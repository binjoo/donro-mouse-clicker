// 丹若鼠标自动点击器（版本号在构建时由 scripts/gen-version.ps1 生成的 version.h 注入）
// 原生 Win32 (Unicode, C++17)，单文件实现。
// 只依赖系统 DLL：user32 / gdi32 / advapi32 / winmm；shell32 动态加载（通知区域图标、打开作者博客）。
// 设置保存在 exe 同目录 data\config.ini（旧同目录 config.ini / DonroMouseClicker.ini 首次启动自动迁移）；旧版注册表键仅在首次启动时迁移并清理。

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <mmsystem.h>
#include <winver.h>
#include "version.h"   // 构建时生成：APP_VERSION_STR / APP_VERSION_WSTR / APP_VERSION_COMMA（dev 构建定义 APP_IS_DEV）

#ifndef MOD_NOREPEAT
#define MOD_NOREPEAT 0x4000
#endif
#ifndef WM_DPICHANGED
#define WM_DPICHANGED 0x02E0
#endif
#ifndef WM_GETDPISCALEDSIZE
#define WM_GETDPISCALEDSIZE 0x02E4
#endif

// ---------------------------------------------------------------- 常量

#define IDI_APP 101
#define IDI_APP_RUN 102       // 运行态图标（亮色石榴籽，资源由 app_run.ico 提供）

#define IDC_BTN_MAIN      1001
#define IDC_BTN_LEFT      1002
#define IDC_BTN_MID       1003
#define IDC_BTN_RIGHT     1004
#define IDC_BTN_START     1005
#define IDC_BTN_STOP      1006
#define IDC_EDIT_INTERVAL 1007
#define IDC_COMBO_UNIT    1008   // 单位选择框（原生 BUTTON 自绘，外观与输入域同款）
#define IDC_LIST_LOG      1009
#define IDC_EDIT_CAP      1010
#define IDC_BTN_AUTO0     1011
#define IDC_BTN_AUTO1     1012
#define IDC_BTN_AUTO2     1013
#define IDC_EDIT_AUTO     1014

#define ID_HK_START 1
#define ID_HK_STOP  2
#define ID_HK_SAME  3

#define TIMER_COUNT  11
#define TIMER_SAVE   12
#define TIMER_BOTTOM 13
#define TIMER_BANNER 14
#define TIMER_FLASH  15
static const int kFlashMs = 420;    // 运行中图标两态轮换间隔（灰籽/亮籽交替闪）

#define WM_APP_KEY (WM_APP + 1)
#define WM_APP_UNITOPEN (WM_APP + 2)
#define WM_APP_UNITKILL (WM_APP + 3)
#define WM_APP_TRAY     (WM_APP + 4)
#define WM_APP_AUTOSTOP (WM_APP + 5)

#define IDM_TRAY_SHOW   1
#define IDM_TRAY_TOGGLE 2
#define IDM_TRAY_EXIT   3

// 窗口标题：开发构建不带版本；发布构建由 version.h 注入 " vYY.M.D.N"
#ifdef APP_IS_DEV
#define APP_TITLE_SUFFIX L""
#else
#define APP_TITLE_SUFFIX L" v" APP_VERSION_WSTR
#endif
static const wchar_t* kAppTitle  = L"丹若鼠标自动点击器" APP_TITLE_SUFFIX;
static const wchar_t* kWinClass  = L"DonroMouseClickerWnd";
static const wchar_t* kMutexName = L"Local\\DonroMouseClicker_SingleInstance";
static const wchar_t* kRegPath   = L"Software\\DonroMouseClicker";   // 仅用于迁移旧版设置后清理
static const wchar_t* kIniName   = L"data\\config.ini";               // 设置文件：exe 同目录 data 子目录（Scoop 以目录联接 persist 整个 data）
static const wchar_t* kLegacyIniName = L"config.ini";                 // 旧位置：exe 同目录，首次启动迁移到 data 子目录
static const wchar_t* kOldIniName = L"DonroMouseClicker.ini";        // 更旧文件名：同上迁移
// 作者博客链接：底栏右侧可点击文字与其打开的地址
static const wchar_t* kAuthorText = L"作者博客：digu.plus";
static const wchar_t* kAuthorUrl  = L"https://digu.plus";

#define kLogMax 200
#define kLogCap 192

// 颜色
static const COLORREF kInk       = RGB(27, 27, 27);
static const COLORREF kAccent    = RGB(0, 95, 184);
static const COLORREF kErr       = RGB(196, 43, 28);
static const COLORREF kBorderGr  = RGB(198, 198, 198);
static const COLORREF kBorderEdit= RGB(207, 207, 207);
static const COLORREF kTextGray  = RGB(118, 118, 118);
// 输入域统一配色：取自系统原生按钮/输入域实测像素（浅底 + 1px 外圈光晕 + 1px 边线，圆角）
static const COLORREF kFieldBg    = RGB(253, 253, 253);
static const COLORREF kFieldFocusBg = RGB(204, 228, 247);
static const COLORREF kChromeHalo  = RGB(240, 240, 240);   // 最外 1px 柔边
static const COLORREF kChromeFill  = RGB(253, 253, 253);   // 填充
static const COLORREF kChromeEdge  = RGB(208, 208, 208);   // 左/上/右 1px 边
static const COLORREF kChromeEdgeB = RGB(186, 186, 186);   // 下沿 1px 略深
static const COLORREF kChromeHot   = RGB(190, 190, 190);
static const COLORREF kChromeHotB  = RGB(172, 172, 172);
static const COLORREF kChromePress = RGB(236, 236, 236);
static const COLORREF kSelBorder   = RGB(0, 84, 153);      // 选中/聚焦描边（与原生分段选中一致）
static const COLORREF kFooterGr  = RGB(108, 108, 108);
// 运行中锁定设置：禁用态配色（灰底灰边，选中段淡蓝）
static const COLORREF kFieldLockedBg = RGB(244, 244, 244);
static const COLORREF kLockEdge      = RGB(214, 214, 214);
static const COLORREF kLockEdgeB     = RGB(200, 200, 200);
static const COLORREF kLockText      = RGB(150, 150, 150);
static const COLORREF kLockSegBg     = RGB(244, 244, 244);
static const COLORREF kLockSegDiv    = RGB(218, 218, 218);
static const COLORREF kLockSegSel    = RGB(160, 199, 240);
static const COLORREF kLockSegSelBot = RGB(142, 185, 231);
static const COLORREF kLockSegText   = RGB(162, 162, 162);

// ---------------------------------------------------------------- DPI 动态 API

typedef BOOL (WINAPI *PFN_SetProcessDpiAwarenessContext)(HANDLE);
typedef BOOL (WINAPI *PFN_SetProcessDPIAware)(void);
typedef UINT (WINAPI *PFN_GetDpiForSystem)(void);
typedef UINT (WINAPI *PFN_GetDpiForWindow)(HWND);
typedef BOOL (WINAPI *PFN_SystemParametersInfoForDpi)(UINT, UINT, PVOID, UINT, UINT);

static PFN_SetProcessDpiAwarenessContext pSetProcessDpiCtx;
static PFN_SetProcessDPIAware            pSetProcessDPIAware;
static PFN_GetDpiForSystem               pGetDpiForSystem;
static PFN_GetDpiForWindow               pGetDpiForWindow;
static PFN_SystemParametersInfoForDpi    pSPIForDpi;

static void InitDpiApis(void) {
    HMODULE u = GetModuleHandleW(L"user32.dll");
    if (!u) return;
    pSetProcessDpiCtx  = (PFN_SetProcessDpiAwarenessContext)(void*)GetProcAddress(u, "SetProcessDpiAwarenessContext");
    pSetProcessDPIAware= (PFN_SetProcessDPIAware)(void*)GetProcAddress(u, "SetProcessDPIAware");
    pGetDpiForSystem   = (PFN_GetDpiForSystem)(void*)GetProcAddress(u, "GetDpiForSystem");
    pGetDpiForWindow   = (PFN_GetDpiForWindow)(void*)GetProcAddress(u, "GetDpiForWindow");
    pSPIForDpi         = (PFN_SystemParametersInfoForDpi)(void*)GetProcAddress(u, "SystemParametersInfoForDpi");
}

// ---------------------------------------------------------------- 状态

struct Settings {
    DWORD startVk, startMods;
    DWORD stopVk, stopMods;
    DWORD unit;   // 1 = 秒/次, 2 = 次/秒
    DWORD milli;  // 输入数值 × 1000
    DWORD mouse;  // 0 左键, 1 中键, 2 右键
    DWORD autoMode;    // 自动停止：0 不限, 1 次数, 2 时长（分钟）
    DWORD autoCount;   // 次数上限（本次运行）
    DWORD autoMinutes; // 时长上限，分钟（本次运行）
};

struct Layout {
    RECT banner, mainBtn, row1, row2, row3, row4;
    RECT seg[3], segAuto[3];
    RECT editFrame, combo, keyStart, keyStop, autoEditFrame, logFrame, logIn, bottom;
    int padX, labelW, ctrlX, logItemH, cw, ch;
};

struct CaptureState {
    bool  active;
    bool  closing;
    int   target;      // 0 = 开始按键, 1 = 停止按键
    int   err;         // 0 等待, 1 按键冲突, 2 缺少修饰键
};

static HINSTANCE g_hInst;
static HWND g_hwnd;
static int  g_dpi = 96;

static Settings g_set;
static Layout   g_L;
static CaptureState g_cap;

// 控件
static HWND g_hBtnMain, g_hBtnLeft, g_hBtnMid, g_hBtnRight;
static HWND g_hBtnAuto[3];
static HWND g_hEditAuto;
static HWND g_hBtnStart, g_hBtnStop;
static HWND g_hEditInterval, g_hLog, g_hEditCap;
static HWND g_hUnitBtn, g_hUnitList;         // 单位选择框 + 弹出列表
static bool g_unitOpen = false;
static ULONGLONG g_unitCloseTick = 0;
static WNDPROC g_oldEditProc, g_oldCapProc, g_oldListProc;
static WNDPROC g_oldSegProc[6];             // 分段单选（左键/中键/右键）子类化
static int g_segHover = -1;                 // 当前悬停段
static LRESULT CALLBACK IntervalEditProc(HWND h, UINT m, WPARAM w, LPARAM l);
static LRESULT CALLBACK AutoEditProc(HWND h, UINT m, WPARAM w, LPARAM l);
static WNDPROC g_oldAutoProc;
static bool g_autoFocus = false, g_autoErr = false;
static LRESULT CALLBACK CapEditProc(HWND h, UINT m, WPARAM w, LPARAM l);
static LRESULT CALLBACK UnitListProc(HWND h, UINT m, WPARAM w, LPARAM l);
static LRESULT CALLBACK SegBtnProc(HWND h, UINT m, WPARAM w, LPARAM l);
static RECT FieldEditRect(const RECT& outer);
static RECT IntervalEditRect(const RECT& outer);
static RECT AutoEditRect(const RECT& outer);
static void CloseUnitList(void);
static void CancelCapture(bool hint);
static void TrayAddOrUpdate(void);
static void TrayRemove(void);

// 字体 / 画刷
static HFONT g_fBase, g_fBold, g_fSmall, g_fSmallBold, g_fState, g_fMetric;
static HBRUSH g_brFace, g_brWhite, g_brLine;
static HBRUSH g_brField, g_brFieldFocus, g_brFieldLocked;
static bool g_editFocus = false;
static HBRUSH g_brBannerRun, g_brBannerStop, g_brBannerRunLine, g_brBannerStopLine;

// 状态图标（停止 = 灰籽灰箭头；运行中 = 亮籽，与灰籽按 kFlashMs 轮换闪烁；任务栏窗口图标与右下角通知区域图标共用）
static HICON g_icoStopBig, g_icoStopSm, g_icoRunBig, g_icoRunSm;
static bool  g_trayAdded;
static bool  g_flashOn;      // 闪烁当前相位：true 显示亮籽，false 显示灰籽

// 横幅切换动画：开始/停止时从左至右划过变色
static bool  g_banFromRun, g_banToRun, g_banAnim;
static ULONGLONG g_banT0;
static const int kBanDurMs = 260;

// 运行状态
static volatile LONG  g_runFlag;      // 0 / 1
static volatile LONGLONG g_intervalUs;
static volatile LONG  g_mouseBtn;
static volatile LONG64 g_count;
static HANDLE g_hClickThread, g_evStop, g_evWake;
static ULONGLONG g_startTick;
static bool g_hiRes;
static LONGLONG g_shownCount;
static LONGLONG g_runStartCount;      // 本次运行开始时的累计计数（算本次次数与平均速率）
static ULONGLONG g_lastRunMs;         // 上一次运行的时长（停止后横幅保留显示）
static int g_cpsTenths = -1;          // 实测速率 ×10，-1 表示尚无足够样本
struct CpsSample { ULONGLONG tick; LONGLONG count; };
static CpsSample g_cpsSamples[16];    // 近约 2.4 秒采样环（TIMER_COUNT 每 150ms 一点）
static int g_cpsHead, g_cpsLen;

// 间隔草稿与提示
static int  g_unitSel = 2;     // 下拉框当前选中的单位（草稿）
static int  g_intervalErr;     // 0 合法, 1 空, 2 越界
static bool g_suppressEdit;

// 保存
static bool g_saveDirty, g_saveFailed;
static bool g_inDestroy;

// 底栏
static wchar_t g_tempText[96];
static bool g_tempRed;
static RECT g_rcLink;

// 日志环
static wchar_t g_logs[kLogMax][kLogCap];
static int g_logStart, g_logCount;

// ---------------------------------------------------------------- 小工具

static int S(int v) { return MulDiv(v, g_dpi, 96); }

static RECT InsetD(const RECT& r, int dx, int dy) {
    RECT x = { r.left + dx, r.top + dy, r.right - dx, r.bottom - dy };
    return x;
}

static const wchar_t* UnitName(DWORD u) { return u == 1 ? L"秒/次" : L"次/秒"; }
static const wchar_t* MouseName(DWORD m) { return m == 1 ? L"中键" : (m == 2 ? L"右键" : L"左键"); }

// 数值（milli = 值 × 1000）显示为去掉尾随零的十进制
static void FormatValue(DWORD milli, wchar_t* out) {
    DWORD ip = milli / 1000, fp = milli % 1000;
    if (fp == 0) { wsprintfW(out, L"%u", ip); return; }
    wchar_t f[8];
    wsprintfW(f, L"%03u", fp);
    int n = 3;
    while (n > 0 && f[n - 1] == L'0') { f[n - 1] = 0; --n; }
    wsprintfW(out, L"%u.%s", ip, f);
}

static void FormatCount(LONGLONG v, wchar_t* out) {
    if (v <= 0) { out[0] = L'0'; out[1] = 0; return; }
    wchar_t tmp[32];
    int n = 0;
    unsigned long long u = (unsigned long long)v;
    while (u > 0 && n < 30) { tmp[n++] = (wchar_t)(L'0' + (u % 10)); u /= 10; }
    int j = 0;
    for (int i = n - 1; i >= 0; --i) {
        // i 是距个位的位数：每三位一组，组间插逗号（首位前不插）
        if (i < n - 1 && (i % 3) == 2) out[j++] = L',';
        out[j++] = tmp[i];
    }
    out[j] = 0;
}

static void FormatDuration(ULONGLONG ms, wchar_t* out) {
    unsigned long long sec = ms / 1000;
    unsigned long long mn = sec / 60, sc = sec % 60;
    if (mn > 5999) mn = 5999;
    wsprintfW(out, L"%02u:%02u", (unsigned)mn, (unsigned)sc);
}

static LONGLONG ReadCount(void) {
    return (LONGLONG)InterlockedCompareExchange64(&g_count, 0, 0);
}

static bool IsRunning(void) { return g_runFlag != 0; }

// 实测速率采样：间隔 1 秒以上用本次运行平均（窗口太短只会跳变），否则用近 1 秒窗口
static void UpdateCpsSample(ULONGLONG now, LONGLONG count) {
    g_cpsSamples[g_cpsHead].tick = now;
    g_cpsSamples[g_cpsHead].count = count;
    g_cpsHead = (g_cpsHead + 1) % 16;
    if (g_cpsLen < 16) ++g_cpsLen;
    if (g_intervalUs >= 1000000) {
        ULONGLONG el = now - g_startTick;
        if (el >= 500) g_cpsTenths = (int)(((count - g_runStartCount) * 10000 + (LONGLONG)el / 2) / (LONGLONG)el);
        return;
    }
    for (int i = 0; i < g_cpsLen; ++i) {
        const CpsSample& s = g_cpsSamples[(g_cpsHead + 16 - g_cpsLen + i) % 16];
        ULONGLONG el = now - s.tick;
        if (el >= 900) {
            g_cpsTenths = (int)(((count - s.count) * 10000 + (LONGLONG)el / 2) / (LONGLONG)el);
            return;
        }
    }
    ULONGLONG el = now - g_startTick;
    if (el >= 500) g_cpsTenths = (int)(((count - g_runStartCount) * 10000 + (LONGLONG)el / 2) / (LONGLONG)el);
}

// ---------------------------------------------------------------- 快捷键名与合法性

static bool IsModifierVk(DWORD vk) {
    switch (vk) {
    case VK_SHIFT: case VK_LSHIFT: case VK_RSHIFT:
    case VK_CONTROL: case VK_LCONTROL: case VK_RCONTROL:
    case VK_MENU: case VK_LMENU: case VK_RMENU:
    case VK_LWIN: case VK_RWIN:
        return true;
    }
    return false;
}

// 无修饰时会占用全局输入的普通键（字母 / 数字 / 符号 / 小键盘 / 空格 / 回车 / Tab / 退格）
static bool IsPlainKey(DWORD vk) {
    if ((vk >= 'A' && vk <= 'Z') || (vk >= '0' && vk <= '9')) return true;
    if (vk >= VK_NUMPAD0 && vk <= VK_DIVIDE) return true;   // 0x60..0x6F
    if (vk >= VK_OEM_1 && vk <= VK_OEM_3) return true;      // 0xBA..0xC0
    if (vk >= VK_OEM_4 && vk <= VK_OEM_8) return true;      // 0xDB..0xDF
    if (vk == VK_OEM_102) return true;
    switch (vk) {
    case VK_SPACE: case VK_RETURN: case VK_TAB: case VK_BACK: case VK_CLEAR:
        return true;
    }
    return false;
}

static bool IsForbiddenMainKey(DWORD vk) {
    return vk == VK_CAPITAL || vk == VK_NUMLOCK || vk == VK_SNAPSHOT;
}

// 能否作为主按键：排除修饰键/禁用键后，还必须有合法的虚拟键码（能映射出扫描码）。
// 有些键盘的 Fn 键、厂商宏键会发出 0xFC / 0xFF 这类未定义虚拟键码，RegisterHotKey 居然也会成功，
// 存进注册表后每次启动只能显示成兜底名，必须在捕获和读取设置时都挡掉。
static bool IsSupportedMainKey(DWORD vk) {
    if (vk == 0 || vk > 0xFE) return false;
    if (IsModifierVk(vk) || IsForbiddenMainKey(vk)) return false;
    return MapVirtualKeyW(vk, MAPVK_VK_TO_VSC_EX) != 0;
}

