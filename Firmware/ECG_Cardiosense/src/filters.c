#include "filters.h"
#include <esp_log.h>
#include <math.h>
#include <string.h>
#include "esp_err.h"
#include "esp_adc/adc_cali.h"
#include "esp_adc/adc_cali_scheme.h"

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

#ifndef BIQUAD_ARRAY_SIZE
#define BIQUAD_ARRAY_SIZE 3
#endif
static const char *TAG = "FILTER CHAIN";

//ADC calibration
static adc_cali_handle_t adc_cali_handle = NULL;
static bool adc_calibration_ready = false;

static bool adc_calibration_init(void)
{
    if (adc_calibration_ready)
    {
        ESP_LOGI(TAG, "ADC calibration already initialized");
        return true;
    }

    adc_cali_line_fitting_config_t cali_config = {.unit_id = ADC_UNIT_1,.atten = ADC_ATTENUATION,
        .bitwidth = ADC_RESOLUTION,.default_vref = 0};

    esp_err_t error = adc_cali_create_scheme_line_fitting(&cali_config, &adc_cali_handle);

    if (error != ESP_OK)
    {
        ESP_LOGE(TAG, "ADC calibration initialization failed: %s", esp_err_to_name(error));
        adc_cali_handle = NULL;
        return false;
    }

    adc_calibration_ready = true;

    ESP_LOGI(TAG, "ADC line-fitting calibration initialized.");
    return true;
}

//filter configurations
static const float SAMPLE_RATE =   (float)(ADC_SAMPLE_RATE_HZ) ;
static const float HPF_CUTOFF =    0.5f ;
static const float LPF_CUTOFF =    100.0f;
static const float NOTCH_CUTOFF =  50.0f ;
static const float  NOTCH_Q =      10.0f;

//discrete coefficients
static float hpf_b0,hpf_b1,hpf_a1;
static float lpf_b0,lpf_b1,lpf_a1;
static float notch_b0,notch_b1,notch_b2,notch_a1,notch_a2;

//filter states
static float hpf_x0 = 0.0f ;
static float hpf_y0 = 0.0f;

static float lpf_y0 =0.0f;
static float lpf_x0 =0.0f;

static float notch_x0[BIQUAD_ARRAY_SIZE]={0.0f,0.0f,0.0f};
static float notch_y0[BIQUAD_ARRAY_SIZE]={0.0f,0.0f,0.0f};

//computing filter coffecients using Bilinear Transformation
static void BLT_coeff(void){
    // time period = sample rate^-1
    float T = 1.0f/SAMPLE_RATE;

    //HPF coeffecients//

    //digital angular frequency
    float omega_hp = (2.0f/T)* tanf((float)M_PI * HPF_CUTOFF * T);

    //denominator normalization factor
    float D_hp = 2.0f + (omega_hp * T);

    hpf_b0 = 2.0f/D_hp;
    hpf_b1 = -2.0f/D_hp;
    hpf_a1 = ((omega_hp * T) - 2.0f)/D_hp;

    //LPF coeffecients//

    //digital angular frequency
    float omega_lp = (2.0f/T)* tanf((float)M_PI * LPF_CUTOFF * T);

    //denominator normalization factor
    float D_lp = 2.0f + (omega_lp * T);

    lpf_b0 = (omega_lp * T)/D_lp;
    lpf_b1 = lpf_b0;
    lpf_a1 = ((omega_lp * T) - 2.0f)/D_lp;

    //NOTCH coeffecients//

    //digital angular frequency
    float omega_notch = (2.0f/T)* tanf((float)M_PI *NOTCH_CUTOFF*T);

    //bilinear constant(2/T)
    float K = 2.0f*SAMPLE_RATE;
    
    //transfer function numerators
    float num_z0 = (K*K)+ (omega_notch*omega_notch);
    float num_z_1 = (-2.0f*(K*K)) + (2.0f*(omega_notch*omega_notch));
    float num_z_2 = (K*K) + (omega_notch*omega_notch);
    
    //transefer function denominators
    float den_z0 = (K*K) + ((omega_notch/NOTCH_Q)*K) + (omega_notch*omega_notch);
    float den_z_1 = (-2.0f*(K*K)) + (2.0f*(omega_notch*omega_notch));
    float den_z_2 = (K*K) - ((omega_notch/NOTCH_Q) *K) + (omega_notch*omega_notch);
    
    //coeffecient normalization 
    notch_b0 = num_z0 / den_z0;
    notch_b1 = num_z_1 / den_z0;
    notch_b2 = num_z_2 / den_z0;
    notch_a1 = den_z_1 / den_z0;
    notch_a2 = den_z_2 / den_z0;

    //console log
    ESP_LOGI(TAG, "Calculated HPF (0.5Hz): b0=%f, b1=%f, a1=%f", hpf_b0, hpf_b1, hpf_a1);
    ESP_LOGI(TAG, "Calculated LPF (100Hz): b0=%f, b1=%f, a1=%f", lpf_b0, lpf_b1, lpf_a1);
    ESP_LOGI(TAG, "Calculated Notch (50Hz): b0=%f, b1=%f, b2=%f, a1=%f, a2=%f", notch_b0, notch_b1, notch_b2, notch_a1, notch_a2);
}

