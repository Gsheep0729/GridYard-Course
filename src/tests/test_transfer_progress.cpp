/**
* @file    test_transfer_progress.cpp
* @version 0.3.0
* @date    2026-11-17
* @author  GridYard Team
* @brief   会话进度与终态保护测试
*
* 检查乱序、迟到、跨会话通知和空文件的展示结果。
*/

#include "core/TransferProgress.h"

// 逐项验证终态保护和零字节处理
int main()
{
    TransferProgress progress;
    progress.begin(QStringLiteral("first"), 10);
    if (!progress.update(QStringLiteral("first"), 4, 10)) return 1;
    if (progress.update(QStringLiteral("other"), 8, 10)) return 2;
    if (progress.update(QStringLiteral("first"), 3, 10)) return 3;
    if (progress.update(QStringLiteral("first"), 11, 10)) return 4;
    if (!progress.finish(QStringLiteral("first"), 10, 10, true)) return 5;
    if (progress.update(QStringLiteral("first"), 10, 10)) return 6;
    if (progress.finish(QStringLiteral("first"), 10, 10, false)) return 7;
    if (progress.processed() != 10 || progress.ratio() != 1.0) return 8;
    progress.begin(QStringLiteral("second"), 0);
    if (progress.ratio() != 0.0 || progress.finish(QStringLiteral("first"), 10, 10, true)) return 9;
    if (!progress.finish(QStringLiteral("second"), 0, 0, true) || progress.ratio() != 1.0) return 10;
    progress.begin(QStringLiteral("third"), 0);
    if (!progress.finish(QStringLiteral("third"), 0, 0, false) || progress.ratio() != 0.0) return 11;
    return 0;
}
