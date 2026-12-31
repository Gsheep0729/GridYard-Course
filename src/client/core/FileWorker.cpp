/**
* @file    FileWorker.cpp
* @version 1.2.0
* @date    2026-11-29
* @author  GridYard Team
* @brief   客户端文件线程的阻塞任务实现
*
* 非所属线程的调用投递到事件队列，任务按投递顺序在 Worker 线程执行。
*/

#include "FileWorker.h"

#include <QMetaObject>
#include <QThread>

#include <stdexcept>
#include <utility>

// 无状态 Worker，构造在装配线程完成
FileWorker::FileWorker() = default;

// 排在退出通知之前的文件任务均已回投给会话线程
FileWorker::~FileWorker() = default;

// 装配线程：把 Worker 交给事件循环线程
void FileWorker::attachToThread(QThread *thread)
{
    moveToThread(thread);
}

// 排队执行文件任务，所属线程内直接执行
void FileWorker::execute(std::function<void()> work)
{
    if (QThread::currentThread() != thread()) {
        const bool queued = QMetaObject::invokeMethod(this, [this, work = std::move(work)]() mutable {
            execute(std::move(work));
        }, Qt::QueuedConnection);
        if (!queued) throw std::runtime_error("无法提交文件任务");
        return;
    }
    work();
}
