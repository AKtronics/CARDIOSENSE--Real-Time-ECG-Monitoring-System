#ifndef ADC_H
#define ADC_H

// adding config 
#include "config.h"

//adc functions
bool adc_init(void);
uint16_t adc_read_sample(void);

#endif