static void MainKeyName(DWORD vk, wchar_t* out, int cap) {
    wchar_t name[64] = L"";
    UINT sc = MapVirtualKeyW(vk, MAPVK_VK_TO_VSC_EX);
    DWORD scan = sc & 0xFF;
    DWORD hi = (sc >> 8) & 0xFF;
    bool ext = (hi == 0xE0 || hi == 0xE1);
    LONG lp = (LONG)(scan << 16);
    if (ext) lp |= (1 << 24);
    int n = 0;
    if (vk == VK_PAUSE) {
        n = GetKeyNameTextW((LONG)(0x45 << 16), name, 63);
    } else {
        n = GetKeyNameTextW(lp, name, 63);
    }
    if (n <= 0) { wsprintfW(name, L"未知键%02X", (unsigned)vk); n = lstrlenW(name); }
    // 去首尾空格
    wchar_t* s = name;
    while (*s == L' ') ++s;
    int len = lstrlenW(s);
    while (len > 0 && s[len - 1] == L' ') s[--len] = 0;
    lstrcpynW(out, s, cap);
}

// Ctrl → Alt → Shift → Win → 主键，以 " + " 连接
static void HotkeyName(DWORD vk, DWORD mods, wchar_t* out, int cap) {
    wchar_t buf[128] = L"";
    if (mods & MOD_CONTROL) lstrcatW(buf, L"Ctrl + ");
    if (mods & MOD_ALT)     lstrcatW(buf, L"Alt + ");
    if (mods & MOD_SHIFT)   lstrcatW(buf, L"Shift + ");
    if (mods & MOD_WIN)     lstrcatW(buf, L"Win + ");
    wchar_t n[64];
    MainKeyName(vk, n, 64);
    lstrcatW(buf, n);
    lstrcpynW(out, buf, cap);
}

static bool IsValidHotkey(DWORD vk, DWORD mods) {
    if (mods & ~(DWORD)(MOD_ALT | MOD_CONTROL | MOD_SHIFT | MOD_WIN)) return false;
    if (!IsSupportedMainKey(vk)) return false;
    if (mods == 0 && IsPlainKey(vk)) return false;
    return true;
}

// ---------------------------------------------------------------- 点击间隔

static DWORD MaxMilliForUnit(DWORD unit) { return unit == 1 ? 3600000 : 1000000; }

static bool IsValidInterval(DWORD unit, DWORD milli) {
    if (unit != 1 && unit != 2) return false;
    return milli >= 100 && milli <= MaxMilliForUnit(unit);
}

static LONGLONG CalcIntervalUs(DWORD unit, DWORD milli) {
    if (unit == 1) {
        // 秒/次：微秒 = 数值 × 1,000,000 = milli × 1000
        return (LONGLONG)milli * 1000;
    }
    // 次/秒：微秒 = 1,000,000 ÷ 数值 = 1,000,000,000 ÷ milli，四舍五入。
    // 用微秒不用毫秒：80 次/秒间隔 12.5ms，取整成 13ms 速率天花板只有 76.9。
    return (LONGLONG)((1000000000ULL + milli / 2) / milli);
}

// ---------------------------------------------------------------- 设置文件（data 子目录 INI）

static wchar_t g_iniPath[MAX_PATH];
static wchar_t g_exeDir[MAX_PATH];   // exe 所在目录，带结尾反斜杠

// 确保 data 目录存在（Scoop 下是 persist 的目录联接，已存在时直接通过）
static bool EnsureDataDir(void) {
    wchar_t dir[MAX_PATH];
    lstrcpynW(dir, g_iniPath, MAX_PATH);
    int i = lstrlenW(dir);
    while (i > 0 && dir[i - 1] != L'\\' && dir[i - 1] != L'/') --i;
    if (i <= 1) return false;
    dir[i - 1] = 0;
    DWORD attr = GetFileAttributesW(dir);
    if (attr != INVALID_FILE_ATTRIBUTES) return (attr & FILE_ATTRIBUTE_DIRECTORY) != 0;
    if (CreateDirectoryW(dir, NULL)) return true;
    attr = GetFileAttributesW(dir);
    return attr != INVALID_FILE_ATTRIBUTES && (attr & FILE_ATTRIBUTE_DIRECTORY) != 0;
}