//filter initialization
bool filters_init(void){

    if (!adc_calibration_init())
    {
        ESP_LOGE(TAG, "Filter initialization aborted: ADC calibration failed.");
        return false;
    }
    
    ESP_LOGI(TAG, "ADC calibrated successfully.");
    
    BLT_coeff();//computes all coeffecients
    filters_reset();//resets filter states
    ESP_LOGI(TAG, "Digital filters initialized successfully.");
    return true;
}


//filter reset
void filters_reset(void){
    hpf_x0 = 0.0f ;
    hpf_y0 = 0.0f;
    lpf_x0 = 0.0f;
    lpf_y0 =0.0f;
    memset(notch_x0, 0, sizeof(notch_x0));//resets input notch array using memset
    memset(notch_y0, 0, sizeof(notch_y0));//resets input notch array using memset
}

//filter chain processing
float filters_process(uint16_t raw_sample){
    //value conversion
    float input; 
    if (adc_calibration_ready && adc_cali_handle != NULL){
        int voltage_mv = 0;
        esp_err_t error = adc_cali_raw_to_voltage(adc_cali_handle, raw_sample, &voltage_mv);

        if (error == ESP_OK){
         // Calibrated conversion
         input = (float)voltage_mv/1000.0f;// Convert mV to Volts
        }
        else{
        // Calibration conversion failed for this sample.
        input = ((float)raw_sample * 3.3f)/4095.0f; //nominal fallback conversion
        }
    } 
    else{
        input = ((float)raw_sample * 3.3f)/4095.0f; // nominal fallback conversion
    }

    //HFP (0.5 Hz)
    float hp_out = (hpf_b0*input) + (hpf_b1*hpf_x0) - (hpf_a1*hpf_y0);
    hpf_x0 =input;
    hpf_y0 =hp_out; //returns hpf output

    //LPF (125 Hz)
    float lp_out = (lpf_b0*hp_out) + (lpf_b1*lpf_x0) - (lpf_a1*lpf_y0);
    lpf_x0 =hp_out;
    lpf_y0 =lp_out; //returns lpf output

    // 3. Notch filter (50 Hz Rejection)
    notch_x0[2] = notch_x0[1];
    notch_x0[1] = notch_x0[0];
    notch_x0[0] = lp_out;

    notch_y0[2] = notch_y0[1];
    notch_y0[1] = notch_y0[0];
    
    notch_y0[0] = ((notch_b0*notch_x0[0]) + 
                    (notch_b1*notch_x0[1]) + 
                    (notch_b2*notch_x0[2]) - 
                    (notch_a1*notch_y0[1]) - 
                    (notch_a2*notch_y0[2]));

    return notch_y0[0];//returns biquad notch filter output
}