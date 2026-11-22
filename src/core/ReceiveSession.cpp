/**
* @file    ReceiveSession.cpp
* @version 0.2.1
* @date    2026-11-14
* @author  GridYard Team
* @brief   单文件请求、接收和回执处理
*
* 按顺序检查会话阶段、数据块和最终发布结果，断连时丢弃半成品。
*/

#include "ReceiveSession.h"

#include "SingleFileRequest.h"
#include "codec/data_chunk_codec_core.h"
#include "codec/json_value_core.h"
#include "codec/json_writer_detail.h"
#include "codec/transfer_req_parser.h"
#include "storage/IncomingFile.h"

#include <utility>

namespace {
// 将合法 UTF-16 文件名转换为 Linux 路径使用的 UTF-8
bool toUtf8(std::u16string_view input, std::string &output)
{
    for (std::size_t i = 0; i < input.size(); ++i) {
        std::uint32_t code = input[i];
        if (code >= 0xd800 && code <= 0xdbff) {
            if (++i == input.size() || input[i] < 0xdc00 || input[i] > 0xdfff) return false;
            code = 0x10000 + ((code - 0xd800) << 10) + (input[i] - 0xdc00);
        } else if (code >= 0xdc00 && code <= 0xdfff) {
            return false;
        }
        if (code < 0x80) output.push_back(static_cast<char>(code));
        else if (code < 0x800) {
            output.push_back(static_cast<char>(0xc0 | (code >> 6)));
            output.push_back(static_cast<char>(0x80 | (code & 0x3f)));
        } else if (code < 0x10000) {
            output.push_back(static_cast<char>(0xe0 | (code >> 12)));
            output.push_back(static_cast<char>(0x80 | ((code >> 6) & 0x3f)));
            output.push_back(static_cast<char>(0x80 | (code & 0x3f)));
        } else {
            output.push_back(static_cast<char>(0xf0 | (code >> 18)));
            output.push_back(static_cast<char>(0x80 | ((code >> 12) & 0x3f)));
            output.push_back(static_cast<char>(0x80 | ((code >> 6) & 0x3f)));
            output.push_back(static_cast<char>(0x80 | (code & 0x3f)));
        }
    }
    return true;
}

// 按共享编码器转义会话标识
std::string response(std::u16string_view session, bool accepted, int error)
{
    std::string result{"{\"session_id\":"};
    gy::core::detail::appendQuoted(result, session);
    result += accepted ? ",\"accepted\":true" : ",\"accepted\":false";
    result += ",\"error_code\":" + std::to_string(error) + '}';
    return result;
}
}

// 只有完整通过准入的请求进入等待确认阶段
ReceiveSession::ReceiveSession(std::string_view request, std::filesystem::path directory)
    : _directory{std::move(directory)}
{
    if (!validSingleFileRequest(request)) return;
    const auto parsed = gy::core::parseTransferReq(request);
    _session = parsed.sessionId;
    _sender = parsed.senderName;
    _name = parsed.rootName;
    if (!toUtf8(_name, _fileName) || !toUtf8(parsed.files[0].sha256, _digest)) return;
    _size = static_cast<std::uint64_t>(parsed.totalBytes);
    _state = State::Waiting;
}

// 临时文件由拥有者析构时清除
ReceiveSession::~ReceiveSession() = default;
// 供网络与界面判断当前阶段
ReceiveSession::State ReceiveSession::state() const { return _state; }
// 返回请求中的会话标识
const std::u16string &ReceiveSession::session() const { return _session; }
// 返回请求中的来源名称
const std::u16string &ReceiveSession::sender() const { return _sender; }
// 返回请求中的文件名
const std::u16string &ReceiveSession::name() const { return _name; }
// 返回请求中的声明大小
std::uint64_t ReceiveSession::size() const { return _size; }
// 返回已写入的字节数
std::uint64_t ReceiveSession::received() const { return _received; }
// 返回发布后的实际位置
const std::filesystem::path &ReceiveSession::savedPath() const { return _savedPath; }

