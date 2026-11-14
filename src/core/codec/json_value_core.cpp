/**
* @file    json_value_core.cpp
* @version 8.3.0
* @date    2026-11-14
* @author  GridYard Team
* @brief   QJson 等价 JSON 值模型与访问器纯 C++ 核心实现
*
* 自 transfer_req_parser.cpp 原位抽取的共享机件（REQ-IN 批已验语义，
* 113 行差分矩阵为回归安全网）：扫描器与访问器实现逐字保持，仅命名
* 空间上移至编解码共享层。
*/

#include "core/codec/json_value_core.h"

#include <charconv>
#include <cmath>
#include <limits>
#include <utility>

namespace gy::core {
namespace {

bool isDigit(char c)
{
    return c >= '0' && c <= '9';
}

bool isHexDigit(char c)
{
    return isDigit(c) || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F');
}

unsigned hexValue(char c)
{
    if (c >= '0' && c <= '9') {
        return static_cast<unsigned>(c - '0');
    }
    if (c >= 'a' && c <= 'f') {
        return static_cast<unsigned>(c - 'a' + 0xA);
    }
    return static_cast<unsigned>(c - 'A' + 0xA);
}

// qjsonparser.cpp eatSpace 同面：空白仅空格/制表/换行/回车
bool isSpace(char c)
{
    return c == ' ' || c == '\t' || c == '\n' || c == '\r';
}

// 严格 UTF-8 解码（qjsonparser scanUtf8Char 同面：非法序列即拒）；
// 成功时给出码点并推进 pos
bool decodeUtf8(std::string_view bytes, std::size_t &pos, char32_t &cp)
{
    const auto lead = static_cast<unsigned char>(bytes[pos]);
    if (lead < 0x80) {
        cp = lead;
        ++pos;
        return true;
    }
    std::size_t extra = 0;
    char32_t value = 0;
    if ((lead & 0xE0) == 0xC0) {
        extra = 1;
        value = lead & 0x1F;
    } else if ((lead & 0xF0) == 0xE0) {
        extra = 2;
        value = lead & 0x0F;
    } else if ((lead & 0xF8) == 0xF0) {
        extra = 3;
        value = lead & 0x07;
    } else {
        return false;
    }
    if (pos + extra >= bytes.size()) {
        return false;
    }
    for (std::size_t k = 1; k <= extra; ++k) {
        const auto cont = static_cast<unsigned char>(bytes[pos + k]);
        if ((cont & 0xC0) != 0x80) {
            return false;
        }
        value = value << 6 | (cont & 0x3F);
    }
    // 过长编码与代理区拒（QUtf8Functions::nextUcs4FromUtf8 同面）
    const std::size_t length = extra + 1;
    if ((length == 2 && value < 0x80) || (length == 3 && value < 0x800)
        || (length == 4 && value < 0x10000) || (value >= 0xD800 && value <= 0xDFFF)
        || value > 0x10FFFF) {
        return false;
    }
    pos += extra + 1;
    cp = value;
    return true;
}

void appendCodePoint(std::u16string &out, char32_t cp)
{
    // QChar::fromUcs4 同面：非 BMP 拆代理对，代理区码点原样单单元
    if (cp >= 0x10000) {
        cp -= 0x10000;
        out.push_back(static_cast<char16_t>(0xD800 + (cp >> 10)));
        out.push_back(static_cast<char16_t>(0xDC00 + (cp & 0x3FF)));
    } else {
        out.push_back(static_cast<char16_t>(cp));
    }
}

// convertDoubleTo<qint64> 同面：仅整数值且落在 int64 域可回检成功
// （x86-64 截断+回转相等判据；Tmin 精确点内含）
bool convertDoubleToInt64(double d, std::int64_t &out)
{
    if (!std::isfinite(d)) {
        return false;
    }
    if (d >= 9223372036854775808.0 || d < -9223372036854775808.0) {
        return false;
    }
    const std::int64_t truncated = static_cast<std::int64_t>(d);
    if (static_cast<double>(truncated) == d) {
        out = truncated;
        return true;
    }
    return false;
}

class JsonScanner {
public:
    explicit JsonScanner(std::string_view bytes)
        : bytes_(bytes)
    {
    }

