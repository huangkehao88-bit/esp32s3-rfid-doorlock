#include <stdio.h>
#include <string.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/queue.h"
#include "nvs_flash.h"
#include "esp_log.h"

#include "rfid.h"
#include "oled.h"
#include "servo.h"
#include "beep.h"
#include "led.h"
#include "encoder.h"
#include "key.h"
#include "light.h"

static const char *TAG = "DOOR";

#define MAX_CARDS        8
#define HOLD_MIN         1
#define HOLD_MAX         10
#define WAIT_TIMEOUT_MS  15000   /* 录卡/删卡等待刷卡超时 */
#define MSG_TIMEOUT_MS   3000    /* 结果提示停留时间 */
#define DENY_TIMEOUT_MS  2000

typedef enum { EVT_CARD = 1, EVT_KEY_ADD, EVT_KEY_DEL } evt_type_t;
typedef struct {
    evt_type_t type;
    uint8_t    uid[4];
} evt_t;

typedef enum {
    ST_IDLE, ST_OPEN, ST_DENIED, ST_LEARN, ST_DEL, ST_MSG
} state_t;

static QueueHandle_t s_evt_queue;
static state_t  s_state = ST_IDLE;
static uint8_t  s_whitelist[MAX_CARDS][4];
static uint8_t  s_card_count = 0;
static uint8_t  s_uid[4] = {0};
static char     s_uid_str[24] = {0};
static int8_t   s_match_idx = -1;
static char     s_msg[24] = {0};
static uint8_t  s_hold_s = 3;
static TickType_t s_state_tick = 0;

/* ------------------------- 白名单（NVS 掉电保存） ------------------------- */

static void wl_load(void)
{
    nvs_handle_t h;
    if (nvs_open("lock", NVS_READONLY, &h) != ESP_OK) {
        return;
    }
    uint8_t buf[MAX_CARDS * 4];
    size_t len = sizeof(buf);
    if (nvs_get_blob(h, "uids", buf, &len) == ESP_OK) {
        uint8_t loaded = (uint8_t)(len / 4);
        /* 去重：旧数据可能残留重复卡号，避免删一张还剩一张 */
        s_card_count = 0;
        for (uint8_t i = 0; i < loaded && s_card_count < MAX_CARDS; i++) {
            int dup = -1;
            for (uint8_t j = 0; j < s_card_count; j++) {
                if (memcmp(s_whitelist[j], &buf[i * 4], 4) == 0) { dup = j; break; }
            }
            if (dup < 0) {
                memcpy(s_whitelist[s_card_count], &buf[i * 4], 4);
                s_card_count++;
            }
        }
    }
    nvs_close(h);

    ESP_LOGI(TAG, "白名单加载完成，共 %d 张", s_card_count);
    for (uint8_t i = 0; i < s_card_count; i++) {
        ESP_LOGI(TAG, "  [%d] %02X %02X %02X %02X", i,
                 s_whitelist[i][0], s_whitelist[i][1],
                 s_whitelist[i][2], s_whitelist[i][3]);
    }
}

static void wl_save(void)
{
    nvs_handle_t h;
    if (nvs_open("lock", NVS_READWRITE, &h) != ESP_OK) {
        ESP_LOGE(TAG, "NVS 打开失败，白名单未保存");
        return;
    }
    if (s_card_count == 0) {
        nvs_erase_key(h, "uids");                 /* 空名单直接擦除，避免旧 blob 残留 */
    } else {
        nvs_set_blob(h, "uids", s_whitelist, s_card_count * 4);
    }
    nvs_commit(h);
    nvs_close(h);
}

static int wl_find(const uint8_t uid[4])
{
    for (uint8_t i = 0; i < s_card_count; i++) {
        if (memcmp(s_whitelist[i], uid, 4) == 0) {
            return i;
        }
    }
    return -1;
}

/* 返回 0=新增成功，1=已存在，-1=已满 */
static int wl_add(const uint8_t uid[4])
{
    if (wl_find(uid) >= 0) return 1;
    if (s_card_count >= MAX_CARDS) return -1;
    memcpy(s_whitelist[s_card_count], uid, 4);
    s_card_count++;
    wl_save();
    ESP_LOGI(TAG, "录卡成功，当前白名单 %d 张", s_card_count);
    return 0;
}

