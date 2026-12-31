/**
* @file    test_cancel_backpressure.cpp
* @version 0.3.1
* @date    2026-11-19
* @author  GridYard Team
* @brief   队列饱和时的取消帧测试
*
* 在事件线程一次填满数据配额，再发送取消帧并检查接收终态。
*/

#include "SendSession.h"
#include "TransferService.h"
#include "TcpListener.h"
#include "support/poll_host.h"
#include "codec/data_chunk_codec_core.h"
#include "codec/frame_codec_core.h"
#include "codec/transfer_control_parser.h"

#include <algorithm>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <string>
#include <unistd.h>
#include <vector>

// 固定队列填充顺序并在回环上核对取消结果
int main()
{
    using namespace std::chrono_literals;
    char pattern[] = "/tmp/gridyard-cancel-queue-XXXXXX";
    const auto *created = ::mkdtemp(pattern);
    if (!created) return 1;
    const std::filesystem::path root{created};
    const auto target = root / "receive";
    std::filesystem::create_directory(target);
    {
        std::ofstream out{root / "large.bin", std::ios::binary};
        const std::string block(1024 * 1024, 'a');
        for (int i = 0; i < 20; ++i) out << block;
    }
    std::ofstream{target / "existing"} << "original";
    int outcome = 0;
    std::mutex mutex;
    std::condition_variable changed;
    bool offered = false, response = false, cancelled = false, acknowledged = false;
    TcpListener::PeerId peer = 0;
    {
        TransferService receiver{0, target, [&](const auto &) {
            std::lock_guard lock{mutex};
            offered = true;
            changed.notify_all();
        }, [&](auto result, const auto &) {
            std::lock_guard lock{mutex};
            cancelled = result == TransferService::Result::Cancelled;
            changed.notify_all();
        }};
        gy::core::FrameCodecCore codec{[&](auto type, auto payload) {
            const std::string text{payload.begin(), payload.end()};
            std::lock_guard lock{mutex};
            if (type == 0x0102) response = true;
            if (type == 0x0401 && gy::core::validTransferCancel(text, u"full")) acknowledged = true;
            changed.notify_all();
        }, {}};
        TcpListener sender;
        if (!sender.listen(0)) return 12;
        PollHost receiverHost;
        receiverHost.add([&] { return receiver.poll(); });
        PollHost senderHost;
        senderHost.add([&] { return sender.pollOnce(); });
        sender.setCallbacks([&](auto id, const auto &, bool) {
            std::lock_guard lock{mutex};
            peer = id;
            changed.notify_all();
        }, [&](auto, auto bytes) { codec.feed(bytes); }, {}, {});
        sender.connectToHost("127.0.0.1", receiver.port(), {});
        {
            std::unique_lock lock{mutex};
            if (!changed.wait_for(lock, 10s, [&] { return peer != 0; })) outcome = 2;
        }
        SendSession session{root / "large.bin", u"full", u"device", u"sender"};
        const auto &request = session.request();
        const auto requestFrame = gy::core::FrameCodecCore::build(0x0101,
            reinterpret_cast<const std::uint8_t *>(request.data()), request.size());
        if (outcome == 0 && !sender.write(peer, requestFrame)) outcome = 3;
        {
            std::unique_lock lock{mutex};
            if (outcome == 0 && !changed.wait_for(lock, 10s, [&] { return offered; })) outcome = 4;
        }
        if (outcome == 0 && !receiver.decide(true)) outcome = 5;
        {
            std::unique_lock lock{mutex};
            if (outcome == 0 && !changed.wait_for(lock, 10s, [&] { return response; })) outcome = 6;
        }
        session.response("{\"session_id\":\"full\",\"accepted\":true,\"error_code\":0}");
        const auto data = gy::core::FrameCodecCore::build(0x0201, session.nextChunk());
        const auto data2 = gy::core::FrameCodecCore::build(0x0201, session.nextChunk());
        const auto data3 = gy::core::FrameCodecCore::build(0x0201, session.nextChunk());
        constexpr std::size_t quota = 16 * 1024 * 1024 - 64 * 1024;
        constexpr std::size_t headerSize = gy::core::DataChunkHeaderCodec::kHeaderSize;
        constexpr auto overhead = gy::core::frame::kHeaderSize + headerSize;
        if (data.size() != data2.size() || data.size() != data3.size()
            || data.size() > (quota - overhead) / 3) return 13;
        const auto lastSize = quota - overhead - 3 * data.size();
        auto header = gy::core::DataChunkHeaderCodec::encode({0, 3 * 4 * 1024 * 1024,
                                                               static_cast<std::uint32_t>(lastSize), 0});
        std::vector<std::uint8_t> partial(headerSize + lastSize, 'a');
        std::copy(header.begin(), header.end(), partial.begin());
        const auto partialFrame = gy::core::FrameCodecCore::build(0x0201, partial);
        const auto cancel = gy::core::encodeTransferCancel(u"full", u"取消");
        const auto cancelFrame = gy::core::FrameCodecCore::build(0x0401,
            reinterpret_cast<const std::uint8_t *>(cancel.data()), cancel.size());
        bool filled = false, refused = false, control = false;
        if (outcome == 0) sender.dispatch([&] {
            filled = sender.write(peer, data, true) && sender.write(peer, data2, true)
                && sender.write(peer, data3, true) && sender.write(peer, partialFrame, true);
            refused = !sender.write(peer, std::vector<std::uint8_t>{1}, true);
            control = sender.write(peer, cancelFrame);
        });
        if (outcome == 0 && (!filled || !refused || !control)) outcome = 7;
        {
            std::unique_lock lock{mutex};
            if (outcome == 0 && !changed.wait_for(lock, 30s, [&] { return cancelled && acknowledged; })) outcome = 8;
        }
        std::ifstream original{target / "existing"};
        std::string value;
        original >> value;
        if (outcome == 0 && value != "original") outcome = 9;
        unsigned files = 0;
        for (const auto &entry : std::filesystem::directory_iterator{target}) {
            static_cast<void>(entry);
            ++files;
        }
        if (outcome == 0 && files != 1) outcome = 10;
    }
    std::filesystem::remove_all(root);
    return outcome;
}