    // 根级入口：BOM 跳过（含"仅三字节不跳"怪癖）+ 单值 + GarbageAtEnd
    bool parseRoot(JsonValue &out)
    {
        if (bytes_.size() > 3 && static_cast<unsigned char>(bytes_[0]) == 0xEF
            && static_cast<unsigned char>(bytes_[1]) == 0xBB
            && static_cast<unsigned char>(bytes_[2]) == 0xBF) {
            pos_ = 3;
        }
        eatSpace();
        if (pos_ >= bytes_.size()) {
            return false;
        }
        if (!parseValue(out)) {
            return false;
        }
        eatSpace();
        return pos_ >= bytes_.size();
    }

private:
    void eatSpace()
    {
        while (pos_ < bytes_.size() && isSpace(bytes_[pos_])) {
            ++pos_;
        }
    }

    bool parseValue(JsonValue &out)
    {
        if (pos_ >= bytes_.size()) {
            return false;
        }
        const char c = bytes_[pos_];
        switch (c) {
        case 'n':
            return parseLiteral(out, "null", JsonType::Null);
        case 't':
            return parseLiteral(out, "true", JsonType::Bool, true);
        case 'f':
            return parseLiteral(out, "false", JsonType::Bool, false);
        case '"':
            return parseString(out);
        case '[':
            return parseArray(out);
        case '{':
            return parseObject(out);
        default:
            return parseNumber(out);
        }
    }

    bool parseLiteral(JsonValue &out, const char *literal, JsonType type, bool b = false)
    {
        const std::string_view expect(literal);
        if (bytes_.compare(pos_, expect.size(), expect) != 0) {
            return false;
        }
        pos_ += expect.size();
        out.type = type;
        out.b = b;
        return true;
    }

    bool parseString(JsonValue &out)
    {
        std::u16string text;
        if (!parseStringInto(text)) {
            return false;
        }
        out.type = JsonType::String;
        out.s = std::move(text);
        return true;
    }

    bool parseStringInto(std::u16string &out)
    {
        ++pos_;  // 开引号
        while (pos_ < bytes_.size()) {
            const char c = bytes_[pos_];
            if (c == '"') {
                ++pos_;
                return true;
            }
            if (c == '\\') {
                ++pos_;
                if (pos_ >= bytes_.size()) {
                    return false;
                }
                const char esc = bytes_[pos_];
                ++pos_;
                switch (esc) {
                case '"':
                    out.push_back(u'"');
                    break;
                case '\\':
                    out.push_back(u'\\');
                    break;
                case '/':
                    out.push_back(u'/');
                    break;
                case 'b':
                    out.push_back(u'\b');
                    break;
                case 'f':
                    out.push_back(u'\f');
                    break;
                case 'n':
                    out.push_back(u'\n');
                    break;
                case 'r':
                    out.push_back(u'\r');
                    break;
                case 't':
                    out.push_back(u'\t');
                    break;
                case 'u': {
                    if (pos_ + 4 > bytes_.size()) {
                        return false;
                    }
                    char32_t unit = 0;
                    for (int k = 0; k < 4; ++k) {
                        if (!isHexDigit(bytes_[pos_])) {
                            return false;
                        }
                        unit = unit << 4 | hexValue(bytes_[pos_]);
                        ++pos_;
                    }
                    // \u 码元原样承载：孤立代理不合并、代理对不重组
                    // （qjsonparser scanEscapeSequence + NM6/NM8 快照实证）
                    out.push_back(static_cast<char16_t>(unit));
                    break;
                }
                default:
                    // QJson 宽容面：非标准转义按该字面字符承载
                    appendCodePoint(out, static_cast<unsigned char>(esc));
                    break;
                }
                continue;
            }
            char32_t cp = 0;
            if (!decodeUtf8(bytes_, pos_, cp)) {
                return false;
            }
            appendCodePoint(out, cp);
        }
        return false;  // 未闭合
    }

