#ifndef __RFID_H_
#define __RFID_H_

#include <stdint.h>
#include "esp_err.h"

/* RC522 初始化，成功返回 ESP_OK */
esp_err_t rfid_init(void);

/* 读卡号：读到卡把 4 字节 UID 填入 uid_out，返回 1；无卡返回 0 */
uint8_t rfid_read_uid(uint8_t uid_out[4]);

/* 把 4 字节 UID 格式化为十六进制字符串（含结束符） */
void rfid_uid_to_str(const uint8_t uid[4], char *str_out, uint8_t max_len);

#endif
