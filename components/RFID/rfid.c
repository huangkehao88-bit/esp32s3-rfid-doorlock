#include "rfid.h"
#include "driver/spi_master.h"
#include "driver/gpio.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "string.h"
#include "esp_log.h"

static const char *TAG = "RFID";

/* RC522 接线：RST=9 CS=13 MOSI=11 SCK=12 MISO=10，IRQ 不接 */
#define RC522_SCK_PIN       GPIO_NUM_12
#define RC522_MOSI_PIN      GPIO_NUM_11
#define RC522_MISO_PIN      GPIO_NUM_10
#define RC522_CS_PIN        GPIO_NUM_13
#define RC522_RST_PIN       GPIO_NUM_9

/* MFRC522 寄存器（对照参考例程寄存器表） */
#define CommandReg      0x01
#define ComIEnReg       0x02
#define ComIrqReg       0x04
#define DivIrqReg       0x05
#define ErrorReg        0x06
#define Status2Reg      0x08
#define FIFODataReg     0x09
#define FIFOLevelReg    0x0A
#define ControlReg      0x0C
#define BitFramingReg   0x0D
#define CollReg         0x0E
#define ModeReg         0x11
#define TxModeReg       0x12
#define RxModeReg       0x13
#define TxControlReg    0x14
#define TxAutoReg       0x15
#define RxSelReg        0x17
#define ModWidthReg     0x24
#define RFCfgReg        0x26
#define TModeReg        0x2A
#define TPrescalerReg   0x2B
#define TReloadRegH     0x2C
#define TReloadRegL     0x2D
#define CRCResultRegL   0x21
#define CRCResultRegH   0x22
#define VersionReg      0x37

/* 命令字（对齐厂商 STM32 / MicroPython 例程） */
#define CMD_IDLE        0x00
#define CMD_RESET       0x0F
#define CMD_CALCRC      0x03
#define CMD_TRANSCEIVE  0x0C
#define CMD_AUTHENT     0x0E

/* 卡类型命令 */
#define PICC_REQA      0x26
#define PICC_WUPA      0x52
#define PICC_ANTICOLL  0x93

static spi_device_handle_t s_rfid_dev = NULL;
static uint8_t s_dbg_irq = 0;
static uint8_t s_dbg_err = 0;
static uint8_t s_dbg_fifo = 0;
static TickType_t s_last_ok_tick = 0;
#define RFID_COOLDOWN_MS   800     /* 读到卡后防抖时间，避免同一张卡重复触发 */

static void write_reg(uint8_t reg, uint8_t val)
{
    spi_transaction_t t = {0};
    t.flags = SPI_TRANS_USE_TXDATA | SPI_TRANS_USE_RXDATA;
    t.length = 16;
    t.tx_data[0] = (reg << 1) & 0x7E;
    t.tx_data[1] = val;
    spi_device_polling_transmit(s_rfid_dev, &t);
}

static uint8_t read_reg(uint8_t reg)
{
    spi_transaction_t t = {0};
    t.flags = SPI_TRANS_USE_TXDATA | SPI_TRANS_USE_RXDATA;
    t.length = 16;
    t.tx_data[0] = ((reg << 1) & 0x7E) | 0x80;
    t.tx_data[1] = 0x00;
    spi_device_polling_transmit(s_rfid_dev, &t);
    return t.rx_data[1];
}

static void set_bitmask(uint8_t reg, uint8_t mask)
{
    write_reg(reg, read_reg(reg) | mask);
}

static void clear_bitmask(uint8_t reg, uint8_t mask)
{
    write_reg(reg, read_reg(reg) & ~mask);
}

/* 与卡片通信，成功返回 1 */
static int to_card(uint8_t cmd, uint8_t *send, uint8_t send_len,
                   uint8_t *back, uint8_t *back_len)
{
    write_reg(ComIEnReg, 0xF7);                     /* 使能 Tx/Rx/Idle/Err/Timer 中断 */
    write_reg(CommandReg, CMD_IDLE);
    write_reg(ComIrqReg, 0x7F);                    /* 清全部中断标志 */
    write_reg(FIFOLevelReg, 0x80);                 /* 清空 FIFO */
    for (uint8_t i = 0; i < send_len; i++) {
        write_reg(FIFODataReg, send[i]);
    }
    write_reg(CommandReg, cmd);
    set_bitmask(BitFramingReg, 0x80);              /* StartSend：启动发送 */

    uint32_t timeout = 2000;
    uint8_t irq = 0;
    do {
        vTaskDelay(pdMS_TO_TICKS(1));
        irq = read_reg(ComIrqReg);
        if (irq & 0x01) break;                     /* 定时器中断：超时无响应 */
    } while (!(irq & 0x30) && --timeout);         /* 等 RxIRQ / IdleIRQ */

    s_dbg_irq = irq;
    s_dbg_err = read_reg(ErrorReg);
    clear_bitmask(BitFramingReg, 0x80);             /* 撤销 StartSend */

    if (timeout == 0 || (s_dbg_err & 0x1B)) {
        set_bitmask(ControlReg, 0x80);              /* 停定时器 */
        write_reg(CommandReg, CMD_IDLE);
        s_dbg_fifo = read_reg(FIFOLevelReg);
        return 0;
    }

    if (back && back_len) {
        uint8_t n = read_reg(FIFOLevelReg);
        s_dbg_fifo = n;
        if (n > *back_len) n = *back_len;
        for (uint8_t i = 0; i < n; i++) {
            back[i] = read_reg(FIFODataReg);
        }
        *back_len = n;
    }
    set_bitmask(ControlReg, 0x80);                  /* 停定时器 */
    write_reg(CommandReg, CMD_IDLE);
    return 1;
}

