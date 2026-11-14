# 26_RFIDDoorLock — RFID 智能门禁储物柜

基于 ESP32-S3 + RC522 的刷卡开锁演示工程，集成 OLED 显示、舵机锁舌、蜂鸣器、状态灯、旋转编码器、按键、光敏传感器。

## 引脚分配

| 模块 | 信号脚 | ESP32-S3 GPIO | 说明 |
| --- | --- | --- | --- |
| RC522 (SPI) | RST | 9 | IRQ 不接 |
| | CS(SDA) | 13 | |
| | MOSI | 11 | |
| | SCK | 12 | |
| | MISO | 10 | |
| OLED SSD1306 (I2C) | SDA | 5 | 四针：GND/VCC/SDA/SCL |
| | SCL | 4 | |
| 旋转编码器 | A | 21 | |
| | B | 19 | |
| | KEY(C/SW) | 20 | 旋钮按下 |
| 按键 | 录卡 ADD | 17 | 内部上拉，按下接 GND |
| | 删卡 DEL | 15 | 内部上拉，按下接 GND |
| 蜂鸣器 | BEEP | 16 | 有源蜂鸣器 |
| 状态灯 | 绿 GREEN | 39 | 授权成功 |
| | 红 RED | 40 | 拒绝/失败 |
| | 蓝 BLUE | 42 | 录卡/删卡模式 |
| 舵机 | PWM | 38 | 50Hz，单独 5V 供电并共地 |
| 光敏 LDR | AO | 1 | ADC1_CH0 |

> 注意：GPIO19/20 已分配给编码器 B/C，固件里 USB-Serial-JTAG 控制台已关闭；烧录和串口日志只能走板载 CH340 串口口，不要再插原生 USB 口。

> 注意：本板带 Octal PSRAM，GPIO33~37 被 PSRAM 占用（DQ4/DQ5/DQ6/DQ7/DQS），严禁再当普通 GPIO、按键或外设使用。

> 编译若出现 `internal compiler error: Segmentation fault`（崩溃在 IDF 自带的 `esp_lcd_panel_rgb.c` 等框架文件，不是本工程代码），是多核并行编译内存峰值把编译器挤崩。已在用户环境变量 `CMAKE_BUILD_PARALLEL_LEVEL=4` 限制并行数；改完需重启 VS Code 生效。偶发时直接再点一次编译即可，ninja 会复用已编译好的目标文件。

## 电平与常见故障

- 蜂鸣器为**低电平有效**（`BEEP_ON_LEVEL=0`）；裸 LED 为**高电平点亮**（`LED_ON_LEVEL=1`）：GPIO → 电阻 → LED 正极，LED 负极 → GND。若换低电平模块，把对应宏改成 0。
- 上电后先看串口监视器（115200）里 `RC522 init, version=0x..`：
  - 读到 `0x91/0x92/0x99` 说明 SPI 通信正常；
  - 读到 `0x00` 或 `0xFF` 说明 SPI 没通，按下面顺序查线：VCC 是否 3.3V、GND 是否共地、MOSI(11)/MISO(10) 是否接反、SCK(12)、CS(13)、RST(9) 是否虚接。
- 刷卡时串口打 `REQA 超时`：无卡贴近或 SPI/RST 异常；打 `防冲突失败`：靠近一点再试。
- OLED 文字左右镜像：把 `components/OLED/oled.c` 初始化里的 `0xA0` / `0xA1` 互换；上下颠倒则把 `0xC8` / `0xC0` 互换。

## 电源与共地

- OLED、RC522、编码器、按键、光敏：VCC 接 3.3V。
- 舵机：VCC 接 5V，不要从 3.3V 取电；舵机地必须和开发板共地。抖动或转不动时改用外部 5V 电源。

## 功能说明

- 待机：OLED 显示 `SCAN CARD`、当前光强、开锁保持时长。
- 刷卡：白名单内 → 舵机开锁、绿灯、短鸣，OLED 显示 `ACCESS OK` + 卡号；超时后自动上锁。
- 不在白名单：红灯、长鸣，显示 `ACCESS DENIED`。
- 录卡：按录卡键进入 `LEARN MODE`（蓝灯），再刷一张卡写入 NVS，掉电不丢。
- 删卡：按删卡键进入 `DELETE MODE`（蓝灯），刷卡删除对应卡号。
- 旋转编码器：左右拧调节开锁保持时长（1~10 秒）。

## 白名单存储

- NVS 命名空间 `lock`，键 `uids`，最多存 8 张卡，每张 4 字节 UID。
- 首次上电白名单为空，需要先进入录卡模式添加授权卡。

## 组件目录

- `components/RFID`：RC522 SPI 驱动（请求、防冲突读 UID）
- `components/OLED`：SSD1306 I2C 驱动 + 5x7 字库
- `components/SERVO`：舵机 LEDC 50Hz 驱动
- `components/BEEP`：蜂鸣器
- `components/LED`：状态灯
- `components/ENCODER`：编码器 A/B 相解码 + 按键
- `components/KEY`：录卡/删卡按键
- `components/LIGHT`：光敏 ADC 采集

## 可扩展模块（本次未接、未写驱动）

- 热敏 NTC：ADC 空闲通道。
- 红外对管：检测柜门是否关紧。
- WS2812：状态氛围灯。
