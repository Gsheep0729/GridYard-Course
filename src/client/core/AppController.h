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
#include <QUrl>
#include <QtQml/qqmlregistration.h>

#include "TransferProgress.h"

#include <memory>

class QQmlEngine;
class QJSEngine;
class QQmlApplicationEngine;
class ReceiveDesk;
class ReceiveDirectory;
class InstanceConfig;
class TransferService;
class TransferHistory;

class AppController : public QObject {
private:
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    Q_PROPERTY(QString applicationName READ applicationName NOTIFY applicationNameChanged)
    Q_PROPERTY(QString applicationVersion READ applicationVersion NOTIFY applicationVersionChanged)
    Q_PROPERTY(QString receiveRootPath READ receiveRootPath NOTIFY receiveRootPathChanged)
    Q_PROPERTY(QString receiveStatus READ receiveStatus NOTIFY receiveStatusChanged)
    Q_PROPERTY(QString settingsDraftPath READ settingsDraftPath NOTIFY settingsDraftPathChanged)
    Q_PROPERTY(QUrl settingsDraftFolder READ settingsDraftFolder NOTIFY settingsDraftPathChanged)
    Q_PROPERTY(int instanceNumber READ instanceNumber NOTIFY instanceNumberChanged)
    Q_PROPERTY(QString networkStatus READ networkStatus NOTIFY networkStatusChanged)
    Q_PROPERTY(bool developerEnabled READ developerEnabled NOTIFY developerEnabledChanged)
    Q_PROPERTY(QString resourcePaths READ resourcePaths NOTIFY resourcePathsChanged)
    Q_PROPERTY(QString transferName READ transferName NOTIFY transferChanged)
    Q_PROPERTY(QString transferSession READ transferSession NOTIFY transferChanged)
    Q_PROPERTY(QString transferPeer READ transferPeer NOTIFY transferChanged)
    Q_PROPERTY(QString transferState READ transferState NOTIFY transferChanged)
    Q_PROPERTY(QString transferDirection READ transferDirection NOTIFY transferChanged)
    Q_PROPERTY(QString transferPath READ transferPath NOTIFY transferChanged)
    Q_PROPERTY(QString offerSize READ offerSize NOTIFY transferChanged)
    Q_PROPERTY(QString transferBytes READ transferBytes NOTIFY transferChanged)
    Q_PROPERTY(double transferRatio READ transferRatio NOTIFY transferChanged)
    Q_PROPERTY(QString sendError READ sendError NOTIFY transferChanged)
    Q_PROPERTY(bool transferBusy READ transferBusy NOTIFY transferChanged)
    Q_PROPERTY(bool offerPending READ offerPending NOTIFY transferChanged)
    Q_PROPERTY(QString historyWarning READ historyWarning NOTIFY historyWarningChanged)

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
    // 返回当前进程的实例号
    int instanceNumber() const;
    // 返回监听状态及端口
    QString networkStatus() const;
    // 返回已保存的开发者开关
    bool developerEnabled() const;
    // 展示本实例的资源路径
    QString resourcePaths() const;
    // 返回设置页中的未保存路径
    QString settingsDraftPath() const;
    // 将设置页路径转换为目录选择器使用的地址
    QUrl settingsDraftFolder() const;
    // 打开设置时恢复已保存路径
    Q_INVOKABLE void beginSettings();
    // 修改设置页路径草稿
    Q_INVOKABLE void setSettingsDraftPath(const QString &path);
    // 从目录选择器更新路径草稿
    Q_INVOKABLE void setSettingsDraftFolder(const QUrl &folder);
    // 保存设置，失败时返回错误文字
    Q_INVOKABLE QString saveDeveloperEnabled(bool enabled);
    // 保存接收路径与开发者开关
    Q_INVOKABLE QString saveSettings(bool enabled, const QString &path);
    // 启动下一个编号的隔离实例
    Q_INVOKABLE QString launchDeveloperInstance();
    // 向数字地址发起连接，结果通过信号返回
    Q_INVOKABLE void connectToPeer(const QString &address, int port);
    // 返回当前或最近一笔任务的文件名
    QString transferName() const;
    // 返回当前会话标识
    QString transferSession() const;
    // 返回对端名称或地址
    QString transferPeer() const;
    // 返回当前任务状态文字
    QString transferState() const;
    // 返回任务方向
    QString transferDirection() const;
    // 返回接收成功后的保存路径
    QString transferPath() const;
    // 返回待确认文件大小
    QString offerSize() const;
    // 返回处理字节与总字节文字
    QString transferBytes() const;
    // 返回展示用进度比例
    double transferRatio() const;
    // 返回最近一次发送输入错误
    QString sendError() const;
    // 返回当前是否占用一笔任务
    bool transferBusy() const;
    // 空闲时关闭准入并允许退出
    Q_INVOKABLE bool beginCloseIfIdle();
    // 确认退出时关闭准入
    Q_INVOKABLE void beginClose();
    // 返回是否等待接收方决定
    bool offerPending() const;
    // 向指定端点发送所选的本地文件
    Q_INVOKABLE QString sendFile(const QString &address, int port, const QUrl &file);
    // 接受或拒绝当前接收请求
    Q_INVOKABLE void decideOffer(bool accept);
    // 取消当前任务，结果由业务线程通知
    Q_INVOKABLE void cancelTransfer();
    // 返回最近一次历史存储故障提示
    QString historyWarning() const;
    // 按会话标识异步查询历史
    Q_INVOKABLE void queryHistory(const QString &session);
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
    void settingsDraftPathChanged();
    void instanceNumberChanged();
    void networkStatusChanged();
    void developerEnabledChanged();
    void resourcePathsChanged();
    void transferChanged();
    void historyWarningChanged();
    void historyQueryResult(const QString &message);
    void peerConnectionResult(const QString &message);
    void developerLaunchResult(const QString &message);

private:
    friend class ControllerTransferProbe;
    // 从业务线程排队通知字节进度
    void postTransferProgress(const QString &session, quint64 processed, quint64 total);
    // 从业务线程排队通知传输终态
    void postTransferTerminal(const QString &session, const QString &path, quint64 processed,
                              quint64 total, bool saved, bool rejected, bool disconnected = false,
                              bool cancelled = false, bool timedOut = false);
    // 只由进程入口与 QML 单例工厂经 singleton() 构造
    explicit AppController(QObject *parent);