// 旧位置 config.ini / DonroMouseClicker.ini → data\config.ini：只在新位置不存在时迁移
static void MigrateOldIni(void) {
    if (!g_iniPath[0] || !g_exeDir[0]) return;
    if (GetFileAttributesW(g_iniPath) != INVALID_FILE_ATTRIBUTES) return;
    const wchar_t* names[2] = { kLegacyIniName, kOldIniName };
    for (int k = 0; k < 2; ++k) {
        wchar_t oldPath[MAX_PATH];
        if (lstrlenW(g_exeDir) + lstrlenW(names[k]) >= MAX_PATH) continue;
        lstrcpynW(oldPath, g_exeDir, MAX_PATH);
        lstrcatW(oldPath, names[k]);
        DWORD attr = GetFileAttributesW(oldPath);
        if (attr == INVALID_FILE_ATTRIBUTES || (attr & FILE_ATTRIBUTE_DIRECTORY)) continue;
        if (!EnsureDataDir()) return;
        if (MoveFileExW(oldPath, g_iniPath, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) return;
        // 改不了名（占用/只读等）就复制一份，再尽量清理旧文件
        if (CopyFileW(oldPath, g_iniPath, FALSE)) DeleteFileW(oldPath);
        return;
    }
}

static void InitIniPath(void) {
    g_iniPath[0] = 0;
    g_exeDir[0] = 0;
    DWORD n = GetModuleFileNameW(NULL, g_iniPath, MAX_PATH);
    if (n == 0 || n >= MAX_PATH) { g_iniPath[0] = 0; return; }
    int i = (int)n;
    while (i > 0 && g_iniPath[i - 1] != L'\\' && g_iniPath[i - 1] != L'/') --i;
    if (i + lstrlenW(kIniName) >= MAX_PATH) { g_iniPath[0] = 0; return; }
    lstrcpynW(g_exeDir, g_iniPath, i + 1);
    lstrcpynW(g_iniPath + i, kIniName, MAX_PATH - i);
    MigrateOldIni();
}

static const char* TrimA(const char* s) {
    while (*s == ' ' || *s == '\t' || *s == '\r' || *s == '\n') ++s;
    return s;
}

static bool ParseDecA(const char* s, DWORD* out) {
    DWORD v = 0;
    int digits = 0;
    s = TrimA(s);
    for (; *s >= '0' && *s <= '9'; ++s) {
        if (++digits > 9) return false;
        v = v * 10 + (DWORD)(*s - '0');
    }
    while (*s == ' ' || *s == '\t' || *s == '\r' || *s == '\n') ++s;
    if (*s != 0 || digits == 0) return false;
    *out = v;
    return true;
}

static void SetDefaultSettings(Settings* s) {
    s->startVk = VK_F6; s->startMods = 0;
    s->stopVk = VK_F7;  s->stopMods = 0;
    s->unit = 2;        s->milli = 10000;   // 10 次/秒 = 100 毫秒
    s->mouse = 0;
    s->autoMode = 0; s->autoCount = 1000; s->autoMinutes = 10;
}

// INI 格式（UTF-8/ASCII，exe 同目录 data 子目录，文件名 config.ini）：
//   [Hotkeys]  StartVk / StartMods / StopVk / StopMods
//   [Interval] Unit（1=秒/次 2=次/秒） / ValueMilli（数值×1000）
//   [Mouse]    Button（0=左键 1=中键 2=右键）
//   [AutoStop] Mode（0=不限 1=次数 2=时长分钟） / Count / Minutes
// 文件不存在或个别项非法时用默认值/忽略该项；任何写入失败都由底栏「设置未能保存」反馈。
static bool LoadIniFile(Settings* out) {
    SetDefaultSettings(out);
    if (!g_iniPath[0]) return false;
    HANDLE h = CreateFileW(g_iniPath, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
        NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    if (h == INVALID_HANDLE_VALUE) return false;
    char buf[4096];
    DWORD got = 0;
    BOOL ok = ReadFile(h, buf, sizeof(buf) - 1, &got, NULL);
    CloseHandle(h);
    if (!ok) return false;
    int len = (int)got;
    buf[len] = 0;
    int start = 0;
    if (len >= 3 && (unsigned char)buf[0] == 0xEF && (unsigned char)buf[1] == 0xBB && (unsigned char)buf[2] == 0xBF) start = 3;

    DWORD startVk = 0, startMods = 0, stopVk = 0, stopMods = 0, unit = 0, milli = 0, mouse = 0;
    DWORD autoMode = 0, autoCount = 0, autoMinutes = 0;
    bool hStartVk = false, hStartMods = false, hStopVk = false, hStopMods = false;
    bool hUnit = false, hMilli = false, hMouse = false;
    bool hAutoMode = false, hAutoCount = false, hAutoMinutes = false;
    char sec[32] = "";

    int i = start;
    while (i < len) {
        int ls = i;
        while (i < len && buf[i] != '\n' && buf[i] != '\r') ++i;
        int le = i;
        while (i < len && (buf[i] == '\n' || buf[i] == '\r')) ++i;
        buf[le] = 0;
        const char* line = TrimA(buf + ls);
        if (*line == 0 || *line == ';' || *line == '#') continue;
        if (*line == '[') {
            const char* rb = line + 1;
            while (*rb && *rb != ']') ++rb;
            int sl = (int)(rb - (line + 1));
            if (sl > 31) sl = 31;
            for (int k = 0; k < sl; ++k) sec[k] = line[1 + k];
            sec[sl] = 0;
            continue;
        }
        const char* eq = line;
        while (*eq && *eq != '=') ++eq;
        if (*eq != '=') continue;
        char key[32];
        int kl = (int)(eq - line);
        while (kl > 0 && (line[kl - 1] == ' ' || line[kl - 1] == '\t')) --kl;
        if (kl <= 0 || kl > 31) continue;
        for (int k = 0; k < kl; ++k) key[k] = line[k];
        key[kl] = 0;
        DWORD v = 0;
        if (!ParseDecA(eq + 1, &v)) continue;
        if (lstrcmpiA(sec, "Hotkeys") == 0) {
            if (lstrcmpiA(key, "StartVk") == 0)        { startVk = v;   hStartVk = true; }
            else if (lstrcmpiA(key, "StartMods") == 0) { startMods = v; hStartMods = true; }
            else if (lstrcmpiA(key, "StopVk") == 0)    { stopVk = v;    hStopVk = true; }
            else if (lstrcmpiA(key, "StopMods") == 0)  { stopMods = v;  hStopMods = true; }
        } else if (lstrcmpiA(sec, "Interval") == 0) {
            if (lstrcmpiA(key, "Unit") == 0)            { unit = v;  hUnit = true; }
            else if (lstrcmpiA(key, "ValueMilli") == 0) { milli = v; hMilli = true; }
        } else if (lstrcmpiA(sec, "Mouse") == 0) {
            if (lstrcmpiA(key, "Button") == 0) { mouse = v; hMouse = true; }
        } else if (lstrcmpiA(sec, "AutoStop") == 0) {
            if (lstrcmpiA(key, "Mode") == 0)         { autoMode = v;    hAutoMode = true; }
            else if (lstrcmpiA(key, "Count") == 0)   { autoCount = v;   hAutoCount = true; }
            else if (lstrcmpiA(key, "Minutes") == 0) { autoMinutes = v; hAutoMinutes = true; }
        }
    }

    if (hStartVk && hStartMods && IsValidHotkey(startVk, startMods)) { out->startVk = startVk; out->startMods = startMods; }
    if (hStopVk && hStopMods && IsValidHotkey(stopVk, stopMods))    { out->stopVk = stopVk;   out->stopMods = stopMods; }
    if (hUnit && hMilli && IsValidInterval(unit, milli))            { out->unit = unit; out->milli = milli; }
    if (hMouse && mouse <= 2) out->mouse = mouse;
    if (hAutoMode && autoMode <= 2) out->autoMode = autoMode;
    if (hAutoCount && autoCount >= 1 && autoCount <= 9999999) out->autoCount = autoCount;
    if (hAutoMinutes && autoMinutes >= 1 && autoMinutes <= 5999) out->autoMinutes = autoMinutes;
    return true;
}

static bool SaveIniFile(void) {
    if (!g_iniPath[0]) return false;
    if (!EnsureDataDir()) return false;
    wchar_t tmp[MAX_PATH + 8];
    wsprintfW(tmp, L"%s.tmp", g_iniPath);

    char body[900];
    int n = wsprintfA(body,
        "; Donro Mouse Clicker settings (data\\config.ini next to the exe)\r\n"
        "; Delete this file to restore defaults.\r\n"
        "; Keys: F1-F12 = 112-123. Mods: Alt=1 Ctrl=2 Shift=4 Win=8.\r\n"
        "; Unit: 1=sec/click 2=clicks/sec. ValueMilli = value x 1000. Mouse: 0=left 1=middle 2=right.\r\n"
        "[Hotkeys]\r\n"
        "StartVk=%lu\r\n"
        "StartMods=%lu\r\n"
        "StopVk=%lu\r\n"
        "StopMods=%lu\r\n"
        "[Interval]\r\n"
        "Unit=%lu\r\n"
        "ValueMilli=%lu\r\n"
        "[Mouse]\r\n"
        "Button=%lu\r\n"
        "[AutoStop]\r\n"
        "Mode=%lu\r\n"
        "Count=%lu\r\n"
        "Minutes=%lu\r\n",
        (unsigned long)g_set.startVk, (unsigned long)g_set.startMods,
        (unsigned long)g_set.stopVk, (unsigned long)g_set.stopMods,
        (unsigned long)g_set.unit, (unsigned long)g_set.milli,
        (unsigned long)g_set.mouse,
        (unsigned long)g_set.autoMode, (unsigned long)g_set.autoCount,
        (unsigned long)g_set.autoMinutes);
    if (n <= 0 || n >= (int)sizeof(body)) return false;

    // 先写临时文件再整体替换，避免写到一半断电留下残缺 INI
    HANDLE h = CreateFileW(tmp, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (h == INVALID_HANDLE_VALUE) return false;
    DWORD wr = 0;
    BOOL ok = WriteFile(h, body, (DWORD)n, &wr, NULL);
    if (ok) FlushFileBuffers(h);
    CloseHandle(h);
    if (!ok || (int)wr != n) { DeleteFileW(tmp); return false; }
    if (!MoveFileExW(tmp, g_iniPath, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
        DeleteFileW(tmp);
        return false;
    }
    return true;
}

// ---- 旧版设置（注册表）一次性迁移：只在 INI 不存在时读取，迁移成功后删掉旧键，之后不再读写注册表
static bool RegReadDword(HKEY k, const wchar_t* name, DWORD* out) {
    DWORD type = 0, sz = sizeof(DWORD), v = 0;
    LONG r = RegQueryValueExW(k, name, NULL, &type, (LPBYTE)&v, &sz);
    if (r != ERROR_SUCCESS) return false;
    if (type != REG_DWORD || sz != sizeof(DWORD)) return false;
    *out = v;
    return true;
}

static void MigrateLegacyRegistry(void) {
    HKEY k;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, kRegPath, 0, KEY_QUERY_VALUE, &k) != ERROR_SUCCESS) return;
    Settings t = g_set;
    DWORD a = 0, b = 0;
    if (RegReadDword(k, L"StartHotkeyVk", &a) && RegReadDword(k, L"StartHotkeyModifiers", &b) && IsValidHotkey(a, b)) {
        t.startVk = a; t.startMods = b;
    }
    if (RegReadDword(k, L"StopHotkeyVk", &a) && RegReadDword(k, L"StopHotkeyModifiers", &b) && IsValidHotkey(a, b)) {
        t.stopVk = a; t.stopMods = b;
    }
    DWORD unit = 0, milli = 0;
    if (RegReadDword(k, L"IntervalUnit", &unit) && RegReadDword(k, L"IntervalValueMilli", &milli) && IsValidInterval(unit, milli)) {
        t.unit = unit; t.milli = milli;
    }
    if (RegReadDword(k, L"MouseButton", &a) && a <= 2) t.mouse = a;
    RegCloseKey(k);
    g_set = t;
    if (SaveIniFile()) RegDeleteKeyW(HKEY_CURRENT_USER, kRegPath);
}

static void DeleteLegacyRegistry(void) {
    // 设置已经以 data\config.ini 为准，顺手清掉旧版残留键（不存在时返回失败，无副作用）
    RegDeleteKeyW(HKEY_CURRENT_USER, kRegPath);
}

static void LoadSettings(void) {
    SetDefaultSettings(&g_set);
    if (LoadIniFile(&g_set)) {
        DeleteLegacyRegistry();
    } else {
        MigrateLegacyRegistry();
    }
}

static bool WriteAllSettings(void) {
    return SaveIniFile();
}

static void ScheduleSave(void) {
    g_saveDirty = true;
    if (!g_hwnd) return;
    KillTimer(g_hwnd, TIMER_SAVE);
    SetTimer(g_hwnd, TIMER_SAVE, 500, NULL);
}

static void FlushSave(void) {
    if (!g_saveDirty) return;
    g_saveDirty = false;
    bool ok = WriteAllSettings();
    if (ok) {
        g_saveFailed = false;
    } else {
        g_saveFailed = true;
        g_saveDirty = true;
    }
    if (!g_inDestroy && g_hwnd) InvalidateRect(g_hwnd, &g_L.bottom, FALSE);
}

// ---------------------------------------------------------------- 日志

static void AddLog(const wchar_t* text) {
    SYSTEMTIME st;
    GetLocalTime(&st);
    wchar_t line[kLogCap];
    wsprintfW(line, L"%02u:%02u:%02u  %s", st.wHour, st.wMinute, st.wSecond, text);

    int idx;
    if (g_logCount >= kLogMax) {
        if (g_hLog) SendMessageW(g_hLog, LB_DELETESTRING, 0, 0);
        idx = g_logStart;
        g_logStart = (g_logStart + 1) % kLogMax;
    } else {
        idx = (g_logStart + g_logCount) % kLogMax;
        ++g_logCount;
    }
    lstrcpynW(g_logs[idx], line, kLogCap);

    if (g_hLog) {
        int n = (int)SendMessageW(g_hLog, LB_ADDSTRING, 0, (LPARAM)line);
        if (n >= 0) SendMessageW(g_hLog, LB_SETTOPINDEX, n, 0);
    }
}

static void PopulateLogBox(void) {
    if (!g_hLog) return;
    for (int i = 0; i < g_logCount; ++i) {
        const wchar_t* line = g_logs[(g_logStart + i) % kLogMax];
        SendMessageW(g_hLog, LB_ADDSTRING, 0, (LPARAM)line);
    }
    int c = (int)SendMessageW(g_hLog, LB_GETCOUNT, 0, 0);
    if (c > 0) SendMessageW(g_hLog, LB_SETTOPINDEX, c - 1, 0);
}

// ---------------------------------------------------------------- 字体与画刷

static HFONT MakeFont(const LOGFONTW& msg, int px, int weight) {
    LOGFONTW lf = msg;
    lf.lfHeight = -MulDiv(px, g_dpi, 96);
    lf.lfWidth = 0;
    lf.lfWeight = weight;
    lf.lfItalic = 0;
    lf.lfUnderline = 0;
    lf.lfStrikeOut = 0;
    lf.lfCharSet = DEFAULT_CHARSET;
    lf.lfOutPrecision = OUT_DEFAULT_PRECIS;
    lf.lfClipPrecision = CLIP_DEFAULT_PRECIS;
    lf.lfQuality = CLEARTYPE_QUALITY;
    lf.lfPitchAndFamily = DEFAULT_PITCH | FF_DONTCARE;
    if (lf.lfFaceName[0] == 0) lstrcpynW(lf.lfFaceName, L"Microsoft YaHei UI", 32);
    return CreateFontIndirectW(&lf);
}

static void CreateFontsOnly(void) {
    NONCLIENTMETRICSW ncm;
    ZeroMemory(&ncm, sizeof(ncm));
    ncm.cbSize = sizeof(ncm);
    BOOL ok = FALSE;
    if (pSPIForDpi) ok = pSPIForDpi(SPI_GETNONCLIENTMETRICS, sizeof(ncm), &ncm, 0, (UINT)g_dpi);
    if (!ok) SystemParametersInfoW(SPI_GETNONCLIENTMETRICS, sizeof(ncm), &ncm, 0);
    g_fBase      = MakeFont(ncm.lfMessageFont, 12, FW_NORMAL);
    g_fBold      = MakeFont(ncm.lfMessageFont, 12, FW_BOLD);
    g_fSmall     = MakeFont(ncm.lfMessageFont, 11, FW_NORMAL);
    g_fSmallBold = MakeFont(ncm.lfMessageFont, 11, FW_BOLD);
    g_fState     = MakeFont(ncm.lfMessageFont, 15, FW_BOLD);
    g_fMetric    = MakeFont(ncm.lfMessageFont, 13, FW_BOLD);
}

static void DeleteFonts(HFONT* fs, int n) {
    for (int i = 0; i < n; ++i) if (fs[i]) DeleteObject(fs[i]);
}

// ---------------------------------------------------------------- 布局

static void RecalcLayout(void) {
    if (!g_hwnd) return;
    RECT cr;
    GetClientRect(g_hwnd, &cr);
    int cw = cr.right, ch = cr.bottom;
    if (cw <= 0 || ch <= 0) return;

    Layout& L = g_L;
    L.cw = cw; L.ch = ch;
    int padX = S(14);
    L.padX = padX;

    L.banner = { 0, 0, cw, S(58) };
    L.mainBtn.left = padX;   L.mainBtn.top = S(70);
    L.mainBtn.right = cw - padX; L.mainBtn.bottom = S(70) + S(36);

    int y = S(115);
    L.row1 = { 0, y, cw, y + S(30) }; y += S(39);
    L.row2 = { 0, y, cw, y + S(30) }; y += S(39);
    L.row3 = { 0, y, cw, y + S(30) }; y += S(39);
    L.row4 = { 0, y, cw, y + S(30) };

    L.labelW = S(60);
    L.ctrlX = padX + L.labelW + S(8);
    int ctrlW = cw - padX - L.ctrlX;

    int sw = ctrlW / 3;
    L.seg[0].left = L.ctrlX; L.seg[0].top = L.row1.top; L.seg[0].right = L.ctrlX + sw; L.seg[0].bottom = L.row1.bottom;
    L.seg[1].left = L.seg[0].right; L.seg[1].top = L.row1.top; L.seg[1].right = L.seg[1].left + sw; L.seg[1].bottom = L.row1.bottom;
    L.seg[2].left = L.seg[1].right; L.seg[2].top = L.row1.top; L.seg[2].right = cw - padX; L.seg[2].bottom = L.row1.bottom;

    // 三行控件统一高度：分段单选、间隔输入框、单位下拉框、改键按钮与捕获框全部同高
    const int rowH = S(30);
    int editW = S(72), comboW = S(82), gap2 = S(6);
    L.editFrame = { L.ctrlX, L.row2.top, L.ctrlX + editW, L.row2.top + rowH };

    int kw = (ctrlW - S(6)) / 2;
    L.keyStart.left = L.ctrlX; L.keyStart.top = L.row3.top; L.keyStart.right = L.ctrlX + kw; L.keyStart.bottom = L.row3.bottom;
    L.keyStop.left = L.keyStart.right + S(6); L.keyStop.top = L.row3.top; L.keyStop.right = cw - padX; L.keyStop.bottom = L.row3.bottom;

    // 自动停止行：三段选择（不限/次数/时长）+ 数值输入框
    {
        int autoSegW = S(190), aw = autoSegW / 3;
        for (int i = 0; i < 3; ++i) {
            L.segAuto[i].left = L.ctrlX + i * aw;
            L.segAuto[i].top = L.row4.top;
            L.segAuto[i].right = (i == 2) ? L.ctrlX + autoSegW : L.ctrlX + (i + 1) * aw;
            L.segAuto[i].bottom = L.row4.bottom;
        }
        L.autoEditFrame = { L.ctrlX + autoSegW + S(6), L.row4.top, cw - padX, L.row4.bottom };
    }

    // 底栏贴底；日志框吃掉剩余高度，窗口略高/略矮都不会留空档
    int bottomH = S(27);
    L.bottom.left = 0; L.bottom.top = ch - bottomH; L.bottom.right = cw; L.bottom.bottom = ch;

    int logTop = L.row4.bottom + S(8);
    int logBottom = L.bottom.top - S(8);
    if (logBottom < logTop + S(40)) logBottom = logTop + S(40);
    L.logFrame = { padX, logTop, cw - padX, logBottom };
    L.logIn = L.logFrame;
    L.logItemH = (L.logIn.bottom - L.logIn.top) / 4;
    if (L.logItemH < 1) L.logItemH = 1;

    // 移动子控件
    if (g_hBtnMain) {
        MoveWindow(g_hBtnMain, L.mainBtn.left, L.mainBtn.top, L.mainBtn.right - L.mainBtn.left, L.mainBtn.bottom - L.mainBtn.top, TRUE);
    }
    if (g_hBtnLeft) {
        MoveWindow(g_hBtnLeft, L.seg[0].left, L.seg[0].top, L.seg[0].right - L.seg[0].left, L.seg[0].bottom - L.seg[0].top, TRUE);
        MoveWindow(g_hBtnMid, L.seg[1].left, L.seg[1].top, L.seg[1].right - L.seg[1].left, L.seg[1].bottom - L.seg[1].top, TRUE);
        MoveWindow(g_hBtnRight, L.seg[2].left, L.seg[2].top, L.seg[2].right - L.seg[2].left, L.seg[2].bottom - L.seg[2].top, TRUE);
    }
    if (g_hBtnStart) {
        MoveWindow(g_hBtnStart, L.keyStart.left, L.keyStart.top, L.keyStart.right - L.keyStart.left, L.keyStart.bottom - L.keyStart.top, TRUE);
        MoveWindow(g_hBtnStop, L.keyStop.left, L.keyStop.top, L.keyStop.right - L.keyStop.left, L.keyStop.bottom - L.keyStop.top, TRUE);
    }
    // 单位选择框与间隔输入框同一行、同顶、同高
    int comboX = L.ctrlX + editW + gap2;
    L.combo = { comboX, L.row2.top, comboX + comboW, L.row2.top + rowH };
    if (g_hUnitBtn) {
        MoveWindow(g_hUnitBtn, L.combo.left, L.combo.top, comboW, rowH, TRUE);
    }
    if (g_unitOpen) CloseUnitList();
    if (g_hEditInterval) {
        RECT ef = IntervalEditRect(L.editFrame);
        MoveWindow(g_hEditInterval, ef.left, ef.top, ef.right - ef.left, ef.bottom - ef.top, TRUE);
    }
    for (int i = 0; i < 3; ++i) {
        if (g_hBtnAuto[i]) MoveWindow(g_hBtnAuto[i], L.segAuto[i].left, L.segAuto[i].top,
            L.segAuto[i].right - L.segAuto[i].left, L.segAuto[i].bottom - L.segAuto[i].top, TRUE);
    }
    if (g_hEditAuto) {
        RECT ef = AutoEditRect(L.autoEditFrame);
        MoveWindow(g_hEditAuto, ef.left, ef.top, ef.right - ef.left, ef.bottom - ef.top, TRUE);
    }
    if (g_hLog) {
        MoveWindow(g_hLog, L.logIn.left, L.logIn.top, L.logIn.right - L.logIn.left, L.logIn.bottom - L.logIn.top, TRUE);
    }
}

// ---------------------------------------------------------------- 绘制

// 输入域外观（与系统原生按钮/分段控件同一套视觉）：圆角、1px 柔边光晕 + 1px 边线、下沿略深。
// 间隔输入框、单位选择框、改键捕获框全部用这一套，保证同高同框。
enum FieldLook { FL_NORMAL = 0, FL_FOCUS, FL_ERR, FL_WAIT, FL_DOWN, FL_LOCKED };

static HRGN MakeRoundRgn(const RECT& r, int rad) {
    if (rad < 1) rad = 1;
    return CreateRoundRectRgn(r.left, r.top, r.right, r.bottom, rad * 2, rad * 2);
}

static void FillRound(HDC dc, const RECT& r, int rad, COLORREF c) {
    if (r.right <= r.left || r.bottom <= r.top) return;
    HRGN rg = MakeRoundRgn(r, rad);
    HBRUSH b = CreateSolidBrush(c);
    FillRgn(dc, rg, b);
    DeleteObject(b);
    DeleteObject(rg);
}

static void DrawFieldChrome(HDC dc, const RECT& r, int look) {
    const int R = S(4);
    COLORREF fill = kChromeFill, halo = kChromeHalo;
    COLORREF edge = kChromeEdge, edgeB = kChromeEdgeB;
    int thick = 1;
    if (look == FL_FOCUS || look == FL_WAIT) { fill = kFieldFocusBg; edge = kSelBorder; edgeB = kSelBorder; }
    else if (look == FL_ERR) { edge = kErr; edgeB = kErr; thick = 2; }
    else if (look == FL_DOWN) { fill = kChromePress; edge = kChromeHot; edgeB = kChromeHotB; }
    else if (look == FL_LOCKED) { fill = kFieldLockedBg; edge = kLockEdge; edgeB = kLockEdgeB; }

    FillRound(dc, r, R, halo);
    RECT r1 = InsetD(r, 1, 1);
    FillRound(dc, r1, R - 1, edge);
    if (edgeB != edge) {
        HRGN rg = MakeRoundRgn(r1, R - 1);
        HRGN bot = CreateRectRgn(r1.left, r1.bottom - 1, r1.right, r1.bottom);
        HRGN tmp = CreateRectRgn(0, 0, 0, 0);
        CombineRgn(tmp, rg, bot, RGN_AND);
        HBRUSH b = CreateSolidBrush(edgeB);
        FillRgn(dc, tmp, b);
        DeleteObject(b);
        DeleteObject(tmp); DeleteObject(bot); DeleteObject(rg);
    }
    RECT r2 = InsetD(r, 1 + thick, 1 + thick);
    FillRound(dc, r2, R - 1 - thick, fill);
}

// 输入域字体的一行高度（单行 EDIT 文字贴顶排版，靠把 EDIT 收成一行高来对齐垂直中心）
static int EditTextH(void) {
    if (!g_fBase) return S(18);
    HDC dc = CreateCompatibleDC(NULL);
    if (!dc) return S(18);
    HGDIOBJ of = SelectObject(dc, g_fBase);
    TEXTMETRICW tm;
    int h = GetTextMetricsW(dc, &tm) ? tm.tmHeight : S(18);
    SelectObject(dc, of);
    DeleteDC(dc);
    return h;
}

// 输入域内部原生 EDIT 的矩形：左右内缩 4px，竖直方向按一行文字高居中（与下拉框/按钮文字对齐）
static RECT FieldEditRect(const RECT& outer) {
    int d = S(2) + 1;
    int lh = EditTextH();
    int cy = (outer.top + outer.bottom + 1) / 2;
    RECT r;
    r.left = outer.left + d;
    r.right = outer.right - d;
    r.top = cy - lh / 2;
    r.bottom = r.top + lh;
    if (r.top < outer.top + d) { r.top = outer.top + d; r.bottom = r.top + lh; }
    if (r.bottom > outer.bottom - d) { r.bottom = outer.bottom - d; r.top = r.bottom - lh; }
    return r;
}

// 间隔输入框：左边多内缩一些，让数字左起位置与单位选择框文字齐平（单行 EDIT 的 EM_SETMARGINS 不生效）
static RECT IntervalEditRect(const RECT& outer) {
    RECT r = FieldEditRect(outer);
    r.left = outer.left + S(9);
    return r;
}
// 自动停止数值框：右侧留出单位（次 / 分钟）的位置，数字不会压到单位上
static RECT AutoEditRect(const RECT& outer) {
    RECT r = IntervalEditRect(outer);
    r.right = outer.right - S(38);
    return r;
}

static void PaintBottom(HDC dc) {
    const RECT& b = g_L.bottom;
    RECT ln = { 0, b.top, b.right, b.top + 1 };
    FillRect(dc, &ln, g_brLine);

    const wchar_t* txt;
    COLORREF col = kFooterGr;
    if (g_tempText[0]) {
        txt = g_tempText;
        if (g_tempRed) col = kErr;
    } else if (g_saveFailed) {
        txt = L"设置未能保存";
        col = kErr;
    } else {
        txt = L"● 设置已自动保存";
    }
    SelectObject(dc, g_fSmall);
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, col);
    RECT lr = { g_L.padX, b.top + 1, b.right - S(178), b.bottom };
    DrawTextW(dc, txt, -1, &lr, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS);

    SetTextColor(dc, kAccent);
    SIZE ts;
    GetTextExtentPoint32W(dc, kAuthorText, lstrlenW(kAuthorText), &ts);
    int x = b.right - g_L.padX - ts.cx;
    int y = b.top + 1 + ((b.bottom - b.top - 1) - ts.cy) / 2;
    TextOutW(dc, x, y, kAuthorText, lstrlenW(kAuthorText));
    g_rcLink.left = x - S(4);
    g_rcLink.top = b.top;
    g_rcLink.right = x + ts.cx + S(4);
    g_rcLink.bottom = b.bottom;
}

// 横幅一帧内容：左栏状态大字（垂直居中），右栏三指标（点击 / 实测 / 时长，
// 值在上、标签在下）。指标列宽按值与标签的实际文字宽度算。
static void PaintBannerLayer(HDC dc, bool run, const RECT& clip) {
    const RECT& B = g_L.banner;
    int saved = SaveDC(dc);
    IntersectClipRect(dc, clip.left, clip.top, clip.right, clip.bottom);

    FillRect(dc, &B, run ? g_brBannerRun : g_brBannerStop);
    RECT bl = { B.left, B.bottom - S(1), B.right, B.bottom };
    FillRect(dc, &bl, run ? g_brBannerRunLine : g_brBannerStopLine);

    HGDIOBJ fOld = SelectObject(dc, g_fState);
    TEXTMETRICW tState;
    GetTextMetricsW(dc, &tState);
    SelectObject(dc, g_fSmall);
    TEXTMETRICW tSmall;
    GetTextMetricsW(dc, &tSmall);
    SelectObject(dc, fOld);

    const int innerTop = B.top, innerBottom = B.bottom - S(1);
    const int gap = S(2);
    const int blockH = tState.tmHeight + gap + tSmall.tmHeight;
    int top = innerTop + ((innerBottom - innerTop) - blockH) / 2;
    if (blockH >= innerBottom - innerTop) top = innerTop;
    const COLORREF subColor = run ? RGB(62, 106, 62) : RGB(93, 93, 93);

    // 状态点（圆点：运行 = 绿 / 停止 = 灰）
    const int dot = S(9);
    const int dotX = g_L.padX;
    const int stateTop = top + (blockH - tState.tmHeight) / 2;
    const int dotY = stateTop + (tState.tmHeight - dot) / 2;
    {
        HBRUSH db = CreateSolidBrush(run ? RGB(21, 155, 21) : RGB(138, 138, 138));
        HGDIOBJ ob = SelectObject(dc, db);
        HGDIOBJ op = SelectObject(dc, GetStockObject(NULL_PEN));
        Ellipse(dc, dotX, dotY, dotX + dot, dotY + dot);
        SelectObject(dc, ob); SelectObject(dc, op);
        DeleteObject(db);
    }

    SetBkMode(dc, TRANSPARENT);

    // 右栏三指标：先量宽定列，再从右往左排
    wchar_t cntBuf[48], cpsBuf[24], durBuf[24];
    FormatCount(ReadCount(), cntBuf);
    if (run || g_lastRunMs > 0) {
        FormatDuration(run ? (GetTickCount64() - g_startTick) : g_lastRunMs, durBuf);
        if (g_cpsTenths >= 0) wsprintfW(cpsBuf, L"%d.%d", g_cpsTenths / 10, g_cpsTenths % 10);
        else wsprintfW(cpsBuf, L"--");
    } else {
        wsprintfW(cpsBuf, L"--");
        wsprintfW(durBuf, L"00:00");
    }
    const wchar_t* vals[3] = { cntBuf, cpsBuf, durBuf };
    const wchar_t* labs[3] = { L"点击 次", L"实测 次/秒", L"时长" };
    // 列宽预留：点击到百万次、实测到四位数、时长到 100 分钟都不挪位
    const wchar_t* reserve[3] = { L"1,000,000", L"1000.0", L"100:00" };
    int colW[3], totalW = 0;
    for (int i = 0; i < 3; ++i) {
        SIZE vs, ls, rs;
        SelectObject(dc, g_fMetric);
        GetTextExtentPoint32W(dc, vals[i], lstrlenW(vals[i]), &vs);
        GetTextExtentPoint32W(dc, reserve[i], lstrlenW(reserve[i]), &rs);
        if (rs.cx > vs.cx) vs.cx = rs.cx;
        SelectObject(dc, g_fSmall);
        GetTextExtentPoint32W(dc, labs[i], lstrlenW(labs[i]), &ls);
        colW[i] = vs.cx > ls.cx ? vs.cx : ls.cx;
        totalW += colW[i];
    }
    totalW += S(16) * 2;
    const int metricsLeft = g_L.cw - g_L.padX - totalW;
    int mx = metricsLeft;
    for (int i = 0; i < 3; ++i) {
        SelectObject(dc, g_fMetric);
        SetTextColor(dc, kInk);
        RECT vr = { mx, top, mx + colW[i], top + tState.tmHeight };
        DrawTextW(dc, vals[i], -1, &vr, DT_RIGHT | DT_TOP | DT_SINGLELINE | DT_NOPREFIX);
        SelectObject(dc, g_fSmall);
        SetTextColor(dc, subColor);
        RECT lr = { mx, top + tState.tmHeight + gap, mx + colW[i], top + blockH };
        DrawTextW(dc, labs[i], -1, &lr, DT_RIGHT | DT_TOP | DT_SINGLELINE | DT_NOPREFIX);
        mx += colW[i] + S(16);
    }

    // 左上：状态大字（运行中绿色，停止深灰）
    SelectObject(dc, g_fState);
    SetTextColor(dc, run ? RGB(20, 107, 20) : kInk);
    RECT sr = { g_L.padX + dot + S(6), stateTop, metricsLeft - S(10), stateTop + tState.tmHeight };
    DrawTextW(dc, run ? L"运行中" : L"已停止", -1, &sr, DT_LEFT | DT_TOP | DT_SINGLELINE | DT_NOPREFIX);

    SelectObject(dc, fOld);
    RestoreDC(dc, saved);
}

// 划过位置（缓出）：从左边界扫到右边界
static int BannerWipeX(void) {
    const RECT& B = g_L.banner;
    ULONGLONG dt = GetTickCount64() - g_banT0;
    if (dt >= (ULONGLONG)kBanDurMs) return B.right;
    int p = (int)(dt * 1000 / (ULONGLONG)kBanDurMs);
    int e = 1000 - (1000 - p) * (1000 - p) / 1000;
    return B.left + (B.right - B.left) * e / 1000;
}

static void PaintAll(HDC dc) {
    RECT full = { 0, 0, g_L.cw, g_L.ch };
    FillRect(dc, &full, g_brFace);
    SetBkMode(dc, TRANSPARENT);

    // ---- 状态横幅：开始/停止切换时旧状态从左至右划过变成新状态
    if (g_banAnim) {
        PaintBannerLayer(dc, g_banFromRun, g_L.banner);
        int wx = BannerWipeX();
        if (wx > g_L.banner.left) {
            RECT lc = { g_L.banner.left, g_L.banner.top, wx, g_L.banner.bottom };
            PaintBannerLayer(dc, g_banToRun, lc);
            // 划过前沿 2px 亮线
            if (wx < g_L.banner.right) {
                int fx0 = wx - 1 < g_L.banner.left ? g_L.banner.left : wx - 1;
                int fx1 = wx + 1 > g_L.banner.right ? g_L.banner.right : wx + 1;
                RECT fl = { fx0, g_L.banner.top, fx1, g_L.banner.bottom - S(1) };
                HBRUSH eb = CreateSolidBrush(g_banToRun ? RGB(84, 160, 96) : RGB(168, 168, 168));
                FillRect(dc, &fl, eb);
                DeleteObject(eb);
            }
        }
    } else {
        PaintBannerLayer(dc, IsRunning(), g_L.banner);
    }

    // ---- 四行标签
    SelectObject(dc, g_fBase);
    SetTextColor(dc, kInk);
    const wchar_t* labels[4] = { L"点击按键", L"点击间隔", L"快捷键", L"自动停止" };
    const RECT* rows[4] = { &g_L.row1, &g_L.row2, &g_L.row3, &g_L.row4 };
    for (int i = 0; i < 4; ++i) {
        RECT lr = { g_L.padX, rows[i]->top, g_L.padX + g_L.labelW, rows[i]->bottom };
        DrawTextW(dc, labels[i], -1, &lr, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
    }

    // ---- 输入域外框（间隔输入框、改键捕获框）：与原生按钮/分段同一套圆角外观
    // 运行中设置锁定：输入框/单位选择框/分段按键/快捷键按钮全部禁用并换成灰底锁定外观
    const bool locked = IsRunning();
    int editLook = locked ? FL_LOCKED : (g_intervalErr ? FL_ERR : (g_editFocus ? FL_FOCUS : FL_NORMAL));
    DrawFieldChrome(dc, g_L.editFrame, editLook);
    int autoLook = (locked || g_set.autoMode == 0) ? FL_LOCKED
                 : (g_autoErr ? FL_ERR : (g_autoFocus ? FL_FOCUS : FL_NORMAL));
    DrawFieldChrome(dc, g_L.autoEditFrame, autoLook);
    if (g_set.autoMode != 0) {
        SelectObject(dc, g_fSmall);
        SetTextColor(dc, locked ? kLockText : kTextGray);
        RECT ur = { g_L.autoEditFrame.right - S(38), g_L.autoEditFrame.top,
                    g_L.autoEditFrame.right - S(9), g_L.autoEditFrame.bottom };
        DrawTextW(dc, g_set.autoMode == 2 ? L"分钟" : L"次", -1, &ur,
                  DT_RIGHT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
    }
    if (g_cap.active) {
        const RECT& cr = (g_cap.target == 0) ? g_L.keyStart : g_L.keyStop;
        DrawFieldChrome(dc, cr, g_cap.err ? FL_ERR : FL_WAIT);
    }

    // ---- 间隔错误红字（紧跟下拉框右侧；运行中设置已锁定，不显示正在编辑的报错）
    if (g_intervalErr && !locked) {
        const wchar_t* ht = (g_unitSel == 2) ? L"输入错误，范围0.1 - 1000" : L"输入错误，范围0.1 - 3600";
        SelectObject(dc, g_fSmall);
        SetTextColor(dc, kErr);
        RECT hr = { g_L.combo.right + S(6), g_L.row2.top, g_L.cw - g_L.padX, g_L.row2.bottom };
        DrawTextW(dc, ht, -1, &hr, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS);
    }

    // ---- 底栏
    PaintBottom(dc);
}

// ---------------------------------------------------------------- 自绘按钮 / 日志

static void DrawLogItem(HDC dc, const DRAWITEMSTRUCT* dis) {
    FillRect(dc, &dis->rcItem, g_brWhite);
    if (dis->itemID == (UINT)-1) return;
    wchar_t buf[256];
    int n = (int)SendMessageW(dis->hwndItem, LB_GETTEXT, dis->itemID, (LPARAM)buf);
    if (n <= 0) return;
    if (n > 250) n = 250;
    buf[n] = 0;

    SetBkMode(dc, TRANSPARENT);
    HGDIOBJ of = SelectObject(dc, g_fSmall);
    TEXTMETRICW tm;
    GetTextMetricsW(dc, &tm);
    int left = dis->rcItem.left + S(8);
    int cy = (dis->rcItem.top + dis->rcItem.bottom) / 2;
    int y = cy - tm.tmHeight / 2;
    if (n >= 8) {
        SetTextColor(dc, RGB(133, 133, 133));
        TextOutW(dc, left, y, buf, 8);
        SIZE ts;
        GetTextExtentPoint32W(dc, buf, 8, &ts);
        SetTextColor(dc, kInk);
        TextOutW(dc, left + ts.cx, y, buf + 8, n - 8);
    } else {
        SetTextColor(dc, kInk);
        TextOutW(dc, left, y, buf, n);
    }
    SelectObject(dc, of);
}

// 单位选择框（自绘按钮）：外框与输入域/原生按钮同一套；左侧文字 + 右侧细 chevron
static void DrawUnitField(HDC dc, const DRAWITEMSTRUCT* dis) {
    RECT r = dis->rcItem;
    const bool disab = (dis->itemState & ODS_DISABLED) != 0;
    int look = FL_NORMAL;
    if (disab) look = FL_LOCKED;
    else if (dis->itemState & ODS_SELECTED) look = FL_DOWN;
    else if (g_unitOpen || (dis->itemState & ODS_FOCUS)) look = FL_FOCUS;
    DrawFieldChrome(dc, r, look);

    SetBkMode(dc, TRANSPARENT);
    HGDIOBJ of = SelectObject(dc, g_fBase);
    SetTextColor(dc, disab ? kLockText : kInk);
    RECT tr = { r.left + S(11), r.top, r.right - S(26), r.bottom };
    DrawTextW(dc, UnitName((DWORD)g_unitSel), -1, &tr, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

    int cx = r.right - S(17), cy = (r.top + r.bottom) / 2 + S(1);
    int dx = S(5), dy = S(3);
    HPEN pen = CreatePen(PS_SOLID, S(1), disab ? RGB(172, 172, 172) : RGB(70, 70, 70));
    HGDIOBJ op = SelectObject(dc, pen);
    POINT pts[3] = { { cx - dx, cy - dy }, { cx, cy + dy }, { cx + dx, cy - dy } };
    Polyline(dc, pts, 3);
    SelectObject(dc, op);
    DeleteObject(pen);
    SelectObject(dc, of);
}

// 分段单选（左键/中键/右键）整组绘制：参考 Element / Ant Design 的实心分段单选。
// 整组共用一圈圆角外框，未选段白底，段间 1px 灰竖线；选中段整格填充主色（上下左右整圈蓝边
// 由填充本身形成，不再只是左右两条线）+ 白色粗体字；未选段悬停/按下为浅蓝底 + 蓝字。
// 每段按钮只画自己窗口范围（调用方已裁剪），所以看起来是一条连体按钮组而不是三个独立按钮。
static int SegIndex(HWND h) {
    if (h == g_hBtnLeft) return 0;
    if (h == g_hBtnMid) return 1;
    if (h == g_hBtnRight) return 2;
    for (int i = 0; i < 3; ++i) if (h == g_hBtnAuto[i]) return 3 + i;
    return -1;
}

static HWND SegHwnd(int idx) {
    if (idx >= 0 && idx <= 2) return idx == 0 ? g_hBtnLeft : (idx == 1 ? g_hBtnMid : g_hBtnRight);
    if (idx >= 3 && idx <= 5) return g_hBtnAuto[idx - 3];
    return NULL;
}

static void DrawSegButton(HDC dc, int idx, bool hover, bool pushed, bool disabled) {
    const int rad = S(4);
    const RECT* segs = (idx >= 3) ? g_L.segAuto : g_L.seg;   // 两组分段共用一套绘制
    const int local = idx % 3;
    RECT own = segs[local];
    int ox = own.left, oy = own.top;
    RECT cell = { 0, 0, own.right - own.left, own.bottom - own.top };
    // 整组几何平移到本段坐标系
    RECT G = { segs[0].left - ox, segs[0].top - oy,
               segs[2].right - ox, segs[2].bottom - oy };

    // 先把本段窗口铺成父窗口底色，圆角外侧的角落不能留旧像素
    FillRect(dc, &cell, g_brFace);
    DrawFieldChrome(dc, G, disabled ? FL_LOCKED : FL_NORMAL);

    int selIdx = (idx >= 3) ? (int)g_set.autoMode : (int)g_set.mouse;
    bool sel = (selIdx == local);

    // 整组内区（跳过 1px 柔边 + 1px 边线）∩ 本段
    RECT in = InsetD(G, 2, 2);
    HRGN rgnInner = MakeRoundRgn(in, rad - 2);
    HRGN rgnCell = CreateRectRgn(cell.left, cell.top, cell.right, cell.bottom);
    HRGN clipInner = CreateRectRgn(0, 0, 0, 0);
    CombineRgn(clipInner, rgnInner, rgnCell, RGN_AND);

    if (sel) {
        // 选中段：整格填主色，连上下外边框带一起盖掉（外轮廓仍按整组圆角裁切）
        HRGN rgnOuter = MakeRoundRgn(G, rad);
        HRGN clipOuter = CreateRectRgn(0, 0, 0, 0);
        CombineRgn(clipOuter, rgnOuter, rgnCell, RGN_AND);
        COLORREF fill = disabled ? kLockSegSel : (pushed ? RGB(0, 74, 143) : (hover ? RGB(12, 106, 196) : kAccent));
        HBRUSH br = CreateSolidBrush(fill);
        FillRgn(dc, clipOuter, br);
        DeleteObject(br);
        // 下沿 1px 略深，和输入域/原生按钮的下沿收边一致
        if (!pushed) {
            HRGN rgnBot = CreateRectRgn(cell.left, cell.bottom - 1, cell.right, cell.bottom);
            HRGN clipBot = CreateRectRgn(0, 0, 0, 0);
            CombineRgn(clipBot, clipOuter, rgnBot, RGN_AND);
            HBRUSH bb = CreateSolidBrush(disabled ? kLockSegSelBot : RGB(0, 76, 147));
            FillRgn(dc, clipBot, bb);
            DeleteObject(bb);
            DeleteObject(clipBot);
            DeleteObject(rgnBot);
        }
        DeleteObject(clipOuter);
        DeleteObject(rgnOuter);
    } else {
        // 未选段：白底；悬停/按下给浅蓝反馈；禁用（运行中）为灰底
        COLORREF bg = disabled ? kLockSegBg : (pushed ? RGB(214, 230, 246) : (hover ? RGB(232, 241, 250) : kFieldBg));
        HBRUSH br = CreateSolidBrush(bg);
        FillRgn(dc, clipInner, br);
        DeleteObject(br);
        // 与左邻段之间的 1px 竖分隔线：只画在“两段都未选中”的缝上（选中段是实心块，边界自带）
        if (local >= 1 && selIdx != local - 1) {
            RECT dv = { 0, in.top, 1, in.bottom };
            HRGN rgnDv = CreateRectRgn(dv.left, dv.top, dv.right, dv.bottom);
            HRGN clipDv = CreateRectRgn(0, 0, 0, 0);
            CombineRgn(clipDv, rgnDv, rgnInner, RGN_AND);
            HBRUSH db = CreateSolidBrush(disabled ? kLockSegDiv : kChromeEdge);
            FillRgn(dc, clipDv, db);
            DeleteObject(db);
            DeleteObject(clipDv);
            DeleteObject(rgnDv);
        }
    }

    static const wchar_t* kLabels[6] = { L"左键", L"中键", L"右键", L"不限", L"次数", L"时长" };
    SetBkMode(dc, TRANSPARENT);
    SelectObject(dc, sel ? g_fBold : g_fBase);
    SetTextColor(dc, sel ? RGB(255, 255, 255) : (disabled ? kLockSegText : ((hover || pushed) ? kAccent : kInk)));
    RECT tr = cell;
    DrawTextW(dc, kLabels[idx], -1, &tr, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);

    DeleteObject(clipInner);
    DeleteObject(rgnCell);
    DeleteObject(rgnInner);
}

// 单位弹出列表项：白底，选中项浅蓝底（与输入域聚焦色一致）
static void DrawUnitItem(HDC dc, const DRAWITEMSTRUCT* dis) {
    RECT r = dis->rcItem;
    bool sel = (dis->itemState & ODS_SELECTED) != 0;
    FillRect(dc, &r, sel ? g_brFieldFocus : g_brWhite);
    if (dis->itemID == (UINT)-1) return;
    wchar_t buf[32];
    int n = (int)SendMessageW(dis->hwndItem, LB_GETTEXT, dis->itemID, (LPARAM)buf);
    if (n <= 0) return;
    SelectObject(dc, g_fBase);
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, kInk);
    RECT tr = { r.left + S(10), r.top, r.right - S(4), r.bottom };
    DrawTextW(dc, buf, -1, &tr, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
}

static void DrawOwnerItem(HDC dc, const DRAWITEMSTRUCT* dis) {
    if (dis->CtlType == ODT_LISTBOX && dis->CtlID == IDC_LIST_LOG) {
        DrawLogItem(dc, dis);
    } else if (dis->CtlType == ODT_LISTBOX && dis->hwndItem == g_hUnitList) {
        DrawUnitItem(dc, dis);
    } else if (dis->CtlType == ODT_BUTTON && dis->CtlID == IDC_COMBO_UNIT) {
        DrawUnitField(dc, dis);
    }
}

// ---------------------------------------------------------------- 控件创建

static HWND MakeCtrl(const wchar_t* cls, DWORD style, int id, const RECT& r, HWND parent) {
    return CreateWindowExW(0, cls, L"", WS_CHILD | WS_VISIBLE | style,
        r.left, r.top, r.right - r.left, r.bottom - r.top,
        parent, (HMENU)(INT_PTR)id, g_hInst, NULL);
}

static HWND CreateLogBox(void) {
    HWND h = CreateWindowExW(0, L"LISTBOX", L"",
        WS_CHILD | WS_VISIBLE | WS_BORDER | WS_VSCROLL | LBS_NOINTEGRALHEIGHT | LBS_OWNERDRAWFIXED | LBS_NOSEL | LBS_HASSTRINGS,
        g_L.logIn.left, g_L.logIn.top, g_L.logIn.right - g_L.logIn.left, g_L.logIn.bottom - g_L.logIn.top,
        g_hwnd, (HMENU)(INT_PTR)IDC_LIST_LOG, g_hInst, NULL);
    if (h) SendMessageW(h, WM_SETFONT, (WPARAM)g_fSmall, FALSE);
    return h;
}

static void CreateControls(void) {
    // 交互控件全部使用 Windows 原生控件（配合 app.manifest 的 Common Controls v6 视觉样式）
    g_hBtnMain  = MakeCtrl(L"BUTTON", BS_DEFPUSHBUTTON | WS_TABSTOP, IDC_BTN_MAIN,  g_L.mainBtn, g_hwnd);
    g_hBtnLeft  = MakeCtrl(L"BUTTON", BS_AUTORADIOBUTTON | BS_PUSHLIKE | WS_GROUP | WS_TABSTOP, IDC_BTN_LEFT,  g_L.seg[0], g_hwnd);
    g_hBtnMid   = MakeCtrl(L"BUTTON", BS_AUTORADIOBUTTON | BS_PUSHLIKE | WS_TABSTOP, IDC_BTN_MID,   g_L.seg[1], g_hwnd);
    g_hBtnRight = MakeCtrl(L"BUTTON", BS_AUTORADIOBUTTON | BS_PUSHLIKE | WS_TABSTOP, IDC_BTN_RIGHT, g_L.seg[2], g_hwnd);
    if (g_hBtnLeft)  SetWindowTextW(g_hBtnLeft,  L"左键");
    if (g_hBtnMid)   SetWindowTextW(g_hBtnMid,   L"中键");
    if (g_hBtnRight) SetWindowTextW(g_hBtnRight, L"右键");
    // 三段保留原生单选按钮的点击/键盘/互斥语义，仅接管绘制为一条分段按钮组
    {
        HWND segH[3] = { g_hBtnLeft, g_hBtnMid, g_hBtnRight };
        for (int i = 0; i < 3; ++i) {
            if (segH[i]) g_oldSegProc[i] = (WNDPROC)SetWindowLongPtrW(segH[i], GWLP_WNDPROC, (LONG_PTR)SegBtnProc);
        }
    }
    if (g_hBtnMain)  SendMessageW(g_hBtnMain, WM_SETFONT, (WPARAM)g_fBold, FALSE);
    if (g_hBtnLeft)  SendMessageW(g_hBtnLeft, WM_SETFONT, (WPARAM)g_fBase, FALSE);
    if (g_hBtnMid)   SendMessageW(g_hBtnMid,  WM_SETFONT, (WPARAM)g_fBase, FALSE);
    if (g_hBtnRight) SendMessageW(g_hBtnRight, WM_SETFONT, (WPARAM)g_fBase, FALSE);

    // 输入框去掉系统边框，外框由父窗口统一绘制（与原生下拉框同高、同底色、同边线）
    g_hEditInterval = MakeCtrl(L"EDIT", ES_LEFT | ES_AUTOHSCROLL | WS_TABSTOP, IDC_EDIT_INTERVAL, IntervalEditRect(g_L.editFrame), g_hwnd);
    if (g_hEditInterval) {
        g_oldEditProc = (WNDPROC)SetWindowLongPtrW(g_hEditInterval, GWLP_WNDPROC, (LONG_PTR)IntervalEditProc);
        SendMessageW(g_hEditInterval, EM_SETLIMITTEXT, 10, 0);
        SendMessageW(g_hEditInterval, WM_SETFONT, (WPARAM)g_fBase, FALSE);
    }

    // 单位选择框：原生 BUTTON 改自绘（外观与输入域/原生按钮同一套），点开弹出原生 LISTBOX
    g_hUnitBtn = MakeCtrl(L"BUTTON", BS_OWNERDRAW | WS_TABSTOP, IDC_COMBO_UNIT, g_L.combo, g_hwnd);
    // 顶层弹出窗口不能把控件 ID 当菜单句柄传，这里菜单传 NULL，后续按 hwndItem 识别
    g_hUnitList = CreateWindowExW(WS_EX_TOOLWINDOW, L"LISTBOX", L"",
        WS_POPUP | WS_BORDER | LBS_NOTIFY | LBS_OWNERDRAWFIXED | LBS_HASSTRINGS | LBS_NOINTEGRALHEIGHT,
        0, 0, 10, 10, g_hwnd, NULL, g_hInst, NULL);
    if (g_hUnitList) {
        SendMessageW(g_hUnitList, WM_SETFONT, (WPARAM)g_fBase, FALSE);
        SendMessageW(g_hUnitList, LB_ADDSTRING, 0, (LPARAM)L"次/秒");
        SendMessageW(g_hUnitList, LB_ADDSTRING, 0, (LPARAM)L"秒/次");
        g_oldListProc = (WNDPROC)SetWindowLongPtrW(g_hUnitList, GWLP_WNDPROC, (LONG_PTR)UnitListProc);
    }

    for (int i = 0; i < 3; ++i) {
        DWORD st = BS_AUTORADIOBUTTON | BS_PUSHLIKE | WS_TABSTOP | (i == 0 ? WS_GROUP : 0);
        g_hBtnAuto[i] = MakeCtrl(L"BUTTON", st, IDC_BTN_AUTO0 + i, g_L.segAuto[i], g_hwnd);
        if (g_hBtnAuto[i]) {
            g_oldSegProc[3 + i] = (WNDPROC)SetWindowLongPtrW(g_hBtnAuto[i], GWLP_WNDPROC, (LONG_PTR)SegBtnProc);
            SendMessageW(g_hBtnAuto[i], WM_SETFONT, (WPARAM)g_fBase, FALSE);
        }
    }
    g_hEditAuto = MakeCtrl(L"EDIT", ES_LEFT | ES_AUTOHSCROLL | WS_TABSTOP, IDC_EDIT_AUTO,
                           AutoEditRect(g_L.autoEditFrame), g_hwnd);
    if (g_hEditAuto) {
        g_oldAutoProc = (WNDPROC)SetWindowLongPtrW(g_hEditAuto, GWLP_WNDPROC, (LONG_PTR)AutoEditProc);
        SendMessageW(g_hEditAuto, EM_SETLIMITTEXT, 7, 0);
        SendMessageW(g_hEditAuto, WM_SETFONT, (WPARAM)g_fBase, FALSE);
    }

    g_hBtnStart = MakeCtrl(L"BUTTON", BS_PUSHBUTTON | WS_TABSTOP, IDC_BTN_START, g_L.keyStart, g_hwnd);
    g_hBtnStop  = MakeCtrl(L"BUTTON", BS_PUSHBUTTON | WS_TABSTOP, IDC_BTN_STOP,  g_L.keyStop, g_hwnd);
    if (g_hBtnStart) SendMessageW(g_hBtnStart, WM_SETFONT, (WPARAM)g_fBase, FALSE);
    if (g_hBtnStop)  SendMessageW(g_hBtnStop,  WM_SETFONT, (WPARAM)g_fBase, FALSE);

    g_hLog = CreateLogBox();

    // 改键捕获框：去掉系统边框，与间隔输入框/下拉框同一套外框，字号与按钮一致
    g_hEditCap = CreateWindowExW(0, L"EDIT", L"",
        WS_CHILD | ES_READONLY | ES_CENTER | ES_AUTOHSCROLL,
        0, 0, 10, 10,
        g_hwnd, (HMENU)(INT_PTR)IDC_EDIT_CAP, g_hInst, NULL);
    if (g_hEditCap) {
        g_oldCapProc = (WNDPROC)SetWindowLongPtrW(g_hEditCap, GWLP_WNDPROC, (LONG_PTR)CapEditProc);
        SendMessageW(g_hEditCap, EM_SETLIMITTEXT, 64, 0);
        SendMessageW(g_hEditCap, WM_SETFONT, (WPARAM)g_fBase, FALSE);
    }
}

// ---------------------------------------------------------------- 点击线程

static void SendOneClick(void) {
    DWORD mb = (DWORD)g_mouseBtn;
    DWORD down, up;
    if (mb == 1) { down = MOUSEEVENTF_MIDDLEDOWN; up = MOUSEEVENTF_MIDDLEUP; }
    else if (mb == 2) { down = MOUSEEVENTF_RIGHTDOWN; up = MOUSEEVENTF_RIGHTUP; }
    else { down = MOUSEEVENTF_LEFTDOWN; up = MOUSEEVENTF_LEFTUP; }
    INPUT in[2];
    ZeroMemory(in, sizeof(in));
    in[0].type = INPUT_MOUSE; in[0].mi.dwFlags = down;
    in[1].type = INPUT_MOUSE; in[1].mi.dwFlags = up;
    if (SendInput(2, in, sizeof(INPUT)) == 2) {
        InterlockedIncrement64(&g_count);
    }
}

#ifndef CREATE_WAITABLE_TIMER_HIGH_RESOLUTION
#define CREATE_WAITABLE_TIMER_HIGH_RESOLUTION 0x00000002
#endif

// 微秒级单调时钟。GetTickCount64 的分辨率只有约 15.6ms，拿它算 10ms 间隔的截止点
// 会出现「定时器已醒、时钟还没走过截止点、再等一轮」，速率直接腰斩，必须用 QPC。
static LONGLONG NowUs(void) {
    static LONGLONG freq = 0;
    if (!freq) { LARGE_INTEGER f; QueryPerformanceFrequency(&f); freq = f.QuadPart; }
    LARGE_INTEGER c;
    QueryPerformanceCounter(&c);
    // 分开算整秒和余数，避免计数器直接乘 1,000,000 在开机约 10 天后溢出
    return c.QuadPart / freq * 1000000 + c.QuadPart % freq * 1000000 / freq;
}

static DWORD WINAPI ClickThreadProc(LPVOID) {
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_ABOVE_NORMAL);
    // 高精度等待定时器：不受系统 15.625ms 时钟节拍取整影响（老系统退回普通定时器）
    HANDLE timer = CreateWaitableTimerExW(NULL, NULL, CREATE_WAITABLE_TIMER_HIGH_RESOLUTION, TIMER_ALL_ACCESS);
    if (!timer) timer = CreateWaitableTimerW(NULL, FALSE, NULL);
    HANDLE ev[3] = { g_evStop, g_evWake, timer };
    // 按绝对截止点排程：下一次点击 = 上一次原定截止点 + 间隔，晚醒时下一轮自动缩短等待追回，
    // 误差不逐轮累积；落后超过一个完整间隔（系统卡顿等）才跳过错过的次数，不突发补点。
    LONGLONG last = NowUs();   // 上一次点击的原定时刻（微秒）
    SendOneClick();
    if (g_set.autoMode == 1 && ReadCount() - g_runStartCount >= (LONGLONG)g_set.autoCount) {
        if (g_hwnd) PostMessageW(g_hwnd, WM_APP_AUTOSTOP, 0, 0);
        if (timer) CloseHandle(timer);
        return 0;
    }
    for (;;) {
        if (!g_runFlag) break;
        bool stop = false, click = false;
        LONGLONG deadline = 0;
        for (;;) {
            if (!g_runFlag) { stop = true; break; }
            LONGLONG ivUs = g_intervalUs;
            deadline = last + ivUs;
            LONGLONG remainUs = deadline - NowUs();
            if (remainUs <= 0) { click = true; break; }
            DWORD w;
            if (timer) {
                LARGE_INTEGER due;
                due.QuadPart = -remainUs * 10;   // 相对时间，100ns 单位
                SetWaitableTimer(timer, &due, 0, NULL, NULL, FALSE);
                w = WaitForMultipleObjects(3, ev, FALSE, INFINITE);
                CancelWaitableTimer(timer);
            } else {
                w = WaitForMultipleObjects(2, ev, FALSE, (DWORD)((remainUs + 999) / 1000));
            }
            if (w == WAIT_OBJECT_0) { stop = true; break; }
            if (w == WAIT_OBJECT_0 + 1) {
                ResetEvent(g_evWake);
                continue;   // 间隔已变，按新间隔从上一次原定时刻重新算截止点
            }
            // 定时器到点 / WAIT_TIMEOUT：回到内层循环重新计算剩余时间
        }
        if (stop) break;
        if (click) {
            LONGLONG ivUs = g_intervalUs;
            last = deadline;
            SendOneClick();
            if (g_set.autoMode == 1 && ReadCount() - g_runStartCount >= (LONGLONG)g_set.autoCount) {
                if (g_hwnd) PostMessageW(g_hwnd, WM_APP_AUTOSTOP, 0, 0);
                break;
            }
            if (NowUs() >= deadline + ivUs) last = NowUs();
        }
    }
    if (timer) CloseHandle(timer);
    return 0;
}

static void UpdateMainButtonText(void) {
    if (!g_hBtnMain) return;
    bool run = IsRunning();
    wchar_t key[80], buf[160];
    if (run) HotkeyName(g_set.stopVk, g_set.stopMods, key, 80);
    else     HotkeyName(g_set.startVk, g_set.startMods, key, 80);
    wsprintfW(buf, L"%s（%s）", run ? L"停止点击" : L"开始点击", key);
    SetWindowTextW(g_hBtnMain, buf);
}

static void UpdateKeyButtons(void) {
    wchar_t key[80], buf[160];
    if (g_hBtnStart) {
        HotkeyName(g_set.startVk, g_set.startMods, key, 80);
        wsprintfW(buf, L"开始按键 %s", key);
        SetWindowTextW(g_hBtnStart, buf);
    }
    if (g_hBtnStop) {
        HotkeyName(g_set.stopVk, g_set.stopMods, key, 80);
        wsprintfW(buf, L"停止按键 %s", key);
        SetWindowTextW(g_hBtnStop, buf);
    }
}

static void UpdateSegmentButtons(void) {
    HWND bs[3] = { g_hBtnLeft, g_hBtnMid, g_hBtnRight };
    for (int i = 0; i < 3; ++i) {
        if (!bs[i]) continue;
        bool sel = ((DWORD)g_set.mouse == (DWORD)i);
        SendMessageW(bs[i], BM_SETCHECK, sel ? BST_CHECKED : BST_UNCHECKED, 0);
        SendMessageW(bs[i], WM_SETFONT, (WPARAM)(sel ? g_fBold : g_fBase), TRUE);
        InvalidateRect(bs[i], NULL, FALSE);
    }
    for (int i = 0; i < 3; ++i) {
        if (!g_hBtnAuto[i]) continue;
        bool sel = ((DWORD)g_set.autoMode == (DWORD)i);
        SendMessageW(g_hBtnAuto[i], BM_SETCHECK, sel ? BST_CHECKED : BST_UNCHECKED, 0);
        SendMessageW(g_hBtnAuto[i], WM_SETFONT, (WPARAM)(sel ? g_fBold : g_fBase), TRUE);
        InvalidateRect(g_hBtnAuto[i], NULL, FALSE);
    }
}

// 自动停止数值框：显示当前模式的值；不限或运行中时禁用
static void SyncAutoEdit(void) {
    if (!g_hEditAuto) return;
    wchar_t v[16];
    wsprintfW(v, L"%lu", (unsigned long)(g_set.autoMode == 2 ? g_set.autoMinutes : g_set.autoCount));
    SetWindowTextW(g_hEditAuto, v);
    g_autoErr = false;
    bool en = !IsRunning() && g_set.autoMode != 0;
    if ((IsWindowEnabled(g_hEditAuto) != FALSE) != en) EnableWindow(g_hEditAuto, en ? TRUE : FALSE);
    InvalidateRect(g_hEditAuto, NULL, TRUE);
    if (g_hwnd) InvalidateRect(g_hwnd, &g_L.row4, FALSE);
}

// ---------------------------------------------------------------- 状态图标 / 通知区域图标

static HICON LoadStateIcon(int resId, int cx, int cy) {
    return (HICON)LoadImageW(g_hInst, MAKEINTRESOURCEW(resId), IMAGE_ICON, cx, cy, LR_DEFAULTCOLOR);
}

static void LoadStateIcons(void) {
    int bx = GetSystemMetrics(SM_CXICON), by = GetSystemMetrics(SM_CYICON);
    int sx = GetSystemMetrics(SM_CXSMICON), sy = GetSystemMetrics(SM_CYSMICON);
    if (bx <= 0) bx = 32;
    if (by <= 0) by = 32;
    if (sx <= 0) sx = 16;
    if (sy <= 0) sy = 16;
    g_icoStopBig = LoadStateIcon(IDI_APP, bx, by);
    g_icoStopSm  = LoadStateIcon(IDI_APP, sx, sy);
    g_icoRunBig  = LoadStateIcon(IDI_APP_RUN, bx, by);
    g_icoRunSm   = LoadStateIcon(IDI_APP_RUN, sx, sy);
}

static void DestroyStateIcons(void) {
    HICON* hs[4] = { &g_icoStopBig, &g_icoStopSm, &g_icoRunBig, &g_icoRunSm };
    for (int i = 0; i < 4; ++i) {
        if (*hs[i]) { DestroyIcon(*hs[i]); *hs[i] = NULL; }
    }
}

// 最小 NOTIFYICONDATAW 布局（Vista+）：Shell_NotifyIconW 从 shell32.dll 动态取，不新增导入库
struct TrayIconDataW {
    DWORD cbSize;
    HWND hWnd;
    UINT uID;
    UINT uFlags;
    UINT uCallbackMessage;
    HICON hIcon;
    wchar_t szTip[128];
    DWORD dwState;
    DWORD dwStateMask;
    wchar_t szInfo[256];
    union { UINT uTimeout; UINT uVersion; };
    wchar_t szInfoTitle[64];
    DWORD dwInfoFlags;
    GUID guidItem;
    HICON hBalloonIcon;
};
typedef BOOL (WINAPI *PFN_ShellNotifyIconW)(DWORD, const TrayIconDataW*);
static PFN_ShellNotifyIconW pTrayNotify;

static void InitTrayApi(void) {
    HMODULE sh = LoadLibraryW(L"shell32.dll");
    if (sh) pTrayNotify = (PFN_ShellNotifyIconW)(void*)GetProcAddress(sh, "Shell_NotifyIconW");
}

// 任务栏窗口图标 + 右下角通知区域图标：停止 = 灰籽灰箭头；运行 = 亮籽与灰籽轮流闪（g_flashOn 控相位）
static void ApplyWindowIcon(bool run) {
    if (!g_hwnd) return;
    const bool lit = run && g_flashOn;
    HICON big = lit ? g_icoRunBig : g_icoStopBig;
    HICON sm  = lit ? g_icoRunSm  : g_icoStopSm;
    if (big) SendMessageW(g_hwnd, WM_SETICON, ICON_BIG, (LPARAM)big);
    if (sm)  SendMessageW(g_hwnd, WM_SETICON, ICON_SMALL, (LPARAM)sm);
}

static void FillTrayData(TrayIconDataW* nid) {
    ZeroMemory(nid, sizeof(*nid));
    nid->cbSize = sizeof(TrayIconDataW);
    nid->hWnd = g_hwnd;
    nid->uID = 1;
}

static void TrayAddOrUpdate(void) {
    if (!pTrayNotify || !g_hwnd) return;
    const bool run = IsRunning();
    TrayIconDataW nid;
    FillTrayData(&nid);
    nid.uFlags = 0x1 | 0x2 | 0x4;          // NIF_MESSAGE | NIF_ICON | NIF_TIP
    nid.uCallbackMessage = WM_APP_TRAY;
    const bool lit = run && g_flashOn;
    nid.hIcon = lit ? (g_icoRunSm ? g_icoRunSm : g_icoRunBig) : (g_icoStopSm ? g_icoStopSm : g_icoStopBig);
    wsprintfW(nid.szTip, L"丹若鼠标自动点击器 · %s", run ? L"运行中" : L"已停止");
    if (!g_trayAdded) {
        if (pTrayNotify(0 /*NIM_ADD*/, &nid)) g_trayAdded = true;
    } else {
        pTrayNotify(1 /*NIM_MODIFY*/, &nid);
    }
}

static void TrayRemove(void) {
    if (!pTrayNotify || !g_trayAdded) return;
    TrayIconDataW nid;
    FillTrayData(&nid);
    pTrayNotify(2 /*NIM_DELETE*/, &nid);
    g_trayAdded = false;
}

static void SyncStateIcons(bool run) {
    if (run) {
        g_flashOn = true;                 // 开始时先亮籽，随后由 TIMER_FLASH 交替
        if (g_hwnd) SetTimer(g_hwnd, TIMER_FLASH, kFlashMs, NULL);
    } else {
        g_flashOn = false;
        if (g_hwnd) KillTimer(g_hwnd, TIMER_FLASH);
    }
    ApplyWindowIcon(run);
    TrayAddOrUpdate();
}

// ---------------------------------------------------------------- 横幅切换动画

static void StartBannerAnim(bool run) {
    if (!g_hwnd || g_inDestroy) return;
    if (run != g_banToRun) {
        bool shown = g_banToRun;
        if (g_banAnim) {
            // 上一次划过还没走完就反向：以当前画面主要呈现的状态为起点
            ULONGLONG dt = GetTickCount64() - g_banT0;
            shown = (dt * 2 >= (ULONGLONG)kBanDurMs) ? g_banToRun : g_banFromRun;
        }
        g_banFromRun = shown;
        g_banToRun = run;
        g_banT0 = GetTickCount64();
        g_banAnim = true;
    }
    if (g_banAnim) SetTimer(g_hwnd, TIMER_BANNER, 15, NULL);
    InvalidateRect(g_hwnd, &g_L.banner, FALSE);
}

// ---------------------------------------------------------------- 运行中锁定设置

// 开始点击后，按键间隔（输入框 + 单位）与快捷键（两枚改键按钮）以及鼠标键选择全部禁用，
// 控件本身变灰锁定、外观同步换成禁用态；停止后恢复可编辑。
static void UpdateSettingsLock(void) {
    const bool lock = IsRunning();
    HWND hs[10] = { g_hEditInterval, g_hUnitBtn, g_hBtnStart, g_hBtnStop, g_hBtnLeft, g_hBtnMid, g_hBtnRight,
                    g_hBtnAuto[0], g_hBtnAuto[1], g_hBtnAuto[2] };
    for (int i = 0; i < 10; ++i) {
        if (hs[i] && ((IsWindowEnabled(hs[i]) != FALSE) == lock)) EnableWindow(hs[i], lock ? FALSE : TRUE);
    }
    if (lock) {
        g_segHover = -1;
        if (g_unitOpen) CloseUnitList();
    }
    if (!g_hwnd) return;
    // 父窗口自绘的外框与各子控件一起刷新为锁定/解锁外观
    InvalidateRect(g_hwnd, &g_L.row1, FALSE);
    InvalidateRect(g_hwnd, &g_L.row2, FALSE);
    if (g_hEditInterval) InvalidateRect(g_hEditInterval, NULL, TRUE);
    if (g_hUnitBtn) InvalidateRect(g_hUnitBtn, NULL, TRUE);
    if (g_hBtnStart) InvalidateRect(g_hBtnStart, NULL, TRUE);
    if (g_hBtnStop) InvalidateRect(g_hBtnStop, NULL, TRUE);
    HWND seg[3] = { g_hBtnLeft, g_hBtnMid, g_hBtnRight };
    for (int i = 0; i < 3; ++i) if (seg[i]) InvalidateRect(seg[i], NULL, TRUE);
    for (int i = 0; i < 3; ++i) if (g_hBtnAuto[i]) InvalidateRect(g_hBtnAuto[i], NULL, TRUE);
    SyncAutoEdit();
}

static void UpdateRunUI(void) {
    if (!g_hwnd || g_inDestroy) return;
    UpdateMainButtonText();
    UpdateSettingsLock();
    StartBannerAnim(IsRunning());
    SyncStateIcons(IsRunning());
    InvalidateRect(g_hwnd, &g_L.banner, FALSE);
}

static void StartClicking(void) {
    if (g_runFlag) return;
    if (g_cap.active) CancelCapture(false);
    g_startTick = GetTickCount64();
    g_runStartCount = ReadCount();
    g_cpsTenths = -1;
    g_cpsHead = 0;
    g_cpsLen = 0;
    UpdateCpsSample(g_startTick, g_runStartCount);
    // 运行期间把系统定时器分辨率提到 1ms：高精度等待定时器在部分机器上仍会被
    // 15.625ms 节拍合并唤醒，实测速率在 30~70 之间跳；停止时恢复。
    g_hiRes = timeBeginPeriod(1) == TIMERR_NOERROR;
    ResetEvent(g_evStop);
    ResetEvent(g_evWake);
    g_runFlag = 1;
    g_hClickThread = CreateThread(NULL, 0, ClickThreadProc, NULL, 0, NULL);
    if (!g_hClickThread) {
        g_runFlag = 0;
        if (g_hiRes) { timeEndPeriod(1); g_hiRes = false; }
        return;
    }
    wchar_t msg[128], val[24];
    FormatValue(g_set.milli, val);
    wsprintfW(msg, L"开始点击 · %s · %s %s", MouseName(g_set.mouse), val, UnitName(g_set.unit));
    if (g_set.autoMode == 1) {
        wchar_t tail[48];
        wsprintfW(tail, L" · 满 %lu 次自动停", (unsigned long)g_set.autoCount);
        lstrcatW(msg, tail);
    } else if (g_set.autoMode == 2) {
        wchar_t tail[48];
        wsprintfW(tail, L" · 满 %lu 分钟自动停", (unsigned long)g_set.autoMinutes);
        lstrcatW(msg, tail);
    }
    AddLog(msg);
    UpdateRunUI();
}

static void StopClicking(bool writeLog) {
    if (!g_runFlag) return;
    g_runFlag = 0;
    SetEvent(g_evStop);
    if (g_hClickThread) {
        WaitForSingleObject(g_hClickThread, 5000);
        CloseHandle(g_hClickThread);
        g_hClickThread = NULL;
    }
    if (g_hiRes) { timeEndPeriod(1); g_hiRes = false; }
    {
        ULONGLONG dur = GetTickCount64() - g_startTick;
        g_lastRunMs = dur;
        LONGLONG runCount = ReadCount() - g_runStartCount;
        if (dur >= 500)
            g_cpsTenths = (int)((runCount * 10000 + (LONGLONG)dur / 2) / (LONGLONG)dur);
        if (writeLog) {
            wchar_t cnt[40], d[24], msg[160];
            FormatCount(runCount, cnt);
            FormatDuration(dur, d);
            if (g_cpsTenths >= 0)
                wsprintfW(msg, L"停止 · 本次 %s 次 · 用时 %s · 实测 %d.%d 次/秒", cnt, d, g_cpsTenths / 10, g_cpsTenths % 10);
            else
                wsprintfW(msg, L"停止 · 本次 %s 次 · 用时 %s", cnt, d);
            AddLog(msg);
        }
    }
    g_shownCount = ReadCount();
    UpdateRunUI();
}

static void ChangeMouseButton(DWORD mb) {
    if (IsRunning() || mb > 2) return;   // 运行中设置锁定
    if (mb == g_set.mouse) return;
    g_set.mouse = mb;
    InterlockedExchange(&g_mouseBtn, (LONG)mb);
    UpdateSegmentButtons();
    if (g_hwnd) InvalidateRect(g_hwnd, &g_L.banner, FALSE);
    ScheduleSave();
    wchar_t msg[96] = L"按键 → ";
    lstrcatW(msg, MouseName(mb));
    lstrcatW(msg, L"（下一次点击生效）");
    AddLog(msg);
}

static void ChangeAutoMode(DWORD mode) {
    if (IsRunning() || mode > 2) return;   // 运行中设置锁定
    if (mode == g_set.autoMode) return;
    g_set.autoMode = mode;
    UpdateSegmentButtons();
    SyncAutoEdit();
    ScheduleSave();
    if (mode == 0) AddLog(L"自动停止 → 不限");
    else if (mode == 1) {
        wchar_t msg[64];
        wsprintfW(msg, L"自动停止 → 满 %lu 次", (unsigned long)g_set.autoCount);
        AddLog(msg);
    } else {
        wchar_t msg[64];
        wsprintfW(msg, L"自动停止 → 满 %lu 分钟", (unsigned long)g_set.autoMinutes);
        AddLog(msg);
    }
}

// 自动停止数值输入：纯数字，次数 1-9999999，时长 1-5999 分钟；非法只标红不应用
static void ValidateAutoValue(void) {
    if (!g_hEditAuto || g_set.autoMode == 0) return;
    wchar_t text[32];
    GetWindowTextW(g_hEditAuto, text, 32);
    DWORD v = 0;
    bool ok = text[0] != 0;
    for (const wchar_t* q = text; *q && ok; ++q) {
        if (*q < L'0' || *q > L'9') ok = false;
        else v = v * 10 + (DWORD)(*q - L'0');
    }
    DWORD hi = (g_set.autoMode == 2) ? 5999 : 9999999;
    if (ok && (v < 1 || v > hi)) ok = false;
    bool wasErr = g_autoErr;
    g_autoErr = !ok;
    if (ok) {
        if (g_set.autoMode == 2) g_set.autoMinutes = v;
        else g_set.autoCount = v;
        ScheduleSave();
    }
    if (wasErr != g_autoErr && g_hwnd) InvalidateRect(g_hwnd, &g_L.row4, FALSE);
}

static void ApplyIntervalRuntime(void) {
    InterlockedExchange64(&g_intervalUs, CalcIntervalUs(g_set.unit, g_set.milli));
    if (g_runFlag) SetEvent(g_evWake);
    if (g_hwnd) InvalidateRect(g_hwnd, &g_L.banner, FALSE);
}

// ---------------------------------------------------------------- 间隔输入解析与校验

static bool IsPartialNumber(const wchar_t* s) {
    int intDigits = 0, fracDigits = 0;
    bool dot = false;
    for (const wchar_t* p = s; *p; ++p) {
        wchar_t c = *p;
        if (c == L'.') {
            if (dot) return false;
            dot = true;
        } else if (c >= L'0' && c <= L'9') {
            if (dot) {
                if (++fracDigits > 3) return false;
            } else {
                if (++intDigits > 5) return false;
            }
        } else {
            return false;
        }
    }
    return true;
}

// 把文本解析为 milli；没有数字（空、只有 "."）时 numeric = false
static void ParseIntervalText(const wchar_t* s, bool* numeric, DWORD* milli) {
    *numeric = false;
    *milli = 0;
    DWORD ip = 0, frac = 0;
    int intDigits = 0, fracDigits = 0;
    bool dot = false, any = false;
    for (const wchar_t* p = s; *p; ++p) {
        wchar_t c = *p;
        if (c == L'.') { if (dot) return; dot = true; continue; }
        if (c < L'0' || c > L'9') return;
        any = true;
        if (!dot) {
            if (intDigits >= 5) return;
            ip = ip * 10 + (DWORD)(c - L'0');
            ++intDigits;
        } else {
            if (fracDigits >= 3) return;
            frac = frac * 10 + (DWORD)(c - L'0');
            ++fracDigits;
        }
    }
    if (!any) return;
    while (fracDigits < 3) { frac *= 10; ++fracDigits; }
    *numeric = true;
    *milli = ip * 1000 + frac;
}

static void ValidateInterval(bool /*fromUnitSwitch*/) {
    wchar_t text[32];
    GetWindowTextW(g_hEditInterval, text, 32);
    bool numeric = false;
    DWORD milli = 0;
    ParseIntervalText(text, &numeric, &milli);
    DWORD unit = (DWORD)g_unitSel;

    int kind;
    if (!numeric) kind = 1;
    else if (milli < 100 || milli > MaxMilliForUnit(unit)) kind = 2;
    else kind = 0;

    int prev = g_intervalErr;
    g_intervalErr = kind;
    if (prev != kind && g_hEditInterval) InvalidateRect(g_hEditInterval, NULL, TRUE);

    if (kind == 0) {
        if (milli != g_set.milli || unit != g_set.unit) {
            g_set.milli = milli;
            g_set.unit = unit;
            ApplyIntervalRuntime();
            wchar_t val[24], msg[96];
            FormatValue(milli, val);
            wsprintfW(msg, L"间隔 → %s %s", val, UnitName(unit));
            AddLog(msg);
            ScheduleSave();
        }
        if (prev != 0) {
            RECT rr = g_L.row2; InflateRect(&rr, S(4), S(4));
            InvalidateRect(g_hwnd, &rr, FALSE);
        }
    } else {
        if (prev != kind) {
            wchar_t curVal[24], val[24], msg[192];
            FormatValue(g_set.milli, curVal);
            if (kind == 1) {
                wsprintfW(msg, L"间隔输入为空，未应用，仍为 %s %s", curVal, UnitName(g_set.unit));
            } else {
                FormatValue(milli, val);
                wsprintfW(msg, L"间隔输入越界（%s %s），未应用，仍为 %s %s", val, UnitName(unit), curVal, UnitName(g_set.unit));
            }
            AddLog(msg);
        }
        RECT rr = g_L.row2; InflateRect(&rr, S(4), S(4));
        InvalidateRect(g_hwnd, &rr, FALSE);
    }
}

// ---------------------------------------------------------------- 单位弹出列表

static void CloseUnitList(void) {
    if (!g_unitOpen) return;
    g_unitOpen = false;
    g_unitCloseTick = GetTickCount64();
    if (g_hUnitList) ShowWindow(g_hUnitList, SW_HIDE);
    if (g_hUnitBtn) InvalidateRect(g_hUnitBtn, NULL, TRUE);
}

static void CommitUnitChoice(void) {
    if (!g_unitOpen) return;
    int sel = g_hUnitList ? (int)SendMessageW(g_hUnitList, LB_GETCURSEL, 0, 0) : -1;
    CloseUnitList();
    if (g_hUnitBtn) SetFocus(g_hUnitBtn);
    if (sel < 0) return;
    int u = (sel == 1) ? 1 : 2;
    if (u == g_unitSel) return;
    g_unitSel = u;
    ValidateInterval(true);
    if (g_hUnitBtn) InvalidateRect(g_hUnitBtn, NULL, TRUE);
}

static void OpenUnitList(void) {
    if (!g_hUnitList || g_unitOpen) return;
    int sel = (g_unitSel == 1) ? 1 : 0;
    int itemH = S(26);
    RECT b = g_L.combo;
    POINT pt = { b.left, b.bottom + S(2) };
    ClientToScreen(g_hwnd, &pt);
    g_unitOpen = true;
    SendMessageW(g_hUnitList, LB_SETCURSEL, sel, 0);
    SetWindowPos(g_hUnitList, HWND_TOPMOST, pt.x, pt.y, b.right - b.left, itemH * 2 + S(1),
        SWP_SHOWWINDOW | SWP_NOACTIVATE);
    if (g_hUnitBtn) InvalidateRect(g_hUnitBtn, NULL, TRUE);
    SetFocus(g_hUnitList);
}

static LRESULT CALLBACK UnitListProc(HWND h, UINT m, WPARAM w, LPARAM l) {
    if (m == WM_KEYDOWN) {
        if (w == VK_RETURN) { CommitUnitChoice(); return 0; }
        if (w == VK_ESCAPE || w == VK_F4) {
            CloseUnitList();
            if (g_hUnitBtn) SetFocus(g_hUnitBtn);
            return 0;
        }
    }
    if (m == WM_LBUTTONUP) {
        LRESULT r = CallWindowProcW(g_oldListProc, h, m, w, l);
        CommitUnitChoice();
        return r;
    }
    if (m == WM_KILLFOCUS) {
        // 焦点可能只是交给选择框（再次点击收起），延后到消息队列里确认，避免误关
        LRESULT r = CallWindowProcW(g_oldListProc, h, m, w, l);
        if (g_unitOpen) PostMessageW(g_hwnd, WM_APP_UNITKILL, 0, 0);
        return r;
    }
    return CallWindowProcW(g_oldListProc, h, m, w, l);
}

// ---------------------------------------------------------------- 输入框子类化

static bool CandidateForChar(HWND h, wchar_t ch) {
    wchar_t text[32];
    int len = GetWindowTextW(h, text, 32);
    DWORD ds = 0, de = 0;
    SendMessageW(h, EM_GETSEL, (WPARAM)&ds, (LPARAM)&de);
    if ((int)de > len) de = (DWORD)len;
    if (ds > de) ds = de;
    wchar_t cand[48];
    int n = 0;
    for (int i = 0; i < (int)ds; ++i) cand[n++] = text[i];
    cand[n++] = ch;
    for (int i = (int)de; i < len; ++i) cand[n++] = text[i];
    cand[n] = 0;
    return IsPartialNumber(cand);
}

static void PasteIntoInterval(HWND h) {
    if (!OpenClipboard(g_hwnd)) return;
    HANDLE hd = GetClipboardData(CF_UNICODETEXT);
    if (hd) {
        const wchar_t* src = (const wchar_t*)GlobalLock(hd);
        if (src) {
            wchar_t text[32];
            int len = GetWindowTextW(h, text, 32);
            DWORD ds = 0, de = 0;
            SendMessageW(h, EM_GETSEL, (WPARAM)&ds, (LPARAM)&de);
            if ((int)de > len) de = (DWORD)len;
            if (ds > de) ds = de;
            wchar_t prefix[40], suffix[40], mid[40];
            int pn = 0, sn = 0, mn = 0;
            for (int i = 0; i < (int)ds; ++i) prefix[pn++] = text[i];
            prefix[pn] = 0;
            for (int i = (int)de; i < len; ++i) suffix[sn++] = text[i];
            suffix[sn] = 0;
            for (const wchar_t* p = src; *p && mn < 20; ++p) {
                if (!((*p >= L'0' && *p <= L'9') || *p == L'.')) continue;
                mid[mn] = *p;
                mid[mn + 1] = 0;
                wchar_t test[160];
                lstrcpynW(test, prefix, 40);
                lstrcatW(test, mid);
                lstrcatW(test, suffix);
                if (IsPartialNumber(test)) ++mn;
            }
            mid[mn] = 0;
            if (mn > 0) {
                wchar_t repl[160];
                lstrcpynW(repl, prefix, 40);
                lstrcatW(repl, mid);
                lstrcatW(repl, suffix);
                SetWindowTextW(h, repl);
                int pos = pn + mn;
                SendMessageW(h, EM_SETSEL, pos, pos);
            }
            GlobalUnlock(hd);
        }
    }
    CloseClipboard();
}

static LRESULT CALLBACK IntervalEditProc(HWND h, UINT m, WPARAM w, LPARAM l) {
    if (m == WM_SETFOCUS || m == WM_KILLFOCUS) {
        g_editFocus = (m == WM_SETFOCUS);
        LRESULT r = CallWindowProcW(g_oldEditProc, h, m, w, l);
        if (g_hwnd) InvalidateRect(g_hwnd, &g_L.editFrame, FALSE);
        InvalidateRect(h, NULL, TRUE);
        return r;
    }
    if (m == WM_CHAR) {
        if (w == 0x08) return CallWindowProcW(g_oldEditProc, h, m, w, l);
        if (w >= 32) {
            if (CandidateForChar(h, (wchar_t)w)) return CallWindowProcW(g_oldEditProc, h, m, w, l);
            return 0;
        }
        return 0;
    }
    if (m == WM_PASTE) { PasteIntoInterval(h); return 0; }
    if (m == WM_CLEAR) return 0;
    return CallWindowProcW(g_oldEditProc, h, m, w, l);
}

// 自动停止数值框：只收数字；失焦时若非法，恢复为当前生效值
static LRESULT CALLBACK AutoEditProc(HWND h, UINT m, WPARAM w, LPARAM l) {
    if (m == WM_SETFOCUS || m == WM_KILLFOCUS) {
        g_autoFocus = (m == WM_SETFOCUS);
        LRESULT r = CallWindowProcW(g_oldAutoProc, h, m, w, l);
        if (m == WM_KILLFOCUS && g_autoErr) SyncAutoEdit();
        if (g_hwnd) InvalidateRect(g_hwnd, &g_L.row4, FALSE);
        InvalidateRect(h, NULL, TRUE);
        return r;
    }
    if (m == WM_CHAR) {
        if (w == 0x08) return CallWindowProcW(g_oldAutoProc, h, m, w, l);
        if (w >= L'0' && w <= L'9') return CallWindowProcW(g_oldAutoProc, h, m, w, l);
        return 0;
    }
    if (m == WM_PASTE || m == WM_CLEAR) return 0;
    return CallWindowProcW(g_oldAutoProc, h, m, w, l);
}

// 改键捕获框：窗口聚焦捕获，不装全局键盘钩子（Win 组合键被系统外壳截走，界面里设不了；
// 已存配置里的 Win 组合仍可经 RegisterHotKey 生效）
static LRESULT CALLBACK CapEditProc(HWND h, UINT m, WPARAM w, LPARAM l) {
    switch (m) {
    case WM_KEYDOWN: case WM_SYSKEYDOWN:
        if (g_cap.active && !(l & (1 << 30))) {   // 忽略长按重复
            DWORD mods = 0;
            if (GetKeyState(VK_CONTROL) & 0x8000) mods |= MOD_CONTROL;
            if (GetKeyState(VK_MENU) & 0x8000)    mods |= MOD_ALT;
            if (GetKeyState(VK_SHIFT) & 0x8000)   mods |= MOD_SHIFT;
            PostMessageW(g_hwnd, WM_APP_KEY, w, (LPARAM)mods);
        }
        return 0;
    case WM_KEYUP: case WM_SYSKEYUP:
    case WM_CHAR: case WM_PASTE: case WM_CLEAR: case WM_CUT:
        return 0;
    }
    return CallWindowProcW(g_oldCapProc, h, m, w, l);
}

// 分段单选子类：保留原生 BUTTON 的点击/选中/键盘逻辑，只把外观换成统一分段按钮组
static LRESULT CALLBACK SegBtnProc(HWND h, UINT m, WPARAM w, LPARAM l) {
    int idx = SegIndex(h);
    if (idx < 0) return DefWindowProcW(h, m, w, l);
    WNDPROC old = g_oldSegProc[idx];
    // 运行中锁定：禁用态不响应任何点击/键盘（包括直接发来的 BM_CLICK），选中项不会被点乱
    if (!IsWindowEnabled(h) &&
        (m == BM_CLICK || m == WM_LBUTTONDOWN || m == WM_LBUTTONUP || m == WM_LBUTTONDBLCLK ||
         m == WM_KEYDOWN || m == WM_KEYUP || m == WM_CHAR || m == WM_SETFOCUS)) {
        return 0;
    }
    switch (m) {
    case WM_ERASEBKGND:
        return 1;
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC dc = BeginPaint(h, &ps);
        // 显式限制在本段窗口内，避免整组外框/底色画到相邻段上
        RECT cr;
        GetClientRect(h, &cr);
        IntersectClipRect(dc, cr.left, cr.top, cr.right, cr.bottom);
        bool pushed = (SendMessageW(h, BM_GETSTATE, 0, 0) & BST_PUSHED) != 0;
        bool disabled = !IsWindowEnabled(h);
        DrawSegButton(dc, idx, !disabled && g_segHover == idx, pushed, disabled);
        EndPaint(h, &ps);
        return 0;
    }
    case WM_PRINTCLIENT:
        if (w) {
            RECT cr;
            GetClientRect(h, &cr);
            IntersectClipRect((HDC)w, cr.left, cr.top, cr.right, cr.bottom);
            bool pushed = (SendMessageW(h, BM_GETSTATE, 0, 0) & BST_PUSHED) != 0;
            bool disabled = !IsWindowEnabled(h);
            DrawSegButton((HDC)w, idx, !disabled && g_segHover == idx, pushed, disabled);
            return 0;
        }
        break;
    case WM_MOUSEMOVE: {
        if (g_segHover != idx) {
            int prev = g_segHover;
            g_segHover = idx;
            TRACKMOUSEEVENT tme;
            tme.cbSize = sizeof(tme);
            tme.dwFlags = TME_LEAVE;
            tme.hwndTrack = h;
            tme.dwHoverTime = 0;
            TrackMouseEvent(&tme);
            if (prev >= 0) {
                HWND ph = SegHwnd(prev);
                if (ph) InvalidateRect(ph, NULL, FALSE);
            }
            InvalidateRect(h, NULL, FALSE);
        }
        break;
    }
    case WM_MOUSELEAVE:
        if (g_segHover == idx) {
            g_segHover = -1;
            InvalidateRect(h, NULL, FALSE);
        }
        break;
    case WM_LBUTTONDOWN: case WM_LBUTTONUP: case WM_LBUTTONDBLCLK:
    case WM_CAPTURECHANGED: case WM_KEYDOWN: case WM_KEYUP:
    case WM_SETFOCUS: case WM_KILLFOCUS: case WM_ENABLE: {
        LRESULT r = CallWindowProcW(old, h, m, w, l);
        InvalidateRect(h, NULL, FALSE);
        return r;
    }
    }
    return CallWindowProcW(old, h, m, w, l);
}

// ---------------------------------------------------------------- 热键注册

static void UnregisterAll(void) {
    UnregisterHotKey(g_hwnd, ID_HK_START);
    UnregisterHotKey(g_hwnd, ID_HK_STOP);
    UnregisterHotKey(g_hwnd, ID_HK_SAME);
}

// 返回位掩码：1 = 开始按键（或同键）注册失败，2 = 停止按键注册失败
static int RegisterFromSettings(void) {
    UnregisterAll();
    int fail = 0;
    if (g_set.startVk == g_set.stopVk && g_set.startMods == g_set.stopMods) {
        if (!RegisterHotKey(g_hwnd, ID_HK_SAME, g_set.startMods | MOD_NOREPEAT, g_set.startVk)) fail |= 1;
    } else {
        if (!RegisterHotKey(g_hwnd, ID_HK_START, g_set.startMods | MOD_NOREPEAT, g_set.startVk)) fail |= 1;
        if (!RegisterHotKey(g_hwnd, ID_HK_STOP, g_set.stopMods | MOD_NOREPEAT, g_set.stopVk)) fail |= 2;
    }
    return fail;
}

// ---------------------------------------------------------------- 底栏短提示

static void ShowBottomTemp(const wchar_t* text, bool red) {
    lstrcpynW(g_tempText, text, 96);
    g_tempRed = red;
    if (g_hwnd) {
        KillTimer(g_hwnd, TIMER_BOTTOM);
        SetTimer(g_hwnd, TIMER_BOTTOM, 3000, NULL);
        InvalidateRect(g_hwnd, &g_L.bottom, FALSE);
    }
}

// ---------------------------------------------------------------- 改键捕获

static RECT CaptureRect(void) {
    return (g_cap.target == 0) ? g_L.keyStart : g_L.keyStop;
}

static void SetCaptureErr(int err) {
    g_cap.err = err;
    const wchar_t* msg = err == 1 ? L"按键冲突，重新设置"
                      : err == 2 ? L"至少包含一个修饰键"
                      : err == 3 ? L"不支持该按键，请换一个"
                      : L"";
    SetWindowTextW(g_hEditCap, msg);
    if (g_hEditCap) InvalidateRect(g_hEditCap, NULL, TRUE);
    RECT r = CaptureRect();
    InflateRect(&r, S(4), S(4));
    InvalidateRect(g_hwnd, &r, FALSE);
}

static void RefocusIfCaptureFocused(void) {
    HWND f = GetFocus();
    if (f == g_hEditCap || f == NULL) SetFocus(g_hwnd);
}

static void CloseCaptureSuccess(bool alreadyRegistered) {
    g_cap.active = false;
    g_cap.closing = true;
    RECT r = CaptureRect();
    if (g_hEditCap) ShowWindow(g_hEditCap, SW_HIDE);
    if (g_hBtnStart) ShowWindow(g_hBtnStart, SW_SHOW);
    if (g_hBtnStop) ShowWindow(g_hBtnStop, SW_SHOW);
    if (!alreadyRegistered) {
        int fail = RegisterFromSettings();
        if (fail) {
            wchar_t name[80], msg[160];
            HotkeyName(g_set.startVk, g_set.startMods, name, 80);
            wsprintfW(msg, L"开始按键 %s 注册失败（按键冲突）", name);
            AddLog(msg);
            ShowBottomTemp(msg, true);
        }
    }
    UpdateKeyButtons();
    UpdateMainButtonText();
    InflateRect(&r, S(4), S(4));
    InvalidateRect(g_hwnd, &r, FALSE);
    if (g_hwnd) InvalidateRect(g_hwnd, &g_L.banner, FALSE);
    RefocusIfCaptureFocused();
    g_cap.closing = false;
}

static void CancelCapture(bool hint) {
    if (!g_cap.active) return;
    RECT r = CaptureRect();
    g_cap.active = false;
    g_cap.closing = true;
    if (g_hEditCap) ShowWindow(g_hEditCap, SW_HIDE);
    if (g_hBtnStart) ShowWindow(g_hBtnStart, SW_SHOW);
    if (g_hBtnStop) ShowWindow(g_hBtnStop, SW_SHOW);

    int fail = RegisterFromSettings();
    if (fail) {
        wchar_t name[80], msg[160];
        HotkeyName(g_set.startVk, g_set.startMods, name, 80);
        wsprintfW(msg, L"开始按键 %s 注册失败（按键冲突）", name);
        AddLog(msg);
        ShowBottomTemp(msg, true);
    } else if (hint) {
        ShowBottomTemp(L"已取消，快捷键未更改。", false);
    }
    UpdateKeyButtons();
    UpdateMainButtonText();
    InflateRect(&r, S(4), S(4));
    InvalidateRect(g_hwnd, &r, FALSE);
    RefocusIfCaptureFocused();
    g_cap.closing = false;
}

static void HandleCaptureKey(DWORD vk, LPARAM lp) {
    if (!g_cap.active) return;
    DWORD mods = (DWORD)lp & 0xFF;
    if (vk == VK_ESCAPE) { CancelCapture(true); return; }
    if (IsModifierVk(vk)) return;
    if (IsForbiddenMainKey(vk)) return;
    // 非标准虚拟键码（如某些键盘 Fn 键发出的 0xFC / 0xFF）：拒绝，留在捕获态等下一个键
    if (!IsSupportedMainKey(vk)) { SetCaptureErr(3); return; }

    int target = g_cap.target;
    DWORD oldVk   = (target == 0) ? g_set.startVk   : g_set.stopVk;
    DWORD oldMods = (target == 0) ? g_set.startMods : g_set.stopMods;
    DWORD otherVk   = (target == 0) ? g_set.stopVk   : g_set.startVk;
    DWORD otherMods = (target == 0) ? g_set.stopMods : g_set.startMods;

    // 与当前已生效键完全相同：直接结束，不提示、不记日志
    if (vk == oldVk && mods == oldMods) {
        CloseCaptureSuccess(false);
        return;
    }

    wchar_t newName[80], oldName[80];
    HotkeyName(vk, mods, newName, 80);
    HotkeyName(oldVk, oldMods, oldName, 80);
    const wchar_t* tlabel = (target == 0) ? L"开始按键" : L"停止按键";
    const wchar_t* olabel = (target == 0) ? L"停止按键" : L"开始按键";

    // 与另一键相同：直接生效，只注册 1 个热键，不提示、不确认
    if (vk == otherVk && mods == otherMods) {
        UnregisterAll();
        if (RegisterHotKey(g_hwnd, ID_HK_SAME, mods | MOD_NOREPEAT, vk)) {
            if (target == 0) { g_set.startVk = vk; g_set.startMods = mods; }
            else             { g_set.stopVk = vk;  g_set.stopMods = mods; }
            wchar_t msg[192];
            wsprintfW(msg, L"%s → %s（与%s相同）", tlabel, newName, olabel);
            AddLog(msg);
            ScheduleSave();
            InvalidateRect(g_hwnd, &g_L.banner, FALSE);
            CloseCaptureSuccess(true);
        } else {
            RECT cr = CaptureRect();
            g_cap.err = 1;
            SetWindowTextW(g_hEditCap, L"按键冲突，重新设置");
            InvalidateRect(g_hEditCap, NULL, TRUE);
            InflateRect(&cr, S(4), S(4));
            InvalidateRect(g_hwnd, &cr, FALSE);
            wchar_t msg[192];
            wsprintfW(msg, L"%s %s 注册失败（按键冲突），未更改，仍为 %s", tlabel, newName, oldName);
            AddLog(msg);
        }
        return;
    }

    // 无修饰的普通字母 / 数字 / 符号键：拒绝，留在捕获态等新键
    if (mods == 0 && IsPlainKey(vk)) {
        SetCaptureErr(2);
        return;
    }

    // 其余：试注册（两个键）
    UnregisterAll();
    bool ok;
    if (target == 0) {
        ok = RegisterHotKey(g_hwnd, ID_HK_START, mods | MOD_NOREPEAT, vk) &&
             RegisterHotKey(g_hwnd, ID_HK_STOP, otherMods | MOD_NOREPEAT, otherVk);
    } else {
        ok = RegisterHotKey(g_hwnd, ID_HK_START, otherMods | MOD_NOREPEAT, otherVk) &&
             RegisterHotKey(g_hwnd, ID_HK_STOP, mods | MOD_NOREPEAT, vk);
    }
    if (ok) {
        if (target == 0) { g_set.startVk = vk; g_set.startMods = mods; }
        else             { g_set.stopVk = vk;  g_set.stopMods = mods; }
        wchar_t msg[192];
        wsprintfW(msg, L"%s → %s（原 %s）", tlabel, newName, oldName);
        AddLog(msg);
        ScheduleSave();
        InvalidateRect(g_hwnd, &g_L.banner, FALSE);
        CloseCaptureSuccess(true);
    } else {
        UnregisterAll();
        RECT cr = CaptureRect();
        g_cap.err = 1;
        SetWindowTextW(g_hEditCap, L"按键冲突，重新设置");
        InvalidateRect(g_hEditCap, NULL, TRUE);
        InflateRect(&cr, S(4), S(4));
        InvalidateRect(g_hwnd, &cr, FALSE);
        wchar_t msg[192];
        wsprintfW(msg, L"%s %s 注册失败（按键冲突），未更改，仍为 %s", tlabel, newName, oldName);
        AddLog(msg);
    }
}

static void BeginCapture(int target) {
    if (g_cap.active || IsRunning()) return;   // 运行中不允许改快捷键
    RECT br = (target == 0) ? g_L.keyStart : g_L.keyStop;
    RECT er = FieldEditRect(br);

    UnregisterAll();

    g_cap.active = true;
    g_cap.closing = false;
    g_cap.target = target;
    g_cap.err = 0;

    SetWindowTextW(g_hEditCap, L"按下快捷键，ESC取消");
    MoveWindow(g_hEditCap, er.left, er.top, er.right - er.left, er.bottom - er.top, TRUE);
    InvalidateRect(g_hEditCap, NULL, TRUE);

    HWND tgt = (target == 0) ? g_hBtnStart : g_hBtnStop;
    if (tgt) ShowWindow(tgt, SW_HIDE);
    ShowWindow(g_hEditCap, SW_SHOW);
    SetFocus(g_hEditCap);   // 窗口聚焦捕获：按键消息直达捕获框子类过程

    InflateRect(&br, S(4), S(4));
    InvalidateRect(g_hwnd, &br, FALSE);
}

// ---------------------------------------------------------------- 链接

static void OpenAuthorUrl(void) {
    HMODULE sh = LoadLibraryW(L"shell32.dll");
    if (!sh) return;
    typedef HINSTANCE (WINAPI *PFN_ShellExecuteW)(HWND, LPCWSTR, LPCWSTR, LPCWSTR, LPCWSTR, INT);
    PFN_ShellExecuteW fn = (PFN_ShellExecuteW)(void*)GetProcAddress(sh, "ShellExecuteW");
    if (fn) fn(g_hwnd, L"open", kAuthorUrl, NULL, NULL, SW_SHOWNORMAL);
    FreeLibrary(sh);
}

// ---------------------------------------------------------------- 通知区域图标交互

static void RestoreMainWindow(void) {
    if (!g_hwnd) return;
    if (IsIconic(g_hwnd)) ShowWindow(g_hwnd, SW_RESTORE);
    else ShowWindow(g_hwnd, SW_SHOW);
    SetForegroundWindow(g_hwnd);
}

static void ShowTrayMenu(void) {
    if (!g_hwnd) return;
    HMENU m = CreatePopupMenu();
    if (!m) return;
    AppendMenuW(m, MF_STRING, IDM_TRAY_SHOW, L"显示主窗口");
    AppendMenuW(m, MF_STRING | (g_cap.active ? MF_GRAYED : 0), IDM_TRAY_TOGGLE,
        IsRunning() ? L"停止点击" : L"开始点击");
    AppendMenuW(m, MF_SEPARATOR, 0, NULL);
    AppendMenuW(m, MF_STRING, IDM_TRAY_EXIT, L"退出");
    POINT pt;
    GetCursorPos(&pt);
    SetForegroundWindow(g_hwnd);
    int cmd = (int)TrackPopupMenu(m, TPM_RIGHTBUTTON | TPM_RETURNCMD | TPM_NONOTIFY, pt.x, pt.y, 0, g_hwnd, NULL);
    PostMessageW(g_hwnd, WM_NULL, 0, 0);
    DestroyMenu(m);
    switch (cmd) {
    case IDM_TRAY_SHOW:
        RestoreMainWindow();
        break;
    case IDM_TRAY_TOGGLE:
        if (!g_cap.active) {
            if (IsRunning()) StopClicking(true);
            else StartClicking();
        }
        break;
    case IDM_TRAY_EXIT:
        PostMessageW(g_hwnd, WM_CLOSE, 0, 0);
        break;
    default:
        break;
    }
}

// ---------------------------------------------------------------- 字体 / DPI 变更

static void ChangeDpi(int dpi) {
    if (dpi < 48) dpi = 96;
    g_dpi = dpi;
    HFONT old[6] = { g_fBase, g_fBold, g_fSmall, g_fSmallBold, g_fState, g_fMetric };
    CreateFontsOnly();
    if (g_hEditInterval) SendMessageW(g_hEditInterval, WM_SETFONT, (WPARAM)g_fBase, TRUE);
    if (g_hEditAuto) SendMessageW(g_hEditAuto, WM_SETFONT, (WPARAM)g_fBase, TRUE);
    if (g_hUnitBtn) InvalidateRect(g_hUnitBtn, NULL, TRUE);
    if (g_hUnitList) SendMessageW(g_hUnitList, WM_SETFONT, (WPARAM)g_fBase, TRUE);
    if (g_hEditCap) SendMessageW(g_hEditCap, WM_SETFONT, (WPARAM)g_fBase, TRUE);
    if (g_hBtnMain) SendMessageW(g_hBtnMain, WM_SETFONT, (WPARAM)g_fBold, TRUE);
    if (g_hBtnStart) SendMessageW(g_hBtnStart, WM_SETFONT, (WPARAM)g_fBase, TRUE);
    if (g_hBtnStop)  SendMessageW(g_hBtnStop,  WM_SETFONT, (WPARAM)g_fBase, TRUE);
    if (g_hLog) SendMessageW(g_hLog, WM_SETFONT, (WPARAM)g_fSmall, TRUE);
    UpdateSegmentButtons();
    UpdateKeyButtons();
    UpdateMainButtonText();
    DeleteFonts(old, 6);
}

static void RebuildLogBox(void) {
    if (g_hLog) {
        DestroyWindow(g_hLog);
        g_hLog = NULL;
    }
    if (!g_hwnd) return;
    g_hLog = CreateLogBox();
    PopulateLogBox();
}

// ---------------------------------------------------------------- 窗口过程

static void InitControlValues(void) {
    g_unitSel = (int)g_set.unit;
    g_suppressEdit = true;
    wchar_t v[24];
    FormatValue(g_set.milli, v);
    if (g_hEditInterval) SetWindowTextW(g_hEditInterval, v);
    g_suppressEdit = false;
    UpdateSegmentButtons();
    SyncAutoEdit();
    UpdateKeyButtons();
    UpdateMainButtonText();
}

static void ReportStartupFailure(int failMask) {
    if (!failMask) return;
    wchar_t name[80], msg[192];
    if (g_set.startVk == g_set.stopVk && g_set.startMods == g_set.stopMods) {
        HotkeyName(g_set.startVk, g_set.startMods, name, 80);
        wsprintfW(msg, L"开始按键 %s 注册失败（按键冲突）", name);
        AddLog(msg);
        ShowBottomTemp(msg, true);
        return;
    }
    if (failMask & 1) {
        HotkeyName(g_set.startVk, g_set.startMods, name, 80);
        wsprintfW(msg, L"开始按键 %s 注册失败（按键冲突）", name);
        AddLog(msg);
        ShowBottomTemp(msg, true);
    }
    if (failMask & 2) {
        HotkeyName(g_set.stopVk, g_set.stopMods, name, 80);
        wsprintfW(msg, L"停止按键 %s 注册失败（按键冲突）", name);
        AddLog(msg);
        ShowBottomTemp(msg, true);
    }
}

static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
    case WM_CREATE:
        g_hwnd = hwnd;
        return 0;

    case WM_SIZE:
        if (wParam != SIZE_MINIMIZED) {
            RecalcLayout();
            InvalidateRect(hwnd, NULL, FALSE);
        }
        return 0;

    case WM_MOVE:
        if (g_unitOpen) CloseUnitList();
        return 0;

    case WM_APP_UNITOPEN:
        if (!g_unitOpen) OpenUnitList();
        return 0;

    case WM_APP_UNITKILL:
        if (g_unitOpen && GetFocus() != g_hUnitList) CloseUnitList();
        return 0;

    case WM_ERASEBKGND:
        return 1;

    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC hdc = BeginPaint(hwnd, &ps);
        if (ps.rcPaint.left < ps.rcPaint.right && ps.rcPaint.top < ps.rcPaint.bottom) {
            RECT cr;
            GetClientRect(hwnd, &cr);
            int w = cr.right, h = cr.bottom;
            if (w > 0 && h > 0) {
                HDC mem = CreateCompatibleDC(hdc);
                HBITMAP bmp = CreateCompatibleBitmap(hdc, w, h);
                HGDIOBJ old = SelectObject(mem, bmp);
                PaintAll(mem);
                int rw = ps.rcPaint.right - ps.rcPaint.left;
                int rh = ps.rcPaint.bottom - ps.rcPaint.top;
                BitBlt(hdc, ps.rcPaint.left, ps.rcPaint.top, rw, rh, mem, ps.rcPaint.left, ps.rcPaint.top, SRCCOPY);
                SelectObject(mem, old);
                DeleteObject(bmp);
                DeleteDC(mem);
            }
        }
        EndPaint(hwnd, &ps);
        return 0;
    }

    case WM_DRAWITEM: {
        const DRAWITEMSTRUCT* dis = (const DRAWITEMSTRUCT*)lParam;
        if (dis) DrawOwnerItem(dis->hDC, dis);
        return TRUE;
    }

    case WM_MEASUREITEM: {
        MEASUREITEMSTRUCT* mis = (MEASUREITEMSTRUCT*)lParam;
        if (mis && mis->CtlType == ODT_LISTBOX && mis->CtlID == IDC_LIST_LOG) {
            mis->itemHeight = (UINT)g_L.logItemH;
            return TRUE;
        }
        if (mis && mis->CtlType == ODT_LISTBOX && mis->CtlID == 0) {
            // 单位弹出列表（顶层弹出窗口无控件 ID，CtlID 为 0）
            mis->itemHeight = (UINT)S(26);
            return TRUE;
        }
        break;
    }

    case WM_CTLCOLOREDIT: {
        HDC dc = (HDC)wParam;
        HWND ctl = (HWND)lParam;
        if (ctl == g_hEditAuto) {
            bool focus = g_autoFocus && !g_autoErr;
            SetTextColor(dc, kInk);
            SetBkColor(dc, focus ? kFieldFocusBg : kFieldBg);
            return (LRESULT)(focus ? g_brFieldFocus : g_brField);
        }
        if (ctl == g_hEditInterval) {
            bool focus = g_editFocus && !g_intervalErr;
            SetTextColor(dc, kInk);
            SetBkColor(dc, focus ? kFieldFocusBg : kFieldBg);
            return (LRESULT)(focus ? g_brFieldFocus : g_brField);
        }
        break;
    }

    case WM_CTLCOLORSTATIC: {
        HDC dc = (HDC)wParam;
        HWND ctl = (HWND)lParam;
        if (ctl == g_hEditCap) {
            // 只读 EDIT（改键捕获框）走 STATIC 着色：等待态底色同蓝框内部，错误态同普通输入域
            bool wait = !g_cap.err;
            SetTextColor(dc, g_cap.err ? kErr : kTextGray);
            SetBkColor(dc, wait ? kFieldFocusBg : kFieldBg);
            return (LRESULT)(wait ? g_brFieldFocus : g_brField);
        }
        if ((ctl == g_hEditInterval || ctl == g_hEditAuto) && !IsWindowEnabled(ctl)) {
            // 运行中禁用态：灰字灰底，与父窗口 FL_LOCKED 外框一致
            SetTextColor(dc, kLockText);
            SetBkColor(dc, kFieldLockedBg);
            return (LRESULT)g_brFieldLocked;
        }
        break;
    }

    case WM_CTLCOLORLISTBOX: {
        HDC dc = (HDC)wParam;
        SetBkColor(dc, RGB(255, 255, 255));
        SetTextColor(dc, kInk);
        return (LRESULT)g_brWhite;
    }

    case WM_COMMAND: {
        WORD id = LOWORD(wParam);
        WORD code = HIWORD(wParam);
        if (id == IDC_BTN_MAIN && code == BN_CLICKED) {
            if (IsRunning()) StopClicking(true);
            else StartClicking();
            return 0;
        }
        if (id >= IDC_BTN_LEFT && id <= IDC_BTN_RIGHT && code == BN_CLICKED) {
            ChangeMouseButton((DWORD)(id - IDC_BTN_LEFT));
            return 0;
        }
        if (id >= IDC_BTN_AUTO0 && id <= IDC_BTN_AUTO2 && code == BN_CLICKED) {
            ChangeAutoMode((DWORD)(id - IDC_BTN_AUTO0));
            return 0;
        }
        if (id == IDC_EDIT_AUTO && code == EN_CHANGE) {
            if (!IsRunning()) ValidateAutoValue();
            return 0;
        }
        if (id == IDC_BTN_START && code == BN_CLICKED) { BeginCapture(0); return 0; }
        if (id == IDC_BTN_STOP && code == BN_CLICKED)  { BeginCapture(1); return 0; }
        if (id == IDC_EDIT_INTERVAL && code == EN_CHANGE) {
            if (!g_suppressEdit && !IsRunning()) ValidateInterval(false);
            return 0;
        }
        if (id == IDC_COMBO_UNIT && code == BN_CLICKED) {
            if (IsRunning()) return 0;
            if (g_unitOpen) { CloseUnitList(); return 0; }
            // 列表刚因焦点落到按钮上而收起时，这次点击视为“收起”，不再重新展开
            if (g_unitCloseTick && GetTickCount64() - g_unitCloseTick < 250) { g_unitCloseTick = 0; return 0; }
            // 延后到按钮点击处理结束后再展开，避免按钮把焦点抢回去
            PostMessageW(hwnd, WM_APP_UNITOPEN, 0, 0);
            return 0;
        }
        if (id == IDC_EDIT_CAP && code == EN_KILLFOCUS) {
            if (g_cap.active && !g_cap.closing) CancelCapture(true);
            return 0;
        }
        break;
    }

    case WM_HOTKEY:
        if (g_cap.active) return 0;
        switch ((int)wParam) {
        case ID_HK_START:
            if (!IsRunning()) StartClicking();
            break;
        case ID_HK_STOP:
            if (IsRunning()) StopClicking(true);
            break;
        case ID_HK_SAME:
            if (IsRunning()) StopClicking(true);
            else StartClicking();
            break;
        default:
            break;
        }
        return 0;

    case WM_TIMER:
        if (wParam == TIMER_COUNT) {
            LONGLONG c = ReadCount();
            if (IsRunning() && g_set.autoMode == 2 &&
                GetTickCount64() - g_startTick >= (ULONGLONG)g_set.autoMinutes * 60000ULL) {
                wchar_t msg[64];
                wsprintfW(msg, L"已满 %lu 分钟，自动停止", (unsigned long)g_set.autoMinutes);
                AddLog(msg);
                StopClicking(true);
                return 0;
            }
            if (IsRunning()) {
                UpdateCpsSample(GetTickCount64(), c);
                g_shownCount = c;
                RECT r = { g_L.banner.right - S(310), 0, g_L.banner.right, g_L.banner.bottom };
                InvalidateRect(hwnd, &r, FALSE);   // 计数、实测速率、运行时长一起刷新
            } else if (c != g_shownCount) {
                g_shownCount = c;
                RECT r = { g_L.banner.right - S(310), 0, g_L.banner.right, g_L.banner.bottom };
                InvalidateRect(hwnd, &r, FALSE);
            }
            return 0;
        }
        if (wParam == TIMER_SAVE) {
            KillTimer(hwnd, TIMER_SAVE);
            FlushSave();
            return 0;
        }
        if (wParam == TIMER_BOTTOM) {
            KillTimer(hwnd, TIMER_BOTTOM);
            g_tempText[0] = 0;
            InvalidateRect(hwnd, &g_L.bottom, FALSE);
            return 0;
        }
        if (wParam == TIMER_BANNER) {
            if (GetTickCount64() - g_banT0 >= (ULONGLONG)kBanDurMs) {
                g_banAnim = false;
                g_banFromRun = g_banToRun;
                KillTimer(hwnd, TIMER_BANNER);
            }
            InvalidateRect(hwnd, &g_L.banner, FALSE);
            return 0;
        }
        if (wParam == TIMER_FLASH) {
            if (!IsRunning()) { KillTimer(hwnd, TIMER_FLASH); return 0; }
            g_flashOn = !g_flashOn;           // 灰籽 <-> 亮籽 轮换，任务栏和托盘同步闪
            ApplyWindowIcon(true);
            TrayAddOrUpdate();
            return 0;
        }
        break;

    case WM_APP_KEY:
        HandleCaptureKey((DWORD)wParam, lParam);
        return 0;

    case WM_APP_AUTOSTOP:
        if (IsRunning()) {
            wchar_t msg[64];
            wsprintfW(msg, L"已满 %lu 次，自动停止", (unsigned long)g_set.autoCount);
            AddLog(msg);
            StopClicking(true);
        }
        return 0;

    case WM_APP_TRAY:
        if ((UINT)lParam == WM_LBUTTONUP || (UINT)lParam == WM_LBUTTONDBLCLK) {
            RestoreMainWindow();
        } else if ((UINT)lParam == WM_RBUTTONUP || (UINT)lParam == WM_CONTEXTMENU) {
            ShowTrayMenu();
        }
        return 0;

    case WM_SETCURSOR:
        if (LOWORD(lParam) == HTCLIENT) {
            POINT pt;
            GetCursorPos(&pt);
            ScreenToClient(hwnd, &pt);
            if (PtInRect(&g_rcLink, pt)) {
                SetCursor(LoadCursorW(NULL, IDC_HAND));
                return TRUE;
            }
            if (g_hEditInterval && IsWindowEnabled(g_hEditInterval) && PtInRect(&g_L.editFrame, pt)) {
                SetCursor(LoadCursorW(NULL, IDC_IBEAM));
                return TRUE;
            }
        }
        break;

    case WM_LBUTTONDOWN: {
        POINT pt = { (short)LOWORD(lParam), (short)HIWORD(lParam) };
        if (PtInRect(&g_rcLink, pt)) {
            OpenAuthorUrl();
            return 0;
        }
        // 输入框本身只占外框中间一行高，点外框内上下留白也聚焦到输入框（运行中已锁定则忽略）
        if (g_hEditInterval && IsWindowEnabled(g_hEditInterval) && PtInRect(&g_L.editFrame, pt)) {
            SetFocus(g_hEditInterval);
            return 0;
        }
        break;
    }

    case WM_GETDPISCALEDSIZE: {
        // 跨显示器时按新 DPI 给外框尺寸：逻辑尺寸 412×400（100% 时 412×400，150% 时 618×600）
        SIZE* sz = (SIZE*)lParam;
        int ndpi = (int)wParam;
        if (sz && ndpi >= 48) { sz->cx = MulDiv(412, ndpi, 96); sz->cy = MulDiv(400, ndpi, 96); }
        return TRUE;
    }

    case WM_DPICHANGED: {
        // 跟随系统 DPI：换字体、按逻辑尺寸 412×400 缩放外框、重排控件
        if (g_cap.active) CancelCapture(false);
        int ndpi = (int)LOWORD(wParam);
        if (ndpi >= 48 && ndpi != g_dpi) ChangeDpi(ndpi);
        const RECT* pr = (const RECT*)lParam;
        int nx = pr ? pr->left : 0, ny = pr ? pr->top : 0;
        SetWindowPos(hwnd, NULL, nx, ny, S(412), S(400), SWP_NOZORDER | SWP_NOACTIVATE);
        RecalcLayout();
        InvalidateRect(hwnd, NULL, FALSE);
        return 0;
    }

    case WM_CLOSE:
        g_cap.active = false;
        StopClicking(false);
        DestroyWindow(hwnd);
        return 0;

    case WM_DESTROY: {
        g_inDestroy = true;
        g_cap.active = false;
        StopClicking(false);
        TrayRemove();
        KillTimer(hwnd, TIMER_COUNT);
        KillTimer(hwnd, TIMER_SAVE);
        KillTimer(hwnd, TIMER_BOTTOM);
        KillTimer(hwnd, TIMER_BANNER);
        KillTimer(hwnd, TIMER_FLASH);
        FlushSave();
        UnregisterAll();
        if (g_evStop) { CloseHandle(g_evStop); g_evStop = NULL; }
        if (g_evWake) { CloseHandle(g_evWake); g_evWake = NULL; }
        HFONT deadFonts[6] = { g_fBase, g_fBold, g_fSmall, g_fSmallBold, g_fState, g_fMetric };
        DeleteFonts(deadFonts, 6);
        g_fBase = g_fBold = g_fSmall = g_fSmallBold = g_fState = g_fMetric = NULL;
        if (g_brFace) { DeleteObject(g_brFace); g_brFace = NULL; }
        if (g_brWhite) { DeleteObject(g_brWhite); g_brWhite = NULL; }
        if (g_brLine) { DeleteObject(g_brLine); g_brLine = NULL; }
        if (g_brField) { DeleteObject(g_brField); g_brField = NULL; }
        if (g_brFieldFocus) { DeleteObject(g_brFieldFocus); g_brFieldFocus = NULL; }
        if (g_brFieldLocked) { DeleteObject(g_brFieldLocked); g_brFieldLocked = NULL; }
        if (g_brBannerRun) { DeleteObject(g_brBannerRun); g_brBannerRun = NULL; }
        if (g_brBannerStop) { DeleteObject(g_brBannerStop); g_brBannerStop = NULL; }
        if (g_brBannerRunLine) { DeleteObject(g_brBannerRunLine); g_brBannerRunLine = NULL; }
        if (g_brBannerStopLine) { DeleteObject(g_brBannerStopLine); g_brBannerStopLine = NULL; }
        g_hwnd = NULL;
        PostQuitMessage(0);
        return 0;
    }

    default:
        break;
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

// 计算启动位置：把指定外框尺寸的窗口摆到显示器工作区（去掉任务栏）正中间。
// 多显示器时以鼠标当前所在的那块屏为准，取不到则退回主屏；窗口比工作区还大时贴左上角。
static void CalcCenteredPos(int w, int h, int* px, int* py) {
    RECT wa;
    bool got = false;
    POINT pt;
    if (GetCursorPos(&pt)) {
        HMONITOR mon = MonitorFromPoint(pt, MONITOR_DEFAULTTOPRIMARY);
        MONITORINFO mi;
        mi.cbSize = sizeof(mi);
        if (mon && GetMonitorInfoW(mon, &mi)) {
            wa = mi.rcWork;
            got = true;
        }
    }
    if (!got && !SystemParametersInfoW(SPI_GETWORKAREA, 0, &wa, 0)) {
        wa.left = 0; wa.top = 0;
        wa.right = GetSystemMetrics(SM_CXSCREEN);
        wa.bottom = GetSystemMetrics(SM_CYSCREEN);
    }
    int x = wa.left + (wa.right - wa.left - w) / 2;
    int y = wa.top + (wa.bottom - wa.top - h) / 2;
    if (x + w > wa.right) x = wa.right - w;
    if (y + h > wa.bottom) y = wa.bottom - h;
    if (x < wa.left) x = wa.left;
    if (y < wa.top) y = wa.top;
    *px = x;
    *py = y;
}

// ---------------------------------------------------------------- 单实例 / 入口

static void BringExistingInstance(void) {
    HWND exist = NULL;
    for (int i = 0; i < 30; ++i) {
        exist = FindWindowW(kWinClass, NULL);
        if (exist) break;
        Sleep(50);
    }
    if (exist) {
        if (IsIconic(exist)) ShowWindow(exist, SW_RESTORE);
        else ShowWindow(exist, SW_SHOW);
        SetForegroundWindow(exist);
    }
}

int WINAPI wWinMain(HINSTANCE hInst, HINSTANCE, LPWSTR, int nCmdShow) {
    g_hInst = hInst;
    InitDpiApis();

    if (pSetProcessDpiCtx) pSetProcessDpiCtx((HANDLE)(LONG_PTR)-4);  // PerMonitorV2
    else if (pSetProcessDPIAware) pSetProcessDPIAware();

    HANDLE mutex = CreateMutexW(NULL, TRUE, kMutexName);
    if (!mutex) return 1;
    if (GetLastError() == ERROR_ALREADY_EXISTS) {
        BringExistingInstance();
        CloseHandle(mutex);
        return 0;
    }

    InitIniPath();
    LoadSettings();
    g_intervalUs = CalcIntervalUs(g_set.unit, g_set.milli);
    g_mouseBtn = (LONG)g_set.mouse;
    g_unitSel = (int)g_set.unit;
    InitTrayApi();
    LoadStateIcons();

    g_evStop = CreateEventW(NULL, TRUE, FALSE, NULL);
    g_evWake = CreateEventW(NULL, TRUE, FALSE, NULL);

    g_brFace = CreateSolidBrush(RGB(243, 243, 243));
    g_brWhite = CreateSolidBrush(RGB(255, 255, 255));
    g_brField = CreateSolidBrush(kFieldBg);
    g_brFieldFocus = CreateSolidBrush(kFieldFocusBg);
    g_brFieldLocked = CreateSolidBrush(kFieldLockedBg);
    g_brLine = CreateSolidBrush(RGB(226, 226, 226));
    g_brBannerRun = CreateSolidBrush(RGB(232, 243, 232));
    g_brBannerStop = CreateSolidBrush(RGB(241, 241, 241));
    g_brBannerRunLine = CreateSolidBrush(RGB(211, 227, 211));
    g_brBannerStopLine = CreateSolidBrush(RGB(224, 224, 224));

    WNDCLASSEXW wc;
    ZeroMemory(&wc, sizeof(wc));
    wc.cbSize = sizeof(wc);
    wc.style = CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc = WndProc;
    wc.hInstance = hInst;
    wc.hIcon = g_icoStopBig ? g_icoStopBig : (HICON)LoadImageW(hInst, MAKEINTRESOURCEW(IDI_APP), IMAGE_ICON,
        GetSystemMetrics(SM_CXICON), GetSystemMetrics(SM_CYICON), 0);
    wc.hIconSm = g_icoStopSm ? g_icoStopSm : (HICON)LoadImageW(hInst, MAKEINTRESOURCEW(IDI_APP), IMAGE_ICON,
        GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON), 0);
    wc.hCursor = LoadCursorW(NULL, IDC_ARROW);
    wc.hbrBackground = NULL;
    wc.lpszClassName = kWinClass;
    RegisterClassExW(&wc);

    // 跟随系统 DPI：逻辑尺寸 412×400，100% 时外框 412×400，150% 时 618×600
    g_dpi = pGetDpiForSystem ? (int)pGetDpiForSystem() : 96;
    if (g_dpi < 48) g_dpi = 96;

    const DWORD style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX | WS_CLIPCHILDREN;
    int winW = S(412), winH = S(400);
    int winX = 0, winY = 0;
    CalcCenteredPos(winW, winH, &winX, &winY);   // 每次启动居中打开，不记位置
    HWND hwnd = CreateWindowExW(WS_EX_CONTROLPARENT, kWinClass, kAppTitle, style,
        winX, winY, winW, winH, NULL, NULL, hInst, NULL);
    if (!hwnd) return 1;

    // 窗口所在屏 DPI 与系统 DPI 不同（多屏缩放不一致）时，按所在屏修正
    if (pGetDpiForWindow) {
        int wdpi = (int)pGetDpiForWindow(hwnd);
        if (wdpi >= 48 && wdpi != g_dpi) {
            g_dpi = wdpi;
            SetWindowPos(hwnd, NULL, winX, winY, S(412), S(400), SWP_NOZORDER | SWP_NOACTIVATE);
        }
    }

    CreateFontsOnly();
    RecalcLayout();
    CreateControls();
    RecalcLayout();
    InitControlValues();

    int fail = RegisterFromSettings();
    ReportStartupFailure(fail);

    SetTimer(hwnd, TIMER_COUNT, 150, NULL);
    ShowWindow(hwnd, nCmdShow ? nCmdShow : SW_SHOWNORMAL);
    UpdateWindow(hwnd);
    ApplyWindowIcon(false); // 显式挂上停止态图标（与运行态切换同一套 WM_SETICON 句柄）
    TrayAddOrUpdate();      // 右下角通知区域常驻图标（停止态丹若红，开始后翠籽绿）

    MSG m;
    while (GetMessageW(&m, NULL, 0, 0) > 0) {
        if (g_cap.active) {
            // 捕获期间不走对话框键盘导航，按键直达捕获框并转成 WM_APP_KEY
            DispatchMessageW(&m);
            continue;
        }
        if (IsDialogMessageW(hwnd, &m)) continue;
        TranslateMessage(&m);
        DispatchMessageW(&m);
    }

    DestroyStateIcons();
    CloseHandle(mutex);
    return (int)m.wParam;
}
