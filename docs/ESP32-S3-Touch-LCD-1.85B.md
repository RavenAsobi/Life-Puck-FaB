# Life Puck：ESP32-S3-Touch-LCD-1.85B 适配

应用界面现已更新为 FaB 专用版本，使用方法见 [FaB 1.85B 使用说明](FAB-1.85B.md)。
本文件以下内容主要记录底层硬件适配；早期构建体积和多游戏菜单描述不代表新版界面。

## 编译和烧录

`platformio.ini` 默认环境为 `board_1_85B`，保留原有板型的独立编译环境。

```sh
pio run -e board_1_85B
pio run -e board_1_85B -t upload
pio device monitor -b 115200
```

若 `pio` 不在 PATH，Windows 可使用 PlatformIO 自带的
`%USERPROFILE%\.platformio\penv\Scripts\pio.exe`。
应用固件：`.pio/build/board_1_85B/firmware.bin`。
使用 PlatformIO 上传会同时写入对应的 bootloader 和 16MB 分区表。
分区文件为 `life_puck_16MB.csv`，两个应用分区各 5MB；单独命名避免被框架内置的
`default_16MB.csv` 覆盖，布局沿用项目现有的 16MB 分区设计。
切换板型后请重新编译；首次烧录无需主动擦除全部 Flash。

## 硬件配置

| 功能 | 1.85B 配置 |
| --- | --- |
| Flash / PSRAM | 16MB / 8MB，qio_opi |
| LCD | ST77916，360×360，QSPI 80MHz |
| LCD 总线 | CS 21，CLK 40，D0/D1/D2/D3 46/45/42/41 |
| LCD 复位 / 背光 | GPIO3 / GPIO5，PWM 20kHz |
| 触摸 | CST816S，I2C 0x15，SDA 11 / SCL 10 |
| 触摸复位 / 中断 | GPIO1 / GPIO4 |
| 音频输出 | ES8311，7 位 I2C 地址 0x18，MCLK 2，BCLK 48，LRCK 38，DOUT 47 |
| 功放使能 | GPIO9，高电平开启 |
| 电量 | BQ27220，I2C 0x55，共享 SDA 11 / SCL 10 |
| 电源 | PWR 键由硬件控制，不使用 1.85C 的 GPIO6/7 电源逻辑 |
| USB | GPIO19/20 原生 USB，启用 USB CDC 日志 |

1.85B 不含 TCA9554，初始化不会访问 GPIO 扩展器。不能使用原有无后缀
`board_1_85` 的独立触摸总线 GPIO1/3：这两个引脚在 B 板上分别负责触摸和屏幕复位。

屏幕使用厂商 1.85B Demo 的两套初始化表，根据寄存器 0x04 识别版本，
读取不到 ID 时使用版本 1；初始化后显式设置 RGB565。
LVGL 使用两块 10 行 DMA 缓冲区，SPI 单次传输上限为 16KB。
触摸默认使用单位变换，不沿用 C 板的偏移、缩放和边缘修正；已有 NVS 校准
仍会被加载，若之前刷过其他固件或坐标不准，请在设置中重新校准。

声音沿用 Life Puck 的 44.1kHz、16 位立体声提示音，ES8311 的 MCLK 为采样率的 256 倍。
功放仅在 I2S 与编解码器初始化成功后打开，关闭声音时禁用功放。
官方网页把 ES8311 地址写为 0x30；Arduino Demo 使用 7 位地址 0x18，代码以 Demo 为准。

电量直接读取 BQ27220 的电压和 SOC，不使用 GPIO8 ADC 和旧的分压换算。
每秒更新一次；I2C 错误、无电池或无效数据时显示 `--% (--V)`，不触发低电量关机。
低电量变暗和保护仅在 BQ27220 报告放电、且电流为负时生效，不沿用“电压低于 1V 代表 USB”的判断。

原有计数、菜单、计时器、设置保存和触摸校准功能保持使用相同应用代码。
IMU、麦克风、RTC 和 TF 卡未接入 Life Puck 的应用功能。

## 本机软件验证（2026-10-19）

- `pio run -e board_1_85B` 完整编译通过。
- `pio run -e board_1_85C` 回归编译通过。
- 环境：PlatformIO Core 6.2.0、pioarduino 55.03.312、Arduino ESP32 3.3.12、LVGL 9.3.0。
- 静态 RAM 95,300 字节，应用使用约 2.53MiB，占 5MB 应用分区的 50.6%。
- 已解析生成的二进制分区表，确认两个 5MB 应用分区无重叠，整体在 16MB 内。
- 已验证 `firmware.factory.bin` 中 bootloader、分区表、应用分别位于
  `0x0`、`0x8000`、`0x10000`，并与独立生成的二进制一致。
- `firmware.factory.bin` 是合并镜像，如使用外部烧录器，写入地址为 `0x0`。

## 实机检查

编译成功只能确认软件能够生成，以下项目仍需在真实 1.85B 上确认：

1. USB 串口可见，屏幕无花屏、颜色正常，亮度可调。
2. 首次启动完成触摸校准，检查四角、菜单和预设编辑器键盘。
3. 启用声音、调整音量，使用短倒计时检查提醒音；关闭声音后应无声。
4. 装电池时电压和百分比合理，USB 充电时不会误触发低电量保护。
5. 断开电池、仅 USB 供电时，电量可能显示未知，不应自动关机。
6. 自动息屏后触摸唤醒，设置修改后重启仍保存，PWR 键能正常开关机。
7. 深度休眠可用 BOOT 唤醒；在复位/上电时按住 BOOT 会进入下载模式。

## 来源和第三方许可

- [Waveshare 1.85B 硬件说明](https://docs.waveshare.com/ESP32-S3-Touch-LCD-1.85B)
- [官方示例仓库](https://github.com/waveshareteam/ESP32-S3-Touch-LCD-1.85B)，
  参考提交 `139e6db584f3737fcfc6a958ee83b79fb69d317c`。
- 屏幕初始化表取自 `Examples/Arduino-V3.2.0/examples/01_lvgl_demo/Display_ST77916.cpp`，
  保存于 `src/hardware/display/st77916_185b_init.h`，Apache-2.0 许可见
  `third_party/Waveshare-LICENSE`。
- ES8311 驱动取自 `Examples/Arduino-V3.2.0/examples/03_audio_out_no_tf/`，
  保留 Espressif 版权和 Apache-2.0 许可，保存于 `src/hardware/audio/es8311/`。
  本地修改：只为 B 板编译、检查 I2C 短读和内存分配失败。
- BQ27220 寄存器定义参考官方示例库 `SensorLib/src/REG/BQ27220Constants.h` 与
  `SensorLib/src/GaugeBQ27220.hpp`；只读实现不修改电量计配置或电池容量参数。
