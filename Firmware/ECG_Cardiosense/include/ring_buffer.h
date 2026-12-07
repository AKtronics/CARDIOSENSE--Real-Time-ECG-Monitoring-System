#ifndef RING_BUFFER_H
#define RING_BUFFER_H

//adding config
#include "config.h"

//iniialize ring buffer
bool ring_buffer_init(void);

//sample push to buffer
bool ring_buffer_push(uint16_t sample);

//sample pop to buffer
bool ring_buffer_pop(uint16_t *sample);

//check buffer emplty
bool ring_buffer_empty(void);

//check buffer full
bool ring_buffer_full(void);

//current samples in buffer
uint16_t ring_buffer_count(void);

#endif