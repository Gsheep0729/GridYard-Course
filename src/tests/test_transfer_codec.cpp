/**
* @file    test_transfer_codec.cpp
* @version 0.2.1
* @date    2026-11-14
* @author  GridYard Team
* @brief   传输帧与数据块头编解码测试
*
* 覆盖分片、粘包、空载荷、超限帧及大端块头。
*/

#include "SingleFileRequest.h"
#include "codec/transfer_req_encoder.h"
#include "codec/transfer_control_parser.h"
#include "codec/data_chunk_codec_core.h"
#include "codec/frame_codec_core.h"

#include <array>
#include <cstdint>
#include <iostream>
#include <string>
#include <utility>
#include <vector>

#define CHECK(condition) do { if (!(condition)) { std::cerr << "检查失败：" << __LINE__ << '\n'; return 1; } } while (false)

// 按线上字节和流式输入验证编解码边界
int main()
{
    using namespace gy::core;
    std::vector<Frame> received;
    std::vector<std::string> errors;
    FrameCodecCore codec{[&](std::uint32_t type, std::vector<std::uint8_t> payload) {
                             received.push_back({type, std::move(payload)});
                         },
                         [&](std::string error) { errors.push_back(std::move(error)); }};
    const std::vector<std::uint8_t> payload{1, 2, 3};
    const auto frame = FrameCodecCore::build(0x0101, payload);
    CHECK((frame == std::vector<std::uint8_t>{0, 0, 1, 1, 0, 0, 0, 3, 1, 2, 3}));
    codec.feed(frame.data(), 5);
    CHECK(received.empty());
    auto remainder = std::vector<std::uint8_t>{frame.begin() + 5, frame.end()};
    const auto empty = FrameCodecCore::build(0x0302, nullptr, 0);
    remainder.insert(remainder.end(), empty.begin(), empty.end());
    codec.feed(remainder);
    CHECK(received.size() == 2);
    CHECK(received[0].type == 0x0101 && received[0].payload == payload);
    CHECK(received[1].type == 0x0302 && received[1].payload.empty());
    codec.feed(std::vector<std::uint8_t>{0, 0, 1, 1, 0, 0x10, 0, 1});
    CHECK(errors.size() == 1);
    CHECK(FrameCodecCore::build(0x0101, nullptr, 1).empty());
    codec.feed(frame);
    CHECK(received.size() == 3);
    const DataChunkHeaderDto header{0x01020304, 0x0102030405060708ULL, 0x10203040, 1};
    const auto bytes = DataChunkHeaderCodec::encode(header);
    const std::array<std::uint8_t, 20> expected{1, 2, 3, 4, 1, 2, 3, 4, 5, 6, 7, 8,
                                                0x10, 0x20, 0x30, 0x40, 0, 0, 0, 1};
    CHECK(bytes == expected);
    const auto decoded = DataChunkHeaderCodec::decode(bytes);
    CHECK(decoded.has_value());
    CHECK(decoded->fileIndex == header.fileIndex && decoded->offset == header.offset);
    CHECK(decoded->chunkSize == header.chunkSize && decoded->isLastChunk == header.isLastChunk);
    CHECK(!DataChunkHeaderCodec::decode(std::span{bytes}.first(19)).has_value());
    TransferReqDto request;
    request.sessionId = u"session";
    request.senderDeviceId = u"device";
    request.senderName = u"sender";
    request.rootName = u"file.txt";
    request.totalFiles = 1;
    request.totalBytes = 3;
    request.protocolVersion = 0x0100;
    request.files.push_back({0, u"file.txt", 3,
                             u"11507a0e2f5e69d5dfa40a62a1bd7b6ee57e6bcd85c67c9b8431b36fff21c437"});
    CHECK(validSingleFileRequest(TransferReqEncoder::encode(request).bytes));
    request.files[0].sha256.clear();
    CHECK(!validSingleFileRequest(TransferReqEncoder::encode(request).bytes));
    request.files[0].sha256 = std::u16string(64, u'f');
    request.files[0].relativePath = u"../file.txt";
    CHECK(!validSingleFileRequest(TransferReqEncoder::encode(request).bytes));
    request.files[0].relativePath = u"file.txt";
    request.totalBytes = 4;
    CHECK(!validSingleFileRequest(TransferReqEncoder::encode(request).bytes));
    request.totalBytes = 3;
    request.protocolVersion = 0x0200;
    CHECK(!validSingleFileRequest(TransferReqEncoder::encode(request).bytes));
    request.protocolVersion = 0x0100;
    request.isDirectory = true;
    CHECK(!validSingleFileRequest(TransferReqEncoder::encode(request).bytes));
    CHECK(!validSingleFileRequest("{}"));
    const auto cancel = encodeTransferCancel(u"session\"1", u"用户取消\n");
    CHECK(validTransferCancel(cancel, u"session\"1"));
    CHECK(parseTransferCancelInbound(cancel).reason == u"用户取消\n");
    CHECK(!validTransferCancel(cancel, u"session"));
    CHECK(!validTransferCancel(cancel, u""));
    CHECK(!validTransferCancel("{}", u"session"));
    CHECK(!validTransferCancel("{\"session_id\":\"session\",\"reason\":1}", u"session"));
    CHECK(!validTransferCancel("{\"session_id\":\"session\",\"reason\":\"x\"", u"session"));
    return 0;
}
