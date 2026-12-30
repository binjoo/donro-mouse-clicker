# 🖱️ 丹若鼠标点击器（Donro）

极轻量 Windows 鼠标连点器。C++ 单文件、原生 Win32 自绘、无额外依赖，exe 约 240 KB，免安装，双击即用。

<p>
  <img src="images/screenshot-stop.png" width="49%" alt="停止状态">
  <img src="images/screenshot-run.png" width="49%" alt="运行状态">
</p>

## ✨ 功能

- 🖱️ 左键 / 中键 / 右键连点，在鼠标当前位置点击
- ⏱️ 间隔两种单位：次/秒（0.1–1000）或秒/次（0.1–3600）
- ⌨️ 开始 / 停止全局快捷键可改，默认 `F6` / `F7`，可设为同一个键切换
- 🛑 自动停止：不限 / 点满 N 次 / 跑满 N 分钟
- 📊 横幅实时显示本次点击数、实测速率、运行时长
- 📌 托盘图标，右键菜单可开始、停止、退出
- 🔂 单实例运行，重复启动调出已有窗口
- 💾 设置自动保存，窗口跟随系统 DPI 缩放

## 📥 下载与安装

系统要求：Windows 10 / 11。

- 直接下载：到 [Releases](../../releases) 下载 `DonroMouseClicker-x64.exe`（64 位）或 `DonroMouseClicker-x86.exe`（32 位），双击运行
- Scoop 安装：

```powershell
scoop bucket add binjoo https://github.com/binjoo/scoop-bucket
scoop install donro-mouse-clicker
```

## 🚀 使用方法

1. 选点击按键，填间隔数值和单位
2. 需要时设自动停止的次数或时长
3. 按 `F6` 开始连点，按 `F7` 停止（快捷键可在界面里点击改键）
4. 设置保存在 exe 同目录 `data\config.ini`，改动自动保存

## 🛠️ 开发与构建

环境：Visual Studio Build Tools（MSVC C++ 工具链 + Windows SDK，含 x86/x64 组件）。

```bat
build.bat        rem 同时构建 x64 + x86
build.bat x64    rem 只构建 x64
```

源码全部在单文件 `main.cpp`（界面、热键、点击线程、托盘）；`resource.rc` / `app.manifest` 为图标与版本资源。本地构建为开发版，版本号显示 `0.0.0.0`；正式版本由 git tag `vYY.M.D.N` 触发 GitHub Actions 发布。

## 📄 许可证

[MIT](LICENSE) © 2026 binjoo

作者博客：<https://digu.plus>
