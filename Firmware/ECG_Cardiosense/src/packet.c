#include "packet.h"
#include "signal_quality.h"
#include <esp_timer.h>
#include <esp_log.h>

static const char *TAG = "PACKET";
static uint16_t g_packet_id = 0;//default packet id

//packet initialization
bool packet_init(void){
    g_packet_id = 0;
    ESP_LOGI(TAG,"Packet generator initialized. ID reset to 0.");
    return true;
}

//packet creation
void packet_create(ecg_packet_t *packet,const float *samples,uint8_t bpm,uint16_t sampling_rate){
    if (packet == NULL || samples == NULL) {
        ESP_LOGE(TAG,"Packet creation failed: NULL pointer");//error log for missing packet and sample
        return;
    }

    //1.assigning metadata
    packet->packet_id = g_packet_id++;
    packet->timestamp_ms = (uint32_t)(esp_timer_get_time()/1000ULL);
    packet->sampling_rate = sampling_rate;
    packet->bpm = bpm;

    //2.setting up internal SQI char to string
    char sqi_grade = signal_quality_get();
    if (sqi_grade == 'G') {
        strncpy(packet->sqi_str, "GOOD", sizeof(packet->sqi_str)-1);
        packet->sqi_str[sizeof(packet->sqi_str) - 1] = '\0';
    } 
    else if (sqi_grade == 'M'){
        strncpy(packet->sqi_str,"MODERATE",sizeof(packet->sqi_str)-1);
        packet->sqi_str[sizeof(packet->sqi_str) - 1] = '\0';
    } 
    else{
        strncpy(packet->sqi_str,"POOR",sizeof(packet->sqi_str)-1);
        packet->sqi_str[sizeof(packet->sqi_str) - 1] = '\0';
    }

    //3.copy the batch of 10 samples
    memcpy(packet->ecg_samples, samples, sizeof(float)*BATCH_SAMPLE_COUNT);
}

//payload creation
size_t packet_format_payload(const ecg_packet_t *pkt,char *out_str,size_t max_len) {
    if (pkt == NULL || out_str == NULL){
        return 0;
    }

    char samples_str[160] = {0};
    int offset = 0;
    
    // Part 1: Format 10 floats using %.4f precision (e.g., 1.6523)
    for (int i = 0; i < BATCH_SAMPLE_COUNT; i++) {
        offset += snprintf(samples_str + offset, sizeof(samples_str) - offset,
                           "%.4f%s", pkt->ecg_samples[i], (i == BATCH_SAMPLE_COUNT - 1) ? "" : ",");
    }

    // Part 2 & 3: Combine with metrics and metadata using Pipes (|)
    int len = snprintf(out_str, max_len,
                       "%s|%u,%s|%u,%u,%u\n",
                       samples_str,
                       pkt->bpm,
                       pkt->sqi_str,
                       (unsigned)pkt->timestamp_ms,
                       pkt->packet_id,
                       pkt->sampling_rate);

    return (len > 0 && (size_t)len < max_len) ? (size_t)len : 0;
}