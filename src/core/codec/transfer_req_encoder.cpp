/**
* @file    transfer_req_encoder.cpp
* @version 1.2.0
* @date    2026-11-14
* @author  GridYard Team
* @brief   传输请求帧十键出站纯 C++ 编码器实现
*
* 顶层键按字母序输出：empty_directories/files/
* is_directory/protocol_version/root_name/sender_device_id/sender_name/
* session_id/total_bytes/total_files，文件项 file_index/relative_path/
* sha256/size_bytes；字符串转义/UTF-8/孤立代理语义与块确认编码器共享
* detail 原语（输出与块确认编码器逐字节一致）；int64 std::to_chars
* 精确十进制不经浮点。成功产出必为完整非空 Compact JSON。
*/

#include "core/codec/transfer_req_encoder.h"

#include "core/codec/json_writer_detail.h"

#include <utility>

namespace gy::core {

// 编码十键 DTO 为紧凑 JSON；资源异常内部捕获转显式错误，不抛入调用方
TransferReqEncodeResult TransferReqEncoder::encode(const TransferReqDto &dto)
{
    TransferReqEncodeResult result;
    try {
        std::string bytes;
        bytes.reserve(256 + dto.sessionId.size() * 3 + dto.senderDeviceId.size() * 3
                      + dto.senderName.size() * 3 + dto.rootName.size() * 3);
        bytes.append("{\"empty_directories\":[");
        for (std::size_t i = 0; i < dto.emptyDirectories.size(); ++i) {
            if (i != 0) {
                bytes.push_back(',');
            }
            detail::appendQuoted(bytes, dto.emptyDirectories[i]);
        }
        bytes.append("],\"files\":[");
        for (std::size_t i = 0; i < dto.files.size(); ++i) {
            if (i != 0) {
                bytes.push_back(',');
            }
            bytes.append("{\"file_index\":");
            detail::appendInt(bytes, dto.files[i].fileIndex);
            bytes.append(",\"relative_path\":");
            detail::appendQuoted(bytes, dto.files[i].relativePath);
            bytes.append(",\"sha256\":");
            detail::appendQuoted(bytes, dto.files[i].sha256);
            bytes.append(",\"size_bytes\":");
            detail::appendInt64(bytes, dto.files[i].sizeBytes);
            bytes.push_back('}');
        }
        bytes.append("],\"is_directory\":");
        bytes.append(dto.isDirectory ? "true" : "false");
        bytes.append(",\"protocol_version\":");
        detail::appendInt(bytes, dto.protocolVersion);
        bytes.append(",\"root_name\":");
        detail::appendQuoted(bytes, dto.rootName);
        bytes.append(",\"sender_device_id\":");
        detail::appendQuoted(bytes, dto.senderDeviceId);
        bytes.append(",\"sender_name\":");
        detail::appendQuoted(bytes, dto.senderName);
        bytes.append(",\"session_id\":");
        detail::appendQuoted(bytes, dto.sessionId);
        bytes.append(",\"total_bytes\":");
        detail::appendInt64(bytes, dto.totalBytes);
        bytes.append(",\"total_files\":");
        detail::appendInt(bytes, dto.totalFiles);
        bytes.push_back('}');

        if (bytes.empty()) {
            result.error = TransferReqEncodeResult::Error::EmptyOutput;
            result.detail = "编码产出为空";
            return result;
        }
        result.bytes = std::move(bytes);
        result.error = TransferReqEncodeResult::Error::None;
        return result;
    } catch (const std::exception &e) {
        result.bytes.clear();
        result.error = TransferReqEncodeResult::Error::EncodingFailed;
        result.detail = e.what();
        return result;
    } catch (...) {
        result.bytes.clear();
        result.error = TransferReqEncodeResult::Error::EncodingFailed;
        result.detail = "未知编码异常";
        return result;
    }
}

}  // namespace gy::core
