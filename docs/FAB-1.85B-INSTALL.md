# FAB PUCK 1.85B v2.1 安装与升级

本版本同时包含应用固件和独立 Token 图片文件系统。第一次从旧版升级时，两者都需要安装。
只更新 `firmware.bin` 可以运行新界面。92 张插画随独立图片文件系统安装。

## 已有设备：保留当前对局和设置

已有 92 张插画的 v2.0 设备只需更新程序。可通过手机 OTA 上传 `firmware.bin`，或在项目根目录通过 USB 运行以下命令。

```powershell
& "$env:USERPROFILE\.platformio\penv\Scripts\pio.exe" run -e board_1_85B -t upload
```

上述命令会写入启动程序、分区表、OTA 启动选择和应用，保留 NVS 对局存档和图片分区。v2.1 能读取 v2.0 的存档。新版首次完整保存后，旧版固件无法读取扩展后的存档。

全新设备或需要重装图片时，再执行以下命令。已有记录请先导出。

```powershell
& "$env:USERPROFILE\.platformio\penv\Scripts\pio.exe" run -e board_1_85B -t uploadfs
```

`uploadfs` 会替换整个图片文件系统，其中也包含新版的 CSV 记录。
从已有 v2 升级时，应先下载想保留的 CSV；仅更新程序可直接使用 OTA，无需再次执行 `uploadfs`。
不要执行全片擦除来完成正常升级。

## 使用发布包

在已安装 littlefs-python 的 PlatformIO Python 环境中，先编译应用和图片文件系统，再生成本地发布包。

```sh
pio run -e board_1_85B
pio run -e board_1_85B -t buildfs
python tools/package_fab_release.py
```

生成的发布包位于项目的 `.pio/fab-release-185b/FAB-PUCK-1.85B-v2.1.0.zip`，包含以下文件。

| 文件 | 用途 |
| --- | --- |
| `firmware.bin` | 1.85B 应用固件；手机 OTA 只上传此文件 |
| `littlefs.bin` | 92 张插画、出处和裁剪清单，USB 写入 `0xa10000` |
| `bootloader.bin` | 启动程序，USB 写入 `0x0` |
| `partitions.bin` | 16MB 分区表，USB 写入 `0x8000` |
| `boot_app0.bin` | USB 安装时选择 app0 启动，写入 `0xe000` |
| `factory-complete.bin` | 16MB 完整初装镜像，包含应用与图片，写入 `0x0`；会覆盖旧对局、设置和 CSV |
| `flash-usb.ps1` | 使用已安装的 PlatformIO Python，按独立地址写入，避开 NVS 区域 |
| `manifest.json` | 各文件 SHA256、大小、地址及图片空间统计 |

解压到单独目录，在该目录打开 PowerShell。把 `COM6` 换成实际串口：

```powershell
# 第一次安装 v2，包括图片；保留 NVS 对局和设置
& .\flash-usb.ps1 -Port COM6 -InstallArtwork

# 以后只通过 USB 更新应用，保留图片文件系统及其中的 CSV
& .\flash-usb.ps1 -Port COM6
```

脚本需要本机已安装 PlatformIO。也可以继续使用上面的项目上传命令。
仅对准备清空的设备使用 `factory-complete.bin`；已有对局的设备优先使用分离镜像。
PlatformIO 自动生成的 `firmware.factory.bin` 只包含应用相关镜像，不包含独立图片文件系统。

## 手机连接

1. 设备工具页 → 齿轮 → `Phone` → `Enable Wi-Fi`。
2. 手机连接屏幕显示的 `FAB-PUCK-xxxxxx` 热点，输入设备显示的 12 位密码。
3. 浏览器打开 `http://192.168.4.1`；该网络不提供互联网，手机询问时选择保持连接。
4. 在 `Tokens` 搜索、收藏或点 `Show` 推送；点图片选择最多四种，再点 `Display selected`。
5. `Table` 调整数量、生命／附加计数和横置，或移除分组。
6. `Settings` 修改双方名称、亮度、声音、息屏设置，以及创建下一局的生命和时间。
7. `Device` 下载 CSV 或上传新版 `firmware.bin`。

热点默认关闭；设备上的 `Stop Wi-Fi` 可以关闭。没有手机连接时，热点约 10 分钟后自动关闭。
OTA 前先在设备上暂停对局计时，结束裁判计时。OTA 会保存对局，检查应用头、1.85B 标识和镜像有效性，然后重启。
重启后热点保持关闭，需要再次在设备上启用；恢复的对局计时器暂停。
不要在 OTA 页面上传 `factory-complete.bin`、`firmware.factory.bin` 或 `littlefs.bin`。

## BOOT 按键

在记分页短按可开始、暂停或继续计时。在 Token 预览页短按可切换插画与规则。
在 `On table` 或 `History` 页面长按会显示清空确认框。其他界面长按约 1 秒可返回当前模式主界面。息屏时首次按键仅唤醒。上电或复位时按住 BOOT 仍可进入下载模式。

## 本轮验证范围

已完成固件编译、实际 LVGL 离屏交互、全部 92 张 JPEG 解码、分屏等分面积和触摸检查、
按键判定、CSV 格式与旧历史导入、OTA 文件格式与板型标识检查，以及文件系统镜像挂载和文件哈希核对。
手机页面已在本地模拟 HTTP 接口上验证搜索、收藏、推送、四种上限、设置、CSV 下载和错误固件提示。

尚未执行开发板实机烧录；无线连接、真实 OTA 写入重启、续航和实体按键手感需要在 1.85B 上确认。
