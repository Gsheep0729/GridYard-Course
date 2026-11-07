/**
* @file    Style.js
* @version 0.1.0
* @date    2026-11-07
* @author  GridYard Team
* @brief   课程版界面样式常量
*
* 取值与完整版界面同源：页面底色、面板底色、品牌蓝与文字灰阶保持一致的
* 视觉谱系，课程版只保留窗口实际用到的键。样式集中在本文件，QML 不写裸色值，
* 也不直接写控件尺寸，改版式只改这一处。
*/

.pragma library

// 颜色：课程版窗口只呈现三栏与信息卡，取主色、底色与三级文字色
const Color = {
    pageBg: "#F5F7FA",
    surfaceLeft: "#EDEDED",
    surfaceMid: "#F7F7F7",
    window: "#FFFFFF",
    borderSoft: "#EEF2F7",
    primary: "#2563EB",
    primaryStrong: "#1D4ED8",
    primarySoft: "#EFF6FF",
    primarySoftHover: "#DBEAFE",
    warning: "#F59E0B",
    textMain: "#111827",
    textSecondary: "#4B5563",
    textMuted: "#6B7280",
    textWeakStrong: "#5A6577",
    textOnAccent: "#FFFFFF",
    receiveAccent: "#8B5CF6",
    receiveAccentSoft: "#F5F3FF"
}

// 字号梯度：与完整版同源，本窗口用到其中五档
const Type = {
    badge: 10,
    caption: 12,
    body: 14,
    heading: 16,
    title: 20
}

// 圆角谱系：只保留本窗口实际使用的方角半径档位
const Radius = {
    sm: 8,
    md: 10,
    lg: 12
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
    base: 160
}

// 三栏分栏与窗口尺寸：与完整版同宽，保证版式延续
const Layout = {
    railWidth: 62,
    sidebarWidth: 240,
    defaultWindowWidth: 980,
    defaultWindowHeight: 725,
    minimumWindowWidth: 720,
    minimumWindowHeight: 520
}