static int pcd_request(uint8_t mode, uint8_t *atqa)
{
    clear_bitmask(Status2Reg, 0x08);
    write_reg(BitFramingReg, 0x07);
    set_bitmask(TxControlReg, 0x03);
    uint8_t len = 2;
    if (!to_card(CMD_TRANSCEIVE, &mode, 1, atqa, &len)) {
        return 0;
    }
    if (len != 2) return 0;                       /* ATQA 应为 16 位 */
    if (atqa[0] == 0xFF && atqa[1] == 0xFF) return 0;  /* MISO 悬空伪响应 */
    if (atqa[0] == 0x00 && atqa[1] == 0x00) return 0;
    return 1;
}

static int pcd_anticoll(uint8_t *uid)
{
    clear_bitmask(Status2Reg, 0x08);
    write_reg(BitFramingReg, 0x00);
    clear_bitmask(CollReg, 0x80);
    uint8_t req[2] = {PICC_ANTICOLL, 0x20};
    uint8_t buf[5] = {0};
    uint8_t len = 5;
    if (!to_card(CMD_TRANSCEIVE, req, 2, buf, &len)) {
        ESP_LOGW(TAG, "防冲突通信失败 irq=0x%02x err=0x%02x fifo=%d",
                 s_dbg_irq, s_dbg_err, s_dbg_fifo);
        return 0;
    }
    if (len < 5) {
        ESP_LOGW(TAG, "防冲突长度不足 len=%d buf=%02X %02X %02X %02X %02X",
                 len, buf[0], buf[1], buf[2], buf[3], buf[4]);
        return 0;
    }
    uint8_t bcc = buf[0] ^ buf[1] ^ buf[2] ^ buf[3];
    if (bcc != buf[4]) {
        ESP_LOGW(TAG, "BCC 校验错 buf=%02X %02X %02X %02X %02X 应为%02X",
                 buf[0], buf[1], buf[2], buf[3], buf[4], bcc);
        return 0;
    }
    if ((buf[0] | buf[1] | buf[2] | buf[3]) == 0) {
        ESP_LOGW(TAG, "卡号全零，拒绝");
        return 0;                 /* 拒绝全零卡号 */
    }
    memcpy(uid, buf, 4);
    set_bitmask(CollReg, 0x80);
    return 1;
}

/* 计算 CRC_A，结果写入 crc[0]=CRC_L, crc[1]=CRC_H */
static void pcd_crc(uint8_t *data, uint8_t len, uint8_t *crc)
{
    clear_bitmask(DivIrqReg, 0x04);                /* 清 CRC 中断标志 */
    write_reg(FIFOLevelReg, 0x80);                 /* 清 FIFO */
    for (uint8_t i = 0; i < len; i++) {
        write_reg(FIFODataReg, data[i]);
    }
    write_reg(CommandReg, CMD_CALCRC);

    uint16_t timeout = 2000;
    do {
        vTaskDelay(pdMS_TO_TICKS(1));
    } while (!(read_reg(DivIrqReg) & 0x04) && --timeout);

    crc[0] = read_reg(CRCResultRegL);
    crc[1] = read_reg(CRCResultRegH);
}

/* 停卡：让卡片退出激活态进入 HALT；轮询用 WUPA 可再次唤醒 */
static void picc_halt(void)
{
    uint8_t buf[4] = {0x50, 0x00, 0, 0};          /* HALT A */
    uint8_t crc[2] = {0};
    pcd_crc(buf, 2, crc);
    buf[2] = crc[0];
    buf[3] = crc[1];
    uint8_t ack[2] = {0};
    uint8_t ack_len = 2;
    to_card(CMD_TRANSCEIVE, buf, 4, ack, &ack_len);
    clear_bitmask(Status2Reg, 0x08);               /* 关闭 Crypto1 */
}