/* 返回 1=删除成功，0=未找到 */
static int wl_remove(const uint8_t uid[4])
{
    int idx = wl_find(uid);
    if (idx < 0) return 0;
    for (uint8_t i = idx; i < s_card_count - 1; i++) {
        memcpy(s_whitelist[i], s_whitelist[i + 1], 4);
    }
    s_card_count--;
    wl_save();
    ESP_LOGI(TAG, "删除第 %d 张，剩余白名单 %d 张", idx, s_card_count);
    return 1;
}

/* ------------------------------ 状态切换 ------------------------------ */

static void enter_state(state_t st)
{
    s_state = st;
    s_state_tick = xTaskGetTickCount();
}

static void handle_card(const uint8_t uid[4])
{
    memcpy(s_uid, uid, 4);
    rfid_uid_to_str(uid, s_uid_str, sizeof(s_uid_str));

    switch (s_state) {
    case ST_IDLE:
        s_match_idx = wl_find(uid);
        ESP_LOGI(TAG, "读卡 %s，匹配 idx=%d，白名单 %d 张",
                 s_uid_str, s_match_idx, s_card_count);
        if (s_match_idx >= 0) {
            enter_state(ST_OPEN);
            servo_set_angle(SERVO_UNLOCK_ANGLE);
            led_color(LED_GREEN);
            beep_short();
        } else {
            enter_state(ST_DENIED);
            led_color(LED_RED);
            beep_long();
        }
        break;

    case ST_LEARN: {
        int r = wl_add(uid);
        if (r == 0)      { strcpy(s_msg, "录卡成功");  led_color(LED_GREEN); beep_short(); }
        else if (r == 1) { strcpy(s_msg, "卡号已存在"); led_color(LED_RED);   beep_long(); }
        else             { strcpy(s_msg, "卡号已满");   led_color(LED_RED);   beep_long(); }
        ESP_LOGI(TAG, "录卡结果: %s", s_msg);
        enter_state(ST_MSG);
        break;
    }

    case ST_DEL: {
        int del_idx = wl_find(uid);
        ESP_LOGI(TAG, "删卡比对: %s，名单序号 idx=%d", s_uid_str, del_idx);
        if (wl_remove(uid)) {
            strcpy(s_msg, "删卡成功");
            led_color(LED_GREEN);
            beep_short();
        } else {
            strcpy(s_msg, "未找到卡");
            led_color(LED_RED);
            beep_long();
        }
        ESP_LOGI(TAG, "删卡结果: %s，剩余 %d 张", s_msg, s_card_count);
        enter_state(ST_MSG);
        break;
    }

    default:
        break;
    }
}

/* ------------------------------ 任务 ------------------------------ */

static void rfid_task(void *param)
{
    uint8_t uid[4];
    while (1) {
        if (rfid_read_uid(uid)) {
            evt_t e = {.type = EVT_CARD};
            memcpy(e.uid, uid, 4);
            xQueueSend(s_evt_queue, &e, 0);
        }
        vTaskDelay(pdMS_TO_TICKS(150));
    }
}

static void input_task(void *param)
{
    while (1) {
        encoder_scan();
        int8_t d = encoder_read_delta();
        if (d > 0 && s_hold_s < HOLD_MAX) s_hold_s++;
        if (d < 0 && s_hold_s > HOLD_MIN) s_hold_s--;

        uint8_t k = key_scan();
        evt_t e;
        if (k == KEY_ADD) {
            ESP_LOGI(TAG, "录卡键按下");
            e.type = EVT_KEY_ADD;
            xQueueSend(s_evt_queue, &e, pdMS_TO_TICKS(50));
        } else if (k == KEY_DEL) {
            ESP_LOGI(TAG, "删卡键按下");
            e.type = EVT_KEY_DEL;
            xQueueSend(s_evt_queue, &e, pdMS_TO_TICKS(50));
        }
        vTaskDelay(pdMS_TO_TICKS(20));
    }
}

