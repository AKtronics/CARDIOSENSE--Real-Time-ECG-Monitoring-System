#ifndef CONFIG_H
#define CONFIG_H

// defining input
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>

//defining gpio and adc
#include <driver/gpio.h>
#include <esp_adc/adc_oneshot.h>

//Sampling and processing
#define ADC_SAMPLE_RATE_HZ       500U //500hz
#define SAMPLE_PERIOD_MS         2U //2ms
#define WINDOW_PERIOD_S          10U //10s
#define WINDOW_SIZE              (ADC_SAMPLE_RATE_HZ * WINDOW_PERIOD_S)

//ESP32S port mapping
// ECG Analog Input (ADC1)
#define ECG_ADC_CHANNEL          ADC_CHANNEL_6 // GPIO34
#define ECG_ADC_GPIO             GPIO_NUM_34

// OLED (I2C)
#define I2C_SDA_PIN              GPIO_NUM_21
#define I2C_SCL_PIN              GPIO_NUM_22

//ADC refinement
#define ADC_ATTENUATION          ADC_ATTEN_DB_12
#define ADC_RESOLUTION           ADC_BITWIDTH_12

//ECG Ring Buffer
#define ECG_BUFFER_SIZE          1024U

// Bluetooth
#define BT_DEVICE_NAME           "CardioSense"
#define BT_SEND_INTERVAL_MS      20U     // 50 Hz packet rate

#endif