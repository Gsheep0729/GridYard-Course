/**
* @file    test_instance_store.cpp
* @version 1.1.0
* @date    2026-11-24
* @author  GridYard Team
* @brief   实例数据枚举与两级清理测试
*
* 在隔离主目录下造出 0、1、3 三套数据，检查枚举口径、文件数与最后使用时间，
* 并确认清缓存不动接收目录、删除实例只移除已确认的专属目录。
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

// 在独立目录中核对实例枚举和两级清理边界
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
    using Cleanup = InstanceStore::Cleanup;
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
    CHECK(store.clearCache(1) == Cleanup::Removed);
    const InstanceConfig first{1};
    CHECK(!std::filesystem::exists(first.databasePath()));
    CHECK(!std::filesystem::exists(first.databasePath().string() + "-wal"));
    CHECK(!std::filesystem::exists(first.logPath()));
    CHECK(!std::filesystem::exists(first.configPath()));
    CHECK(std::filesystem::exists(first.receivePath() / "one.txt"));
    CHECK(std::filesystem::exists(first.receivePath() / "two.txt"));
    CHECK(store.clearCache(1) == Cleanup::Empty);  // 已无可删内容
    // 其他编号不受影响
    CHECK(std::filesystem::exists(home / "GridYard" / "instance-3" / "document" / "three.txt"));
    CHECK(std::filesystem::exists(InstanceConfig{3}.databasePath()));
    CHECK(std::filesystem::exists(home / "GridYard" / "document" / "zero.txt"));

    // 经确认的独占默认目录连同里面的两个普通文件一起移除
    CHECK(store.removableDirectory(1) == first.receivePath());
    CHECK(store.removeAll(1, first.receivePath()) == Cleanup::Removed);
    CHECK(!std::filesystem::exists(first.receivePath()));
    CHECK(std::filesystem::exists(home / "GridYard" / "instance-3" / "document" / "three.txt"));

    // 不存在或越界的编号返回失败但不抛异常
    CHECK(store.clearCache(7) == Cleanup::Empty);
    CHECK(store.removeAll(7, {}) == Cleanup::Empty);
    CHECK(store.clearCache(12) == Cleanup::Failed);
    CHECK(store.removeAll(-1, {}) == Cleanup::Failed);

    // 枚举会随数据消失而减少，0 号接收目录仍在时保留
    const auto remaining = store.list(InstanceConfig{0});
    CHECK(remaining.size() == 2);
    CHECK(remaining[0].instance == 0);
    CHECK(remaining[1].instance == 3);

    // 共享目录先清掉一方的设置，再删另一方也不能误删接收文件
    InstanceConfig fourth{4};
    const auto shared = InstanceConfig{3}.receivePath();
    const auto alias = home / "alias";
    std::filesystem::create_directory_symlink(shared, alias);
    CHECK(fourth.saveSettings(false, alias / "."));
    CHECK(store.removableDirectory(3).empty());
    CHECK(store.removeAll(3, shared) == Cleanup::Failed);
    CHECK(std::filesystem::exists(InstanceConfig{3}.databasePath()));
    CHECK(store.clearCache(4) == Cleanup::Removed);
    CHECK(store.removableDirectory(3).empty());
    CHECK(store.removeAll(3, {}) == Cleanup::Removed);
    CHECK(std::filesystem::exists(shared / "three.txt"));
    CHECK(std::filesystem::is_symlink(alias));

    // 自定义目录和设置旁边的其他文件都不属于程序缓存
    InstanceConfig fifth{5};
    const auto custom = home / "personal";
    makeFile(custom / "other.txt", "keep");
    makeFile(custom / "nested" / "child.txt");
    makeFile(fifth.configPath().parent_path() / "keep.txt", "manual");
    CHECK(fifth.saveSettings(true, custom));
    CHECK(store.removableDirectory(5).empty());
    CHECK(store.removeAll(5, custom) == Cleanup::Failed);
    CHECK(store.removeAll(5, {}) == Cleanup::Removed);
    CHECK(store.removeAll(5, {}) == Cleanup::Empty);
    CHECK(!std::filesystem::exists(fifth.configPath()));
    CHECK(std::filesystem::file_size(custom / "other.txt") == 4);
    CHECK(std::filesystem::file_size(fifth.configPath().parent_path() / "keep.txt") == 6);
    CHECK(std::filesystem::exists(custom / "nested" / "child.txt"));

    // 即使指定其他编号的默认目录或下级目录，删除确认也不得扩大已有范围
    InstanceConfig sixth{6};
    const auto zero = InstanceConfig{0}.receivePath();
    CHECK(sixth.saveSettings(false, zero / "folder"));
    CHECK(store.removableDirectory(0).empty());
    CHECK(store.removeAll(6, {}) == Cleanup::Removed);
    CHECK(store.removableDirectory(0).empty());
    CHECK(std::filesystem::exists(zero / "zero.txt"));
    CHECK(sixth.saveSettings(false, zero));
    CHECK(store.removeAll(6, {}) == Cleanup::Removed);
    CHECK(std::filesystem::exists(zero / "zero.txt"));

    // 改回自己的目录也不能抹掉曾经共享的事实
    const auto second = InstanceConfig{2}.receivePath();
    makeFile(second / "shared.txt");
    const auto alias2 = home / "alias2";
    std::filesystem::create_directory_symlink(second, alias2);
    CHECK(fourth.saveSettings(true, alias2 / "."));
    CHECK(fourth.saveSettings(true, fourth.defaultReceivePath()));
    CHECK(store.removableDirectory(2).empty());
    CHECK(store.removeAll(2, second) == Cleanup::Failed);
    CHECK(std::filesystem::exists(second / "shared.txt"));

    // 目录链接、非普通文件、配置读取失败都须保留，已删一项不算整组成功
    InstanceConfig seventh{7};
    makeInstance(7);
    std::filesystem::create_directories(seventh.receivePath().parent_path());
    std::filesystem::create_directory_symlink(custom, seventh.receivePath());
    CHECK(store.removableDirectory(7).empty());
    CHECK(store.removeAll(7, {}) == Cleanup::Removed);
    CHECK(std::filesystem::is_symlink(seventh.receivePath()));
    CHECK(std::filesystem::exists(custom / "other.txt"));
    InstanceConfig eighth{8};
    makeInstance(8);
    makeFile(eighth.receivePath() / "inside.txt");
    std::filesystem::create_hard_link(custom / "other.txt", eighth.receivePath() / "hard-link");
    CHECK(store.removableDirectory(8).empty());
    std::filesystem::remove(eighth.receivePath() / "hard-link");
    std::filesystem::create_symlink(custom / "other.txt", eighth.receivePath() / "link");
    CHECK(store.removableDirectory(8).empty());
    std::filesystem::create_directory(eighth.databasePath().string() + "-wal");
    CHECK(store.clearCache(8) == Cleanup::Failed);
    CHECK(std::filesystem::exists(eighth.databasePath()));
    CHECK(std::filesystem::exists(eighth.configPath()));
    CHECK(std::filesystem::is_symlink(eighth.receivePath() / "link"));
    InstanceConfig ninth{9};
    makeInstance(9);
    makeFile(ninth.configPath(), "receive=relative\n");
    CHECK(store.clearCache(9) == Cleanup::Failed);
    CHECK(std::filesystem::exists(ninth.configPath()));
    CHECK(std::filesystem::exists(ninth.logPath()));

    std::filesystem::remove_all(home);
    return 0;
}
