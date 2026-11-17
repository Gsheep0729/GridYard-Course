/**
* @file    TransferProgress.h
* @version 0.3.0
* @date    2026-11-17
* @author  GridYard Team
* @brief   界面任务的进度与终态保护
*
* 只接受当前在途会话的单调进度和首次终态。
*/

#pragma once

#include <QString>
#include <QtGlobal>

class TransferProgress {
public:
    // 开始展示新会话
    void begin(const QString &session, quint64 total)
    {
        _session = session;
        _processed = 0;
        _total = total;
        _active = true;
        _saved = false;
    }
    // 拒绝旧会话、终态以及倒退或越界的进度
    bool update(const QString &session, quint64 processed, quint64 total)
    {
        if (!_active || session != _session || processed < _processed || processed > total) return false;
        _processed = processed;
        _total = total;
        return true;
    }
    // 只接收当前会话的首次终态
    bool finish(const QString &session, quint64 processed, quint64 total, bool saved)
    {
        if (!update(session, processed, total)) return false;
        _active = false;
        _saved = saved;
        return true;
    }
    // 返回已处理字节数
    quint64 processed() const { return _processed; }
    // 返回声明总字节数
    quint64 total() const { return _total; }
    // 返回展示用比例，空文件仅在保存成功后完成
    double ratio() const { return _total == 0 ? (_saved ? 1.0 : 0.0) : double(_processed) / double(_total); }

private:
    QString _session;  // 当前会话标识
    quint64 _processed{0};  // 已处理字节
    quint64 _total{0};  // 声明总字节
    bool _active{false};  // 是否仍接受事件
    bool _saved{false};  // 是否成功完成
};
