#include "oled.h"
#include "bpm.h"
#include "signal_quality.h"
#include "config.h"

#include <esp_log.h>
#include <esp_timer.h>
#include <driver/i2c.h>
#include <stdio.h>
#include <string.h>

static const char *TAG = "OLED_DISPLAY";

//oled config
#define OLED_I2C_ADDR   0x3C//default i2c address for o.96 oled display
#define OLED_WIDTH      128//horizontal resolution
#define OLED_HEIGHT     64//vertical resolution
#define OLED_BUF_SIZE   (OLED_WIDTH*OLED_HEIGHT/8)//frame buffer size (128 pixels * 64 pixels)/8 bits per byte = 1024 bytes

static uint8_t oled_buffer[OLED_BUF_SIZE];//oled frame buffer


// Compact 5x7 ASCII Font Table (ASCII 32 ' ' to 90 'Z')//
static const uint8_t font5x7[][5] = {
    {0x00, 0x00, 0x00, 0x00, 0x00}, // Space
    {0x00, 0x00, 0x5F, 0x00, 0x00}, // !
    {0x00, 0x07, 0x00, 0x07, 0x00}, // "
    {0x14, 0x7F, 0x14, 0x7F, 0x14}, // #
    {0x24, 0x2A, 0x7F, 0x2A, 0x12}, // $
    {0x23, 0x13, 0x08, 0x64, 0x62}, // %
    {0x36, 0x49, 0x55, 0x22, 0x50}, // &
    {0x00, 0x05, 0x03, 0x00, 0x00}, // '
    {0x00, 0x1C, 0x22, 0x41, 0x00}, // (
    {0x00, 0x41, 0x22, 0x1C, 0x00}, // )
    {0x14, 0x08, 0x3E, 0x08, 0x14}, // *
    {0x08, 0x08, 0x3E, 0x08, 0x08}, // +
    {0x00, 0x50, 0x30, 0x00, 0x00}, // ,
    {0x08, 0x08, 0x08, 0x08, 0x08}, // -
    {0x00, 0x60, 0x60, 0x00, 0x00}, // .
    {0x20, 0x10, 0x08, 0x04, 0x02}, // /
    {0x3E, 0x51, 0x49, 0x45, 0x3E}, // 0
    {0x00, 0x42, 0x7F, 0x40, 0x00}, // 1
    {0x42, 0x61, 0x51, 0x49, 0x46}, // 2
    {0x21, 0x41, 0x45, 0x4B, 0x31}, // 3
    {0x18, 0x14, 0x12, 0x7F, 0x10}, // 4
    {0x27, 0x45, 0x45, 0x45, 0x39}, // 5
    {0x3C, 0x4A, 0x49, 0x49, 0x30}, // 6
    {0x01, 0x71, 0x09, 0x05, 0x03}, // 7
    {0x36, 0x49, 0x49, 0x49, 0x36}, // 8
    {0x06, 0x49, 0x49, 0x29, 0x1E}, // 9
    {0x00, 0x36, 0x36, 0x00, 0x00}, // :
    {0x00, 0x56, 0x36, 0x00, 0x00}, // ;
    {0x08, 0x14, 0x22, 0x41, 0x00}, // <
    {0x14, 0x14, 0x14, 0x14, 0x14}, // =
    {0x00, 0x41, 0x22, 0x14, 0x08}, // >
    {0x02, 0x01, 0x51, 0x09, 0x06}, // ?
    {0x32, 0x49, 0x79, 0x41, 0x3E}, // @
    {0x7E, 0x11, 0x11, 0x11, 0x7E}, // A
    {0x7F, 0x49, 0x49, 0x49, 0x36}, // B
    {0x3E, 0x41, 0x41, 0x41, 0x22}, // C
    {0x7F, 0x41, 0x41, 0x22, 0x1C}, // D
    {0x7F, 0x49, 0x49, 0x49, 0x41}, // E
    {0x7F, 0x09, 0x09, 0x09, 0x01}, // F
    {0x3E, 0x41, 0x49, 0x49, 0x7A}, // G
    {0x7F, 0x08, 0x08, 0x08, 0x7F}, // H
    {0x00, 0x41, 0x7F, 0x41, 0x00}, // I
    {0x20, 0x40, 0x41, 0x3F, 0x01}, // J
    {0x7F, 0x08, 0x14, 0x22, 0x41}, // K
    {0x7F, 0x40, 0x40, 0x40, 0x40}, // L
    {0x7F, 0x02, 0x0C, 0x02, 0x7F}, // M
    {0x7F, 0x04, 0x08, 0x10, 0x7F}, // N
    {0x3E, 0x41, 0x41, 0x41, 0x3E}, // O
    {0x7F, 0x09, 0x09, 0x09, 0x06}, // P
    {0x3E, 0x41, 0x51, 0x21, 0x5E}, // Q
    {0x7F, 0x09, 0x19, 0x29, 0x46}, // R
    {0x46, 0x49, 0x49, 0x49, 0x31}, // S
    {0x01, 0x01, 0x7F, 0x01, 0x01}, // T
    {0x3F, 0x40, 0x40, 0x40, 0x3F}, // U
    {0x1F, 0x20, 0x40, 0x20, 0x1F}, // V
    {0x3F, 0x40, 0x38, 0x40, 0x3F}, // W
    {0x63, 0x14, 0x08, 0x14, 0x63}, // X
    {0x07, 0x08, 0x70, 0x08, 0x07}, // Y
    {0x61, 0x51, 0x49, 0x45, 0x43}  // Z
};

