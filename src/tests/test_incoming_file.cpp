/**
* @file    test_incoming_file.cpp
* @version 0.2.1
* @date    2026-11-14
* @author  GridYard Team
* @brief   单文件临时存储的隔离目录测试
*
* 验证大小和偏移约束、同名避让、错误清理及零字节发布。
*/

#include "storage/IncomingFile.h"

#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <string>
#include <vector>

#define CHECK(condition) do { if (!(condition)) { std::cerr << "检查失败：" << __LINE__ << '\n'; return 1; } } while (false)

// 在隔离目录中检查接收结果和失败后的文件状态
int main()
{
    char pattern[] = "/tmp/gridyard-incoming-XXXXXX";
    CHECK(::mkdtemp(pattern) != nullptr);
    const std::filesystem::path root{pattern};
    const std::vector<std::uint8_t> data{'n', 'e', 'w'};
    const std::string digest = "11507a0e2f5e69d5dfa40a62a1bd7b6ee57e6bcd85c67c9b8431b36fff21c437";
    const std::string emptyDigest = "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855";
    {
        std::ofstream old{root / "file.txt"};
        old << "old";
        CHECK(old.good());
    }
    {
        IncomingFile file{root, "file.txt", data.size(), digest};
        CHECK(file.ready());
        CHECK(file.append(0, std::span{data}.first(1)));
        CHECK(file.append(1, std::span{data}.subspan(1)));
        CHECK(file.publish() == root / "file (1).txt");
    }
    {
        std::ifstream old{root / "file.txt"};
        std::ifstream received{root / "file (1).txt"};
        CHECK(std::string(std::istreambuf_iterator<char>{old}, {}) == "old");
        CHECK(std::string(std::istreambuf_iterator<char>{received}, {}) == "new");
    }
    {
        IncomingFile empty{root, "empty", 0, emptyDigest};
        CHECK(empty.ready());
        CHECK(empty.append(0, {}));
        CHECK(empty.publish() == root / "empty");
        CHECK(std::filesystem::file_size(root / "empty") == 0);
    }
    {
        IncomingFile badOffset{root, "bad-offset", 3, digest};
        CHECK(!badOffset.append(1, data));
        CHECK(badOffset.publish().empty());
        IncomingFile tooLong{root, "too-long", 2, digest};
        CHECK(!tooLong.append(0, data));
        CHECK(tooLong.publish().empty());
        IncomingFile incomplete{root, "incomplete", 4, digest};
        CHECK(incomplete.append(0, data));
        CHECK(incomplete.publish().empty());
        IncomingFile mismatch{root, "mismatch", 3, emptyDigest};
        CHECK(mismatch.append(0, data));
        CHECK(mismatch.publish().empty());
        IncomingFile disconnected{root, "disconnected", 3, digest};
        CHECK(disconnected.append(0, data));
        IncomingFile failedPublish{root, std::string(4096, 'x'), 0, emptyDigest};
        CHECK(failedPublish.ready());
        CHECK(failedPublish.publish().empty());
        IncomingFile invalid{root, "../escape", 0, emptyDigest};
        CHECK(!invalid.ready());
        IncomingFile invalidDigest{root, "invalid-digest", 0, ""};
        CHECK(!invalidDigest.ready());
        IncomingFile nonHexDigest{root, "invalid-digest", 0, std::string(64, 'z')};
        CHECK(!nonHexDigest.ready());
    }
    CHECK(std::distance(std::filesystem::directory_iterator{root}, std::filesystem::directory_iterator{}) == 3);
    {
        IncomingFile unavailable{root / "missing", "file", 0, emptyDigest};
        CHECK(!unavailable.ready());
    }
    std::filesystem::remove_all(root);
    return 0;
}
