#include "oled.h"
#include "oledfont.h"
#include "oledfont_cn.h"
#include "driver/i2c.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "string.h"
#include "ctype.h"

static const char *TAG = "OLED";

#define OLED_I2C_PORT   I2C_NUM_0
#define OLED_SDA_PIN    GPIO_NUM_5
#define OLED_SCL_PIN    GPIO_NUM_4
#define OLED_WIDTH      128
#define OLED_HEIGHT     64

#define ASCII_W         6       /* ASCII 字宽（5 点 + 1 列间距） */
#define CN_W            16      /* 中文字宽 */
#define CN_H            16      /* 中文字高（2 页） */

static uint8_t s_addr = 0x3C;
static uint8_t s_buf[OLED_WIDTH * OLED_HEIGHT / 8];

static bool addr_ack(uint8_t addr)
{
    uint8_t d = 0;
    return i2c_master_write_to_device(OLED_I2C_PORT, addr, &d, 1,
                                     pdMS_TO_TICKS(20)) == ESP_OK;
}

static esp_err_t oled_write_cmd(uint8_t cmd)
{
    uint8_t tx[2] = {0x00, cmd};
    return i2c_master_write_to_device(OLED_I2C_PORT, s_addr,
                                       tx, sizeof(tx), pdMS_TO_TICKS(50));
}

static esp_err_t oled_write_data(const uint8_t *data, uint8_t len)
{
    uint8_t tx[OLED_WIDTH + 1];
    tx[0] = 0x40;
    memcpy(tx + 1, data, len);
    return i2c_master_write_to_device(OLED_I2C_PORT, s_addr,
                                       tx, len + 1, pdMS_TO_TICKS(50));
}

static const uint8_t *font_glyph(char ch)
{
    for (uint16_t i = 0; i < OLED_FONT_COUNT; i++) {
        if (oled_font_table[i].ch == ch) {
            return oled_font_table[i].glyph;
        }
    }
    char up = (char)toupper((uint8_t)ch);
    for (uint16_t i = 0; i < OLED_FONT_COUNT; i++) {
        if (oled_font_table[i].ch == up) {
            return oled_font_table[i].glyph;
        }
    }
    return oled_font_table[0].glyph;
}

static const uint8_t *cn_glyph(uint32_t code)
{
    for (uint16_t i = 0; i < OLED_CN_FONT_COUNT; i++) {
        if (oled_cn_font_table[i].code == code) {
            return oled_cn_font_table[i].glyph;
        }
    }
    return NULL;
}

/* 画一个 ASCII 5x7 字符，col 为起始列 */
static void draw_ascii(uint8_t page, uint8_t col, char ch)
{
    const uint8_t *g = font_glyph(ch);
    for (uint8_t r = 0; r < 7; r++) {
        uint8_t bits = g[r];
        for (uint8_t c = 0; c < 5; c++) {
            uint16_t idx = page * OLED_WIDTH + col + c;
            /* 字模 bit0 在最右列，映射到第 c 列时取 (4-c) 位 */
            if (bits & (1 << (4 - c))) {
                s_buf[idx] |= (1 << r);
            } else {
                s_buf[idx] &= ~(1 << r);
            }
        }
    }
}

/* 画一个 16x16 中文，占 page、page+1 两页，col 为起始列 */
static void draw_cn(uint8_t page, uint8_t col, const uint8_t *glyph)
{
    for (uint8_t pg = 0; pg < 2; pg++) {
        for (uint8_t c = 0; c < CN_W; c++) {
            uint8_t byte = glyph[pg * CN_W + c];
            for (uint8_t r = 0; r < 8; r++) {
                uint16_t idx = (page + pg) * OLED_WIDTH + col + c;
                if (byte & (1 << r)) {
                    s_buf[idx] |= (1 << r);
                } else {
                    s_buf[idx] &= ~(1 << r);
                }
            }
        }
    }
}

/* 解析一个 UTF-8 字符，返回码点；*out_len 为占用字节数 */
static uint32_t utf8_next(const char *s, int *out_len)
{
    uint8_t b0 = (uint8_t)s[0];
    if (b0 < 0x80) {
        *out_len = 1;
        return b0;
    }
    if ((b0 & 0xE0) == 0xC0 && s[1]) {
        *out_len = 2;
        return ((uint32_t)(b0 & 0x1F) << 6) | ((uint32_t)s[1] & 0x3F);
    }
    if ((b0 & 0xF0) == 0xE0 && s[1] && s[2]) {
        *out_len = 3;
        return ((uint32_t)(b0 & 0x0F) << 12) |
               ((uint32_t)(s[1] & 0x3F) << 6) |
               ((uint32_t)s[2] & 0x3F);
    }
    *out_len = 1;
    return b0;
}

