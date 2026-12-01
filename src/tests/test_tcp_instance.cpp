/**
* @file    test_tcp_instance.cpp
* @version 0.2.0
* @date    2026-11-12
* @author  GridYard Team
* @brief   TCP 关闭和实例配置隔离测试
*
* 使用本地临时路径与内核分配的端口检查监听、占用、连接和退出。
*/

#include "TcpListener.h"
#include "storage/InstanceConfig.h"
#include "support/poll_host.h"

#include <arpa/inet.h>
#include <sys/socket.h>
#include <unistd.h>

#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <future>
#include <iostream>
#include <string>

// 失败时报告测试位置
#define CHECK(condition) do { if (!(condition)) { std::cerr << "检查失败：" << __LINE__ << '\n'; return 1; } } while (false)

// 选择本地临时端口，关闭探测套接字后由被测监听器绑定
int main()
{
    char root[] = "/tmp/gridyard-instance-XXXXXX";
    CHECK(mkdtemp(root) != nullptr);
    CHECK(setenv("HOME", root, 1) == 0);
    CHECK(setenv("XDG_CONFIG_HOME", (std::string(root) + "/config").c_str(), 1) == 0);
    CHECK(setenv("XDG_DATA_HOME", (std::string(root) + "/data").c_str(), 1) == 0);
    CHECK(setenv("XDG_STATE_HOME", (std::string(root) + "/state").c_str(), 1) == 0);
    InstanceConfig first{1};
    InstanceConfig second{2};
    CHECK(first.configPath() != second.configPath());
    CHECK(first.logPath() != second.logPath());
    CHECK(first.receivePath() != second.receivePath());
    CHECK(first.databasePath() != second.databasePath());
    CHECK(first.developerEnabled());
    CHECK(first.saveDeveloperEnabled(true));
    CHECK(InstanceConfig{1}.developerEnabled());
    CHECK(second.developerEnabled());
    CHECK(first.saveDeveloperEnabled(false));
    CHECK(!InstanceConfig{1}.developerEnabled());
    const auto customReceive = std::filesystem::path{root} / "custom receive";
    CHECK(first.saveSettings(true, customReceive));
    CHECK(InstanceConfig{1}.receivePath() == customReceive);
    CHECK(InstanceConfig{1}.developerEnabled());
    // 保存后首行必须是显式值，读盘不再依赖缺省
    {
        std::ifstream file{first.configPath()};
        std::string line;
        CHECK(static_cast<bool>(std::getline(file, line)));
        CHECK(line == "developer=1");
    }
    CHECK(second.receivePath() != customReceive);
    CHECK(first.saveDeveloperEnabled(false));
    CHECK(InstanceConfig{1}.receivePath() == customReceive);
    CHECK(!InstanceConfig{1}.developerEnabled());
    {
        std::ifstream file{first.configPath()};
        std::string line;
        CHECK(static_cast<bool>(std::getline(file, line)));
        CHECK(line == "developer=0");
    }
    CHECK(!first.saveSettings(true, "relative"));
    CHECK(!first.saveSettings(true, std::filesystem::path{std::string(root) + "/bad\npath"}));
    CHECK(InstanceConfig{1}.receivePath() == customReceive);
    CHECK(!std::filesystem::exists(first.receivePath()));
    CHECK(!std::filesystem::exists(first.databasePath()));
    const auto blockedConfig = std::filesystem::path{root} / "blocked";
    {
        std::ofstream file{blockedConfig};
        file << "unchanged";
        CHECK(file.good());
    }
    CHECK(setenv("XDG_CONFIG_HOME", blockedConfig.c_str(), 1) == 0);
    InstanceConfig inaccessible{3};
    CHECK(!inaccessible.saveDeveloperEnabled(true));
    CHECK(!inaccessible.saveSettings(true, customReceive));
    CHECK(inaccessible.receivePath() != customReceive);
    CHECK(inaccessible.developerEnabled());
    {
        std::ifstream file{blockedConfig};
        std::string content;
        CHECK(static_cast<bool>(std::getline(file, content)));
        CHECK(content == "unchanged");
    }

    const int probe = socket(AF_INET, SOCK_STREAM, 0);
    CHECK(probe >= 0);
    sockaddr_in address{};
    address.sin_family = AF_INET;
    address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    CHECK(bind(probe, reinterpret_cast<sockaddr *>(&address), sizeof(address)) == 0);
    socklen_t size = sizeof(address);
    CHECK(getsockname(probe, reinterpret_cast<sockaddr *>(&address), &size) == 0);
    const auto port = ntohs(address.sin_port);
    close(probe);
    int connection = -1;
    std::promise<std::string> connected;
    auto connectionResult = connected.get_future();
    {
        TcpListener listener;
        CHECK(listener.listen(port));
        CHECK(listener.error().empty());
        PollHost host;
        host.add([&] { return listener.pollOnce(); });
        TcpListener occupied;
        CHECK(!occupied.listen(port));
        CHECK(!occupied.error().empty());
        connection = socket(AF_INET, SOCK_STREAM, 0);
        CHECK(connection >= 0);
        CHECK(connect(connection, reinterpret_cast<sockaddr *>(&address), sizeof(address)) == 0);
        listener.connectToHost("127.0.0.1", port, [&](const std::string &error) { connected.set_value(error); });
        CHECK(connectionResult.wait_for(std::chrono::seconds(5)) == std::future_status::ready);
        CHECK(connectionResult.get().empty());
    }
    close(connection);
    {
        TcpListener listener;
        CHECK(listener.listen(port));
        CHECK(listener.error().empty());
    }
    std::filesystem::remove_all(root);
    return 0;
}
