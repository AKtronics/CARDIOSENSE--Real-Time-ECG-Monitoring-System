#include "signal_quality.h"
#include <esp_log.h>
#include <string.h>

static const char *TAG = "SIGNAL_QUALITY";

//buffer size
#define SQI_BUFFER_SIZE   ADC_SAMPLE_RATE_HZ  //1s buffer @ 500hz

//1.rail clipping 

#define V_RAIL_POS        1.65f               //+1.65V positive half saturation limit
#define V_RAIL_NEG        -1.65f              //-1.65V negative half saturation limit
#define V_RAIL_COUNT_MAX  100u                // max 10 rail crossover allowed

//2.peak to peak amplitude
#define VPP_MAX_ALLOWED   3.30f               //maximum 1.3 Vpp allowed (3mv)

//3.zeo crossing noise check(ZCR)
#define ZCR_MAX_GOOD      55u                // maximum zcr allowed for good SQI 
#define ZCR_MAX_MODERATE  85u                 // maximum zcr allowed for moderate SQI
#define ZCR_MIN_GOOD      4u                  // minimum zcr allowed for good SQI 
//   ZCR | Grade    |
//   < 4 | Poor     |
//  4–55 | Good     |
// 56–85 | Moderate |
//  > 85 | Poor     |


//parameters//
//buffer(ping pong buffer)
static float A_buffer[SQI_BUFFER_SIZE]={0};   //default buffer
static float B_buffer[SQI_BUFFER_SIZE]={0};   //shift buffer
static bool active_buffer;                    // false = Write to A, true = Write to B
static uint16_t write_idx = 0;                //write index to check max buffer size for each buffer
static volatile char latest_sqi_grade = 'P';  // defaults to 'P' until 1st frame evaluates

//zcr global variable
static float prev_samp =0.0f;//initialized at 0 then maintains previous sample continuity along buffers

//rail clipping check//
static bool rail_clipping(const float buffer[SQI_BUFFER_SIZE]){

    //rail crossover counter
    uint16_t rail_count = 0;

    for (int i = 0;i<SQI_BUFFER_SIZE;i++){
        float sample = buffer[i];
        if(sample > V_RAIL_POS || sample < V_RAIL_NEG){
            rail_count++;
        }
    }
    if(rail_count>V_RAIL_COUNT_MAX){
        //rail clipping not allowed
        return  true;
    }
    else{
        return false;
        //rail clipping allowed
    }
      
}

//Vpp check//
static float V_peak_to_peak(const float buffer[SQI_BUFFER_SIZE]){

    //peak to peak amplitude values 
    float vmax =buffer[0];
    float vmin= buffer[0];
    float vpp =0.0f;

    for (int i = 1;i<SQI_BUFFER_SIZE;i++){
        float sample = buffer[i];

        if(sample>vmax){
            vmax=buffer[i];
        }
        if(sample<vmin){
            vmin=buffer[i];
        }
    }
    vpp =(vmax-vmin);
    return  vpp;
}

//ZCR check//
static char zcr_check(const float buffer[SQI_BUFFER_SIZE]){

    //ZCR sample states
    uint16_t zcr_count=0;

    for (int i = 0;i<SQI_BUFFER_SIZE;i++){
        float samp = buffer[i];
        if(prev_samp*samp <0.0f){
            zcr_count++;
        }
        prev_samp =samp;
    }
    if(zcr_count>ZCR_MAX_MODERATE || zcr_count<ZCR_MIN_GOOD){
        return 'P';//poor
    }
    else if(zcr_count>ZCR_MAX_GOOD && zcr_count <=ZCR_MAX_MODERATE){
        return 'M';//moderate
    }
    else{
        return 'G';//good
    }    
}

//SQI evaluation//
static char evaluate_sqi(const float buffer[SQI_BUFFER_SIZE]){
    //Rail saturation check
    if (rail_clipping(buffer)){
        ESP_LOGW(TAG, "SQI: Rail clipping detected");
        return 'P';
    }    
    else{
        //Max Vpp check
        float vpp = V_peak_to_peak(buffer);
        if (vpp > VPP_MAX_ALLOWED) {
            ESP_LOGW(TAG, "SQI: Excess amplitude Vpp = %.3fV", vpp);
            return 'P';
        }
        else{
            // Stage 3: Zero-crossing frequency evaluation
            char grade = zcr_check(buffer);
            ESP_LOGI(TAG, "SQI Evaluated: Grade '%c' (Vpp = %.3fV)", grade, vpp);
            return grade;
        }
    }
}

//SQI initialization
bool signal_quality_init(void){

    write_idx=0;
    active_buffer=false;
    latest_sqi_grade='P';
    prev_samp=0.0f;

    memset(A_buffer,0,sizeof(A_buffer));
    memset(B_buffer,0,sizeof(B_buffer));

    ESP_LOGI(TAG,"Signal Quality initialized successfully (Frame Size: %d)", SQI_BUFFER_SIZE);
    return true;
}

//SQI processing 
void signal_quality_process(float sample){

    //ping pong buffer setup
    // Push incoming sample to active write buffer
    float *current_write_buf = active_buffer ? B_buffer : A_buffer;
    current_write_buf[write_idx++] = sample;

    // Check if 1-n frame is full
    if (write_idx >= SQI_BUFFER_SIZE) {
        float *eval_buf = current_write_buf;

        // Ping-pong swap, switches write pointer to secondary buffer
        active_buffer = !active_buffer;
        write_idx = 0;

        // Process full frame and update global SQI result
        latest_sqi_grade = evaluate_sqi(eval_buf);
    }
}

//current SQI 
char signal_quality_get(void){
    return latest_sqi_grade;
}