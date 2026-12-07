#ifndef BPM_H
#define BPM_H

//adding config
#include "config.h"

// initializes BPM calculation and timers
bool bpm_init(void);

// evaluates the filtered sample for R peak
bool bpm_detect_r_peak(float filtered_sample,uint32_t timestamp_ms);// peak detected -> true

// Retrieves the latest heart rate
uint8_t bpm_get_current(void);

#endif