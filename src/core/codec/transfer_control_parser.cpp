/**
* @file    transfer_control_parser.cpp
* @version 8.3.0
* @date    2026-11-14
* @author  GridYard Team
* @brief   传输响应/块确认/取消帧入站解析纯 C++ 核心实现
*
* 旧 QJson 观测语义的等价实现（rsp-oracle 快照 106 行逐行对账）：JSON
* 机件经 json_value_core 共享层（REQ-IN 批同源）；本文件仅承载三帧的
* 宽松取值域——fromJson 失败/非对象根等价空对象，accessor 默认值面
* （toBool/toInt(default)/toString）与生产链逐一同构，零拒绝分支。
*/

#include "core/codec/transfer_control_parser.h"

#include "core/codec/json_value_core.h"
#include "core/codec/json_writer_detail.h"

#include <string_view>

namespace gy::core {
namespace {

// 宽松根面：fromJson 失败→空文档，等价 Undefined（调用方按空对象取
// 默认值——零拒绝分支承载）
JsonValue lenientRoot(std::string_view bytes)
{
    JsonValue root;
    if (!parseJson(bytes, root)) {
        root = JsonValue{JsonType::Undefined};
    }
    return root;
}

// object() 同面：非对象根得空对象——空对象查找即全默认
const JsonValue &objectOrEmpty(const JsonValue &root)
{
    return root.type == JsonType::Object ? root : jsonUndefined();
}

// error_code 默认参数与生产链对齐：toInt(协议 Success=0)
// （src/shared/protocol.h ErrorCode::Success=0，核心层不反向依赖 shared 头）
constexpr std::int32_t kDefaultErrorCode = 0;

}  // namespace

TransferRspInbound parseTransferRspInbound(std::string_view bytes)
{
    // 生命周期拆行：lenientRoot 按值临时若直接绑定 objectOrEmpty 引用形参，
    // 仅存活到整句结束（[class.temporary] 引用形参规则），json 将全函数体
    // 悬垂——具名局部 root 使两分支引用（Object 根与 Undefined 单例）均
    // 全函数体有效（B04b 根因定谳的最小修法）
    JsonValue root = lenientRoot(bytes);
    const JsonValue &json = objectOrEmpty(root);

    TransferRspInbound out;
    const JsonValue *accepted = json.find(u"accepted");
    out.accepted = jsonToBool(accepted ? *accepted : jsonUndefined(), false);
    const JsonValue *errorCode = json.find(u"error_code");
    out.errorCodeInt = jsonToInt(errorCode ? *errorCode : jsonUndefined(), kDefaultErrorCode);
    const JsonValue *reason = json.find(u"reason");
    out.reason = jsonToString(reason ? *reason : jsonUndefined());
    return out;
}

ChunkAckInbound parseChunkAckInbound(std::string_view bytes)
{
    // 生命周期拆行：lenientRoot 按值临时若直接绑定 objectOrEmpty 引用形参，
    // 仅存活到整句结束（[class.temporary] 引用形参规则），json 将全函数体
    // 悬垂——具名局部 root 使两分支引用（Object 根与 Undefined 单例）均
    // 全函数体有效（B04b 根因定谳的最小修法）
    JsonValue root = lenientRoot(bytes);
    const JsonValue &json = objectOrEmpty(root);

    ChunkAckInbound out;
    const JsonValue *verified = json.find(u"verified");
    out.verified = jsonToBool(verified ? *verified : jsonUndefined(), false);
    const JsonValue *fileIndex = json.find(u"file_index");
    out.fileIndex = jsonToInt(fileIndex ? *fileIndex : jsonUndefined(), 0);
    const JsonValue *errorCode = json.find(u"error_code");
    out.errorCodeInt = jsonToInt(errorCode ? *errorCode : jsonUndefined(), kDefaultErrorCode);
    const JsonValue *errorMsg = json.find(u"error_msg");
    out.errorMsg = jsonToString(errorMsg ? *errorMsg : jsonUndefined());
    return out;
}

TransferCancelInbound parseTransferCancelInbound(std::string_view bytes)
{
    // 生命周期拆行：lenientRoot 按值临时若直接绑定 objectOrEmpty 引用形参，
    // 仅存活到整句结束（[class.temporary] 引用形参规则），json 将全函数体
    // 悬垂——具名局部 root 使两分支引用（Object 根与 Undefined 单例）均
    // 全函数体有效（B04b 根因定谳的最小修法）
    JsonValue root = lenientRoot(bytes);
    const JsonValue &json = objectOrEmpty(root);

    TransferCancelInbound out;
    const JsonValue *reason = json.find(u"reason");
    out.reason = jsonToString(reason ? *reason : jsonUndefined());
    return out;
}

// 沿用取消帧键序和共享字符串转义
std::string encodeTransferCancel(std::u16string_view session, std::u16string_view reason)
{
    std::string bytes{"{\"reason\":"};
    detail::appendQuoted(bytes, reason);
    bytes += ",\"session_id\":";
    detail::appendQuoted(bytes, session);
    bytes += '}';
    return bytes;
}

// 严格校验关联字段，避免旧会话取消当前任务
bool validTransferCancel(std::string_view bytes, std::u16string_view session)
{
    JsonValue json;
    if (session.empty() || !parseJson(bytes, json) || json.type != JsonType::Object) return false;
    const auto *id = json.find(u"session_id");
    const auto *reason = json.find(u"reason");
    return id != nullptr && id->type == JsonType::String && id->s == session
        && reason != nullptr && reason->type == JsonType::String;
}

}  // namespace gy::core
