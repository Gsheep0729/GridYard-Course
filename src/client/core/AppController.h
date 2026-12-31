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

#include <QList>
#include <QObject>
#include <QSet>
#include <QString>
#include <QUrl>
#include <QVariant>
#include <QtQml/qqmlregistration.h>

#include "TransferProgress.h"

#include <functional>
#include <cstdint>
#include <memory>

class QQmlEngine;
class QJSEngine;
class QQmlApplicationEngine;
class QThread;
class QTimer;
class ReceiveDesk;
class ReceiveDirectory;
class StorageBroker;
class FileWorker;
class StorageWorker;
class TransferWorker;

class AppController : public QObject {
private:
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    Q_PROPERTY(QString applicationName READ applicationName NOTIFY applicationNameChanged)
    Q_PROPERTY(QString applicationVersion READ applicationVersion NOTIFY applicationVersionChanged)
    Q_PROPERTY(QString localDeviceName READ localDeviceName NOTIFY localDeviceNameChanged)
    Q_PROPERTY(QString localEndpointText READ localEndpointText NOTIFY localEndpointTextChanged)
    Q_PROPERTY(QVariantList devices READ devices NOTIFY devicesChanged)
    Q_PROPERTY(QVariantList localInstances READ localInstances NOTIFY localInstancesChanged)
    Q_PROPERTY(QVariantList instanceList READ instanceList NOTIFY instanceListChanged)
    Q_PROPERTY(bool cleanupPending READ cleanupPending NOTIFY cleanupPendingChanged)
    Q_PROPERTY(QString instanceLimitReason READ instanceLimitReason NOTIFY instanceLimitReasonChanged)
    Q_PROPERTY(QString selectedKey READ selectedKey NOTIFY selectionChanged)
    Q_PROPERTY(QString selectedName READ selectedName NOTIFY selectionChanged)
    Q_PROPERTY(QString selectedSubtitle READ selectedSubtitle NOTIFY selectionChanged)
    Q_PROPERTY(QString selectedStatus READ selectedStatus NOTIFY selectionChanged)
    Q_PROPERTY(bool selectionIsDevice READ selectionIsDevice NOTIFY selectionChanged)
    Q_PROPERTY(bool activeTaskReachable READ activeTaskReachable NOTIFY transferChanged)
    Q_PROPERTY(QString activeTaskLabel READ activeTaskLabel NOTIFY transferChanged)
    Q_PROPERTY(bool pendingFileReady READ pendingFileReady NOTIFY pendingChanged)
    Q_PROPERTY(QString pendingFileName READ pendingFileName NOTIFY pendingChanged)
    Q_PROPERTY(QString pendingTargetLabel READ pendingTargetLabel NOTIFY pendingChanged)
    Q_PROPERTY(QString pendingTargetKey READ pendingTargetKey NOTIFY pendingChanged)
    Q_PROPERTY(QString taskOwnerKey READ taskOwnerKey NOTIFY transferChanged)
    Q_PROPERTY(QString receiveRootPath READ receiveRootPath NOTIFY receiveRootPathChanged)
    Q_PROPERTY(QString receiveStatus READ receiveStatus NOTIFY receiveStatusChanged)
    Q_PROPERTY(QString settingsDraftPath READ settingsDraftPath NOTIFY settingsDraftPathChanged)
    Q_PROPERTY(QUrl settingsDraftFolder READ settingsDraftFolder NOTIFY settingsDraftPathChanged)
    Q_PROPERTY(bool settingsDraftDeveloper READ settingsDraftDeveloper NOTIFY settingsDraftDeveloperChanged)
    Q_PROPERTY(bool settingsModified READ settingsModified NOTIFY settingsModifiedChanged)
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
    Q_PROPERTY(QString transferPhase READ transferPhase NOTIFY transferChanged)
    Q_PROPERTY(QString transferTaskType READ transferTaskType NOTIFY transferChanged)
    Q_PROPERTY(bool transferBusy READ transferBusy NOTIFY transferChanged)
    Q_PROPERTY(quint64 currentOfferGeneration READ currentOfferGeneration NOTIFY currentOfferGenerationChanged)
    Q_PROPERTY(bool offerPending READ offerPending NOTIFY transferChanged)
    Q_PROPERTY(QString historyWarning READ historyWarning NOTIFY historyWarningChanged)
    Q_PROPERTY(int listenPort READ listenPort NOTIFY listenPortChanged)
    Q_PROPERTY(quint64 transferProcessed READ transferProcessed NOTIFY transferChanged)
    Q_PROPERTY(quint64 transferTotal READ transferTotal NOTIFY transferChanged)
    Q_PROPERTY(quint64 prepareProcessed READ prepareProcessed NOTIFY transferChanged)
    Q_PROPERTY(double prepareRatio READ prepareRatio NOTIFY transferChanged)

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
    // 本机名称，与发送侧自报名同一来源
    QString localDeviceName() const;
    // 本机实例身份与监听端口摘要
    QString localEndpointText() const;
    // 运行内手动添加的设备条目，供列表绑定
    QVariantList devices() const;
    // 注册表里存活的其他本机实例，独立于手动条目
    QVariantList localInstances() const;
    // 实例列表：存在数据的编号与运行中实例的并集
    QVariantList instanceList() const;
    // 编号耗尽或拉起失败的原因，设置页常驻展示
    QString instanceLimitReason() const;
    // 重新扫描实例数据目录并通知界面
    Q_INVOKABLE void refreshInstanceList();
    // 避免并行清库与变更接收路径
    bool cleanupPending() const;
    // 清空本实例缓存，可选连带清理已停止子实例
    Q_INVOKABLE QString clearCache(bool includeStopped);
    // 按编号重开实例，结果由轮询与后续提示体现
    Q_INVOKABLE QString reopenInstance(int instance);
    // 二次确认中列出将被删除的接收目录
    Q_INVOKABLE QString removableDirectory(int instance) const;
    // 按确认时的路径删除已停止实例的数据
    Q_INVOKABLE QString removeInstance(int instance, const QString &confirmedDirectory);
    // 用户在关窗确认里取消时作废重启，开关已落盘为关
    Q_INVOKABLE void cancelRestart();
    // 取走并清除重启标志，供进程入口在退出后重新拉起
    static bool takeRestartRequest();
    // 实际监听端口，监听失败时为零
    std::uint16_t boundPort() const;
    // 当前选中会话的键，空串表示未选择
    QString selectedKey() const;
    // 当前选中会话的标题
    QString selectedName() const;
    // 当前选中会话的副行说明
    QString selectedSubtitle() const;
    // 当前选中会话的状态词
    QString selectedStatus() const;
    // 当前选中项是否为设备条目
    bool selectionIsDevice() const;
    // 在途任务所属会话是否与当前选中不同
    bool activeTaskReachable() const;
    // 返回活动任务的入口文字
    QString activeTaskLabel() const;
    // 是否已暂存待发送文件
    bool pendingFileReady() const;
    // 暂存文件名
    QString pendingFileName() const;
    // 暂存文件的发送目标
    QString pendingTargetLabel() const;
    // 暂存文件冻结的目标会话键
    QString pendingTargetKey() const;
    // 当前或最近任务所属的会话键
    QString taskOwnerKey() const;
    // 按地址和端口添加设备，重复时定位原条目
    Q_INVOKABLE QString addDevice(const QString &address, int port);
    // 切换右侧会话
    Q_INVOKABLE void selectDevice(const QString &key);
    // 打开文件选择器前冻结当前设备端点
    Q_INVOKABLE bool beginPickFile();
    // 暂存选择器的文件，仍归属于冻结的端点
    Q_INVOKABLE QString setPendingFile(const QUrl &file);
    // 放弃暂存文件
    Q_INVOKABLE void cancelPendingFile();
    // 向冻结端点发送暂存文件
    Q_INVOKABLE QString sendPendingFile();
    // 回到当前或最近任务所属会话
    Q_INVOKABLE bool selectActiveTask();
    // 返回默认接收根路径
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
    // 返回设置页里的开发者开关草稿
    bool settingsDraftDeveloper() const;
    // 草稿与已保存值是否不同，驱动保存按钮与未保存提示
    bool settingsModified() const;
    // 打开设置时恢复已保存路径
    Q_INVOKABLE void beginSettings();
    // 修改设置页路径草稿
    Q_INVOKABLE void setSettingsDraftPath(const QString &path);
    // 从目录选择器更新路径草稿
    Q_INVOKABLE void setSettingsDraftFolder(const QUrl &folder);
    // 修改设置页开发者开关草稿
    Q_INVOKABLE void setSettingsDraftDeveloper(bool enabled);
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
    // 返回已处理字节数
    quint64 transferProcessed() const;
    // 返回声明总字节数
    quint64 transferTotal() const;
    // 返回发送前已校验字节数
    quint64 prepareProcessed() const;
    // 返回发送前校验进度比例
    double prepareRatio() const;
    // 返回本实例的监听端口
    int listenPort() const;
    // 返回最近一次发送输入错误
    QString sendError() const;
    // 返回任务阶段的稳定标识，供任务卡取色
    QString transferPhase() const;
    // 返回任务方向标识 send 或 receive
    QString transferTaskType() const;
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
    Q_INVOKABLE void decideOffer(bool accept, quint64 generation);
    // 当前弹窗展示的来件代次，0 表示该请求已失效
    quint64 currentOfferGeneration() const;
    // 取消当前任务，结果由会话线程通知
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
    void localDeviceNameChanged();
    void localEndpointTextChanged();
    void listenPortChanged();
    void devicesChanged();
    void localInstancesChanged();
    void instanceListChanged();
    void instanceLimitReasonChanged();
    void openRequestHandled();
    void selectionChanged();
    void pendingChanged();
    void receiveRootPathChanged();
    void receiveStatusChanged();
    void settingsDraftPathChanged();
    void settingsDraftDeveloperChanged();
    void settingsModifiedChanged();
    void instanceNumberChanged();
    void networkStatusChanged();
    void developerEnabledChanged();
    void resourcePathsChanged();
    void transferChanged();
    void historyWarningChanged();
    void historyQueryResult(const QString &message);
    void peerConnectionResult(const QString &message);
    // 发送准入结果（校验错误仍同步返回，准入结果由此通知）
    void sendAdmissionResult(bool accepted, const QString &message);
    // 接收决定是否生效
    void offerDecisionApplied(bool applied);
    // 当前接收请求代次变化，0 表示没有待确认请求
    void currentOfferGenerationChanged(quint64 generation);
    void developerLaunchResult(const QString &message);
    // 清理期间暂停重复操作，结果送回发起操作的窗口
    void cleanupPendingChanged();
    void cleanupFinished(int instance, const QString &message);

private:
    friend class ControllerTransferProbe;
    // 从会话线程排队通知字节进度
    void postTransferProgress(const QString &session, quint64 processed, quint64 total);
    // 从会话线程排队通知传输终态
    void postTransferTerminal(const QString &session, const QString &path, quint64 processed,
                              quint64 total, bool saved, bool rejected, bool disconnected = false,
                              bool cancelled = false, bool timedOut = false);
    // 只由进程入口与 QML 单例工厂经 singleton() 构造
    explicit AppController(QObject *parent);

