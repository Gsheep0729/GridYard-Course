/**
* @file    transfer_req_encoder.h
* @version 8.3.0
* @date    2026-11-14
* @author  GridYard Team
* @brief   传输请求帧十键出站纯 C++ 编码器
*
* FileSenderWorker::sendTransferRequest 出站 JSON 的纯 C++ 内部实现：
* DTO 字段以 UTF-16 码元承载 QString（经 bridge toStdU16 无损转换），
* 顶层与文件项均按旧 QJsonObject 字母序输出，键序/转义/整数序列化与
* 已查收旧基线捕获原件逐字节对齐；字符串写出与块确认编码器共享
* detail 原语，int64 字段精确十进制不经浮点。独立实现不复制 Qt 源码、
* 不引入通用 JSON 框架；帧头与上限仍由 FrameCodecCore 负责。
*/

#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace gy::core {

// 传输请求文件项 DTO：字符串字段以 UTF-16 码元承载
struct TransferReqFileDto {
    std::int32_t fileIndex = 0;   // 文件在清单中的序号
    std::u16string relativePath;  // 相对根目录路径
    std::int64_t sizeBytes = 0;   // 文件字节数
    std::u16string sha256;        // hex 编码 SHA-256
};

// 传输请求出站十键 DTO：字符串字段以 UTF-16 码元承载，跨层无损携带
// NUL/孤立代理等全部码元
struct TransferReqDto {
    std::u16string sessionId;                        // 本次传输唯一标识
    std::u16string senderDeviceId;                   // 发送端设备标识
    std::u16string senderName;                       // 发送端显示名称
    bool isDirectory = false;                        // 是否目录传输
    std::u16string rootName;                         // 根目录名
    std::int32_t totalFiles = 0;                     // 文件总数
    std::int64_t totalBytes = 0;                     // 总字节数
    std::int32_t protocolVersion = 0;                // 协议版本
    std::vector<TransferReqFileDto> files;           // 文件清单（原序）
    std::vector<std::u16string> emptyDirectories;    // 空目录（清单原序）
};

// 编码结果：成功时 bytes 为完整非空 Compact JSON；失败时 bytes 清空、
// error 非 None 且 detail 携带原因
struct TransferReqEncodeResult {
    // 错误分类：None=成功；EmptyOutput=产出为空；EncodingFailed=内部异常
    enum class Error { None, EmptyOutput, EncodingFailed };
    std::string bytes;
    Error error = Error::None;
    std::string detail;
};

class TransferReqEncoder {
public:
    // 编码十键 DTO 为紧凑 JSON；声明域内全总——资源异常内部捕获转显式
    // 错误，不抛入调用方
    static TransferReqEncodeResult encode(const TransferReqDto &dto);
};

}  // namespace gy::core
