/**
* @file    SingleFileRequest.cpp
* @version 0.2.1
* @date    2026-11-14
* @author  GridYard Team
* @brief   单文件请求字段验证
*
* 在通用解析器之外收窄为单文件，并拒绝丢失或类型错误的必填字段。
*/

#include "SingleFileRequest.h"

#include "codec/json_value_core.h"
#include "codec/transfer_req_parser.h"

#include <string>

namespace {
// 必须存在且不能包含文件系统或界面无法表达的空字符
bool validText(const gy::core::JsonValue *value)
{
    return value != nullptr && value->type == gy::core::JsonType::String && !value->s.empty()
        && value->s.find(u'\0') == std::u16string::npos;
}

// 摘要按十六进制编码，兼容大小写
bool validDigest(const gy::core::JsonValue *value)
{
    if (!validText(value) || value->s.size() != 64) return false;
    for (const auto digit : value->s) {
        if (!((digit >= u'0' && digit <= u'9') || (digit >= u'a' && digit <= u'f')
              || (digit >= u'A' && digit <= u'F'))) return false;
    }
    return true;
}
}

// 先检查必填字段类型，再复用通用请求解析及版本校验
bool validSingleFileRequest(std::string_view request)
{
    using namespace gy::core;
    JsonValue root;
    if (!parseJson(request, root) || root.type != JsonType::Object) return false;
    if (!validText(root.find(u"session_id")) || !validText(root.find(u"sender_device_id"))
        || !validText(root.find(u"sender_name")) || !validText(root.find(u"root_name"))) return false;
    const auto *directory = root.find(u"is_directory");
    const auto *count = root.find(u"total_files");
    const auto *total = root.find(u"total_bytes");
    const auto *files = root.find(u"files");
    const auto *version = root.find(u"protocol_version");
    if (directory == nullptr || directory->type != JsonType::Bool || directory->b
        || count == nullptr || count->type != JsonType::Int64 || count->i != 1
        || total == nullptr || total->type != JsonType::Int64 || total->i < 0
        || files == nullptr || files->type != JsonType::Array || files->arr.size() != 1
        || version == nullptr || version->type != JsonType::Int64 || version->i < 0 || version->i > 65535
        || (version->i != 0 && (version->i >> 8) != 1)) return false;
    const auto &file = files->arr.front();
    if (file.type != JsonType::Object) return false;
    const auto *name = file.find(u"relative_path");
    const auto *size = file.find(u"size_bytes");
    const auto *index = file.find(u"file_index");
    const auto *rootName = root.find(u"root_name");
    if (!validText(name) || name->s == u"." || name->s == u".."
        || name->s.find(u'/') != std::u16string::npos || name->s != rootName->s
        || size == nullptr || size->type != JsonType::Int64 || size->i != total->i
        || index == nullptr || index->type != JsonType::Int64 || index->i != 0
        || !validDigest(file.find(u"sha256"))) return false;
    const auto *emptyDirectories = root.find(u"empty_directories");
    if (emptyDirectories != nullptr
        && (emptyDirectories->type != JsonType::Array || !emptyDirectories->arr.empty())) return false;
    return !parseTransferReq(request).rejected;
}