    // 创建 QML 引擎并加载主窗口，重复调用不做二次加载
    void initializeUi();
    // 按地址与端口查找设备条目在列表中的下标，找不到返回 -1
    int deviceIndex(const QString &key) const;
    // 在手动条目与本机实例条目中查找，找不到返回空映射
    QVariantMap peerEntry(const QString &key) const;
    // 由地址与端口组合设备键，端口不同即不同条目
    static QString deviceKey(const QString &address, int port);
    // 重建选中会话的展示字段
    void refreshSelection();
    // 设备条目所在会话键，接收会话按文件会话标识生成
    static QString receiveKey(const QString &session);
    // 创建存储 Worker 与所属线程，并打开历史数据库
    void startStorage();
    // 创建文件 Worker 与所属线程，承载阻塞文件任务
    void startFileWorker();
    // 创建会话 Worker、完成启动握手并连接准入与任务信号
    void startTransfer();
    // 新的接收请求到达界面线程
    void onTransferOffer(quint64 generation, const QString &name, const QString &sender,
                         const QString &session, quint64 size);
    // 会话 Worker 的发送准备阶段到达界面线程
    void onTransferStage(const QString &session, int stage, quint64 processed, quint64 total);
    // 会话 Worker 的字节进度到达界面线程
    void onTransferProgress(const QString &session, quint64 processed, quint64 total);
    // 会话 Worker 的任务终态到达界面线程
    void onTransferTerminal(const QString &session, const QString &path, quint64 processed,
                            quint64 total, bool saved, bool rejected, bool disconnected,
                            bool cancelled, bool timedOut);
    // 发送准入结果回到界面线程
    void applySendAdmission(const QString &session, bool accepted, const QString &message);
    // 接收决定是否生效回到界面线程
    void applyOfferDecision(quint64 generation, bool applied);
    // 两秒一轮：清过期、同步本机实例、按需拉起、消费打开请求
    void pollInstances();
    // 把注册表里存活的其他实例同步为本机测试条目
    void syncLocalInstances();
    // 核对开关、实例状态、运行条件与重试次数后才允许自动拉起
    bool fixtureLaunchAllowed() const;
    // 闸门成立时派生一个 fixture 实例
    void maybeLaunchFixture();
    // 派生一个子实例，并通过回执轮询统一收尾
    QString spawnChild(const QStringList &extraArguments);
    // 拉起收尾：解除在途标志、保留常驻原因
    void finishChildLaunch(const QString &reason);
    // 保存与清库后同步路径、草稿和会话线程
    void syncSettings(bool enabled);
    // 清库或删除由存储线程持锁处理，负编号代表清空本机缓存
    QString queueCleanup(int instance, bool includeStopped, const QString &directory);
    // 只有清本实例缓存才需要重新读取配置并恢复准入
    void finishCleanup(int instance, const QString &message);
    // 关闭开发者模式时按注册表终止其他实例，不删数据
    void stopChildInstances();
    // 请求按正常关窗流程退出，由进程入口在返回后重启
    void requestRestart();

