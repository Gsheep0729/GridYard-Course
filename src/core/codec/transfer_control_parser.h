/**
* @file    transfer_control_parser.h
* @version 8.3.0
* @date    2026-11-14
* @author  GridYard Team
* @brief   传输响应/块确认/取消帧入站解析纯 C++ 核心（旧 QJson 语义等价实现）
*
* FileSenderWorker::onFrameReady 三 case 与 FileReceiverWorker::
* handleCancel 入站取值域的纯 C++ 内部实现：与 N02 根本不同——全宽松
* 取值零拒绝分支，fromJson 失败/非对象根等价空对象，全字段落默认值
* （rsp-oracle 快照 106 行逐行对账，访问器语义经 json_value_core 共享
* 层与 REQ-IN 批同源）。字段以 UTF-16 码元承载；errorCodeInt 与
* gy::protocol::ErrorCode 数值对齐（桥接 cast 直映）；生产 worker 换
* bridge 调用属乙批，本层不改变任何生产调用点。
*/

#pragma once

#include <cstdint>
#include <string>
#include <string_view>

namespace gy::core {

// 入站传输响应 DTO：errorCodeInt 与 gy::protocol::ErrorCode 数值对齐
// （Success=0；枚举 cast 在 worker/桥接层，数值保持双射）
struct TransferRspInbound {
    bool accepted = false;
    std::int32_t errorCodeInt = 0;
    std::u16string reason;
};

// 入站块确认 DTO：fileIndex 数值承载（与 _currentFileIndex 的对账出口
// 随 worker 两面，不在解析域）
struct ChunkAckInbound {
    bool verified = false;
    std::int32_t fileIndex = 0;
    std::int32_t errorCodeInt = 0;
    std::u16string errorMsg;
};

// 入站取消通知 DTO：发送/接收两侧同帧型同取值面（单链式与命名 object
// 链值等价，rsp-oracle SC/RC 槽实证）
struct TransferCancelInbound {
    std::u16string reason;
};

// 三帧入站解析：恒成功结构（无返回错误分类），缺键/错型/解析失败均落
// 默认值——accepted/verified=false、errorCodeInt=0（协议 Success，与
// 生产 accessor 链默认参数对齐）、fileIndex=0、字符串空。资源耗尽类
// 异常向外传播（与 QJsonDocument::fromJson 同契约），不内吞
TransferRspInbound parseTransferRspInbound(std::string_view bytes);
ChunkAckInbound parseChunkAckInbound(std::string_view bytes);
TransferCancelInbound parseTransferCancelInbound(std::string_view bytes);

// 按取消帧格式编码会话和原因
std::string encodeTransferCancel(std::u16string_view session, std::u16string_view reason);
// 校验取消帧属于当前会话
bool validTransferCancel(std::string_view bytes, std::u16string_view session);

}  // namespace gy::core
