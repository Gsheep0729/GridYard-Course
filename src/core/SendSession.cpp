/**
* @file    SendSession.cpp
* @version 0.2.1
* @date    2026-11-14
* @author  GridYard Team
* @brief   单文件发送与回执校验
*
* 发送前计算摘要，按固定上限读取数据，仅凭有效保存回执结束成功。
*/

#include "SendSession.h"

#include "ReceiveSession.h"
#include "SingleFileRequest.h"
#include "codec/data_chunk_codec_core.h"
#include "codec/json_value_core.h"
#include "codec/transfer_req_encoder.h"
#include "storage/PicoSha2.h"

#include <algorithm>
#include <chrono>
#include <exception>
#include <limits>
#include <system_error>
#include <utility>

namespace {
constexpr std::size_t kBufferSize = 4 * 1024 * 1024;  // 与接收端读取块同一量级
}

// 保持同一个打开文件用于摘要与后续读取，避免文件名替换改变来源
SendSession::SendSession(const std::filesystem::path &file, std::u16string session,
                         std::u16string senderId, std::u16string senderName,
                         const std::atomic_bool *cancelled,
                         HashProgressCallback onHashProgress)
    : _session{std::move(session)}
{
    if (cancelled && cancelled->load()) return;
    std::error_code ec;
    if (!std::filesystem::is_regular_file(file, ec) || ec) return;
    const auto size = std::filesystem::file_size(file, ec);
    if (ec || size > static_cast<std::uint64_t>(std::numeric_limits<std::int64_t>::max())) return;
    _size = size;
    _file.open(file, std::ios::binary);
    if (!_file) return;
    picosha2::hash256_one_by_one hasher;
    std::vector<char> buffer(kBufferSize);
    std::uint64_t read = 0;
    auto lastReport = std::chrono::steady_clock::now();
    bool reported = false;
    if (onHashProgress && _size > 0) {
        onHashProgress(0, _size);
        reported = true;
    }
    while (read < _size) {
        if (cancelled && cancelled->load()) return;
        const auto count = static_cast<std::streamsize>(std::min<std::uint64_t>(_size - read, buffer.size()));
        _file.read(buffer.data(), count);
        if ((cancelled && cancelled->load()) || _file.gcount() != count) return;
        hasher.process(buffer.begin(), buffer.begin() + count);
        read += static_cast<std::uint64_t>(count);
        if (onHashProgress) {
            const auto now = std::chrono::steady_clock::now();
            if (!reported || read == _size || now - lastReport >= std::chrono::milliseconds{50}) {
                onHashProgress(read, _size);
                lastReport = now;
                reported = true;
            }
        }
    }
    if ((cancelled && cancelled->load()) || _file.peek() != std::char_traits<char>::eof() || _file.bad()) return;
    _file.clear();
    _file.seekg(0);
    if (!_file) return;
    hasher.finish();
    const auto digest = picosha2::get_hash_hex_string(hasher);
    gy::core::TransferReqDto dto;
    try {
        dto.rootName = file.filename().u16string();
    } catch (const std::exception &) {
        return;
    }
    dto.sessionId = _session;
    dto.senderDeviceId = std::move(senderId);
    dto.senderName = std::move(senderName);
    dto.totalFiles = 1;
    dto.totalBytes = static_cast<std::int64_t>(_size);
    dto.protocolVersion = 0x0100;
    dto.files.push_back({0, dto.rootName, dto.totalBytes, std::u16string(digest.begin(), digest.end())});
    _request = gy::core::TransferReqEncoder::encode(dto).bytes;
    if (!validSingleFileRequest(_request)) {
        _request.clear();
        return;
    }
    _state = State::WaitingResponse;
}

// 返回会话当前阶段
SendSession::State SendSession::state() const { return _state; }
// 返回请求中声明的文件长度
std::uint64_t SendSession::size() const { return _size; }
// 供网络连接发送请求帧
const std::string &SendSession::request() const { return _request; }

// 响应必须指向当前会话且包含明确的决定和错误码
void SendSession::response(std::string_view payload)
{
    if (_state != State::WaitingResponse) return;
    gy::core::JsonValue json;
    if (!gy::core::parseJson(payload, json) || json.type != gy::core::JsonType::Object) {
        _state = State::Failed;
        return;
    }
    const auto *session = json.find(u"session_id");
    const auto *accepted = json.find(u"accepted");
    const auto *error = json.find(u"error_code");
    if (session == nullptr || session->type != gy::core::JsonType::String || session->s != _session
        || accepted == nullptr || accepted->type != gy::core::JsonType::Bool
        || error == nullptr || error->type != gy::core::JsonType::Int64
        || (accepted->b && error->i != 0) || (!accepted->b && error->i == 0)) {
        _state = State::Failed;
        return;
    }
    if (accepted->b) _state = State::Sending;
    else _state = error->i == 5001 ? State::Rejected : State::Failed;
}

// 每次生成一块，零字节文件生成只有块头的末块
std::vector<std::uint8_t> SendSession::nextChunk()
{
    if (_state != State::Sending) return {};
    const auto count = static_cast<std::size_t>(std::min<std::uint64_t>(_size - _offset, kBufferSize));
    const bool last = _offset + count == _size;
    const auto header = gy::core::DataChunkHeaderCodec::encode({0, _offset, static_cast<std::uint32_t>(count), last ? 1u : 0u});
    std::vector<std::uint8_t> result(header.size() + count);
    std::copy(header.begin(), header.end(), result.begin());
    if (count != 0) {
        _file.read(reinterpret_cast<char *>(result.data() + header.size()), static_cast<std::streamsize>(count));
        if (_file.gcount() != static_cast<std::streamsize>(count)) {
            _state = State::Failed;
            return {};
        }
    }
    _offset += count;
    if (last) _state = State::WaitingReceipt;
    return result;
}

// 保存回执必须能证明该会话已经成功发布
void SendSession::receipt(std::string_view payload)
{
    if (_state != State::WaitingReceipt) return;
    _state = validSaveReceipt(payload, _session) ? State::Saved : State::Failed;
}

// 断开后不能把没有回执的发送标记为成功
void SendSession::disconnected()
{
    if (_state == State::WaitingResponse || _state == State::Sending || _state == State::WaitingReceipt) {
        _state = State::Failed;
    }
}
