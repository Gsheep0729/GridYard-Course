/**
* @file    AppController.h
* @version 0.1.0
* @date    2026-11-07
* @author  GridYard Team
* @brief   应用逻辑层的组合根与 QML 单例
*
* 装配存储与核心业务对象，持有 QML 引擎，并把接收路径和检查状态
* 以只读属性发布给窗口。窗口只读属性并上报意图，不承担业务判断。
*/

#pragma once

#include <QObject>
#include <QString>
#include <QtQml/qqmlregistration.h>

#include <memory>

class QQmlEngine;
class QJSEngine;
class QQmlApplicationEngine;
class ReceiveDesk;
class ReceiveDirectory;

class AppController : public QObject {
private:
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    Q_PROPERTY(QString applicationName READ applicationName NOTIFY applicationNameChanged)
    Q_PROPERTY(QString applicationVersion READ applicationVersion NOTIFY applicationVersionChanged)
    Q_PROPERTY(QString receiveRootPath READ receiveRootPath NOTIFY receiveRootPathChanged)
    Q_PROPERTY(QString receiveStatus READ receiveStatus NOTIFY receiveStatusChanged)

public:
    virtual ~AppController() override;
    AppController(const AppController &) = delete;
    AppController &operator=(const AppController &) = delete;

    // 进程内唯一的控制器实例，负责一次性装配并加载窗口
    static AppController *singleton();
    // QML 单例工厂，必须返回与 singleton() 相同的实例
    static AppController *create(QQmlEngine *engine, QJSEngine *scriptEngine);

    // 应用名，取应用对象上的静态声明
    QString applicationName() const;
    // 应用版本，取应用对象上的静态声明
    QString applicationVersion() const;
    // 默认接收根路径
    QString receiveRootPath() const;
    // 接收目录检查状态的界面文字
    QString receiveStatus() const;
    // 重新检查接收目录并通知界面
    Q_INVOKABLE void refreshReceiveDirectory();
    // 窗口根对象是否创建成功，启动链据此决定是否进入事件循环
    bool uiReady() const;
    // 退出时先销毁组合根与它持有的引擎，再让应用对象析构：
    // 反过来会让引擎在应用对象析构途中拆解，留下未清理的连接
    static void shutdown();

signals:
    void applicationNameChanged();
    void applicationVersionChanged();
    void receiveRootPathChanged();
    void receiveStatusChanged();

private:
    // 只由进程入口与 QML 单例工厂经 singleton() 构造
    explicit AppController(QObject *parent);

    // 创建 QML 引擎并加载主窗口，重复调用不做二次加载
    void initializeUi();

    std::unique_ptr<QQmlApplicationEngine> _engine{nullptr};   // QML 引擎，随控制器销毁
    std::unique_ptr<ReceiveDirectory> _receiveDirectory{nullptr};  // 接收路径持有者
    std::unique_ptr<ReceiveDesk> _receiveDesk{nullptr};        // 接收状态业务入口
};