    bool parseNumber(JsonValue &out)
    {
        const std::size_t start = pos_;
        bool isInt = true;
        if (pos_ < bytes_.size() && bytes_[pos_] == '-') {
            ++pos_;
        }
        if (pos_ < bytes_.size() && bytes_[pos_] == '0') {
            ++pos_;
        } else {
            while (pos_ < bytes_.size() && isDigit(bytes_[pos_])) {
                ++pos_;
            }
        }
        if (pos_ < bytes_.size() && bytes_[pos_] == '.') {
            ++pos_;
            while (pos_ < bytes_.size() && isDigit(bytes_[pos_])) {
                isInt = isInt && bytes_[pos_] == '0';
                ++pos_;
            }
        }
        if (pos_ < bytes_.size() && (bytes_[pos_] == 'e' || bytes_[pos_] == 'E')) {
            isInt = false;
            ++pos_;
            if (pos_ < bytes_.size() && (bytes_[pos_] == '-' || bytes_[pos_] == '+')) {
                ++pos_;
            }
            while (pos_ < bytes_.size() && isDigit(bytes_[pos_])) {
                ++pos_;
            }
        }
        const std::string_view token = bytes_.substr(start, pos_ - start);

        if (isInt) {
            std::int64_t n = 0;
            const auto [ptr, ec] = std::from_chars(token.data(), token.data() + token.size(), n);
            if (ec == std::errc() && ptr == token.data() + token.size()) {
                out.type = JsonType::Int64;
                out.i = n;
                return true;
            }
        }
        double d = 0.0;
        const auto [ptr, ec] = std::from_chars(token.data(), token.data() + token.size(), d);
        if (ec != std::errc() || ptr != token.data() + token.size()) {
            // 溢出或非零下溢使整个报文失效，不能留下其余字段继续分发。
            return false;
        }
        std::int64_t asInt = 0;
        if (convertDoubleToInt64(d, asInt)) {
            out.type = JsonType::Int64;
            out.i = asInt;
        } else {
            out.type = JsonType::Double;
            out.d = d;
        }
        return true;
    }

    bool parseArray(JsonValue &out)
    {
        if (++nesting_ > 1024) {
            return false;
        }
        ++pos_;  // '['
        out.type = JsonType::Array;
        eatSpace();
        if (pos_ < bytes_.size() && bytes_[pos_] == ']') {
            ++pos_;
            --nesting_;
            return true;
        }
        while (pos_ < bytes_.size()) {
            eatSpace();
            JsonValue item;
            if (!parseValue(item)) {
                return false;
            }
            out.arr.push_back(std::move(item));
            eatSpace();
            if (pos_ >= bytes_.size()) {
                return false;
            }
            if (bytes_[pos_] == ']') {
                ++pos_;
                --nesting_;
                return true;
            }
            if (bytes_[pos_] != ',') {
                return false;
            }
            ++pos_;
        }
        return false;
    }

    bool parseObject(JsonValue &out)
    {
        if (++nesting_ > 1024) {
            return false;
        }
        ++pos_;  // '{'
        out.type = JsonType::Object;
        eatSpace();
        if (pos_ < bytes_.size() && bytes_[pos_] == '}') {
            ++pos_;
            --nesting_;
            return true;
        }
        while (pos_ < bytes_.size()) {
            eatSpace();
            if (pos_ >= bytes_.size() || bytes_[pos_] != '"') {
                return false;
            }
            std::u16string key;
            if (!parseStringInto(key)) {
                return false;
            }
            eatSpace();
            if (pos_ >= bytes_.size() || bytes_[pos_] != ':') {
                return false;
            }
            ++pos_;
            eatSpace();
            JsonValue value;
            if (!parseValue(value)) {
                return false;
            }
            // 重复键覆写原位：查找与 QJson unique-last 后一致取最后值
            bool replaced = false;
            for (auto &entry : out.obj) {
                if (entry.first == key) {
                    entry.second = std::move(value);
                    replaced = true;
                    break;
                }
            }
            if (!replaced) {
                out.obj.emplace_back(std::move(key), std::move(value));
            }
            eatSpace();
            if (pos_ >= bytes_.size()) {
                return false;
            }
            if (bytes_[pos_] == '}') {
                ++pos_;
                --nesting_;
                return true;
            }
            if (bytes_[pos_] != ',') {
                return false;
            }
            ++pos_;
            eatSpace();
            // 严格面：尾逗号即错（qjsonparser ValueSeparator 后 EndObject
            // 报 MissingObject）
            if (pos_ < bytes_.size() && bytes_[pos_] == '}') {
                return false;
            }
        }
        return false;
    }

