/**
* @file    json_value_core.h
* @version 1.2.0
* @date    2026-11-14
* @author  GridYard Team
* @brief   JSON 值模型与访问器纯 C++ 核心（编解码共享原语）
*
* 入站解析族共享的 JSON 机件（与 json_writer_detail.h 同族的共享头
* 做法）：扫描器按 JSON 语法接受输入，并兼容发送端的实际序列化行为
* ——BOM 仅在三个字节齐全时跳过、数字按整数/浮点两级存储归类、字符串
* 转义宽容处理且 \u 码元原样承载、对象重复键保留最后值、嵌套上限 1024、
* 根值之后的多余内容判为失败；访问器给出与发送端一致的取值（toInt
* 精度回检与 int32 往返、整数精确、字符串十进制全串消费、非数型取
* 默认值）。值字符串以 UTF-16 码元承载，NUL/孤立代理无损。
*/

#pragma once

#include <cstdint>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace gy::core {

// JSON 值类型：数字按整数/浮点两级存储区分，
// 其余类型按值形态归类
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

// JSON 值模型：对象键值对按解析序存储，重复键覆写原位（查找取最后值）
struct JsonValue {
    JsonType type = JsonType::Null;  // 区分空值和未定义的成员
    bool b = false;  // 仅布尔值读此项
    std::int64_t i = 0;  // 整数不经浮点转换，保留字节数精度
    double d = 0.0;  // 容纳带小数或指数的数字
    std::u16string s;  // 保留转义中的 UTF-16 码元
    std::vector<JsonValue> arr;  // 按输入顺序保留数组元素
    std::vector<std::pair<std::u16string, JsonValue>> obj;  // 重复键原位替换

    // 对象成员用递归键值容器保存自身，析构若在类内生成会遭遇尚未完整的键值对类型，
    // 故析构在类外定义；拷贝与移动显式默认，保留搬移语义以免整棵子树被深拷贝。
    JsonValue() = default;
    // 仅置类型的便捷构造：供 Undefined 等无负载值直接写成 JsonValue{类型}
    explicit JsonValue(JsonType initialType) : type(initialType) {}
    JsonValue(const JsonValue &) = default;
    JsonValue(JsonValue &&) = default;
    JsonValue &operator=(const JsonValue &) = default;
    JsonValue &operator=(JsonValue &&) = default;
    ~JsonValue();

    // 数值型判定：整数字面量与浮点字面量同为数值型
    bool isNumber() const { return type == JsonType::Int64 || type == JsonType::Double; }

    // 缺键返回空指针，以便与显式写入的空值区分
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

// 析构体在类型完整处生成，逐成员默认释放
inline JsonValue::~JsonValue() = default;

// 严格根解析：BOM 跳过、单值、根值后不得有余料；失败返回 false（调用
// 方按自身宽松面处理）。资源耗尽类异常向外传播，不内吞
bool parseJson(std::string_view bytes, JsonValue &out);

// Undefined 单例：缺键与非对象根的取值承载
const JsonValue &jsonUndefined();

// 访问器语义：
// toBool——仅 Bool 取值否则默认；toInt——Int64 走 int32 往返校验、
// Double 走精度回检（非精确整数面落默认值）；toInteger——Int64 取值、
// Double 走精度回检（非精确整数面落默认值）、
// 其余类型默认值；toString——仅 String 取值否则空；toLongLong——
// 整数精确、双精度 qRound64 半程离零、字符串十进制全串
// 消费、布尔 1/0、空值与其余 0
bool jsonToBool(const JsonValue &v, bool defaultValue);
std::int32_t jsonToInt(const JsonValue &v, std::int32_t defaultValue);
std::int64_t jsonToInteger(const JsonValue &v, std::int64_t defaultValue);
std::u16string jsonToString(const JsonValue &v);
std::int64_t jsonToLongLong(const JsonValue &v);

}  // namespace gy::core