void oled_init(void)
{
    i2c_config_t i2c_cfg = {
        .mode = I2C_MODE_MASTER,
        .sda_io_num = OLED_SDA_PIN,
        .scl_io_num = OLED_SCL_PIN,
        .sda_pullup_en = GPIO_PULLUP_ENABLE,
        .scl_pullup_en = GPIO_PULLUP_ENABLE,
        .master.clk_speed = 100000,
    };
    i2c_param_config(OLED_I2C_PORT, &i2c_cfg);
    i2c_driver_install(OLED_I2C_PORT, I2C_MODE_MASTER, 0, 0, 0);

    uint8_t found = 0;
    for (uint8_t a = 0x08; a < 0x78; a++) {
        if (addr_ack(a)) {
            ESP_LOGI(TAG, "I2C 设备应答: 0x%02X", a);
            if (a == 0x3C || a == 0x3D) found = a;
            else if (!found) found = a;
        }
    }
    if (found) {
        s_addr = found;
        ESP_LOGI(TAG, "使用 OLED 地址 0x%02X", s_addr);
    } else {
        ESP_LOGW(TAG, "总线上没有设备应答：查 VCC/GND、SDA(5)/SCL(4) 是否接反或虚接");
    }

    oled_write_cmd(0xAE);   /* 显示关闭 */
    oled_write_cmd(0xD5); oled_write_cmd(0x80);
    oled_write_cmd(0xA8); oled_write_cmd(0x3F);
    oled_write_cmd(0xD3); oled_write_cmd(0x00);
    oled_write_cmd(0x40);
    oled_write_cmd(0x8D); oled_write_cmd(0x14);   /* 电荷泵 */
    oled_write_cmd(0x20); oled_write_cmd(0x00);   /* 页寻址模式 */
    oled_write_cmd(0xA1);   /* 段重映射：左右方向纠正 */
    oled_write_cmd(0xC8);
    oled_write_cmd(0xDA); oled_write_cmd(0x12);
    oled_write_cmd(0x81); oled_write_cmd(0xFF);
    oled_write_cmd(0xD9); oled_write_cmd(0xF1);
    oled_write_cmd(0xDB); oled_write_cmd(0x40);
    oled_write_cmd(0xA4);
    oled_write_cmd(0xA6);
    oled_write_cmd(0xAF);   /* 显示打开 */

    oled_fill(0xFF);        /* 全屏点亮自检 1.5 秒 */
    vTaskDelay(pdMS_TO_TICKS(1500));
    oled_clear();
}

void oled_fill(uint8_t pat)
{
    memset(s_buf, pat, sizeof(s_buf));
    oled_flush();
}

void oled_clear(void)
{
    memset(s_buf, 0, sizeof(s_buf));
    oled_flush();
}

void oled_show_string(uint8_t page, uint8_t col, const char *str)
{
    /* 先清整行（中文占 page、page+1 两页），避免上一条较长文本残留 */
    for (uint8_t c = 0; c < OLED_WIDTH; c++) {
        s_buf[page * OLED_WIDTH + c] = 0;
        s_buf[(page + 1) * OLED_WIDTH + c] = 0;
    }

    uint8_t c = col;
    const char *p = str;

    while (*p != '\0') {
        int n = 1;
        uint32_t code = utf8_next(p, &n);

        if (code < 0x80) {
            if (c > OLED_WIDTH - ASCII_W) break;
            draw_ascii(page, c, (char)code);
            c += ASCII_W;
        } else {
            const uint8_t *g = cn_glyph(code);
            if (g && c <= OLED_WIDTH - CN_W) {
                draw_cn(page, c, g);
            }
            c += CN_W;          /* 缺字也按中文宽占位，保持排版对齐 */
        }
        p += n;
    }
    oled_flush();
}

void oled_flush(void)
{
    for (uint8_t page = 0; page < 8; page++) {
        oled_write_cmd(0xB0 | page);
        oled_write_cmd(0x00);
        oled_write_cmd(0x10);
        oled_write_data(&s_buf[page * OLED_WIDTH], OLED_WIDTH);
    }
}
