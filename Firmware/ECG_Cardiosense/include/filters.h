#ifndef FILTERS_H
#define FILTERS_H

// adding config 
#include "config.h"

// initiaizes filter chain
bool filters_init(void);

// processes ADC samples through DSP filters ( Lowpass, Highpass, Notch)
float filters_process(uint16_t raw_sample);

//resetting filter
void filters_reset(void);

#endif