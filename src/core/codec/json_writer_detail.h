/**
* @file    json_writer_detail.h
* @version 8.3.0
* @date    2026-11-14
* @author  GridYard Team
* @brief   核心出站编码器共享的 JSON 字符串/整数写出原语
*
* chunk_ack_encoder 与 transfer_req_encoder 两个出站编码器共享的
* UTF-16 码元转义与精确十进制写出实现：四原语逐字来自块确认编码器
* 既有匿名命名空间（行为与冻结 r2 基线及 25 件捕获原件一致），
* appendInt64 为请求编码器 64 位字段新增。仅限核心编码器 .cpp 内部
* 消费，不构成公共接口，不引入通用 JSON 框架。
*/

#pragma once

#include <charconv>
#include <cstdint>
#include <string>
#include <string_view>

namespace gy::core::detail {

// 追加 \uXXXX 四位小写十六进制（其余控制码与孤立代理转义共用）
inline void appendHex4(std::string &out, std::uint16_t value)
{
    static constexpr char kHex[] = "0123456789abcdef";
    out.push_back('\\');
    out.push_back('u');
    out.push_back(kHex[(value >> 12) & 0xF]);
    out.push_back(kHex[(value >> 8) & 0xF]);
    out.push_back(kHex[(value >> 4) & 0xF]);
    out.push_back(kHex[value & 0xF]);
}

// 追加 index 处单个码元的转义或 UTF-8 字节；合法代理对时置 pairConsumed
// 由调用方跳过低位单元
inline void appendUnit(std::string &out, std::u16string_view text, std::size_t index,
                       bool &pairConsumed)
{
    const char16_t unit = text[index];
    // 五快捷短转义与引号反斜杠
    switch (unit) {
    case u'"':
        out.append("\\\"");
        return;
    case u'\\':
        out.append("\\\\");
        return;
    case u'\b':
        out.append("\\b");
        return;
    case u'\f':
        out.append("\\f");
        return;
    case u'\n':
        out.append("\\n");
        return;
    case u'\r':
        out.append("\\r");
        return;
    case u'\t':
        out.append("\\t");
        return;
    default:
        break;
    }

    // 其余控制码（含 NUL）按 \u00xx 小写
    if (unit < 0x20) {
        appendHex4(out, unit);
        return;
    }

    // 高代理：后随合法低代理合并为 4 字节 UTF-8，否则孤立转义保留
    if (unit >= 0xD800 && unit <= 0xDBFF) {
        if (index + 1 < text.size() && text[index + 1] >= 0xDC00
            && text[index + 1] <= 0xDFFF) {
            const char32_t codePoint = 0x10000 + ((char32_t(unit) - 0xD800) << 10)
                + (char32_t(text[index + 1]) - 0xDC00);
            out.push_back(char(0xF0 | (codePoint >> 18)));
            out.push_back(char(0x80 | ((codePoint >> 12) & 0x3F)));
            out.push_back(char(0x80 | ((codePoint >> 6) & 0x3F)));
            out.push_back(char(0x80 | (codePoint & 0x3F)));
            pairConsumed = true;
            return;
        }
        appendHex4(out, unit);
        return;
    }

    // 孤立低代理：转义保留
    if (unit >= 0xDC00 && unit <= 0xDFFF) {
        appendHex4(out, unit);
        return;
    }

    // BMP 非代理码元按 UTF-8（ASCII 单字节/U+0080~U+07FF 两字节/其余三字节）
    if (unit < 0x80) {
        out.push_back(char(unit));
        return;
    }
    if (unit < 0x800) {
        out.push_back(char(0xC0 | (unit >> 6)));
        out.push_back(char(0x80 | (unit & 0x3F)));
        return;
    }
    out.push_back(char(0xE0 | (unit >> 12)));
    out.push_back(char(0x80 | ((unit >> 6) & 0x3F)));
    out.push_back(char(0x80 | (unit & 0x3F)));
}

// 追加带引号转义字符串；空串产出 ""
inline void appendQuoted(std::string &out, std::u16string_view text)
{
    out.push_back('"');
    for (std::size_t i = 0; i < text.size(); ++i) {
        bool pairConsumed = false;
        appendUnit(out, text, i, pairConsumed);
        if (pairConsumed) {
            ++i;
        }
    }
    out.push_back('"');
}

// 追加有符号整数精确十进制（不经浮点）
inline void appendInt(std::string &out, std::int32_t value)
{
    char buffer[16] = {};
    const auto result = std::to_chars(buffer, buffer + sizeof(buffer), value);
    out.append(buffer, result.ptr);
}

// 追加有符号 64 位整数精确十进制（不经浮点；请求编码器 int64 字段使用）
inline void appendInt64(std::string &out, std::int64_t value)
{
    char buffer[32] = {};
    const auto result = std::to_chars(buffer, buffer + sizeof(buffer), value);
    out.append(buffer, result.ptr);
}

}  // namespace gy::core::detail
