/**
* @file    test_receive_session.cpp
* @version 0.2.1
* @date    2026-11-14
* @author  GridYard Team
* @brief   单文件接收会话测试
*
* 在隔离目录检查用户决定、数据约束、保存回执及断连清理。
*/

#include "ReceiveSession.h"
#include "codec/data_chunk_codec_core.h"
#include "codec/transfer_req_encoder.h"

#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <span>
#include <string>
#include <vector>

#define CHECK(condition) do { if (!(condition)) { std::cerr << "检查失败：" << __LINE__ << '\n'; return 1; } } while (false)

// 生成带指定内容摘要的请求
std::string makeRequest(std::int64_t size, const std::u16string &digest)
{
    gy::core::TransferReqDto request;
    request.sessionId = u"session-1";
    request.senderDeviceId = u"device";
    request.senderName = u"sender";
    request.rootName = u"file.txt";
    request.totalFiles = 1;
    request.totalBytes = size;
    request.protocolVersion = 0x100;
    request.files.push_back({0, u"file.txt", size, digest});
    return gy::core::TransferReqEncoder::encode(request).bytes;
}

// 生成包含块头与数据的载荷
std::vector<std::uint8_t> makeChunk(std::uint64_t offset, std::span<const std::uint8_t> bytes, bool last)
{
    const auto header = gy::core::DataChunkHeaderCodec::encode({0, offset, static_cast<std::uint32_t>(bytes.size()), last ? 1u : 0u});
    std::vector<std::uint8_t> result{header.begin(), header.end()};
    result.insert(result.end(), bytes.begin(), bytes.end());
    return result;
}

// 验证请求决定、成功回执和失败清理
int main()
{
    char pattern[] = "/tmp/gridyard-session-XXXXXX";
    CHECK(::mkdtemp(pattern) != nullptr);
    const std::filesystem::path root{pattern};
    const std::u16string digest = u"11507a0e2f5e69d5dfa40a62a1bd7b6ee57e6bcd85c67c9b8431b36fff21c437";
    const std::u16string emptyDigest = u"e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855";
    const std::vector<std::uint8_t> content{'n', 'e', 'w'};
    {
        std::ofstream existing{root / "file.txt"};
        existing << "old";
    }
    {
        ReceiveSession rejected{makeRequest(3, digest), root};
        CHECK(rejected.state() == ReceiveSession::State::Waiting);
        CHECK(rejected.sender() == u"sender" && rejected.name() == u"file.txt" && rejected.size() == 3);
        CHECK(!rejected.decide(false).empty());
        CHECK(rejected.state() == ReceiveSession::State::Rejected);
        CHECK(rejected.decide(true).empty());
    }
    {
        ReceiveSession received{makeRequest(3, digest), root};
        CHECK(!received.decide(true).empty());
        CHECK(received.chunk(makeChunk(0, std::span{content}.first(1), false)).empty());
        const auto receipt = received.chunk(makeChunk(1, std::span{content}.subspan(1), true));
        CHECK(received.state() == ReceiveSession::State::Saved);
        CHECK(received.savedPath() == root / "file (1).txt");
        CHECK(validSaveReceipt(receipt, u"session-1"));
        CHECK(!validSaveReceipt(receipt, u"another-session"));
        CHECK(!validSaveReceipt("{\"verified\":true}", u"session-1"));
    }
    {
        std::ifstream existing{root / "file.txt"};
        std::ifstream received{root / "file (1).txt"};
        CHECK(std::string(std::istreambuf_iterator<char>{existing}, {}) == "old");
        CHECK(std::string(std::istreambuf_iterator<char>{received}, {}) == "new");
    }
    {
        ReceiveSession empty{makeRequest(0, emptyDigest), root};
        CHECK(!empty.decide(true).empty());
        CHECK(validSaveReceipt(empty.chunk(makeChunk(0, {}, true)), u"session-1"));
        CHECK(std::filesystem::file_size(empty.savedPath()) == 0);
    }
    {
        ReceiveSession broken{makeRequest(3, digest), root};
        CHECK(!broken.decide(true).empty());
        CHECK(!validSaveReceipt(broken.chunk(makeChunk(1, content, true)), u"session-1"));
        CHECK(broken.state() == ReceiveSession::State::Failed);
        ReceiveSession mismatch{makeRequest(3, emptyDigest), root};
        CHECK(!mismatch.decide(true).empty());
        CHECK(!validSaveReceipt(mismatch.chunk(makeChunk(0, content, true)), u"session-1"));
        CHECK(mismatch.state() == ReceiveSession::State::Failed);
        ReceiveSession disconnected{makeRequest(3, digest), root};
        CHECK(!disconnected.decide(true).empty());
        CHECK(disconnected.chunk(makeChunk(0, std::span{content}.first(1), false)).empty());
        disconnected.disconnected();
        CHECK(disconnected.state() == ReceiveSession::State::Failed);
    }
    CHECK(std::distance(std::filesystem::directory_iterator{root}, std::filesystem::directory_iterator{}) == 3);
    std::filesystem::remove_all(root);
    return 0;
}
