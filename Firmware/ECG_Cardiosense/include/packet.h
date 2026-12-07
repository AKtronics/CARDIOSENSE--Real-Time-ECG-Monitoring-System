#ifndef PACKET_H
#define PACKET_H

//include config
#include "config.h"

//packet limits
#define BATCH_SAMPLE_COUNT 10
#define PACKET_MAX_STR_LEN 256

// packet structure
typedef struct
{
    uint16_t packet_id;
    uint32_t timestamp_ms;
    uint16_t sampling_rate;
    char sqi_str[10]; 
    float ecg_samples[BATCH_SAMPLE_COUNT];
    uint8_t bpm;
} ecg_packet_t;

//initialize packet
bool packet_init(void);

//packet generation
void packet_create(ecg_packet_t *packet, const float *samples, uint8_t bpm, uint16_t sampling_rate);

//comma/delimeter separated packet payload string
size_t packet_format_payload(const ecg_packet_t *pkt, char *out_str, size_t max_len);

#endif