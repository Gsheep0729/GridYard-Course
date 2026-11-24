/**
* @file    test_instance_registry.cpp
* @version 1.1.0
* @date    2026-11-24
* @author  GridYard Team
* @brief   本机实例注册表读写与清理测试
*
* 用临时运行目录检查条目往返、损坏内容丢弃、三项身份存活判定、自身排除、
* 过期清理与请求文件读写，不依赖 Qt 与网络。
*/

#include "storage/InstanceRegistry.h"

#include <signal.h>
#include <sys/wait.h>
#include <unistd.h>

#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <thread>

// 失败时报告测试位置
#define CHECK(condition) do { if (!(condition)) { std::cerr << "检查失败：" << __LINE__ << '\n'; return 1; } } while (false)

namespace {

// 直接写原始内容，模拟外部损坏或旧版本残留
bool writeRaw(const std::filesystem::path &path, const std::string &content)
{
    std::ofstream out{path, std::ios::trunc};
    if (!out) return false;
    out << content;
    return static_cast<bool>(out);
}

}

int main()
{
    char root[] = "/tmp/gridyard-registry-XXXXXX";
    CHECK(mkdtemp(root) != nullptr);
    const std::filesystem::path runtime{root};
    InstanceRegistry registry{runtime};
    CHECK(registry.available());
    CHECK(registry.readAll().empty());
    CHECK(registry.instanceDirectory() == runtime / "GridYard" / "instances");
    CHECK(registry.requestDirectory() == runtime / "GridYard" / "requests");

    // 往返读写逐字段一致
    RegistryEntry entry;
    entry.instance = 3;
    entry.pid = 41207;
    entry.procStart = 18437211;
    entry.bootId = InstanceRegistry::currentBootId();
    entry.name = "instance-3";
    entry.port = 35130;
    entry.startedAt = 1764232800;
    CHECK(!entry.bootId.empty());
    CHECK(registry.writeEntry(entry));
    auto entries = registry.readAll();
    CHECK(entries.size() == 1);
    CHECK(entries[0].instance == 3);
    CHECK(entries[0].pid == 41207);
    CHECK(entries[0].procStart == 18437211);
    CHECK(entries[0].bootId == entry.bootId);
    CHECK(entries[0].name == "instance-3");
    CHECK(entries[0].port == 35130);
    CHECK(entries[0].startedAt == 1764232800);
    // 文件是单行固定键序，便于人工排查
    {
        std::ifstream file{registry.instanceDirectory() / "3.json"};
        std::string line;
        CHECK(static_cast<bool>(std::getline(file, line)));
        CHECK(line.starts_with("{\"instance\":3,\"pid\":41207,\"procStart\":18437211,\"bootId\":\""));
        CHECK(line.find("\"name\":\"instance-3\",\"port\":35130,\"startedAt\":1764232800}") != std::string::npos);
    }

    // 截断、类型错、多字段、键序打乱都整条丢弃
    const auto directory = registry.instanceDirectory();
    CHECK(writeRaw(directory / "4.json", "{\"instance\":4,\"pid\":"));
    CHECK(writeRaw(directory / "5.json",
                   "{\"instance\":5,\"pid\":\"12\",\"procStart\":1,\"bootId\":\"x\",\"name\":\"instance-5\",\"port\":35150,\"startedAt\":1}\n"));
    CHECK(writeRaw(directory / "6.json",
                   "{\"instance\":6,\"pid\":12,\"procStart\":1,\"bootId\":\"x\",\"name\":\"instance-6\",\"port\":35160,\"startedAt\":1,\"extra\":1}\n"));
    CHECK(writeRaw(directory / "7.json",
                   "{\"pid\":12,\"instance\":7,\"procStart\":1,\"bootId\":\"x\",\"name\":\"instance-7\",\"port\":35170,\"startedAt\":1}\n"));
    CHECK(registry.readAll().size() == 1);

    // 存活判定要求 pid、启动时刻、boot id 三者同时成立
    const pid_t child = ::fork();
    CHECK(child >= 0);
    if (child == 0) {
        // 子进程只等待被杀；限时闹钟兜住父进程中途失败留下的孤儿
        ::alarm(30);
        for (;;) std::this_thread::sleep_for(std::chrono::seconds{1});
    }
    const auto childStart = InstanceRegistry::processStart(static_cast<long>(child));
    CHECK(childStart != 0);
    RegistryEntry live;
    live.instance = 2;
    live.pid = static_cast<long>(child);
    live.procStart = childStart;
    live.bootId = InstanceRegistry::currentBootId();
    live.name = "instance-2";
    live.port = 35120;
    live.startedAt = 1764232800;
    CHECK(registry.writeEntry(live));
    CHECK(registry.isAlive(live));
    auto wrongStart = live;
    wrongStart.procStart = childStart + 1;
    CHECK(!registry.isAlive(wrongStart));
    auto wrongBoot = live;
    wrongBoot.bootId = "00000000-0000-0000-0000-000000000000";
    CHECK(!registry.isAlive(wrongBoot));
    auto wrongPid = live;
    wrongPid.pid = 999999;
    wrongPid.procStart = 1;
    CHECK(!registry.isAlive(wrongPid));
    // 自身进程一律排除
    RegistryEntry self;
    self.instance = 0;
    self.pid = InstanceRegistry::currentPid();
    self.procStart = InstanceRegistry::processStart(self.pid);
    self.bootId = InstanceRegistry::currentBootId();
    self.name = "default";
    self.port = 35100;
    CHECK(registry.writeEntry(self));
    CHECK(!registry.isAlive(self));

    // 清理只删过期条目，自身与存活条目保留
    CHECK(registry.pruneExpired() >= 4);
    bool selfKept = false;
    bool liveKept = false;
    for (const auto &item : registry.readAll()) {
        selfKept = selfKept || item.instance == 0;
        liveKept = liveKept || item.instance == 2;
    }
    CHECK(selfKept);
    CHECK(liveKept);
    CHECK(registry.readAll().size() == 2);

    ::kill(child, SIGKILL);
    CHECK(::waitpid(child, nullptr, 0) == child);
    // 子进程退出后条目在判定中变为过期
    CHECK(!registry.isAlive(live));
    CHECK(registry.pruneExpired() == 1);
    CHECK(registry.readAll().size() == 1);

    // 请求文件写入、读出与删除
    CHECK(registry.writeOpenRequest());
    auto requests = registry.readOpenRequests();
    CHECK(requests.size() == 1);
    CHECK(requests[0].pid == InstanceRegistry::currentPid());
    CHECK(requests[0].procStart == InstanceRegistry::processStart(requests[0].pid));
    CHECK(requests[0].bootId == InstanceRegistry::currentBootId());
    CHECK(requests[0].at > 0);
    CHECK(requests[0].path.filename().string().starts_with("open-"));
    CHECK(registry.removeOpenRequest(requests[0]));
    CHECK(registry.readOpenRequests().empty());
    // 损坏请求同样整条丢弃
    CHECK(writeRaw(registry.requestDirectory() / "open-1-1.json", "{\"pid\":"));
    CHECK(registry.readOpenRequests().empty());

    // 环境变量全缺时停用，写入失败
    CHECK(unsetenv("XDG_RUNTIME_DIR") == 0);
    CHECK(unsetenv("XDG_CACHE_HOME") == 0);
    CHECK(unsetenv("HOME") == 0);
    CHECK(InstanceRegistry::resolveRuntimeRoot().empty());
    InstanceRegistry disabled{};
    CHECK(!disabled.available());
    CHECK(!disabled.writeEntry(live));
    CHECK(!disabled.writeOpenRequest());
    CHECK(disabled.readAll().empty());
    CHECK(disabled.readOpenRequests().empty());
    CHECK(!disabled.removeEntry(2));

    std::filesystem::remove_all(runtime);
    return 0;
}
