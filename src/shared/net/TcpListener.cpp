/**
* @file    TcpListener.cpp
* @version 0.2.0
* @date    2026-11-12
* @author  GridYard Team
* @brief   事件反应器与 TCP 监听的生命周期
*
* 连接及其回调由网络线程持有，跨线程操作经事件循环派发。
*/

#include "TcpListener.h"

#include "core/net_reactor.h"
#include "core/tcp_server_core.h"
#include "core/tcp_socket_core.h"

#include <algorithm>
#include <condition_variable>
#include <deque>
#include <fstream>
#include <mutex>
#include <thread>
#include <unordered_map>
#include <vector>

struct TcpListener::Impl {
    gy::net::NetReactor reactor;  // 网络事件循环
    gy::net::TcpServerCore server{reactor};  // 本实例监听器
    std::vector<std::unique_ptr<gy::net::TcpSocketCore>> peers;  // 事件线程持有的连接
    std::string error;  // 启动失败说明
    std::filesystem::path logPath;  // 本实例日志
    std::unordered_map<PeerId, gy::net::TcpSocketCore *> sockets;  // 连接标识到套接字
    PeerId nextId{1};  // 下一个连接标识
    OpenCallback opened;  // 连接建立通知
    DataCallback data;  // 接收字节通知
    CloseCallback closed;  // 连接关闭通知
    WrittenCallback written;  // 写队列推进通知
    bool stopped{false};  // 已停止新的出站连接
    std::mutex logMutex;  // 保护待写日志
    std::condition_variable logReady;  // 唤醒日志线程
    std::deque<std::string> logQueue;  // 按顺序待写的连接记录
    bool logStopping{false};  // 日志线程停止标志
    std::thread logThread;  // 不占用网络事件线程的日志线程

    // 在网络线程登记连接并安装回调
    PeerId registerPeer(gy::net::TcpSocketCore *socket)
    {
        const auto id = nextId++;
        sockets.emplace(id, socket);
        socket->setReadCallback([this, socket, id] {
            auto bytes = socket->readAll();
            auto callback = data;
            if (callback) callback(id, std::move(bytes));
        });
        socket->setWrittenCallback([this, id](std::int64_t) {
            auto callback = written;
            if (callback) callback(id);
        });
        socket->setCloseCallback([this, socket, id](gy::net::SocketCloseReason) {
            sockets.erase(id);
            auto callback = closed;
            if (callback) callback(id);
            std::erase_if(peers, [socket](const auto &peer) { return peer.get() == socket; });
            log("TCP 连接已关闭");
        });
        return id;
    }

    // 在事件线程排队连接状态
    void log(const char *message)
    {
        if (logPath.empty()) return;
        {
            std::lock_guard lock{logMutex};
            logQueue.emplace_back(message);
        }
        logReady.notify_one();
    }

    // 在独立线程按顺序写出连接记录
    void writeLogs()
    {
        for (;;) {
            std::string message;
            {
                std::unique_lock lock{logMutex};
                logReady.wait(lock, [this] { return logStopping || !logQueue.empty(); });
                if (logQueue.empty() && logStopping) return;
                message = std::move(logQueue.front());
                logQueue.pop_front();
            }
            std::error_code ec;
            std::filesystem::create_directories(logPath.parent_path(), ec);
            std::ofstream out{logPath, std::ios::app};
            out << message << '\n';
        }
    }

    // 接管连接并通知业务层
    void accept(int descriptor, const std::string &address)
    {
        auto peer = std::make_unique<gy::net::TcpSocketCore>(reactor);
        auto *socket = peer.get();
        if (socket->adopt(descriptor)) {
            const auto id = registerPeer(socket);
            peers.push_back(std::move(peer));
            log("TCP 连接已建立");
            auto callback = opened;
            if (callback) callback(id, address, false);
        }
    }
};

// 构造监听器后启动其事件线程
TcpListener::TcpListener(std::uint16_t port, std::filesystem::path logPath)
    : _impl{std::make_unique<Impl>()}
{
    _impl->logPath = std::move(logPath);
    if (!_impl->logPath.empty()) _impl->logThread = std::thread([impl = _impl.get()] { impl->writeLogs(); });
    _impl->server.setConnectionCallback([impl = _impl.get()](int descriptor, const std::string &address) {
        impl->accept(descriptor, address);
    });
    if (!_impl->server.listen(port, false)) {
        _impl->error = _impl->server.errorString();
        return;
    }
    _impl->reactor.start();
}

// 先关闭监听与连接，再等待事件线程排空并退出
TcpListener::~TcpListener()
{
    _impl->server.close();
    if (_impl->reactor.isRunning()) {
        _impl->reactor.dispatchSync([impl = _impl.get()] {
            for (auto &peer : impl->peers) {
                peer->setCloseCallback({});
                peer->abort();
            }
        });
        _impl->reactor.stop();
        _impl->peers.clear();
    }
    if (_impl->logThread.joinable()) {
        {
            std::lock_guard lock{_impl->logMutex};
            _impl->logStopping = true;
        }
        _impl->logReady.notify_one();
        _impl->logThread.join();
    }
}