static void ui_task(void *param)
{
    evt_t e;
    char line[24];

    while (1) {
        while (xQueueReceive(s_evt_queue, &e, 0) == pdTRUE) {
            if (e.type == EVT_CARD) {
                handle_card(e.uid);
            } else if (e.type == EVT_KEY_ADD) {
                if (s_state == ST_IDLE) {
                    strcpy(s_msg, "录卡模式");
                    led_color(LED_BLUE);
                    enter_state(ST_LEARN);
                    ESP_LOGI(TAG, "进入录卡模式");
                } else if (s_state == ST_LEARN) {
                    led_off_all();
                    enter_state(ST_IDLE);
                    ESP_LOGI(TAG, "退出录卡模式，返回待机");
                }
            } else if (e.type == EVT_KEY_DEL) {
                if (s_state == ST_IDLE) {
                    strcpy(s_msg, "删卡模式");
                    led_color(LED_BLUE);
                    enter_state(ST_DEL);
                    ESP_LOGI(TAG, "进入删卡模式");
                } else if (s_state == ST_DEL) {
                    led_off_all();
                    enter_state(ST_IDLE);
                    ESP_LOGI(TAG, "退出删卡模式，返回待机");
                }
            }
        }

        TickType_t now = xTaskGetTickCount();

        if (s_state == ST_OPEN &&
            (now - s_state_tick) >= pdMS_TO_TICKS(s_hold_s * 1000)) {
            servo_set_angle(SERVO_LOCK_ANGLE);
            led_off_all();
            enter_state(ST_IDLE);
        } else if (s_state == ST_DENIED &&
                   (now - s_state_tick) >= pdMS_TO_TICKS(DENY_TIMEOUT_MS)) {
            led_off_all();
            enter_state(ST_IDLE);
        } else if ((s_state == ST_LEARN || s_state == ST_DEL) &&
                   (now - s_state_tick) >= pdMS_TO_TICKS(WAIT_TIMEOUT_MS)) {
            led_off_all();
            enter_state(ST_IDLE);
        } else if (s_state == ST_MSG &&
                   (now - s_state_tick) >= pdMS_TO_TICKS(MSG_TIMEOUT_MS)) {
            led_off_all();
            enter_state(ST_IDLE);
        }

        uint8_t light = light_read_percent();
        (void)light;
        oled_show_string(0, 0, "RFID 门禁锁");

        switch (s_state) {
        case ST_IDLE:
            oled_show_string(2, 0, "请刷卡");
            oled_show_string(4, 0, s_uid_str);
            snprintf(line, sizeof(line), "名单:%d 时长:%ds", s_card_count, s_hold_s);
            oled_show_string(6, 0, line);
            break;
        case ST_OPEN:
            oled_show_string(2, 0, "开锁成功");
            oled_show_string(4, 0, s_uid_str);
            snprintf(line, sizeof(line), "序号:#%d", s_match_idx);
            oled_show_string(6, 0, line);
            break;
        case ST_DENIED:
            oled_show_string(2, 0, "开锁失败");
            oled_show_string(4, 0, s_uid_str);
            oled_show_string(6, 0, "未授权");
            break;
        case ST_LEARN:
        case ST_DEL:
            oled_show_string(2, 0, s_msg);
            oled_show_string(4, 0, s_uid_str);
            snprintf(line, sizeof(line), "名单:%d", s_card_count);
            oled_show_string(6, 0, line);
            break;
        case ST_MSG:
            oled_show_string(2, 0, s_msg);
            oled_show_string(4, 0, s_uid_str);
            snprintf(line, sizeof(line), "名单:%d", s_card_count);
            oled_show_string(6, 0, line);
            break;
        }

        vTaskDelay(pdMS_TO_TICKS(200));
    }
}

void app_main(void)
{
    esp_err_t err = nvs_flash_init();
    if (err == ESP_ERR_NVS_NO_FREE_PAGES || err == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK(nvs_flash_erase());
        err = nvs_flash_init();
    }
    ESP_ERROR_CHECK(err);
    wl_load();
    strcpy(s_uid_str, "---- ---- ---- ----");

    oled_init();
    rfid_init();
    servo_init();
    beep_init();
    led_init();
    encoder_init();
    key_init();
    light_init();

    s_evt_queue = xQueueCreate(8, sizeof(evt_t));

    xTaskCreatePinnedToCore(rfid_task,  "rfid_task",  4096, NULL, 5, NULL, 0);
    xTaskCreatePinnedToCore(input_task, "input_task", 3072, NULL, 5, NULL, 1);
    xTaskCreatePinnedToCore(ui_task,    "ui_task",    4096, NULL, 5, NULL, 0);

    ESP_LOGI(TAG, "RFID Door Lock started, %d cards in whitelist", s_card_count);
}
