# ESP32-S3 RFID 智能门禁储物柜

基于 ESP32-S3 + RC522 的刷卡开锁工程，集成 OLED 显示、舵机锁舌、蜂鸣器、状态灯、旋转编码器、按键、光敏传感器。八个外设各自独立成组件，放卡、删卡、调开锁保持时长都能在板上直接完成，不需要连电脑。

![ESP-IDF](https://img.shields.io/badge/ESP--IDF-5.x-blue?style=flat-square)
![ESP32-S3](https://img.shields.io/badge/MCU-ESP32--S3-green?style=flat-square)
![RC522](https://img.shields.io/badge/RFID-RC522-orange?style=flat-square)
![Components](https://img.shields.io/badge/components-8-lightgrey?style=flat-square)

```mermaid
stateDiagram-v2
    [*] --> 待机
    待机 --> 开锁成功: 刷卡命中白名单
    待机 --> 开锁失败: 卡不在名单
    开锁成功 --> 待机: 保持时长到
    开锁失败 --> 待机: 提示超时
    待机 --> 录卡模式: 按录卡键
    待机 --> 删卡模式: 按删卡键
    录卡模式 --> 待机: 写 NVS 后返回
    删卡模式 --> 待机: 比对后返回
```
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

- 蜂鸣器为**低电平有效**（`BEEP_ON_LEVEL=0`）；裸 LED 同样为**低电平点亮**（`LED_ON_LEVEL=0`）：阳极经电阻接 3.3V，阴极接 GPIO，GPIO 拉低点亮、拉高熄灭。若换成阳极接 GPIO、阴极接 GND 的接法，把对应宏改成 1。
- 上电后先看串口监视器（115200）里 `自检 ver[0]…ver[4]=0x..`：
  - 读到固定的 `0x82`（FM17522 类兼容克隆芯片）或标准库的 `0x88/0x90/0x91/0x92`，说明 SPI 通信正常；
  - 连读全是 `0x00` 或 `0xFF` 说明 SPI 没通，按下面顺序查线：VCC 是否 3.3V、GND 是否共地、MOSI(11)/MISO(10) 是否接反、SCK(12)、CS(13)、RST(9) 是否虚接。
- 刷卡时串口打 `REQA 超时`：无卡贴近或 SPI/RST 异常；打 `防冲突失败`：靠近一点再试。
- OLED 文字左右镜像：把 `components/OLED/oled.c` 初始化里的 `0xA0` / `0xA1` 互换；上下颠倒则把 `0xC8` / `0xC0` 互换。

## 电源与共地

- OLED、RC522、编码器、按键、光敏：VCC 接 3.3V。
- 舵机：VCC 接 5V，不要从 3.3V 取电；舵机地必须和开发板共地。抖动或转不动时改用外部 5V 电源。
- 舵机调试：`servo_init()` 里有一段上电自检摆动（0°→90°→0°，各停几百毫秒），不经过刷卡流程。上电后舵机若能摆一下，说明 PWM 输出、信号线和舵机本体正常；若完全不动，先查信号线是否接 GPIO38、5V 供电和共地。确认正常后可删掉 `servo.c` 自检里的两次中间角度切换，只保留回上锁角度。

## 功能说明

- 待机：OLED 显示标题、`请刷卡`、最近读到的卡号、白名单张数和当前开锁保持时长。
- 刷卡：白名单内 → 舵机开锁、绿灯、短鸣，OLED 显示 `开锁成功` + 卡号 + 序号；保持到时长后自动回锁。
- 不在白名单：红灯、长鸣，显示 `开锁失败` / `未授权`。
- 录卡：按录卡键进入录卡模式（蓝灯），再刷一张卡写入 NVS，掉电不丢；重复卡号提示已存在；模式下再按一次录卡键可退出返回待机。
- 删卡：按删卡键进入删卡模式（蓝灯），刷卡从白名单删除对应卡号；串口会打印 `删卡比对: 卡号，名单序号 idx`，`idx=-1` 表示这张卡不在名单里；模式下再按一次删卡键可退出返回待机。
- 旋转编码器：左右拧动调节开锁保持时长（1~10 秒）。编码器中间的按压键当前已接线并在驱动里做了按键事件检测，主流程暂未绑定动作，留作后续功能（如确认/菜单切换）。

### 编码器是怎么工作的

编码器是一个带 A/B 两相输出的旋转电位开关：拧动时 A、B 两相电平有先后翻转，`encoder.c` 在 A 相跳变时按 B 相电平判断顺时针还是逆时针，累加出一个增量值；`input_task` 每 20ms 读一次增量，顺时针加一、逆时针减一，从而调大或调小 `s_hold_s`（开锁保持秒数）。它和录卡/删卡那两个独立按键不是一回事：按键是单路高低电平，编码器是双相相位解码。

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
