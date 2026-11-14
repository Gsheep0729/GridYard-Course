/**
* @file    data_chunk_codec_core.h
* @version 8.3.0
* @date    2026-11-14
* @author  GridYard Team
* @brief   DataChunk 20字节定宽大端头纯 C++ 编解码器
*
* 发送端构造与接收端解码 DataChunk 20 字节大端头的纯 C++ 内部实现：
* 固定 std::array<uint8_t,20> 编码与 std::optional 加 span 解码在全
* u32/u64 值域总计 noexcept，无堆分配、无值域校验、无错误分支；帧头
* 与载荷上限仍由 FrameCodecCore 负责，写序与旧 QDataStream 逐字节一致。
*/

#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>

namespace gy::core {

// DataChunk 20 字节头 DTO：四字段无符号原宽（与旧 quint32/quint64 同域）
struct DataChunkHeaderDto {
    std::uint32_t fileIndex = 0;    // 文件索引
    std::uint64_t offset = 0;       // 文件内字节偏移
    std::uint32_t chunkSize = 0;    // 声明块大小（与实际体长解耦）
    std::uint32_t isLastChunk = 0;  // 末块标记（接受集=任意 u32，仅==1 判末块）
};

// 编码/解码器：encode 按线上序大端移位直写定宽 20 字节，全值域总计
// noexcept；decode 对 <20 输入返回空、>=20 只读前 20（等价旧
// payload.left(20) 读语义），尾部由调用方承担
class DataChunkHeaderCodec {
public:
    // 定宽头长度
    static constexpr std::size_t kHeaderSize = 20;

    // 编码四字段 DTO 为 20 字节大端头（无分配无失败分支）
    static std::array<std::uint8_t, kHeaderSize> encode(const DataChunkHeaderDto &header) noexcept;

    // 解码只读字节视图为 DTO；size<20 返回空，>=20 只取前 20
    static std::optional<DataChunkHeaderDto> decode(std::span<const std::uint8_t> bytes) noexcept;
};

}  // namespace gy::core
