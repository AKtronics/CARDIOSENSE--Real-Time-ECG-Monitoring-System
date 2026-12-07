#include "bpm.h"
#include <esp_log.h>
#include <math.h>
#include <string.h>

static const char *TAG = "BPM_DETECTOR";

//system configurations
#define RR_BUFFER_SIZE          8                   // 8 beat buffer for sliding window average
#define MWI_SIZE                75                  // window of 150ms @ 500hz
#define T_WAVE_LIMIT_MS         360                //detects beat upto 360ms 
#define REFRACTORY_MS           200                 // Absolute refractory period
#define MIN_RR_INTERVAL_MS      240                 // MAX BPM 250
#define MAX_RR_INTERVAL_MS      2000                // MIN BPM 30
static bool bpm_initialized = false;

//block states//
//bandpass filter states
static float bp_x[3]={0},bp_y[3]={0};
//differential delay filter states
static float diff_x[5]={0};
//moving window buffer states
static float MWI_buffer[MWI_SIZE]={0};
static float MWI_sum =0.0f;
static int MWI_indx =0;

//signal parameters//
static float prev_mwi = 0.0f; //n-1 buffer value
static float prev_prev_mwi =0.0f; //n-2 buffer value
static uint8_t current_bpm =0; //current bpm
static float current_slope_max =0.0f; //current signal slope
static float prev_slope_max =0.0f; //previous signal slope
static float current_bp_max = 0.0f; //current bandpass peak

//searchback parameters//
static float noise_i =0.0f; //integrated noise
static float noise_f =0.0f; //filtered moise
static uint32_t noise_peak =0;

//threshold parameters//
// integrated parameters
static float spk_i = 0.0f, //signal peak estimate
            npk_i = 0.0f,  //noise peak estimate
            th_i1 = 0.0f,  //primary threshold
            th_i2 = 0.0f;  //searchback threshold
//filtered parameters            
static float spk_f = 0.0f,  //signal peak estimate
            npk_f = 0.0f,   //noise peak estimate
            th_f1 = 0.0f,   //primary threshold
            th_f2 = 0.0f;   //searchback threshold

//bpm timing parameters//
static uint32_t last_qrs_ts = 0; //last peak
static uint32_t rr_avg = 0;      //average peak
static uint32_t rr_buffer[RR_BUFFER_SIZE] = {0}; //buffer setup
static uint8_t  rr_idx = 0 ;     //buffer index
static uint8_t  rr_count = 0;    //buffer count       



//BPM threshold//
static void update_thresholds(void){

    // Primary threshold
    th_i1 = npk_i + 0.25f * (spk_i - npk_i);

    //Searchback threshold
    th_i2 = 0.5f * th_i1;
    th_f1 = npk_f + 0.25f * (spk_f - npk_f);
    th_f2 = 0.5f * th_f1;
}

//BPM update//
static void update_bpm(uint32_t rr_interval){

    //reject physiologically unreasonable RR intervals.
    if (rr_interval < MIN_RR_INTERVAL_MS || rr_interval > MAX_RR_INTERVAL_MS){
        ESP_LOGW(TAG,"RR interval rejected: %lu ms",(unsigned long)rr_interval);
        return;
    }

    //store RR interval
    rr_buffer[rr_idx] = rr_interval;
    rr_idx = (rr_idx + 1)%RR_BUFFER_SIZE;
    
    if (rr_count < RR_BUFFER_SIZE){
        rr_count++;
    }

    //Calculate moving average
    uint32_t rr_sum = 0;
    for (int i = 0; i < rr_count; i++){
        rr_sum += rr_buffer[i];
    }

    if (rr_count > 0){
        rr_avg = rr_sum/rr_count;
    }

    //Convert RR interval to BPM 
    if (rr_avg > 0){
        current_bpm =(uint8_t)(60000UL/rr_avg);
    }
}


