# Token 官方插画资源

53 个目录条目各有一张默认插画，19 个条目支持异画切换。Corrupted Corpse 有 14 张插画，包含 3 张韩语版。
本次按 FaBrary 的印刷版本逐一比对插画，新增 27 张，包含 Lightning Flow、Runechant 和 Spectral Shield 的不同配色。使用相同插画的闪卡、语言版和再版合并为同一选择。
所有 92 张图片均为 360×360、非渐进 JPEG，输出在 `data/tokens/`。
图片本身不包含卡名栏、规则栏、数值栏、卡框或署名栏；名称和数量由设备界面另外绘制。

原有 42 张插画下载自 Legend Story Studios 的公开图片存储：
`https://legendstory-production-s3-public.s3.amazonaws.com/media/cards/large/`。
卡牌编号和图片链接通过固定版本的 [The FAB Cube 元数据](https://github.com/the-fab-cube/flesh-and-blood-cards/tree/b12186694cf58738f03c525fa3f1f814df61d21e) 定位。
官方图库示例：[Aether Ashwing](https://cards.fabtcg.com/card/aether-ashwing/)、[Runechant](https://cards.fabtcg.com/card/runechant/)。

© Legend Story Studios；插画作者、版本编号、可用的来源链接、原图哈希、裁剪框和输出哈希逐张记录在
`data/token-art-manifest.json`。原图缓存位于 `.pio/fab-art/source/`，不部署到设备。

图片处理仅使用确定性的程序裁剪、缩放和 JPEG 压缩，没有使用 AI 重绘。
默认裁掉标准卡框的完整插画外沿；Blade Dance、Gate to i'Arathael 和 Lightning Flow 使用独立裁剪框。
补充图片来自单独提供的原图、[FaBrary Token 图库](https://fabrary.net/cards?query=t%3AToken)
和[官方裁判博客预览](https://blog.judge.fabtcg.com/blog/2026/11/05/world-championship-2026-updates/)。
Goldkiss Rum 原画瓶身标签含文字，选取瓶盖、瓶颈和上部环境的无字区域。
Runechant 等插画中的魔法符号属于原画内容，予以保留。

## 重建

使用安装了 Pillow 的 Python：

```powershell
python tools/fetch_token_art.py
```

裁剪参数在 `tools/token_art_crops.json`，归一化坐标依次为左、上、右、下。
脚本先选用普通、无替画标记的官方印刷版本；有缓存时直接复用原图。
输出清单保留实际采用版本的作者信息和补充图片的来源。重建原始图集时会保留已导入补图和异画。

联系表输出在 `.pio/fab-art/contact-sheet.jpg`；已逐张检查卡框与卡面文字的裁切边界。
实际设备界面预览见 [使用说明](FAB-1.85B.md)。

## 手机管理页

[管理页源码](../web/fab/index.html)使用 HTML、CSS 和 JavaScript，直接显示设备上的同一套插画。
