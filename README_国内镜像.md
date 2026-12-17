# ESP32-C3 SuperMini + GC9A01 交通灯双显示 — 编译说明

## 接线（ESP32-C3 SuperMini）
| GC9A01(7pin) | ESP32-C3 | 说明 |
|---|---|---|
| VCC | 3.3V | 不要接 5V |
| GND | GND | |
| SCL | GPIO2 | SPI SCLK |
| SDA | GPIO3 | SPI MOSI |
| DC  | GPIO6 | |
| CS  | GPIO7 | |
| RST | GPIO10 | |

| 其他 | ESP32-C3 |
|---|---|
| DHT20 SDA | GPIO1 |
| DHT20 SCL | GPIO0 |
| 蜂鸣器 + | GPIO20 |

> 若你的屏背光 BL 也引出(有的 7pin 把 BL 接到 VCC)，GPIO8 可留空；工程里 TFT_BL=8，不用可删。

## 方式一：PlatformIO CLI（推荐，可复现）
```bash
# 1) 装 PlatformIO Core (需 Python3)
pip install -i https://mirrors.cloud.tencent.com/pypi/simple platformio

# 2) 进入本目录，编译
cd tfl_lamp
pio run

# 3) 编译成功后 bin 在：
#    .pio/build/esp32c3_supermini/firmware.bin
#     bootloader.bin / partitions.bin 在同目录

# 4) 烧录(接上板子)：
pio run -t upload
```

## 方式二：国内镜像（下载平台/工具链慢时必配）
推荐设环境变量(Windows 用系统环境变量，mac/Linux 写 ~/.bashrc)：
```bash
# PlatformIO 包/平台走国内源
export PLATFORMIO_CORE_DIR=~/.platformio
# GitHub release 走 jihulab 镜像(platformio.ini 里已给示例)
```
本工程 platformio.ini 里已放好 jihulab 镜像示例，把 framework-arduinoespressif32 那行
换成 jihulab 地址即可加速。

## 方式三：Arduino IDE
1. 首选项→附加开发板URL：`https://arduino.me/packages/esp32.json`
2. 开发板管理器装 esp32(2.0.17)
3. 库管理器装 TFT_eSPI、DHT20(RobTillaart)
4. 把 include/User_Setup.h 内容覆盖到 TFT_eSPI 库的 User_Setup.h
5. 选板 `ESP32C3 Dev Module`，编译/上传

## 烧录注意
- SuperMini 进下载模式：按住 BOOT，点一下 RESET，再松开 BOOT(部分板子自动进)。
- 烧录波特率 921600，若失败降到 115200。
- 若用 esptool 直烧 firmware.bin，地址 0x10000；bootloader 0x0，partitions 0x8000。
