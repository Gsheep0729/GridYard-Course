/**
* @file    FormatUtils.js
* @version 1.0.0
* @date    2026-11-24
* @author  GridYard Team
* @brief   界面展示格式化工具
*
* 体积与时间按既有同一档式输出，供任务卡与列表复用。
*/

.pragma library

// 字节数转可读体积，入参缺失时返回占位符
function formatBytes(bytes) {
    if (bytes === undefined || bytes === null || isNaN(bytes)) return "-"
    if (bytes < 1024) return bytes + " B"
    if (bytes < 1024 * 1024) return (bytes / 1024).toFixed(1) + " KB"
    if (bytes < 1024 * 1024 * 1024) return (bytes / (1024 * 1024)).toFixed(1) + " MB"
    return (bytes / (1024 * 1024 * 1024)).toFixed(1) + " GB"
}

// 把秒级时间戳转成本地时刻，空值返回空串
function formatTime(seconds) {
    if (!seconds) return ""
    const date = new Date(seconds * 1000)
    if (isNaN(date.getTime())) return ""
    return date.toLocaleTimeString(Qt.locale(), "HH:mm")
}
