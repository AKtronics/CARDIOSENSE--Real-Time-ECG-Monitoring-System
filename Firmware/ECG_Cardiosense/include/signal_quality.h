#ifndef SIGNAL_QUALITY_H
#define SIGNAL_QUALITY_H

//adding config
#include "config.h"

//initialize signal quality module
bool signal_quality_init(void);

//processing ecg signal filtered sample
void signal_quality_process(float sample);

//returns signal quality(GOOD,MODERATE,POOR)
char signal_quality_get(void);

#endif
