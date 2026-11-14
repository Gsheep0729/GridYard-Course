/**
* @file    IncomingFile.h
* @version 0.2.1
* @date    2026-11-14
* @author  GridYard Team
* @brief   单文件接收的临时存储与发布
*
* 在接收目录内独占创建临时文件，按声明长度顺序写入，校验通过后避让同名发布。
*/

#pragma once

#include <cstdint>
#include <filesystem>
#include <memory>
#include <span>
#include <string>

namespace picosha2 {
class hash256_one_by_one;
}

class IncomingFile {
public:
    // 构造时检查文件名并独占创建临时文件
    IncomingFile(const std::filesystem::path &directory, const std::string &name, std::uint64_t size,
                 const std::string &sha256);
    // 删除未发布的临时文件
    ~IncomingFile();
    IncomingFile(const IncomingFile &) = delete;
    IncomingFile &operator=(const IncomingFile &) = delete;

    // 返回当前临时文件是否仍可接收
    bool ready() const;
    // 按声明偏移写入，错误后不能继续发布
    bool append(std::uint64_t offset, std::span<const std::uint8_t> bytes);
    // 完成长度及摘要检查后发布，失败返回空路径
    std::filesystem::path publish();

private:
    std::filesystem::path _directory;  // 接收目录
    std::filesystem::path _temporary;  // 独占的临时文件名
    std::string _name;  // 发送方提供的单文件名
    std::string _expectedDigest;  // 已验证格式的摘要
    std::unique_ptr<picosha2::hash256_one_by_one> _digest;  // 增量摘要状态
    std::uint64_t _expected{0};  // 声明长度
    std::uint64_t _written{0};  // 已写入长度
    int _file{-1};  // 临时文件描述符
    bool _failed{false};  // 出错后不能发布
};