    // 创建 QML 引擎并加载主窗口，重复调用不做二次加载
    void initializeUi();

    int _instance{0};  // 启动时确定的实例编号
    bool _developerEnabled{false};  // 已保存的开关
    std::unique_ptr<InstanceConfig> _config{nullptr};  // 实例配置及路径
    std::unique_ptr<TransferHistory> _history{nullptr};  // 实例传输历史
    QString _historyWarning;  // 最近存储故障
    std::unique_ptr<TransferService> _transfer{nullptr};  // 单文件会话及网络线程
    QString _settingsDraftPath;  // 设置页未保存的接收路径
    TransferProgress _progress;  // 当前会话的字节与终态
    QString _transferName;  // 当前或最近任务文件名
    QString _transferSession;  // 当前或最近会话标识
    QString _transferPeer;  // 当前任务对端
    QString _transferState;  // 当前任务状态
    QString _transferDirection;  // 发送或接收方向
    QString _transferPath;  // 实际保存位置
    QString _offerSize;  // 待接收文件的大小
    QString _sendError;  // 发送入口的输入提示
    bool _transferBusy{false};  // 本端任务是否在途
    bool _offerPending{false};  // 是否等待接收确认
    std::unique_ptr<QQmlApplicationEngine> _engine{nullptr};   // QML 引擎，随控制器销毁
    std::unique_ptr<ReceiveDirectory> _receiveDirectory{nullptr};  // 接收路径持有者
    std::unique_ptr<ReceiveDesk> _receiveDesk{nullptr};        // 接收状态业务入口
};
