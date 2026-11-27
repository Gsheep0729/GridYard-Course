/**
* @file    data_chunk_codec_core.cpp
* @version 1.2.0
* @date    2026-11-14
* @author  GridYard Team
* @brief   DataChunk 20字节定宽大端头编解码实现
*
* 大端移位直写直读（与 FrameCodecCore 的 u32 组装同范式），全值域
* 总计 noexcept：定宽 20 字节输出无分配无失败分支，解码短输入返回
* 空而不解引用尾部。
*/

#include "data_chunk_codec_core.h"

namespace gy::core {

// 按线上序大端移位直写 20 字节：fileIndex(4)+offset(8)+chunkSize(4)+isLastChunk(4)
std::array<std::uint8_t, DataChunkHeaderCodec::kHeaderSize>
DataChunkHeaderCodec::encode(const DataChunkHeaderDto &header) noexcept
{
    std::array<std::uint8_t, kHeaderSize> bytes{};
    bytes[0] = static_cast<std::uint8_t>(header.fileIndex >> 24);
    bytes[1] = static_cast<std::uint8_t>(header.fileIndex >> 16);
    bytes[2] = static_cast<std::uint8_t>(header.fileIndex >> 8);
    bytes[3] = static_cast<std::uint8_t>(header.fileIndex);
    bytes[4] = static_cast<std::uint8_t>(header.offset >> 56);
    bytes[5] = static_cast<std::uint8_t>(header.offset >> 48);
    bytes[6] = static_cast<std::uint8_t>(header.offset >> 40);
    bytes[7] = static_cast<std::uint8_t>(header.offset >> 32);
    bytes[8] = static_cast<std::uint8_t>(header.offset >> 24);
    bytes[9] = static_cast<std::uint8_t>(header.offset >> 16);
    bytes[10] = static_cast<std::uint8_t>(header.offset >> 8);
    bytes[11] = static_cast<std::uint8_t>(header.offset);
    bytes[12] = static_cast<std::uint8_t>(header.chunkSize >> 24);
    bytes[13] = static_cast<std::uint8_t>(header.chunkSize >> 16);
    bytes[14] = static_cast<std::uint8_t>(header.chunkSize >> 8);
    bytes[15] = static_cast<std::uint8_t>(header.chunkSize);
    bytes[16] = static_cast<std::uint8_t>(header.isLastChunk >> 24);
    bytes[17] = static_cast<std::uint8_t>(header.isLastChunk >> 16);
    bytes[18] = static_cast<std::uint8_t>(header.isLastChunk >> 8);
    bytes[19] = static_cast<std::uint8_t>(header.isLastChunk);
    return bytes;
}

// 短输入返回空；>=20 只读前 20 字节大端组装，尾部忽略，无值域校验
std::optional<DataChunkHeaderDto>
DataChunkHeaderCodec::decode(std::span<const std::uint8_t> bytes) noexcept
{
    if (bytes.size() < kHeaderSize) {
        return std::nullopt;
    }
    DataChunkHeaderDto header;
    header.fileIndex = (static_cast<std::uint32_t>(bytes[0]) << 24)
        | (static_cast<std::uint32_t>(bytes[1]) << 16)
        | (static_cast<std::uint32_t>(bytes[2]) << 8)
        | static_cast<std::uint32_t>(bytes[3]);
    header.offset = (static_cast<std::uint64_t>(bytes[4]) << 56)
        | (static_cast<std::uint64_t>(bytes[5]) << 48)
        | (static_cast<std::uint64_t>(bytes[6]) << 40)
        | (static_cast<std::uint64_t>(bytes[7]) << 32)
        | (static_cast<std::uint64_t>(bytes[8]) << 24)
        | (static_cast<std::uint64_t>(bytes[9]) << 16)
        | (static_cast<std::uint64_t>(bytes[10]) << 8)
        | static_cast<std::uint64_t>(bytes[11]);
    header.chunkSize = (static_cast<std::uint32_t>(bytes[12]) << 24)
        | (static_cast<std::uint32_t>(bytes[13]) << 16)
        | (static_cast<std::uint32_t>(bytes[14]) << 8)
        | static_cast<std::uint32_t>(bytes[15]);
    header.isLastChunk = (static_cast<std::uint32_t>(bytes[16]) << 24)
        | (static_cast<std::uint32_t>(bytes[17]) << 16)
        | (static_cast<std::uint32_t>(bytes[18]) << 8)
        | static_cast<std::uint32_t>(bytes[19]);
    return header;
}

}  // namespace gy::core