//bpm initialization
bool bpm_init(){
    memset(bp_x, 0, sizeof(bp_x)); 
    memset(bp_y, 0, sizeof(bp_y));
    memset(diff_x, 0, sizeof(diff_x));
    memset(MWI_buffer, 0, sizeof(MWI_buffer));
    
    
    MWI_sum = 0.0f; 
    MWI_indx = 0;

    prev_mwi = 0.0f;
    prev_prev_mwi = 0.0f;
    current_bpm = 0;
    current_slope_max = 0.0f;
    prev_slope_max = 0.0f;
    current_bp_max =0.0f;
    noise_i = 0.0f;
    noise_f = 0.0f;
    noise_peak = 0;
    
    //spk_i = 0.10f;
    //npk_i = 0.02f;
    //spk_f = 0.10f;
    //npk_f = 0.02f;
    spk_i = 0.0f;
    npk_i = 0.0f;
    spk_f = 0.0f;
    npk_f = 0.0f;
     // Estimated integrated peak amplitude for an R-wave 
      // Estimated integrated noise floor 
     // Estimated filtered bandpass peak (250 mV above baseline)
     // Estimated filtered bandpass noise floor (20 mV noise ripples)
    
    //updating threshold
    update_thresholds();

    last_qrs_ts = 0; 
    rr_avg = 0; 
    rr_idx = 0;
    rr_count = 0;
    memset(rr_buffer, 0, sizeof(rr_buffer));

    bpm_initialized = true;
    
    ESP_LOGI(TAG, "Strict Pan-Tompkins initialized.");
    return true;
}