    int _instance{0};  // 启动时确定的实例编号
    QString _localDeviceName;  // 启动时解析的主机名
    bool _developerEnabled{false};  // 已保存的开关
    bool _fixture{false};  // 本进程是否为自动拉起的测试实例
    std::unique_ptr<StorageBroker> _storage{nullptr};  // 数据层代管者：配置、注册表与实例目录
    std::unique_ptr<QThread> _storageThread{nullptr};  // 存储 Worker 的事件循环线程
    StorageWorker *_storageWorker{nullptr};  // 历史读写 Worker，由 finished→deleteLater 回收
    std::unique_ptr<QThread> _fileThread{nullptr};  // 文件 Worker 的事件循环线程
    FileWorker *_fileWorker{nullptr};  // 阻塞文件任务 Worker，由 finished→deleteLater 回收
    QString _storageWarning;  // 最近存储故障
    std::unique_ptr<QThread> _transferThread{nullptr};  // 会话与网络 Worker 的事件循环线程
    TransferWorker *_transferWorker{nullptr};  // 单文件会话与网络 Worker，由 finished→deleteLater 回收
    quint16 _boundPort{0};  // 启动握手得到的实际监听端口
    QString _networkError;  // 启动握手或监听失败说明
    quint64 _currentOfferGeneration{0};  // 界面缓存的有效接收请求代次
    bool _closing{false};  // 已请求关闭新任务准入
    QString _settingsDraftPath;  // 设置页未保存的接收路径
    bool _settingsDraftDeveloper{false};  // 设置页未保存的开发者开关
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
    quint64 _prepareProcessed{0};  // 发送前已校验字节数
    quint64 _prepareTotal{0};  // 发送前文件总字节数
    int _sendStageRank{0};  // 发送阶段序号：0 准备、1 连接、2 等待确认、3 传输中
    QVariantList _devices;  // 运行内手动添加的设备条目
    QVariantList _localInstances;  // 注册表同步的本机实例条目
    QVariantList _instanceList;  // 实例管理弹窗的数据快照
    QString _instanceLimitReason;  // 编号耗尽或拉起失败的原因
    bool _cleanupPending{false};  // 清理结果回到界面之前禁止重复排队
    bool _stoppingChildren{false};  // 关闭开发者模式后等待子实例退出
    bool _launchPending{false};  // 是否有一次拉起在途
    bool _launchIsFixture{false};  // 在途拉起是否来自自动拉起
    int _fixtureFailures{0};  // 本次运行自动拉起的连续失败次数
    QSet<QString> _handledRequests;  // 已响应但尚未删除的请求文件
    std::function<bool(const QStringList &)> _childLauncher;  // 子实例派发，留作测试注入
    QString _selectedKey;  // 当前选中会话键
    QString _taskOwnerKey;  // 当前或最近任务所属会话键
    QString _pendingSendSession;  // 当前暂存文件正在等待的发送准入结果
    QString _pendingPath;  // 暂存待发送文件路径
    QString _pendingKey;  // 暂存文件冻结的目标会话键
    int _pendingPort{0};  // 暂存文件冻结的目标端口
    QString _pendingAddress;  // 暂存文件冻结的目标地址
    QString _receivePeerName;  // 本次接收的自报来源
    std::unique_ptr<QQmlApplicationEngine> _engine{nullptr};   // QML 引擎，随控制器销毁
    std::unique_ptr<ReceiveDirectory> _receiveDirectory{nullptr};  // 接收路径持有者
    std::unique_ptr<ReceiveDesk> _receiveDesk{nullptr};        // 接收状态业务入口
    QTimer *_pollTimer{nullptr};  // 两秒轮询定时器，父对象为控制器
};
