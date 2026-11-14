/**
* @file    transfer_req_parser.cpp
* @version 8.3.0
* @date    2026-11-14
* @author  GridYard Team
* @brief   传输请求帧入站解析纯 C++ 核心实现
*
* 旧 QJson 观测语义的等价实现（req-oracle-r2 快照 113 行逐行对账）：
* JSON 机件（扫描器/值模型/访问器）自本文件原位抽取至 json_value_core
* 共享层（REQ-IN 批已验语义，113 行差分矩阵为回归安全网），本文件保留
* 传输请求域逻辑与路径面（qdir.cpp/qfilesystementry.cpp：cleanPath 段
* 归一、unix 绝对路径判据、fileName 末分隔符截取）。
*/

#include "core/codec/transfer_req_parser.h"

#include "core/codec/json_value_core.h"

#include <limits>
#include <string_view>
#include <utility>
#include <vector>

namespace gy::core {
namespace {

// —— 路径面（qdir.cpp / qfilesystementry.cpp 同面） ——

// unix 判据：仅以 '/' 起始为绝对路径
bool pathIsAbsolute(std::u16string_view path)
{
    return !path.empty() && path.front() == u'/';
}

// 段归一：折叠冗余分隔、丢弃 "."、相对根内 ".." 弹栈、根外 ".." 保留、
// 空结果回 "."（qt_normalizePathSegments 相对面 + 尾斜杠剥离）
std::u16string pathClean(std::u16string_view path)
{
    if (path.empty()) {
        return std::u16string(path);
    }
    std::vector<std::u16string_view> stack;
    std::size_t i = 0;
    while (i < path.size()) {
        while (i < path.size() && path[i] == u'/') {
            ++i;
        }
        const std::size_t begin = i;
        while (i < path.size() && path[i] != u'/') {
            ++i;
        }
        if (i == begin) {
            break;
        }
        const std::u16string_view segment = path.substr(begin, i - begin);
        if (segment == u".") {
            continue;
        }
        if (segment == u"..") {
            if (!stack.empty() && stack.back() != u"..") {
                stack.pop_back();
            } else {
                stack.push_back(segment);
            }
            continue;
        }
        stack.push_back(segment);
    }
    if (stack.empty()) {
        return u".";
    }
    std::u16string joined;
    for (std::size_t k = 0; k < stack.size(); ++k) {
        if (k != 0) {
            joined.push_back(u'/');
        }
        joined.append(stack[k]);
    }
    return joined;
}

bool pathIsSafeRelative(std::u16string_view path)
{
    if (path.empty() || pathIsAbsolute(path)) {
        return false;
    }
    const std::u16string cleaned = pathClean(path);
    return cleaned != u".." && cleaned.substr(0, 3) != u"../";
}

// QFileSystemEntry::fileName 同面：末分隔符之后子串（无分隔符即原文）
std::u16string pathFileName(std::u16string_view path)
{
    const std::size_t slash = path.rfind(u'/');
    return std::u16string(slash == std::u16string_view::npos ? path : path.substr(slash + 1));
}

}  // namespace

TransferReqParsed parseTransferReq(std::string_view bytes)
{
    TransferReqParsed result;

    JsonValue root;
    if (!parseJson(bytes, root) || root.type != JsonType::Object) {
        result.rejected = true;
        result.error = TransferReqParsed::Error::InvalidPayload;
        return result;
    }

    // 必串提取（requireString 同面：isString 且非空才取值）
    auto requireString = [&root](std::u16string_view key) -> std::u16string {
        const JsonValue *val = root.find(key);
        if (val != nullptr && val->type == JsonType::String && !val->s.empty()) {
            return val->s;
        }
        return {};
    };
    result.sessionId = requireString(u"session_id");
    result.senderDeviceId = requireString(u"sender_device_id");
    result.senderName = requireString(u"sender_name");

    auto reject = [&result](TransferReqParsed::Error error) {
        result.rejected = true;
        result.error = error;
        return result;
    };

    if (result.sessionId.empty() || result.senderDeviceId.empty() || result.senderName.empty()) {
        return reject(TransferReqParsed::Error::InvalidPayload);
    }

    const JsonValue *totalFilesValue = root.find(u"total_files");
    if (totalFilesValue == nullptr || !totalFilesValue->isNumber()) {
        return reject(TransferReqParsed::Error::InvalidPayload);
    }
    const JsonValue *totalBytesValue = root.find(u"total_bytes");
    if (totalBytesValue == nullptr || !totalBytesValue->isNumber()) {
        return reject(TransferReqParsed::Error::InvalidPayload);
    }
    const JsonValue *filesValue = root.find(u"files");
    if (filesValue == nullptr || filesValue->type != JsonType::Array) {
        return reject(TransferReqParsed::Error::InvalidPayload);
    }

    const JsonValue *isDirectoryValue = root.find(u"is_directory");
    result.isDirectory = jsonToBool(isDirectoryValue ? *isDirectoryValue : jsonUndefined(), false);
    const JsonValue *rootNameValue = root.find(u"root_name");
    result.rootName = jsonToString(rootNameValue ? *rootNameValue : jsonUndefined());
    result.totalFiles = jsonToInt(*totalFilesValue, 0);
    result.totalBytes = jsonToLongLong(*totalBytesValue);

    // 协议版本：主版本不一致拒绝会话，次版本差异安全降级（警告面属
    // worker，解析域无副作用不判次版本）。本地版本 kProtocolVersion=
    // 0x0100 与 src/shared/protocol.h:35 对齐——核心层不反向依赖
    // shared 头，数值变化面由差分矩阵版本槽兜底
    constexpr std::uint16_t kLocalProtocolVersion = 0x0100;
    const JsonValue *versionValue = root.find(u"protocol_version");
    const JsonValue &version = versionValue ? *versionValue : jsonUndefined();
    const auto senderVersion = static_cast<std::uint16_t>(jsonToInt(version, 0));
    if (senderVersion > 0) {
        const auto senderMajor = static_cast<std::uint8_t>(senderVersion >> 8);
        const auto localMajor = static_cast<std::uint8_t>(kLocalProtocolVersion >> 8);
        if (senderMajor != localMajor) {
            return reject(TransferReqParsed::Error::ProtocolMismatch);
        }
    }

    if (result.rootName.empty() || pathFileName(result.rootName) != result.rootName) {
        return reject(TransferReqParsed::Error::InvalidFileName);
    }

    // 文件清单逐项：toObject 宽松面、三字段提取、负数拒、路径安全拒
    std::int64_t computedTotalBytes = 0;
    for (const JsonValue &fileValue : filesValue->arr) {
        const JsonValue &fileObj = fileValue.type == JsonType::Object ? fileValue : jsonUndefined();
        TransferReqParsedFile item;
        const JsonValue *rel = fileObj.find(u"relative_path");
        item.relativePath = rel ? jsonToString(*rel) : std::u16string();
        const JsonValue *size = fileObj.find(u"size_bytes");
        item.sizeBytes = size ? jsonToLongLong(*size) : 0;
        const JsonValue *sha = fileObj.find(u"sha256");
        item.sha256 = sha ? jsonToString(*sha) : std::u16string();
        if (item.sizeBytes < 0) {
            return reject(TransferReqParsed::Error::InvalidPayload);
        }
        if (!pathIsSafeRelative(item.relativePath)) {
            return reject(TransferReqParsed::Error::InvalidFilePath);
        }
        if (item.sizeBytes > std::numeric_limits<std::int64_t>::max() - computedTotalBytes) {
            return reject(TransferReqParsed::Error::InvalidPayload);
        }
        computedTotalBytes += item.sizeBytes;
        result.files.push_back(std::move(item));
    }

    // 空目录逐项：toArray 宽松面（非数组得空）+ 逐项 toString + 路径安全
    const JsonValue *directoriesValue = root.find(u"empty_directories");
    if (directoriesValue != nullptr && directoriesValue->type == JsonType::Array) {
        for (const JsonValue &directory : directoriesValue->arr) {
            const std::u16string relativePath = jsonToString(directory);
            if (!pathIsSafeRelative(relativePath)) {
                return reject(TransferReqParsed::Error::InvalidFilePath);
            }
            result.emptyDirectories.push_back(relativePath);
        }
    }

    if (result.totalFiles != static_cast<std::int32_t>(result.files.size())) {
        return reject(TransferReqParsed::Error::FileListMismatch);
    }
    if (result.totalBytes != computedTotalBytes) {
        return reject(TransferReqParsed::Error::InvalidPayload);
    }

    return result;
}

}  // namespace gy::core