    std::string_view bytes_;
    std::size_t pos_ = 0;
    int nesting_ = 0;
};

}  // namespace

bool parseJson(std::string_view bytes, JsonValue &out)
{
    JsonScanner scanner(bytes);
    return scanner.parseRoot(out);
}

const JsonValue &jsonUndefined()
{
    static const JsonValue undefined{JsonType::Undefined};
    return undefined;
}

bool jsonToBool(const JsonValue &v, bool defaultValue)
{
    return v.type == JsonType::Bool ? v.b : defaultValue;
}

// toInt：Int64 走 int32 往返校验；Double 走 convertDoubleTo<int> 精度
// 回检（非精确整数面落默认值——NM12/PV8 定谳面）
std::int32_t jsonToInt(const JsonValue &v, std::int32_t defaultValue)
{
    if (v.type == JsonType::Int64) {
        const std::int32_t wrapped = static_cast<std::int32_t>(v.i);
        return static_cast<std::int64_t>(wrapped) == v.i ? wrapped : defaultValue;
    }
    if (v.type == JsonType::Double) {
        std::int64_t asInt = 0;
        if (convertDoubleToInt64(v.d, asInt)
            && asInt >= std::numeric_limits<std::int32_t>::min()
            && asInt <= std::numeric_limits<std::int32_t>::max()) {
            return static_cast<std::int32_t>(asInt);
        }
        return defaultValue;
    }
    return defaultValue;
}

// toInteger 同面（qjsonvalue.cpp:725-745 convertDoubleTo<qint64> 语义）：
// Int64 直接取值；Double 走精度回检——仅整数值且落在 int64 域才转换，
// 非精确整数面落默认值（T25-T28 快照：2^53+1 精确/2.5 落默认）；串型/
// 布尔/空值与其余类型落默认值。与 jsonToLongLong（toVariant().
// toLongLong 语义，串型十进制消费）语义不同，二者并存
std::int64_t jsonToInteger(const JsonValue &v, std::int64_t defaultValue)
{
    if (v.type == JsonType::Int64) {
        return v.i;
    }
    if (v.type == JsonType::Double) {
        std::int64_t asInt = 0;
        return convertDoubleToInt64(v.d, asInt) ? asInt : defaultValue;
    }
    return defaultValue;
}

// qRound64 同面：qRound 半程离零 + int64 域检查；越界面不在矩阵内按 0
// 承载并申报
std::int64_t qRound64(double d)
{
    if (!std::isfinite(d) || d >= 9223372036854775808.0 || d < -9223372036854775808.0) {
        return 0;
    }
    return d >= 0.0 ? static_cast<std::int64_t>(std::floor(d + 0.5))
                    : static_cast<std::int64_t>(std::ceil(d - 0.5));
}

// toVariant().toLongLong 同面：整数精确；双精度 qRound64 舍入；字符串
// 十进制全串消费（QString::toLongLong 基面）；布尔 1/0；空值/其余 0
std::int64_t jsonToLongLong(const JsonValue &v)
{
    switch (v.type) {
    case JsonType::Int64:
        return v.i;
    case JsonType::Double:
        return qRound64(v.d);
    case JsonType::String: {
        std::size_t pos = 0;
        while (pos < v.s.size() && (v.s[pos] == u' ' || v.s[pos] == u'\t' || v.s[pos] == u'\n'
                                    || v.s[pos] == u'\r')) {
            ++pos;
        }
        bool negative = false;
        if (pos < v.s.size() && (v.s[pos] == u'+' || v.s[pos] == u'-')) {
            negative = v.s[pos] == u'-';
            ++pos;
        }
        if (pos >= v.s.size()) {
            return 0;
        }
        std::int64_t value = 0;
        bool any = false;
        for (; pos < v.s.size() && v.s[pos] >= u'0' && v.s[pos] <= u'9'; ++pos) {
            any = true;
            value = value * 10 + (v.s[pos] - u'0');
        }
        if (!any || pos != v.s.size()) {
            return 0;
        }
        return negative ? -value : value;
    }
    case JsonType::Bool:
        return v.b ? 1 : 0;
    case JsonType::Null:
    case JsonType::Undefined:
    case JsonType::Array:
    case JsonType::Object:
    default:
        return 0;
    }
}

std::u16string jsonToString(const JsonValue &v)
{
    return v.type == JsonType::String ? v.s : std::u16string();
}

}  // namespace gy::core
