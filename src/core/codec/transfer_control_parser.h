/**
* @file    transfer_control_parser.h
* @version 1.2.0
* @date    2026-11-14
* @author  GridYard Team
* @brief   传输响应/块确认/取消帧入站解析纯 C++ 核心
*
* 三类入站帧的取值域实现：一律宽松取值、不设拒绝分支，解析失败或根
* 不是对象时按空对象处理，字段缺失落默认值（访问器语义经
* json_value_core 共享层）。字段以 UTF-16 码元承载；errorCodeInt 与
* 协议错误码数值对齐。本层不改变任何生产调用点。
*/

#pragma once

#include <cstdint>
#include <string>
#include <string_view>

namespace gy::core {

// 入站传输响应 DTO：errorCodeInt 与协议错误码数值对齐（Success=0）
struct TransferRspInbound {
    bool accepted = false;
    std::int32_t errorCodeInt = 0;
    std::u16string reason;
};

// 入站块确认 DTO：fileIndex 数值承载（与当前文件索引的对应不在解析域）
struct ChunkAckInbound {
    bool verified = false;
    std::int32_t fileIndex = 0;
    std::int32_t errorCodeInt = 0;
    std::u16string errorMsg;
};

// 入站取消通知 DTO：发送/接收两侧同帧型同取值面
struct TransferCancelInbound {
    std::u16string reason;
};

// 三帧入站解析：恒成功结构（无返回错误分类），缺键/错型/解析失败均落
// 默认值——accepted/verified=false、errorCodeInt=0（协议 Success）、
// fileIndex=0、字符串空。资源耗尽类异常向外传播，不内吞
TransferRspInbound parseTransferRspInbound(std::string_view bytes);
ChunkAckInbound parseChunkAckInbound(std::string_view bytes);
TransferCancelInbound parseTransferCancelInbound(std::string_view bytes);

// 按取消帧格式编码会话和原因
std::string encodeTransferCancel(std::u16string_view session, std::u16string_view reason);
// 校验取消帧属于当前会话
bool validTransferCancel(std::string_view bytes, std::u16string_view session);

}  // namespace gy::core