//i2c control command for oled
static void ssd1306_send_cmd(uint8_t cmd) {
    i2c_cmd_handle_t link = i2c_cmd_link_create();
    i2c_master_start(link);
    i2c_master_write_byte(link, (OLED_I2C_ADDR << 1) | I2C_MASTER_WRITE, true);// transmit I2C device address with WRITE flag bit (R/W = 0)

    //control byte
    i2c_master_write_byte(link, 0x00, true);
    i2c_master_write_byte(link, cmd, true);
    i2c_master_stop(link);
    i2c_master_cmd_begin(I2C_NUM_0, link, pdMS_TO_TICKS(100));// execute I2C with 100ms maximum timeout window
    i2c_cmd_link_delete(link);
}

//buffer data transmission
static void ssd1306_flush_buffer(void) {
    ssd1306_send_cmd(0x21); ssd1306_send_cmd(0); ssd1306_send_cmd(OLED_WIDTH - 1);
    ssd1306_send_cmd(0x22); ssd1306_send_cmd(0); ssd1306_send_cmd((OLED_HEIGHT/8) - 1);

    i2c_cmd_handle_t link = i2c_cmd_link_create();
    i2c_master_start(link);
    i2c_master_write_byte(link, (OLED_I2C_ADDR << 1) | I2C_MASTER_WRITE, true);
    i2c_master_write_byte(link, 0x40, true);
    i2c_master_write(link, oled_buffer, OLED_BUF_SIZE, true);
    i2c_master_stop(link);
    i2c_master_cmd_begin(I2C_NUM_0, link, pdMS_TO_TICKS(100));
    i2c_cmd_link_delete(link);
}

//oled pixel setup
static void draw_pixel(int x, int y, bool on) {
    if (x < 0 || x >= OLED_WIDTH || y < 0 || y >= OLED_HEIGHT) return;
    if (on){
        oled_buffer[x + (y / 8) * OLED_WIDTH] |= (1 << (y % 8));
    } 
    else{
        oled_buffer[x + (y / 8) * OLED_WIDTH] &= ~(1 << (y % 8));
    }
}

//oled character setup
static void draw_char(int x, int y, char c) {
    if (c >= 'a' && c <= 'z') c -= 32; // convert lowercase to uppercase
    if (c < 32 || c > 90) c = ' ';
    
    int font_idx = c - 32;
    for (int i = 0; i < 5; i++){
        uint8_t line = font5x7[font_idx][i];
        for (int j = 0; j < 7; j++){
            if (line & (1 << j)){
                draw_pixel(x + i, y + j, true);
            }
        }
    }
}

//oled string setup
static void draw_string(int x, int y, const char *str) {
    while (*str) {
        draw_char(x, y, *str);
        x += 6; // 5px char width + 1px spacing
        str++;
    }
}

//oled line setup
static void draw_hline(int x, int y, int width) {
    for (int i = 0; i < width; i++) {
        draw_pixel(x + i, y, true);
    }
}