// 接受时先准备文件，失败不能回复接受
std::string ReceiveSession::decide(bool accept)
{
    if (_state != State::Waiting) return {};
    if (!accept) {
        _state = State::Rejected;
        return response(_session, false, 5001);
    }
    return decidePrepared(prepareFile());
}

// 使用不会随会话状态改变的请求信息创建临时文件
std::shared_ptr<IncomingFile> ReceiveSession::prepareFile() const
{
    return std::make_shared<IncomingFile>(_directory, _fileName, _size, _digest);
}

// 仅在仍等待决定时接管文件并回复对端
std::string ReceiveSession::decidePrepared(std::shared_ptr<IncomingFile> file)
{
    if (_state != State::Waiting) return {};
    _file = std::move(file);
    if (!_file || !_file->ready()) {
        _file.reset();
        _state = State::Failed;
        return response(_session, false, 4001);
    }
    _state = State::Receiving;
    return response(_session, true, 0);
}

// 忙时不能冒充用户拒绝
std::string ReceiveSession::unavailable()
{
    if (_state != State::Waiting) return {};
    _state = State::Failed;
    return response(_session, false, 9999);
}

// 仅在匹配的末块完成发布后生成成功回执
std::string ReceiveSession::chunk(std::span<const std::uint8_t> payload)
{
    if (_state != State::Receiving) return {};
    const auto header = gy::core::DataChunkHeaderCodec::decode(payload);
    constexpr std::size_t headerSize = gy::core::DataChunkHeaderCodec::kHeaderSize;
    constexpr std::size_t maxChunk = 8 * 1024 * 1024;
    if (!header || header->fileIndex != 0 || header->offset != _received
        || header->chunkSize > maxChunk || header->chunkSize != payload.size() - headerSize
        || header->isLastChunk > 1 || header->chunkSize > _size - _received
        || (header->isLastChunk == 1) != (_received + header->chunkSize == _size)
        || (header->chunkSize == 0 && header->isLastChunk == 0)
        || !_file->append(_received, payload.subspan(headerSize))) {
        _file.reset();
        _state = State::Failed;
        return receipt(false);
    }
    _received += header->chunkSize;
    if (header->isLastChunk == 0) return {};
    _savedPath = _file->publish();
    _file.reset();
    _state = _savedPath.empty() ? State::Failed : State::Saved;
    return receipt(_state == State::Saved);
}

// 非终态断连不能保留临时文件
void ReceiveSession::disconnected()
{
    if (_state == State::Waiting || _state == State::Receiving) {
        _file.reset();
        _state = State::Failed;
    }
}

// 保存回执含会话关联，失败码不能被误判为成功
std::string ReceiveSession::receipt(bool saved) const
{
    std::string result{"{\"session_id\":"};
    gy::core::detail::appendQuoted(result, _session);
    result += saved ? ",\"verified\":true,\"saved\":true,\"error_code\":0,\"file_index\":0}"
                    : ",\"verified\":false,\"saved\":false,\"error_code\":9999,\"file_index\":0}";
    return result;
}

// 仅接受字段齐全、类型和值都匹配的同会话保存回执
bool validSaveReceipt(std::string_view payload, std::u16string_view session)
{
    using namespace gy::core;
    JsonValue json;
    if (session.empty() || !parseJson(payload, json) || json.type != JsonType::Object) return false;
    const auto *id = json.find(u"session_id");
    const auto *verified = json.find(u"verified");
    const auto *saved = json.find(u"saved");
    const auto *error = json.find(u"error_code");
    const auto *index = json.find(u"file_index");
    return id != nullptr && id->type == JsonType::String && id->s == session
        && verified != nullptr && verified->type == JsonType::Bool && verified->b
        && saved != nullptr && saved->type == JsonType::Bool && saved->b
        && error != nullptr && error->type == JsonType::Int64 && error->i == 0
        && index != nullptr && index->type == JsonType::Int64 && index->i == 0;
}
