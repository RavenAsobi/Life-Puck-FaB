# Life Puck · FaB

**一台圆屏，最多同时展示四种 Token。** 为 Waveshare ESP32-S3-Touch-LCD-1.85B 制作的《Flesh and Blood》双人记分器，支持玩家与裁判两种模式。

A two-player life counter and token tracker for Flesh and Blood on the Waveshare ESP32-S3-Touch-LCD-1.85B. Display up to four tokens, track separate groups and manage a match from the round touchscreen.

[操作指南](docs/FAB-1.85B.md) · [安装与升级](docs/FAB-1.85B-INSTALL.md) · [硬件适配](docs/ESP32-S3-Touch-LCD-1.85B.md) · [插画来源](docs/FAB-ARTWORK.md) · [许可](LICENSE)

| 四种 Token 同屏 | 双人记分 | 切换异画 |
|:---:|:---:|:---:|
| <img src="docs/previews/fab-185b-token-4.png" alt="四种 Token 分区显示插画、名称和数量" width="240"> | <img src="docs/previews/fab-185b-match.png" alt="对坐玩家读取各自的血量和中央倒计时" width="240"> | <img src="docs/previews/fab-185b-artwork.png" alt="用左右箭头切换同一条目的插画" width="240"> |

*预览取自固件的 LVGL 离屏渲染。卡图 © Legend Story Studios。*

## 对局中怎么用

- **Token 图鉴**　收录 47 种 Token 和 6 种生成牌，共 92 张插画。19 个条目支持切换异画。收藏常用条目，在预览页短按 BOOT 键可查看规则。
- **桌面管理**　点 `Add to table` 加入桌面。同名 Token 可分组，最多保留 8 组，独立记录数量、生命或附加计数及横置状态。在 `On table` 中点 `Display up to 4` 选择同屏组合。
- **玩家模式**　支持 CC、Silver Age 和自定义对局。两人对坐可分别调整生命，另有倒计时、撤销、六类指示物和单骰或双骰。
- **裁判模式**　支持倒计时、桌号、轮次、呼叫计时、补时确认及记录导出。
- **手机管理**　在设备上打开 `Phone → Enable Wi-Fi`，连接屏幕显示的热点，在浏览器访问 `http://192.168.4.1`。可选图、修改玩家名、下载 CSV 和更新应用。无需外网。

本项目用于辅助展示与记录。参加比赛时，请按赛事要求准备实体 Token。

## 编译与安装

准备 16 MB Flash、8 MB PSRAM 的 1.85B 开发板，安装 [PlatformIO](https://platformio.org/)，在仓库根目录运行以下命令。图片已经包含在仓库中，无需重新下载。

```sh
pio run -e board_1_85B
pio run -e board_1_85B -t buildfs
```

首次在新设备上安装时，依次写入应用和 LittleFS 图片文件系统。

```sh
pio run -e board_1_85B -t upload
pio run -e board_1_85B -t uploadfs
```

> **升级前先导出对局记录。** `uploadfs` 会替换整个图片文件系统，包括其中的 CSV。设备已有相同版本图库时，只更新应用即可。其他板型使用原有界面，请勿混刷。

## 开发与验证

| 路径 | 内容 |
| --- | --- |
| [src/fab](src/fab/) | LVGL 页面、对局状态、计时、记录、离线图库、无线管理 |
| [web/fab](web/fab/) | 手机管理页。修改后运行 `python tools/embed_fab_web.py` |
| [data/tokens](data/tokens/) | 360 × 360 JPEG，配套[来源与校验清单](data/token-art-manifest.json) |
| [tests/fab](tests/fab/) | 状态模型、真实 LVGL 界面测试与本地网页测试接口 |
| [tools](tools/) | 资源转换、测试和 USB 安装包生成工具 |

Windows 下安装 PlatformIO 的 MinGW 工具链后，可以在没有开发板的情况下运行状态模型和界面测试。

```powershell
pio pkg install -e board_1_85B
pio pkg install --global --tool platformio/toolchain-gccmingw32
python tools/test_fab_host.py
```

测试输出和截图保存在 `.pio/fab-host/`。硬件触摸、电池、音频和无线连接仍需实机验证。

## 来源与许可

本项目基于 [ahfontaine 的 Guition Fork](https://github.com/ahfontaine/Life-Puck--Guition-Fork)，延续了 [Platinplayer23 的多硬件版本](https://github.com/Platinplayer23/Life-Puck---Multi-Hardware-Fork) 和 [Jon Tiritilli 的 Life Puck](https://github.com/jontiritilli/life-puck)。其他板型和早期功能见[多硬件说明](README-upstream.md)。

软件保留上游的 [Free for Personal Use License](LICENSE)。仅限个人非商业用途，商业使用须取得权利人的明确书面许可。请保留原版权及许可声明。Waveshare 与 Espressif 驱动分别保留其[第三方许可](third_party/Waveshare-LICENSE)和[驱动许可](src/hardware/audio/es8311/LICENSE)。

卡图、图标和品牌图的权利归各自权利人所有，软件许可不授予这些素材的独立使用权。插画作者、版本及来源见[资源说明](docs/FAB-ARTWORK.md)。卡图 © Legend Story Studios。

Life Puck · FaB is an independent project and is not affiliated with or endorsed by Legend Story Studios. Legend Story Studios owns the Flesh and Blood characters, cards, artwork and logos. Flesh and Blood™, Legend Story Studios® and set names are trademarks of Legend Story Studios. [Asset terms](https://legacy.fabtcg.com/en/resources/terms-use-licensed-assets/).
