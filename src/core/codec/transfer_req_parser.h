/**
* @file    transfer_req_parser.h
* @version 1.2.0
* @date    2026-11-14
* @author  GridYard Team
* @brief   传输请求帧入站解析纯 C++ 核心
*
* 传输请求帧的解析域实现：JSON 接受集、数字两级存储（int64 域整数
* 字面量精确承载）、取值转换（toInt 精度回检默认值、精确整数、非数型
* 默认值）、重复键后胜与路径安全归一判定，以协议字段约定和发送端的
* 实际序列化行为为准。字段以 UTF-16 码元承载，跨层无损携带 NUL 与
* 孤立代理；错误枚举数值与协议错误码对齐。
*/

#pragma once

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace gy::core {

// 入站文件项 DTO：字符串字段以 UTF-16 码元承载（与出站 TransferReqDto
// 同口径，NUL/孤立代理等不可 UTF-8 码元无损）
struct TransferReqParsedFile {
    std::u16string relativePath;  // 相对根目录路径（原样承载，不归一）
    std::int64_t sizeBytes = 0;   // 文件字节数
    std::u16string sha256;        // 摘要原文（解析域无校验）
};

// 入站解析结果：错误数值与协议错误码对齐（2003/3001-3004）；三个必串
// 字段在根对象检查后即填充（含必串判空失败点，供上层映射响应帧
// session_id 陈旧态语义）；其余字段按固定顺序渐进填充
struct TransferReqParsed {
    // 错误分类：数值与协议错误码一一对应（Success=0 对齐）
    enum class Error {
        Success = 0,
        InvalidPayload = 2003,
        ProtocolMismatch = 3001,
        InvalidFileName = 3002,
        InvalidFilePath = 3003,
        FileListMismatch = 3004,
    };
    bool rejected = false;
    Error error = Error::Success;
    std::u16string sessionId;       // requireString("session_id") 终值
    std::u16string senderDeviceId;  // requireString("sender_device_id") 终值
    std::u16string senderName;      // requireString("sender_name") 终值
    bool isDirectory = false;       // toBool(false) 语义
    std::u16string rootName;        // toString 语义
    std::int32_t totalFiles = 0;    // toInt 语义（非精确整数面落默认值）
    std::int64_t totalBytes = 0;    // toVariant().toLongLong 语义
    std::vector<TransferReqParsedFile> files;        // 清单原序
    std::vector<std::u16string> emptyDirectories;    // 空目录原序
};

// 解析传输请求 JSON：bytes 为完整帧载荷（UTF-8）。拒绝时 rejected=true
// 且 error 非 Success；成功出口提取面为全量终态。资源耗尽类异常向外
// 传播，不内吞
TransferReqParsed parseTransferReq(std::string_view bytes);

}  // namespace gy::core
