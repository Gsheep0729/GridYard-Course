/**
* @file    test_instance_store.cpp
* @version 1.1.0
* @date    2026-11-24
* @author  GridYard Team
* @brief   实例数据枚举与两级清理测试
*
* 在隔离主目录下造出 0、1、3 三套数据，检查枚举口径、文件数与最后使用时间，
* 并确认清缓存不动接收目录、删实例移除整棵树。
*/

#include "storage/InstanceConfig.h"
#include "storage/InstanceStore.h"

#include <unistd.h>

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>

// 失败时报告测试位置
#define CHECK(condition) do { if (!(condition)) { std::cerr << "检查失败：" << __LINE__ << '\n'; return 1; } } while (false)

namespace {

// 造一个非空文件，模拟已收到的文件
void makeFile(const std::filesystem::path &path, const std::string &content = "data")
{
    std::error_code error;
    std::filesystem::create_directories(path.parent_path(), error);
    std::ofstream out{path, std::ios::trunc};
    out << content;
}

// 造出某编号的库、配置与日志，接收目录另造
void makeInstance(int instance)
{
    const InstanceConfig config{instance};
    makeFile(config.databasePath());
    makeFile(config.configPath(), "developer=0\n");
    makeFile(config.logPath());
}

}

int main()
{
    char root[] = "/tmp/gridyard-store-XXXXXX";
    CHECK(mkdtemp(root) != nullptr);
    CHECK(setenv("HOME", root, 1) == 0);
    CHECK(setenv("XDG_CONFIG_HOME", (std::string(root) + "/config").c_str(), 1) == 0);
    CHECK(setenv("XDG_DATA_HOME", (std::string(root) + "/data").c_str(), 1) == 0);
    CHECK(setenv("XDG_STATE_HOME", (std::string(root) + "/state").c_str(), 1) == 0);

    const auto home = std::filesystem::path{root};
    // 0 号接收目录在 ~/GridYard/document，与 1 至 9 不同层
    makeFile(home / "GridYard" / "document" / "zero.txt");
    makeFile(home / "GridYard" / "instance-1" / "document" / "one.txt");
    makeFile(home / "GridYard" / "instance-1" / "document" / "two.txt");
    makeFile(home / "GridYard" / "instance-3" / "document" / "three.txt");
    makeInstance(1);
    makeInstance(3);

    const InstanceStore store;
    const auto summaries = store.list(InstanceConfig{0});
    CHECK(summaries.size() == 3);
    CHECK(summaries[0].instance == 0);
    CHECK(summaries[1].instance == 1);
    CHECK(summaries[2].instance == 3);
    CHECK(summaries[0].fileCount == 1);
    CHECK(summaries[1].fileCount == 2);
    CHECK(summaries[2].fileCount == 1);
    CHECK(summaries[1].port == 35110);
    CHECK(summaries[1].name == "instance-1");
    CHECK(summaries[1].hasData);
    CHECK(summaries[1].lastUsedAt > 0);

    // 清缓存：库、日志、配置都没了，接收目录里的文件一个不少
    CHECK(store.clearCache(1));
    const InstanceConfig first{1};
    CHECK(!std::filesystem::exists(first.databasePath()));
    CHECK(!std::filesystem::exists(first.databasePath().string() + "-wal"));
    CHECK(!std::filesystem::exists(first.logPath()));
    CHECK(!std::filesystem::exists(first.configPath()));
    CHECK(std::filesystem::exists(first.receivePath() / "one.txt"));
    CHECK(std::filesystem::exists(first.receivePath() / "two.txt"));
    CHECK(store.clearCache(1) == false);  // 已无可删内容
    // 其他编号不受影响
    CHECK(std::filesystem::exists(home / "GridYard" / "instance-3" / "document" / "three.txt"));
    CHECK(std::filesystem::exists(InstanceConfig{3}.databasePath()));
    CHECK(std::filesystem::exists(home / "GridYard" / "document" / "zero.txt"));

    // 删实例：接收目录整棵树一起移除
    CHECK(store.removeAll(1));
    CHECK(!std::filesystem::exists(first.receivePath()));
    CHECK(std::filesystem::exists(home / "GridYard" / "instance-3" / "document" / "three.txt"));

    // 不存在或越界的编号返回失败但不抛异常
    CHECK(store.clearCache(7) == false);
    CHECK(store.removeAll(7) == false);
    CHECK(store.clearCache(12) == false);
    CHECK(store.removeAll(-1) == false);

    // 枚举会随数据消失而减少，0 号接收目录仍在时保留
    const auto remaining = store.list(InstanceConfig{0});
    CHECK(remaining.size() == 2);
    CHECK(remaining[0].instance == 0);
    CHECK(remaining[1].instance == 3);

    std::filesystem::remove_all(home);
    return 0;
}
