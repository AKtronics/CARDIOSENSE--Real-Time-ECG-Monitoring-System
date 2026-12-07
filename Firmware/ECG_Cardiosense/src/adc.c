#include "adc.h"
#include <esp_log.h>

//module creation
static const char *TAG = "ADC_MODULE"; //allocating data adc to TAG
static adc_oneshot_unit_handle_t adc_handle = NULL ; //creating ADC handle
static bool adc_initialized = false; //adc ini check flag
 #define ADC_FAULT_RESET_THRESHOLD   50   // ~100ms of continuous failures @ 500Hz

// adc initialization
bool adc_init(void){

   //adc initilization check
   if (adc_initialized){
        ESP_LOGW(TAG, "ADC already initialized");
        return true;
   }
    //create adc (init)
    adc_oneshot_unit_init_cfg_t init_config ={
        .unit_id = ADC_UNIT_1,
        .ulp_mode =ADC_ULP_MODE_DISABLE,
    };

    //adc peripheral
    esp_err_t error = adc_oneshot_new_unit(&init_config, &adc_handle);

    //error check 1: peripheral
    if (error != ESP_OK) {
        ESP_LOGE(TAG, "Failed to initialize ADC unit: %s", esp_err_to_name(error));
        return false;
    }
     //create adc specs(cfg)
     adc_oneshot_chan_cfg_t chan_config={
        .bitwidth = ADC_RESOLUTION,
        .atten = ADC_ATTENUATION,
     }; 
     
     //adc config
     error =adc_oneshot_config_channel(adc_handle,ECG_ADC_CHANNEL,&chan_config) ;

     //error check 2: specs
     if (error!= ESP_OK){
      ESP_LOGE(TAG,"Failed to configure ADC channel:%s",esp_err_to_name(error));
      adc_oneshot_del_unit(adc_handle);
      adc_handle = NULL;
      return false;
     }

     adc_initialized =true;
     ESP_LOGI(TAG,"ADC hardware configured on GPIO %d.",ECG_ADC_GPIO);
     return true;
}     

//reading samples
uint16_t adc_read_sample(void){
   static uint16_t last_valid_sample = 2048;
   static uint16_t consecutive_failures = 0;
   int raw_adc_value =0;

   //error check 3: adc handle 
   if ( adc_initialized && adc_handle != NULL){
      esp_err_t error =adc_oneshot_read(adc_handle, ECG_ADC_CHANNEL, &raw_adc_value);

      //error check 4: adc reading
      if (error != ESP_OK){
         consecutive_failures++;
         ESP_LOGE(TAG, "ADC read failed (%u consecutive): %s",
                      consecutive_failures, esp_err_to_name(error));

         if (consecutive_failures >= ADC_FAULT_RESET_THRESHOLD){
            ESP_LOGW(TAG, "Sustained ADC fault — reinitializing peripheral");
            adc_oneshot_del_unit(adc_handle);
            adc_handle = NULL;
            adc_initialized = false;
            adc_init();
            consecutive_failures = 0;
            }
         return last_valid_sample;
      }
   }
   else{
    ESP_LOGE(TAG,"ADC not initialized.");
    return 0;
   }
   consecutive_failures = 0;

   //clamping adc value
   if(raw_adc_value < 0){
      raw_adc_value = 0;
   } 
    else if(raw_adc_value > 4095){
      raw_adc_value = 4095;
   }
   last_valid_sample = (uint16_t)raw_adc_value;
   return (uint16_t)last_valid_sample ; //returns adc value
}  