//R peak detection
bool bpm_detect_r_peak(float sample, uint32_t timestamp_ms) {
    if (!bpm_initialized){
        return false;
    }
    bool is_beat = false;


    // 1. Bandpass filter(5-15 Hz)//
    bp_x[0] = sample;
    float bp_out = ((0.059f * bp_x[0]) + (0.0f * bp_x[1]) - (0.059f * bp_x[2]) 
                   + (1.868f * bp_y[1]) - (0.883f * bp_y[2]));
    
    // Shift states
    bp_x[2] = bp_x[1]; 
    bp_x[1] = bp_x[0];
    bp_y[2] = bp_y[1]; 
    bp_y[1] = bp_out;

    if (fabsf(bp_out) >current_bp_max) {
        current_bp_max = fabsf(bp_out);
    }


    // 2. 5-Point derivative filter//
    diff_x[0] = bp_out;
    float diff_out = 0.125f* (2.0f*diff_x[0] + diff_x[1] - diff_x[3] - 2.0f * diff_x[4]);
    
    for (int i = 4; i > 0; i--){
        diff_x[i] = diff_x[i - 1];
    }

    if (fabsf(diff_out) > current_slope_max) {
        current_slope_max = fabsf(diff_out);
    }


    // 3. Squaring stage//
    float sq_out = (diff_out*diff_out);


    // 4. Moving Window Integration(150 ms)//
    static uint32_t mwi_sample_counter = 0;
    MWI_sum = fmaxf(0.0f,MWI_sum + sq_out - MWI_buffer[MWI_indx]);
    MWI_buffer[MWI_indx] = sq_out;
    MWI_indx = (MWI_indx + 1) % MWI_SIZE;

    mwi_sample_counter++;
        if (mwi_sample_counter >= 1000){
            float exact_sum = 0.0f;//refreshes value every 1000 sample
            for (int i = 0; i < MWI_SIZE; i++){
                exact_sum += MWI_buffer[i];
            }
            MWI_sum = exact_sum;
            mwi_sample_counter = 0;
        }

    float mwi_out = MWI_sum / MWI_SIZE;

    // 5. Peak finding(local maxima inside the integrated signal)//
    if (prev_mwi > prev_prev_mwi && mwi_out <= prev_mwi){

        float peak_i = prev_mwi;
        float peak_f = current_bp_max;
        uint32_t now = timestamp_ms;
        uint32_t current_rr = (last_qrs_ts > 0) ? (now - last_qrs_ts) : 0;

        // Search-back status flag
        bool searchback_recovered = false;

        //absolute refractory period
        if (last_qrs_ts > 0 && (now - last_qrs_ts) < REFRACTORY_MS){
            // Still in refractory → treat as noise
            npk_i = 0.125f * peak_i + 0.875f * npk_i;
            npk_f = 0.125f * peak_f + 0.875f * npk_f;
            update_thresholds();
        }
        else{
            // Search Back Mechanism //
            // it triggers if no beat is detected within 166% of the running average
            if (rr_avg > 0 && current_rr >(uint32_t)(1.66f *rr_avg)){
                if (noise_i > th_i2 && noise_f > th_f2){

                    // recover the missed beat from saved noise peak registers
                    spk_i = 0.25f * noise_i + 0.75f * spk_i;
                    spk_f = 0.25f * noise_f + 0.75f * spk_f;

                    update_thresholds();

                    update_bpm(noise_peak - last_qrs_ts);

                    last_qrs_ts = noise_peak;
                    is_beat = true;

                    // Search-back successfully recovered a beat
                    searchback_recovered = true;

                    ESP_LOGW(TAG, "Search-back: Beat recovered at %u ms",(uint32_t)(noise_peak));
                
                    // Clear search-back latch to prevent an infinite recursive loop
                    noise_i = 0.0f;
                    noise_f = 0.0f;
                    current_rr = timestamp_ms - last_qrs_ts; // Re-calculate the local interval
                }
            }    
        }
        if (!searchback_recovered){
            //Standard Evaluation//
            if (last_qrs_ts > 0 && current_rr < REFRACTORY_MS) {

            npk_i = 0.125f * peak_i + 0.875f * npk_i;
            npk_f = 0.125f * peak_f + 0.875f * npk_f;
            }

            else if (peak_i > th_i1 && peak_f > th_f1) {
                bool is_t_wave = false;

                // T-Wave discrimination(Slope check)
                if (current_rr < T_WAVE_LIMIT_MS && last_qrs_ts > 0){
                    
                    if (current_slope_max < 0.5f * prev_slope_max){
                        is_t_wave = true;
                        ESP_LOGI(TAG, "T-Wave discriminated at %u ms",(uint32_t)(timestamp_ms));
                    }
                }

                if (!is_t_wave){
                    
                    // Valid QRS Beat Detected
                    spk_i = 0.125f * peak_i + 0.875f * spk_i;
                    spk_f = 0.125f * peak_f + 0.875f * spk_f;
                
                    if (last_qrs_ts > 0) {
                        update_bpm(current_rr);
                        ESP_LOGI(TAG, "QRS Detected! BPM: %u", current_bpm);
                    }

                    last_qrs_ts = timestamp_ms;
                    prev_slope_max = current_slope_max;
                    is_beat = true;

                    // Clear searchback parameters since a real peak was successfully found
                    noise_i = 0.0f;
                    noise_f = 0.0f;
                } 
                else{
                    // Classified as T-Wave noise
                    npk_i = 0.125f * peak_i + 0.875f * npk_i;
                    npk_f = 0.125f * peak_f + 0.875f * npk_f;
                }
            } 
            else{
                // Signal did not cross primary thresholds(noise)
                npk_i = 0.125f * peak_i + 0.875f * npk_i;
                npk_f = 0.125f * peak_f + 0.875f * npk_f;

                // stores the strongest noise peak parameters for searchback recovery
                if (peak_i > noise_i) {
                    noise_i = peak_i;
                    noise_f = peak_f;
                    noise_peak = timestamp_ms;
                }
            }
        
            update_thresholds();
        }

        // resets the peak trackers to prepare for the next window
        current_bp_max = 0.0f;
        current_slope_max = 0.0f;
        
    }

    //shifting previous values 
    prev_prev_mwi = prev_mwi;
    prev_mwi = mwi_out;

    return is_beat;
}

uint8_t bpm_get_current(void) {
    return (uint8_t)(current_bpm);
}