esp_err_t rfid_init(void)
{
    /* 硬件复位 */
    gpio_config_t rst_cfg = {
        .intr_type = GPIO_INTR_DISABLE,
        .mode = GPIO_MODE_OUTPUT,
        .pin_bit_mask = 1ull << RC522_RST_PIN,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .pull_up_en = GPIO_PULLUP_DISABLE,
    };
    gpio_config(&rst_cfg);
    gpio_set_level(RC522_RST_PIN, 0);
    vTaskDelay(pdMS_TO_TICKS(50));
    gpio_set_level(RC522_RST_PIN, 1);
    vTaskDelay(pdMS_TO_TICKS(50));

    spi_bus_config_t bus_cfg = {
        .flags = SPICOMMON_BUSFLAG_MASTER,
        .intr_flags = 0,
        .max_transfer_sz = 32,
        .miso_io_num = RC522_MISO_PIN,
        .mosi_io_num = RC522_MOSI_PIN,
        .quadhd_io_num = -1,
        .quadwp_io_num = -1,
        .sclk_io_num = RC522_SCK_PIN,
    };
    esp_err_t e = spi_bus_initialize(SPI2_HOST, &bus_cfg, SPI_DMA_CH_AUTO);
    if (e != ESP_OK) { ESP_LOGE(TAG, "SPI 总线初始化失败: %d", e); return e; }

    spi_device_interface_config_t dev_cfg = {
        .clock_source = SPI_CLK_SRC_DEFAULT,
        .clock_speed_hz = 250000,
        .mode = 0,
        .queue_size = 7,
        .spics_io_num = RC522_CS_PIN,
    };
    e = spi_bus_add_device(SPI2_HOST, &dev_cfg, &s_rfid_dev);
    if (e != ESP_OK) { ESP_LOGE(TAG, "SPI 设备挂载失败: %d", e); return e; }

    write_reg(CommandReg, CMD_RESET);
    vTaskDelay(pdMS_TO_TICKS(50));

    write_reg(TxModeReg, 0x00);
    write_reg(RxModeReg, 0x00);
    write_reg(ModWidthReg, 0x26);
    write_reg(TModeReg, 0x80);
    write_reg(TPrescalerReg, 0xA9);
    write_reg(TReloadRegH, 0x03);
    write_reg(TReloadRegL, 0xE8);
    write_reg(TxAutoReg, 0x40);
    write_reg(ModeReg, 0x3D);
    clear_bitmask(CollReg, 0x80);
    set_bitmask(TxControlReg, 0x03);              /* 打开天线 */
    vTaskDelay(pdMS_TO_TICKS(50));                /* 射频场稳定 */

    /* 链路自检：VersionReg 应读到非 0x00/0xFF；连读 5 次看 MISO 是否稳定 */
    for (uint8_t i = 0; i < 5; i++) {
        ESP_LOGI(TAG, "自检 ver[%d]=0x%02x", i, read_reg(VersionReg));
        vTaskDelay(pdMS_TO_TICKS(100));
    }
    ESP_LOGI(TAG, "自检 irq=0x%02x err=0x%02x fifo=%d",
             read_reg(ComIrqReg), read_reg(ErrorReg), read_reg(FIFOLevelReg));
    return ESP_OK;
}

uint8_t rfid_read_uid(uint8_t uid_out[4])
{
    TickType_t now = xTaskGetTickCount();
    if (now - s_last_ok_tick < pdMS_TO_TICKS(RFID_COOLDOWN_MS)) {
        return 0;                 /* 防抖期内不重复读卡 */
    }

    uint8_t atqa[2] = {0};

    set_bitmask(TxControlReg, 0x03);               /* 确保射频场打开 */

    /* 用 WUPA(0x52) 而不是 REQA(0x26)：既能寻空闲卡，也能唤醒上一轮被 HALT 的卡 */
    if (!pcd_request(PICC_WUPA, atqa)) {
        return 0;                 /* 待机无卡，静默不刷屏 */
    }
    vTaskDelay(pdMS_TO_TICKS(5));
    for (uint8_t i = 0; i < 3; i++) {
        if (pcd_anticoll(uid_out)) {
            ESP_LOGI(TAG, "读到卡: %02X %02X %02X %02X",
                     uid_out[0], uid_out[1], uid_out[2], uid_out[3]);
            picc_halt();                           /* 读完停卡，避免卡停在激活态 */
            s_last_ok_tick = now;
            return 1;
        }
        vTaskDelay(pdMS_TO_TICKS(30));
    }
    ESP_LOGW(TAG, "防冲突失败：把卡贴近天线中心再试");
    return 0;
}

void rfid_uid_to_str(const uint8_t uid[4], char *str_out, uint8_t max_len)
{
    snprintf(str_out, max_len, "%02X %02X %02X %02X",
             uid[0], uid[1], uid[2], uid[3]);
}
