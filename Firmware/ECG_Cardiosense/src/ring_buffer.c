#include "ring_buffer.h"
#include<esp_log.h>
#include <freertos/FreeRTOS.h>

static const char *TAG ="RING_BUFFER" ;
//module variable creation 
static uint16_t buffer[ECG_BUFFER_SIZE];  //buffer of size 1024
static uint16_t head; // head of buffer
static uint16_t tail; //tail of buffer
static uint16_t count; //counts samples in buffer
static bool ring_buffer_initialized = false; //buffer ini. check flag

//spinlock protecting head/tail/count
static portMUX_TYPE rb_mux = portMUX_INITIALIZER_UNLOCKED;

//buffer initialization
bool ring_buffer_init(void){
    if (ring_buffer_initialized){
        ESP_LOGW(TAG, "Ring buffer already initialized");
        return true;
    }
    portENTER_CRITICAL(&rb_mux);
    head = 0;
    tail = 0;
    count = 0;
    portEXIT_CRITICAL(&rb_mux);

    ring_buffer_initialized = true;
    ESP_LOGI(TAG, "Ring buffer initialized.");
    return true;
}
//sample push
bool ring_buffer_push(uint16_t sample){
    if (!ring_buffer_initialized){
        return false;
    }
    
    portENTER_CRITICAL(&rb_mux);
    if (count >= ECG_BUFFER_SIZE){
        tail = (tail + 1) % ECG_BUFFER_SIZE;
        count--; //push push the new sample
    }

    //head operation
    buffer[head]=sample;
    head =(head+1)% ECG_BUFFER_SIZE;
    
    //count increament
    count++;
    portEXIT_CRITICAL(&rb_mux);

    return true;
}

//sample pop
bool ring_buffer_pop(uint16_t *sample){
    if(!ring_buffer_initialized || sample == NULL){
        return false;
    }
    portENTER_CRITICAL(&rb_mux);
    if (count == 0){
        portEXIT_CRITICAL(&rb_mux);
        return false;
    }
    //tail operation
    *sample=buffer[tail];
    tail=(tail+1)%ECG_BUFFER_SIZE;

    //count decreament
    count--;
    portEXIT_CRITICAL(&rb_mux);
    return true;
}

//buffer empty check
bool ring_buffer_empty(void){

    portENTER_CRITICAL(&rb_mux);
    if (count == 0){
        portEXIT_CRITICAL(&rb_mux);
        return true;
    }
    else{
        portEXIT_CRITICAL(&rb_mux);
        return false;
    }
}

//buffer full check
bool ring_buffer_full(void){

    portENTER_CRITICAL(&rb_mux);
    if(count>=ECG_BUFFER_SIZE){
        portEXIT_CRITICAL(&rb_mux);
        return true;
    }
    else{
        portEXIT_CRITICAL(&rb_mux);
        return false;
    }       
}

//buffer count
uint16_t ring_buffer_count(void){
    portENTER_CRITICAL(&rb_mux);
    uint16_t c = count;
    portEXIT_CRITICAL(&rb_mux);
    return c;
}