// 从事件线程创建出站连接并汇报结果
void TcpListener::connectToHost(const std::string &address, std::uint16_t port,
                                std::function<void(const std::string &)> callback, bool notifyOpen,
                                OpenCallback opened)
{
    if (!_impl->reactor.isRunning()) {
        if (callback) callback("网络未启动");
        return;
    }
    _impl->reactor.dispatchSync([impl = _impl.get(), address, port, notifyOpen, callback = std::move(callback),
                                 opened = std::move(opened)]() mutable {
        if (impl->stopped) {
            if (callback) callback("网络已停止");
            return;
        }
        auto peer = std::make_unique<gy::net::TcpSocketCore>(impl->reactor);
        auto *socket = peer.get();
        const auto id = impl->registerPeer(socket);
        impl->peers.push_back(std::move(peer));
        socket->connectToHost(address, port, [impl, socket, id, address, notifyOpen, callback = std::move(callback),
                                              opened = std::move(opened)](const std::string &error) {
            if (error.empty()) {
                impl->log("TCP 连接已建立");
                auto onOpened = opened ? opened : impl->opened;
                if (notifyOpen && onOpened) onOpened(id, address, true);
                if (!notifyOpen) {
                    impl->reactor.scheduleAfter(0, [impl, id] {
                        const auto it = impl->sockets.find(id);
                        if (it != impl->sockets.end()) it->second->abort();
                    });
                }
            } else {
                impl->log(("TCP 连接失败：" + error).c_str());
            }
            if (callback) callback(error);
            if (!error.empty()) {
                impl->sockets.erase(id);
                std::erase_if(impl->peers, [socket](const auto &item) { return item.get() == socket; });
            }
        });
    });
}

// 在事件线程替换业务通知回调
void TcpListener::setCallbacks(OpenCallback opened, DataCallback data, CloseCallback closed, WrittenCallback written)
{
    _impl->reactor.dispatchSync([impl = _impl.get(), opened = std::move(opened), data = std::move(data),
                                closed = std::move(closed), written = std::move(written)]() mutable {
        impl->opened = std::move(opened);
        impl->data = std::move(data);
        impl->closed = std::move(closed);
        impl->written = std::move(written);
    });
}

// 在所属线程关闭所有连接并停止新连接
void TcpListener::stopConnections()
{
    _impl->server.close();
    _impl->reactor.dispatchSync([impl = _impl.get()] {
        impl->stopped = true;
        impl->opened = {};
        impl->data = {};
        impl->closed = {};
        impl->written = {};
        for (auto &peer : impl->peers) {
            peer->setCloseCallback({});
            peer->abort();
        }
        impl->sockets.clear();
    });
}

// 返回启动时确定的端口
std::uint16_t TcpListener::port() const { return _impl->server.serverPort(); }

// 只在整个数据块可放入队列时写入
bool TcpListener::write(PeerId peer, const std::vector<std::uint8_t> &bytes, bool reserveControl)
{
    constexpr std::size_t maximum = 16 * 1024 * 1024;
    constexpr std::size_t reserve = 64 * 1024;
    const std::size_t limit = reserveControl ? maximum - reserve : maximum;
    if (bytes.size() > limit || !_impl->reactor.isRunning()) return false;
    bool accepted = false;
    _impl->reactor.dispatchSync([impl = _impl.get(), peer, &bytes, &accepted, limit] {
        const auto it = impl->sockets.find(peer);
        if (it == impl->sockets.end() || !it->second->isConnected()) return;
        const auto pending = static_cast<std::size_t>(it->second->bytesToWrite());
        if (pending > limit - bytes.size()) return;
        it->second->write(bytes);
        accepted = true;
    });
    return accepted;
}

// 在网络线程调整读操作的背压
void TcpListener::setReadPaused(PeerId peer, bool paused)
{
    _impl->reactor.dispatchSync([impl = _impl.get(), peer, paused] {
        const auto it = impl->sockets.find(peer);
        if (it != impl->sockets.end()) it->second->setReadPaused(paused);
    });
}

// 延后关闭避免在读写回调栈中销毁套接字
void TcpListener::closePeer(PeerId peer)
{
    if (!_impl->reactor.isRunning()) return;
    _impl->reactor.scheduleAfter(0, [impl = _impl.get(), peer] {
        const auto it = impl->sockets.find(peer);
        if (it != impl->sockets.end()) it->second->abort();
    });
}

// 排空队列后在事件线程关闭连接
void TcpListener::finishPeer(PeerId peer)
{
    if (!_impl->reactor.isRunning()) return;
    _impl->reactor.scheduleAfter(0, [impl = _impl.get(), peer] {
        const auto it = impl->sockets.find(peer);
        if (it != impl->sockets.end()) it->second->disconnectFromHost();
    });
}

// 将会话状态操作串行放入网络线程
void TcpListener::dispatch(std::function<void()> task)
{
    _impl->reactor.dispatchSync(std::move(task));
}

// 返回绑定失败的系统说明
const std::string &TcpListener::error() const
{
    return _impl->error;
}
