# 丹若鼠标自动点击器（DonroMouseClicker）

原生 Win32（Unicode / C++17）单文件实现的鼠标自动连点小工具：按一下全局热键，鼠标按设定间隔连续点击左键 / 中键 / 右键；再按一下停止。

只依赖系统 DLL：`user32`、`gdi32`、`advapi32`、`winmm`；`shell32` 动态加载（托盘图标、打开作者博客）。生成的 exe 约 240 KB，免安装。

作者博客：<https://digu.plus>

## 功能

- 全局热键开始 / 停止（默认 `F6` / `F7`，可在界面里改键；两键可设为同一个键，按一下开始、再按一下停止）
- 点击按键：左键 / 中键 / 右键
- 点击间隔：支持 **秒/次** 与 **次/秒** 两种单位，范围 0.1–1000 次/秒（1–10000 ms）或 0.1–3600 秒/次
- 运行中：禁用设置项并换灰底锁定外观；横幅状态切换有划过动画；任务栏与托盘图标在「灰籽 / 亮籽」之间约 420 ms 轮换闪烁
- 设置自动保存到 exe 同目录 `data\config.ini`（写入失败会提示）；单实例运行；高 DPI 固定 618×600 布局
- 托盘图标：左键还原窗口，右键菜单可显示主窗口 / 开始或停止 / 退出

## 下载

到 [Releases](../../releases) 页面下载最新版本，每个版本提供两个架构的 exe：

- `DonroMouseClicker-x64.exe`：64 位 Windows（Intel/AMD x64 原生；ARM64 Windows 通过系统 x64 模拟运行）
- `DonroMouseClicker-x86.exe`：32 位 Windows（64 位 Windows 上也能通过 WOW64 运行）

两个文件功能完全相同，双击运行即可（设置写在同目录 `data\config.ini`，两者共用同一份配置）。

## 从源码构建（本地）

需要 Visual Studio Build Tools（MSVC C++ 工具链 + Windows SDK，含 x86/x64 组件），`build.bat` 会自动用 `vswhere` / 常见路径寻找 `vcvars64.bat` 与 `vcvars32.bat`：

```bat
build.bat            rem 同时构建 x64 + x86（开发版）
build.bat x64        rem 只构建 x64
build.bat x86        rem 只构建 x86
```

- 本地默认构建为**开发版**：自动生成 `version.h`，版本显示 `0.0.0.0`，窗口标题不带版本号
- 产物：`DonroMouseClicker-x64.exe` 与 `DonroMouseClicker-x86.exe`（与源码同目录）
- 每个架构都在独立的子 cmd 中调用各自的 vcvars 编译，环境互不干扰
- `version.h`、`*.exe`、`*.obj`、`*.res` 都是构建产物，已在 `.gitignore` 中，不入库

## 版本与发布

版本号只在**发布**时产生，日常 commit 不带版本号：

```
vYY.M.D.N      例：v26.12.26.0
  YY  两位年份
  M   月
  D   日
  N   当天第几版，从 0 开始（当天第一版为 .0，第二版为 .1，跨天自动回到 .0）
```

- **日常 push 到 main**：`.github/workflows/ci.yml` 只做开发构建（版本 `0.0.0.0`）并上传 artifact，不产生版本、不发布
- **发布（本地一条命令）**：提交完代码后运行 `release.bat`
  1. 按今天日期 + 当天已有 tag 自动算出下一个版本号（如 `v26.12.26.0`）
  2. 用该版本生成 `version.h` 并本地编译一遍 x64 + x86 做冒烟测试
  3. 打 annotated tag `v26.12.26.0` 并 push（含 tag）
  4. GitHub Actions 由 tag 触发（`.github/workflows/release.yml`）：从 tag 取版本 → 编译 x64 + x86 两个 exe → 自动创建 GitHub Release 并附上 `DonroMouseClicker-x64.exe` 与 `DonroMouseClicker-x86.exe`
- **也可手动发布**：`git tag -a v26.12.26.0 -m "Release v26.12.26.0"` 后 `git push origin v26.12.26.0`，效果相同

> tag 是版本号的唯一来源；同一份源码打不同 tag 就编出对应版本，源码本身不需要为改版本而提交。

## 目录结构

```
main.cpp                 全部源码（界面、设置、热键、点击线程、自绘控件、托盘）
resource.rc / app.manifest   图标与版本资源、Common Controls v6 清单
app.ico / app_run.ico    停止态图标（16–256 px）/ 运行态图标（16–64 px）
build.bat                本地编译（默认 dev 同时出 x64 + x86；可加 x64/x86/release）
release.bat              本地一键发布：算版本 → 编译 → 打 tag → push
scripts/gen-version.ps1  生成 version.h（-Dev 或 -Tag vYY.M.D.N）
scripts/next-version.ps1 算当天下一个版本号
.github/workflows/       CI（push 构建 dev x64+x86）与 Release（tag 触发构建并发布两个 exe）
.temp/                   本地设计稿、图标源、预览图等（.gitignore，不上传）
```

## 许可

[MIT](LICENSE) © 2026 binjoo
