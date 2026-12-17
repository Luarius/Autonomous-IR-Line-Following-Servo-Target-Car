# 自主红外循迹舵机打靶小车

**Autonomous IR Line-Following Servo Target Car**

V08 小车使用 ESP32-S3 和八路传感器自主循迹。识别赛道标志后，云台舵机转向电子靶并发送红外码。小车连接手机热点，网页支持按住行驶、松手停车，也能调整舵机和循迹参数。

## 烧录与使用

1. 用 Arduino IDE 打开 **V08WifiCarBasic.ino**，使用 Arduino-ESP32 3.3.12。板型选 **ESP32S3 Dev Module**，将 Flash Size 设为 **16 MB**，PSRAM 设为 **OPI PSRAM**，USB CDC On Boot 设为 **Enabled**。
2. 将 **HotspotConfig.example.h** 复制为同目录的 **HotspotConfig.h**，在副本里填写 2.4 GHz 热点名和密码。Git 会忽略这份本地配置。
3. 上传后打开热点，复位小车。将串口监视器设为 115200，在连接同一热点的设备上打开串口显示的网页地址。

[Arduino 工程](./V08WifiCarBasic/V08WifiCarBasic.ino) · [原版功能说明](./V08WifiCarBasic/使用说明.txt)

## 接线 / Wiring

| 功能 / Function | ESP32-S3 GPIO |
| --- | --- |
| 循迹传感器 OUT1 至 OUT8，从左到右 / Line sensors left to right | 48, 7, 8, 9, 10, 11, 38, 40 |
| 左电机 IN1、IN2 / Left motor | 14, 15 |
| 右电机 IN1、IN2 / Right motor | 12, 13 |
| 前轮转向舵机 / Steering servo | 47 |
| 云台舵机 / Pan servo | 1 |
| 红外模块，ESP32-S3 端 TX、RX / Infrared module, ESP32-S3 TX and RX | 41, 42 |

## Build and use

The V08 car follows a track with eight sensors. When it detects a track marker, the pan servo points the infrared module at an electronic target and the module sends an infrared code. In the web controller, hold a direction button to drive and release it to stop.

1. Open **V08WifiCarBasic.ino** in Arduino IDE with Arduino-ESP32 3.3.12. Select **ESP32S3 Dev Module**, **16 MB** flash, **OPI PSRAM**, and **Enabled** for USB CDC On Boot.
2. Copy **HotspotConfig.example.h** to **HotspotConfig.h** in the same folder. Enter your 2.4 GHz hotspot name and password in the copy. Git ignores the local file.
3. Upload the sketch, turn on the hotspot, and reset the car. In Serial Monitor at 115200 baud, find the web controller address. Open it from a device on the same hotspot.
