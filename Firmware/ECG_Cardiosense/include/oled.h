#ifndef OLED_H
#define OLED_H

//adding config
#include "config.h"

//initialize oled display 
bool oled_init(void);

//updating oled
void oled_update(void);

//clearing display
void oled_clear(void);

#endif