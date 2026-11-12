/**
* @file    TcpListener.cpp
* @version 0.2.0
* @date    2026-11-12
* @author  GridYard Team
* @brief   事件反应器与 TCP 监听的生命周期
*
* 连接只用于建立和关闭，业务协议留给后续版本。
*/

#include "TcpListener.h"

#include "core/net_reactor.h"
#include "core/tcp_server_core.h"
#include "core/tcp_socket_core.h"

#include <algorithm>
#include <fstream>
#include <vector>

struct TcpListener::Impl {
    gy::net::NetReactor reactor;  // 网络事件循环
    gy::net::TcpServerCore server{reactor};  // 本实例监听器
    std::vector<std::unique_ptr<gy::net::TcpSocketCore>> peers;  // 事件线程持有的连接
    std::string error;  // 启动失败说明
    std::filesystem::path logPath;  // 本实例日志

    // 在事件线程追加连接状态
    void log(const char *message)
    {
        if (logPath.empty()) return;
        std::error_code ec;
        std::filesystem::create_directories(logPath.parent_path(), ec);
        std::ofstream out{logPath, std::ios::app};
        out << message << '\n';
    }

    // 接管连接并消费本阶段不处理的数据
    void accept(int descriptor)
    {
        auto peer = std::make_unique<gy::net::TcpSocketCore>(reactor);
        auto *socket = peer.get();
        socket->setReadCallback([socket] { socket->readAll(); });
        socket->setCloseCallback([this, socket](gy::net::SocketCloseReason) {
            std::erase_if(peers, [socket](const auto &peer) { return peer.get() == socket; });
            log("TCP 连接已关闭");
        });
        if (socket->adopt(descriptor)) {
            peers.push_back(std::move(peer));
            log("TCP 连接已建立");
        }
    }
};

// 构造监听器后启动其事件线程
TcpListener::TcpListener(std::uint16_t port, std::filesystem::path logPath)
    : _impl{std::make_unique<Impl>()}
{
    _impl->logPath = std::move(logPath);
    _impl->server.setConnectionCallback([impl = _impl.get()](int descriptor, const std::string &) {
        impl->accept(descriptor);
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
}

// 从事件线程创建出站连接并汇报结果
void TcpListener::connectToHost(const std::string &address, std::uint16_t port,
                                std::function<void(const std::string &)> callback)
{
    if (!_impl->reactor.isRunning()) {
        if (callback) callback("网络未启动");
        return;
    }
    _impl->reactor.dispatchSync([impl = _impl.get(), address, port, callback = std::move(callback)]() mutable {
        auto peer = std::make_unique<gy::net::TcpSocketCore>(impl->reactor);
        auto *socket = peer.get();
        socket->setReadCallback([socket] { socket->readAll(); });
        socket->setCloseCallback([impl, socket](gy::net::SocketCloseReason) {
            std::erase_if(impl->peers, [socket](const auto &item) { return item.get() == socket; });
            impl->log("TCP 连接已关闭");
        });
        impl->peers.push_back(std::move(peer));
        socket->connectToHost(address, port, [impl, socket, callback = std::move(callback)](const std::string &error) {
            if (error.empty()) {
                impl->log("TCP 连接已建立");
            } else {
                impl->log(("TCP 连接失败：" + error).c_str());
            }
            if (callback) callback(error);
            if (!error.empty()) {
                std::erase_if(impl->peers, [socket](const auto &item) { return item.get() == socket; });
            }
        });
    });
}

// 返回绑定失败的系统说明
const std::string &TcpListener::error() const
{
    return _impl->error;
}