//oled initialization
bool oled_init(void) {
    i2c_config_t conf = {
        .mode = I2C_MODE_MASTER,
        .sda_io_num = I2C_SDA_PIN,
        .sda_pullup_en = GPIO_PULLUP_ENABLE,
        .scl_io_num = I2C_SCL_PIN,
        .scl_pullup_en = GPIO_PULLUP_ENABLE,
        .master.clk_speed = 400000,
    };
    
    //i2c setup
    i2c_param_config(I2C_NUM_0, &conf);
    esp_err_t err = i2c_driver_install(I2C_NUM_0, conf.mode, 0, 0, 0);

    if(err ==ESP_OK){
        ESP_LOGI(TAG,"I2C driver installed successfully");
    } 
    else if(err ==ESP_ERR_INVALID_STATE){
        //driver already installed
        ESP_LOGW(TAG,"I2C driver already installed, continuing");
    } 
    else{
        ESP_LOGE(TAG,"I2C driver install failed: %s",esp_err_to_name(err));
        return false;
    }

    // SSD1306 OLED command initialization sequence
    ssd1306_send_cmd(0xAE); // Display OFF
    ssd1306_send_cmd(0xD5); ssd1306_send_cmd(0x80); //set clock ratio
    ssd1306_send_cmd(0xA8); ssd1306_send_cmd(0x3F); //multiplex ratio 64
    ssd1306_send_cmd(0xD3); ssd1306_send_cmd(0x00); //display offset 0
    ssd1306_send_cmd(0x40);                          //start line 0
    ssd1306_send_cmd(0x8D); ssd1306_send_cmd(0x14); //enable charge pump
    ssd1306_send_cmd(0x20); ssd1306_send_cmd(0x00);  // horizontal addressing mode
    ssd1306_send_cmd(0xA1);                         //segment re-map
    ssd1306_send_cmd(0xC8);                         //COM scan direction
    ssd1306_send_cmd(0xDA); ssd1306_send_cmd(0x12); //COM pins hardware config
    ssd1306_send_cmd(0x81); ssd1306_send_cmd(0xCF); //contrast
    ssd1306_send_cmd(0xD9); ssd1306_send_cmd(0xF1); //Pre-charge
    ssd1306_send_cmd(0xDB); ssd1306_send_cmd(0x40); //VCOMH deselect
    ssd1306_send_cmd(0xA4);                         //output follows RAM
    ssd1306_send_cmd(0xA6);                         //normal display
    ssd1306_send_cmd(0xAF);                          //display ON

    //oled error log
    oled_clear();
    ESP_LOGI(TAG, "Native SSD1306 OLED initialized successfully");
    return true;
}

//oled data refresh
void oled_clear(void){
    memset(oled_buffer, 0x00, sizeof(oled_buffer));
    ssd1306_flush_buffer();
}

//oled data updation
void oled_update(void){
    char buf[24];

    uint8_t bpm=bpm_get_current();
    char sqi_grade=signal_quality_get();

    uint64_t uptime_us =esp_timer_get_time();
    uint32_t total_sec =(uint32_t)(uptime_us/1000000ULL);
    uint32_t hrs  =total_sec/3600;
    uint32_t mins =(total_sec % 3600)/60;
    uint32_t secs =total_sec % 60;

    const char *sqi_str ="POOR";//poor sqi
    if (sqi_grade =='G') sqi_str ="GOOD";//good sqi
    else if (sqi_grade =='M') sqi_str ="MODERATE";//moderate sqi

    memset(oled_buffer,0x00,sizeof(oled_buffer));

    // Header
    draw_string(0, 0,"CARDIOSENSE - LIVE");
    draw_hline(0, 9, 128);

    //row 1: BPM//
    draw_string(0,16,"BPM");
    if (bpm == 0){
        draw_string(56,16,"--- BPM");
    }
    else{
        snprintf(buf, sizeof(buf),"%u BPM",bpm);
        draw_string(56,16,buf);
    }

    //row 2: SQI//
    draw_string(0,28,"SQI");
    draw_string(56,28,sqi_str);

    //row 3: Sample Rate//
    draw_string(0,40,"SAMPLE");
    snprintf(buf,sizeof(buf),"%d HZ",ADC_SAMPLE_RATE_HZ);
    draw_string(56,40,buf);

    //row 4: Time//
    draw_string(0,52,"TIME");
    snprintf(buf,sizeof(buf),"%02u:%02u:%02u",(unsigned)hrs,(unsigned)mins,(unsigned)secs);
    draw_string(56,52,buf);

    ssd1306_flush_buffer();
}