/**
* @file    FileWorker.h
* @version 1.2.0
* @date    2026-11-29
* @author  GridYard Team
* @brief   客户端文件线程的阻塞任务 Worker
*
* 接收核心层投来的阻塞文件任务并在所属线程顺序执行，由传输服务
* 通过注入的执行器接口使用。
*/

#pragma once

#include <QObject>

#include <functional>

class FileWorker : public QObject {
private:
    Q_OBJECT

public:
    FileWorker();
    // 析构在所属线程由 finished→deleteLater 触发
    virtual ~FileWorker() override;

    // 排队执行一次文件任务，所属线程内调用直接执行
    void execute(std::function<void()> work);
};
