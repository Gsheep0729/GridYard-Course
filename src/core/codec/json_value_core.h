/**
* @file    json_value_core.h
* @version 8.3.0
* @date    2026-11-14
* @author  GridYard Team
* @brief   QJson 等价 JSON 值模型与访问器纯 C++ 核心（编解码共享原语）
*
* 入站解析族共享的 JSON 机件（json_writer_detail.h 同族先例：编解码
* 原语经共享头供多消费方）：扫描器按 qjsonparser.cpp 语法面接受（BOM
* 跳过含"仅三字节不跳"怪癖、数字两级存储按 isInt 全串消费归类、字符
* 串转义宽容面与 \u 原样码元、对象重复键保留最后值、嵌套上限 1024、
* 根级 GarbageAtEnd）；访问器按 qjsonvalue.cpp/qvariant.cpp 精确复制
* （toInt 精度回检默认值与 int32 往返、toVariant 整数精确与双精度
* qRound64、字符串十进制全串消费、非数型默认值）。值字符串以 UTF-16
* 码元承载，NUL/孤立代理无损。语义由 req-oracle-r2 113 行与
* rsp-oracle 快照逐行对账冻结，非 Qt 源码复制。
*/

#pragma once

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace gy::core {

// JSON 值类型：数字按 qjsonparser 两级存储区分为 Int64/Double，
// 其余类型与 QCborValue 分类一致
enum class JsonType {
    Null,
    Bool,
    Int64,
    Double,
    String,
    Array,
    Object,
    Undefined,
};

// JSON 值模型：对象键值对按解析序存储，重复键覆写原位（查找取最后
// 值，与 QJson stable_sort+unique-last 后的结果一致）
struct JsonValue {
    JsonType type = JsonType::Null;
    bool b = false;
    std::int64_t i = 0;
    double d = 0.0;
    std::u16string s;
    std::vector<JsonValue> arr;
    std::vector<std::pair<std::u16string, JsonValue>> obj;

    // 对齐 QJsonValue::isDouble：整数字面量与浮点字面量同为数值型
    bool isNumber() const { return type == JsonType::Int64 || type == JsonType::Double; }

    const JsonValue *find(std::u16string_view key) const
    {
        for (const auto &entry : obj) {
            if (entry.first == key) {
                return &entry.second;
            }
        }
        return nullptr;
    }
};

// 严格根解析：BOM 跳过+单值+GarbageAtEnd；失败返回 false（调用方按
// 自身宽松面处理）。与 QJsonDocument::fromJson 同契约：资源耗尽类异常
// 向外传播，不内吞
bool parseJson(std::string_view bytes, JsonValue &out);

// Undefined 单例：缺键与非对象根的取值承载
const JsonValue &jsonUndefined();

// 访问器语义（qjsonvalue.cpp/qvariant.cpp 同面）：
// toBool——仅 Bool 取值否则默认；toInt——Int64 走 int32 往返校验、
// Double 走精度回检（非精确整数面落默认值）；toInteger——Int64 取值、
// Double 走 convertDoubleTo<qint64> 精度回检（非精确整数面落默认值）、
// 其余类型默认值；toString——仅 String 取值否则空；toVariant().
// toLongLong——整数精确、双精度 qRound64 半程离零、字符串十进制全串
// 消费、布尔 1/0、空值与其余 0
bool jsonToBool(const JsonValue &v, bool defaultValue);
std::int32_t jsonToInt(const JsonValue &v, std::int32_t defaultValue);
std::int64_t jsonToInteger(const JsonValue &v, std::int64_t defaultValue);
std::u16string jsonToString(const JsonValue &v);
std::int64_t jsonToLongLong(const JsonValue &v);

}  // namespace gy::core
