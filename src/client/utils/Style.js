/**
* @file    Style.js
* @version 0.1.0
* @date    2026-11-07
* @author  GridYard Team
* @brief   课程版界面样式常量
*
* 颜色沿用完整版的深浅双表，并随系统主题选择；尺寸与字级供课程版三栏使用。
*/

.pragma library

const Light = {
    pageBg: "#F5F7FA",
    surface: "#EDEDED",
    surfaceLeft: "#EDEDED",
    surfaceMid: "#F7F7F7",
    surfaceSoft: "#F9FAFB",
    window: "#FFFFFF",
    menuBackground: "#F2F3F5",
    menuShadow: "#471F2937",
    border: "#E5E7EB",
    borderSoft: "#EEF2F7",
    switchKnobBorder: "#D1D5DB",
    hoverSoft: "#E7EBF3",
    primary: "#2563EB",
    primarySoft: "#EFF6FF",
    primarySoftHover: "#DBEAFE",
    primarySoftSelected: "#D6E4FF",
    success: "#10B981",
    successSoft: "#ECFDF5",
    successHover: "#D1FAE5",
    warning: "#F59E0B",
    warningSoft: "#FFFBEB",
    error: "#EF4444",
    errorHover: "#DC2626",
    errorPressed: "#B91C1C",
    errorSoft: "#FEF2F2",
    statusWarnBg: "#FFFBEB",
    statusWarnFg: "#B45309",
    statusOkBg: "#ECFDF5",
    statusOkFg: "#047857",
    statusErrBg: "#FEF2F2",
    statusErrFg: "#B91C1C",
    statusErrBgCard: "#FEE2E2",
    toastGlyphOk: "#047857",
    toastGlyphErr: "#B91C1C",
    primaryStrong: "#1D4ED8",
    receiveAccentStrong: "#6D28D9",
    textMain: "#111827",
    textSecondary: "#4B5563",
    textMuted: "#6B7280",
    textWeak: "#9CA3AF",
    textWeakStrong: "#5A6577",
    textOnAccent: "#FFFFFF",
    receiveAccent: "#8B5CF6",
    receiveAccentSoft: "#F5F3FF",
    receiveAccentSoftHover: "#EDE9FE",
    menubar: "#7F7F7F",
    menubarSelect: "#E1E1E1",
    menubarClicked: "#D5D5D5",
    transparent: "#00000000"
}

const Dark = {
    pageBg: "#0F172A",
    surface: "#1E293B",
    surfaceLeft: "#1E293B",
    surfaceMid: "#24314A",
    surfaceSoft: "#26334A",
    window: "#2D3A54",
    menuBackground: "#25324A",
    menuShadow: "#99000000",
    border: "#3C4C69",
    borderSoft: "#33425C",
    switchKnobBorder: "#94A3B8",
    hoverSoft: "#2A3A56",
    primary: "#2563EB",
    primarySoft: "#1D3054",
    primarySoftHover: "#2A4270",
    primarySoftSelected: "#2B4574",
    success: "#34D399",
    successSoft: "#0E2B20",
    successHover: "#163D2E",
    warning: "#FBBF24",
    warningSoft: "#2E2309",
    error: "#F87171",
    errorHover: "#EF4444",
    errorPressed: "#DC2626",
    errorSoft: "#331A1D",
    statusWarnBg: "#3A2D0B",
    statusWarnFg: "#FCD34D",
    statusOkBg: "#0C2E22",
    statusOkFg: "#6EE7B7",
    statusErrBg: "#3F2328",
    statusErrFg: "#FCA5A5",
    statusErrBgCard: "#3F2328",
    toastGlyphOk: "#FFFFFF",
    toastGlyphErr: "#FFFFFF",
    primaryStrong: "#93C5FD",
    receiveAccentStrong: "#C4B5FD",
    textMain: "#F1F5F9",
    textSecondary: "#CBD5E1",
    textMuted: "#A9B6C6",
    textWeak: "#6B7F99",
    textWeakStrong: "#A9B6C6",
    textOnAccent: "#FFFFFF",
    receiveAccent: "#A78BFA",
    receiveAccentSoft: "#251E42",
    receiveAccentSoftHover: "#312958",
    menubar: "#97A5B8",
    menubarSelect: "#33425C",
    menubarClicked: "#3A4A66",
    transparent: "#00000000"
}

// 系统主题变化时重新选择对应色表
const Color = {}
Object.keys(Light).forEach(function (key) {
    Object.defineProperty(Color, key, {
        enumerable: true,
        get: function () {
            return Qt.styleHints.colorScheme === Qt.Dark ? Dark[key] : Light[key]
        }
    })
})

// 字号梯度：与完整版同源，本窗口用到其中五档
const Type = {
    badge: 10,
    caption: 12,
    body: 14,
    heading: 16,
    title: 20,
    display: 48
}

// 圆角谱系：只保留本窗口实际使用的方角半径档位
const Radius = {
    xs: 4,
    badge: 6,
    sm: 8,
    md: 10,
    lg: 12,
    xl: 16
}

// 间距：布局与控件内边距统一取值，避免各处自拟数字
const Space = {
    xxs: 2,
    xs: 4,
    sm: 8,
    md: 12,
    lg: 16,
    xl: 20
}

// 控件尺寸：标识方块、入口行、标记、状态点与分隔线宽度
const Size = {
    hairline: 1,
    statusDot: 8,
    folderMark: 28,
    brandMark: 36,
    headerHeight: 44,
    entryHeight: 56
}

// 动效时长（毫秒）：悬停与按下反馈使用同一档
const Motion = {
    fast: 120,
    base: 160,
    slow: 180
}

// 三栏分栏与窗口尺寸：与完整版同宽，保证版式延续
const Layout = {
    railWidth: 62,
    sidebarWidth: 240,
    defaultWindowWidth: 980,
    defaultWindowHeight: 725,
    minimumWindowWidth: 860,
    minimumWindowHeight: 620
}
