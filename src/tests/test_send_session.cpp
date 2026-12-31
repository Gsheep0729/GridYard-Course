/**
* @file    test_send_session.cpp
* @version 0.2.1
* @date    2026-11-14
* @author  GridYard Team
* @brief   单文件发送和接收会话测试
*
* 以隔离文件对接双方会话，检查回执、拒绝、零字节和错误收尾。
*/

#include "ReceiveSession.h"
#include "SendSession.h"

#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <string>
#include <utility>
#include <vector>

#define CHECK(condition) do { if (!(condition)) { std::cerr << "检查失败：" << __LINE__ << '\n'; return 1; } } while (false)

// 在隔离目录验证发送和接收状态交互
int main()
{
    char pattern[] = "/tmp/gridyard-send-XXXXXX";
    CHECK(::mkdtemp(pattern) != nullptr);
    const std::filesystem::path root{pattern};
    const auto incoming = root / "incoming";
    CHECK(std::filesystem::create_directory(incoming));
    const auto source = root / "file.txt";
    {
        std::ofstream out{source, std::ios::binary};
        out << "new";
        CHECK(out.good());
    }
    {
        SendSession sender{source, u"s1", u"device", u"sender"};
        CHECK(sender.state() == SendSession::State::WaitingResponse);
        ReceiveSession receiver{sender.request(), incoming};
        CHECK(receiver.state() == ReceiveSession::State::Waiting);
        sender.response(receiver.decide(true));
        CHECK(sender.state() == SendSession::State::Sending);
        const auto receipt = receiver.chunk(sender.nextChunk());
        CHECK(sender.state() == SendSession::State::WaitingReceipt);
        sender.receipt(receipt);
        CHECK(sender.state() == SendSession::State::Saved);
        std::ifstream in{receiver.savedPath(), std::ios::binary};
        CHECK(std::string(std::istreambuf_iterator<char>{in}, {}) == "new");
    }
    {
        SendSession sender{source, u"s2", u"device", u"sender"};
        ReceiveSession receiver{sender.request(), incoming};
        sender.response(receiver.decide(false));
        CHECK(sender.state() == SendSession::State::Rejected);
        CHECK(sender.nextChunk().empty());
    }
    {
        SendSession sender{source, u"busy-session", u"device", u"sender"};
        ReceiveSession receiver{sender.request(), incoming};
        const auto response = receiver.unavailable();
        CHECK(response == "{\"session_id\":\"busy-session\",\"accepted\":false,\"error_code\":9999}");
        CHECK(receiver.state() == ReceiveSession::State::Failed);
        CHECK(receiver.unavailable().empty());
        sender.response(response);
        CHECK(sender.state() == SendSession::State::Failed);
        CHECK(sender.nextChunk().empty());
    }
    {
        SendSession sender{source, u"failed", u"device", u"sender"};
        ReceiveSession receiver{sender.request(), root / "missing-directory"};
        sender.response(receiver.decide(true));
        CHECK(receiver.state() == ReceiveSession::State::Failed);
        CHECK(sender.state() == SendSession::State::Failed);
    }
    {
        const auto zero = root / "zero";
        std::ofstream{zero};
        SendSession sender{zero, u"s3", u"device", u"sender"};
        ReceiveSession receiver{sender.request(), incoming};
        sender.response(receiver.decide(true));
        const auto receipt = receiver.chunk(sender.nextChunk());
        sender.receipt(receipt);
        CHECK(sender.state() == SendSession::State::Saved);
        CHECK(std::filesystem::file_size(receiver.savedPath()) == 0);
    }
    {
        SendSession sender{source, u"s4", u"device", u"sender"};
        ReceiveSession receiver{sender.request(), incoming};
        sender.response(receiver.decide(true));
        sender.nextChunk();
        sender.receipt("{\"verified\":true,\"saved\":true,\"error_code\":0,\"file_index\":0,\"session_id\":\"other\"}");
        CHECK(sender.state() == SendSession::State::Failed);
    }
    {
        SendSession sender{source, u"s5", u"device", u"sender"};
        ReceiveSession receiver{sender.request(), incoming};
        sender.response(receiver.decide(true));
        {
            std::ofstream changed{source, std::ios::binary | std::ios::trunc};
            changed << "bad";
        }
        sender.receipt(receiver.chunk(sender.nextChunk()));
        CHECK(sender.state() == SendSession::State::Failed);
        CHECK(receiver.state() == ReceiveSession::State::Failed);
    }
    {
        const auto large = root / "large";
        const std::string original(4 * 1024 * 1024 + 3, 'x');
        {
            std::ofstream out{large, std::ios::binary};
            out.write(original.data(), static_cast<std::streamsize>(original.size()));
            CHECK(out.good());
        }
        std::vector<std::pair<std::uint64_t, std::uint64_t>> hashSteps;
        SendSession sender{large, u"large", u"device", u"sender", nullptr,
                           [&](std::uint64_t done, std::uint64_t total) { hashSteps.emplace_back(done, total); }};
        CHECK(hashSteps.size() >= 2);
        CHECK(hashSteps.front().first == 0 && hashSteps.front().second == original.size());
        CHECK(hashSteps.back().first == original.size() && hashSteps.back().second == original.size());
        for (std::size_t i = 1; i < hashSteps.size(); ++i) {
            CHECK(hashSteps[i].second == original.size());
            CHECK(hashSteps[i].first >= hashSteps[i - 1].first);
        }
        ReceiveSession receiver{sender.request(), incoming};
        sender.response(receiver.decide(true));
        CHECK(receiver.chunk(sender.nextChunk()).empty());
        CHECK(sender.state() == SendSession::State::Sending);
        sender.receipt(receiver.chunk(sender.nextChunk()));
        CHECK(sender.state() == SendSession::State::Saved);
        std::ifstream in{receiver.savedPath(), std::ios::binary};
        CHECK(std::string(std::istreambuf_iterator<char>{in}, {}) == original);
    }
    {
        SendSession sender{source, u"s6", u"device", u"sender"};
        sender.disconnected();
        CHECK(sender.state() == SendSession::State::Failed);
        SendSession missing{root / "missing", u"s7", u"device", u"sender"};
        CHECK(missing.state() == SendSession::State::Failed);
        SendSession forged{source, u"s8", u"device", u"sender"};
        forged.response("{\"session_id\":\"other\",\"accepted\":true,\"error_code\":0}");
        CHECK(forged.state() == SendSession::State::Failed);
    }
    std::filesystem::remove_all(root);
    return 0;
}
