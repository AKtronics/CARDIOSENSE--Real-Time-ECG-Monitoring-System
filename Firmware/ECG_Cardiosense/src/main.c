#include <stdio.h>
#include <esp_log.h>
#include <esp_timer.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <freertos/queue.h>
#include <freertos/freertos_debug.h>
#include <nvs_flash.h>

//all project modules
#include "config.h"
#include "adc.h"
#include "ring_buffer.h"
#include "filters.h"
#include "bpm.h"
#include "signal_quality.h"
#include "oled.h"
#include "packet.h"
#include "bluetooth.h"

#ifndef PIO_UNIT_TESTING// for testing purpose in Platform IO

static const char *TAG = "APP_MAIN";
static const float AMP_GAIN = 1100.0f ; //ecg AFE gain

//dedicated ADC Sampling Task//
static void adc_sampling_task(void *pvParameters){
    
    // Set up precise timing for 500Hz(2ms)
    TickType_t xLastWakeTime = xTaskGetTickCount();
    const TickType_t xFrequency = pdMS_TO_TICKS(SAMPLE_PERIOD_MS);
    
    //core tasks opertion log
    ESP_LOGI(TAG,"ADC Sampling Task started on Core %d", xPortGetCoreID());

    while(1){
        //1. Hardware Acquisition//
        uint16_t raw_val = adc_read_sample();
        
        //2. Push raw sample to ring buffer//
        ring_buffer_push(raw_val);

        //7. Block task until 2ms has passed since last execution
        vTaskDelayUntil(&xLastWakeTime, xFrequency);
    }
}

//ecg processing and batching//
static void ecg_processing_task(void *pvParameters){
    //batching samples for packet creation
    float batch_samples[BATCH_SAMPLE_COUNT];
    int batch_idx = 0;
    
    //core tasks opertion log
    ESP_LOGI(TAG,"ECG Processing Task started on Core %d", xPortGetCoreID());

    while(1){
        uint16_t popped_value = 0;

        //2. Pop raw sample from ring buffer when ready//
        if (ring_buffer_pop(&popped_value)){

            //3. Digital Signal Processing//
            float filtered_val = filters_process(popped_value);

            //4. Evaluate Signal Quality and BPM//
            uint32_t current_time_ms =(uint32_t)(esp_timer_get_time()/1000ULL);
            signal_quality_process(filtered_val);
            bpm_detect_r_peak(filtered_val,current_time_ms);

            //5. Batching for Bluetooth Packets//
            float ecg_mv =(filtered_val/AMP_GAIN)*1000.0f;// back conversion to origanal ecg values (mv)
            batch_samples[batch_idx++] =ecg_mv;

            //when hits 10 samples(BATCH_SAMPLE_COUNT)
            if (batch_idx >= BATCH_SAMPLE_COUNT){
                batch_idx = 0;
                 
                //6. Bluetooth transmission of packets//
                //only generate and transmit if Java client sent "START"
                if (bluetooth_start()){
                    ecg_packet_t pkt;
                    packet_create(&pkt, batch_samples,bpm_get_current(),ADC_SAMPLE_RATE_HZ);//packet creation
                    bluetooth_send_packet(&pkt);//sending packet
                }
            }
        }
        else{
            //Yield CPU briefly if buffer is empty to avoid waiting
            vTaskDelay(1);
        }
    }
}

static void oled_update_task(void *pvParameters){
    while(1){
        oled_update();
        //delay for 1s(1Hz refresh rate)
        vTaskDelay(pdMS_TO_TICKS(1000));
    }
}

void app_main(void){

    //starting project
    ESP_LOGI(TAG,"......................................");
    ESP_LOGI(TAG,"Starting CardioSense Initialization...");
    ESP_LOGI(TAG,"......................................");

    //initialize NVS Flash (Required for Bluetooth controller)
    esp_err_t ret = nvs_flash_init();
    if (ret == ESP_ERR_NVS_NO_FREE_PAGES || ret == ESP_ERR_NVS_NEW_VERSION_FOUND){
        ESP_ERROR_CHECK(nvs_flash_erase());
        ret = nvs_flash_init();
    }
    ESP_ERROR_CHECK(ret);

    //1. initializing all modules//
    if (!adc_init()){ 
        ESP_LOGE(TAG,"ADC Init Failed");
    }
    if (!filters_init()){
        ESP_LOGE(TAG,"Filters Init Failed");
    }
    if (!bpm_init()){
        ESP_LOGE(TAG,"BPM Init Failed");
    }
    if (!signal_quality_init()){
        ESP_LOGE(TAG,"SQI Init Failed");
    }
    if (!ring_buffer_init()){
        ESP_LOGE(TAG,"Ring Buffer Init Failed");
    }
    if (!packet_init()){
        ESP_LOGE(TAG,"Packet Init Failed");
    }
    
    //2. initializing peripherals(I2C & Bluetooth)//
    if (!oled_init()){
        ESP_LOGE(TAG, "OLED Init Failed");
    }
    if (!bluetooth_init()){
        ESP_LOGE(TAG, "Bluetooth Init Failed");
    }
    
    //system initialization log
    ESP_LOGI(TAG,"System ready. Launching FreeRTOS Tasks.");

    //3. create FreeRTOS tasks
    //ADC sampling task gets highest priority (6) and is pinned to Core 1 for strict 2ms timing
    xTaskCreatePinnedToCore(adc_sampling_task, "ADC_Sampling_Task", 2048, NULL, 6, NULL, 1);

    //ECG processing gets high priority (5) and is pinned to Core 1
    xTaskCreatePinnedToCore(ecg_processing_task,"ECG_Task",4096,NULL,5,NULL,1);
    
    //OLED updating gets lower priority (2) and is pinned to Core 0 (leaving Core 1 for critical timing)
    xTaskCreatePinnedToCore(oled_update_task,"OLED_Task",4096,NULL,2,NULL,0);

}
#endif