/**
* @file    IncomingFile.cpp
* @version 0.2.1
* @date    2026-11-14
* @author  GridYard Team
* @brief   单文件临时存储与同名避让实现
*
* 使用独占创建和不覆盖的链接操作，避免检查与发布之间覆盖其他文件。
*/

#include "IncomingFile.h"
#include "PicoSha2.h"

#include <cerrno>
#include <cstdlib>
#include <fcntl.h>
#include <unistd.h>
#include <vector>

// 仅接受单个文件名，临时文件与最终文件位于同一目录
IncomingFile::IncomingFile(const std::filesystem::path &directory, const std::string &name, std::uint64_t size,
                           const std::string &sha256)
    : _directory{directory}
    , _name{name}
    , _expectedDigest{sha256}
    , _digest{std::make_unique<picosha2::hash256_one_by_one>()}
    , _expected{size}
{
    for (auto &digit : _expectedDigest) {
        if (digit >= 'A' && digit <= 'F') digit += 'a' - 'A';
        if (!((digit >= '0' && digit <= '9') || (digit >= 'a' && digit <= 'f'))) {
            _failed = true;
            return;
        }
    }
    if (_expectedDigest.size() != 64 || name.empty() || name == "." || name == ".."
        || name.find('/') != std::string::npos || name.find('\0') != std::string::npos) {
        _failed = true;
        return;
    }
    const auto pattern = (_directory / ".gridyard-XXXXXX").string();
    std::vector<char> buffer{pattern.begin(), pattern.end()};
    buffer.push_back('\0');
    _file = ::mkstemp(buffer.data());
    if (_file < 0) {
        _failed = true;
        return;
    }
    try {
        _temporary = buffer.data();
    } catch (...) {
        ::close(_file);
        ::unlink(buffer.data());
        throw;
    }
}

// 生命周期结束时清除半成品
IncomingFile::~IncomingFile()
{
    if (_file >= 0) ::close(_file);
    if (!_temporary.empty()) ::unlink(_temporary.c_str());
}

// 未出错且描述符仍打开时可以接收数据
bool IncomingFile::ready() const
{
    return !_failed && _file >= 0;
}

// 检查偏移和剩余长度后完整写入，避免越界和断续数据
bool IncomingFile::append(std::uint64_t offset, std::span<const std::uint8_t> bytes)
{
    if (!ready() || offset != _written || bytes.size() > _expected - _written) {
        _failed = true;
        return false;
    }
    std::size_t done = 0;
    while (done < bytes.size()) {
        const auto count = ::write(_file, bytes.data() + done, bytes.size() - done);
        if (count < 0 && errno == EINTR) continue;
        if (count <= 0) {
            _failed = true;
            return false;
        }
        done += static_cast<std::size_t>(count);
    }
    if (!bytes.empty()) _digest->process(bytes.begin(), bytes.end());
    _written += done;
    return true;
}

// 以不覆盖的链接创建最终文件，冲突时保留扩展名并递增编号
std::filesystem::path IncomingFile::publish()
{
    if (!ready() || _written != _expected) {
        _failed = true;
        return {};
    }
    _digest->finish();
    if (picosha2::get_hash_hex_string(*_digest) != _expectedDigest) {
        _failed = true;
        return {};
    }
    if (::close(_file) != 0) {
        _file = -1;
        _failed = true;
        return {};
    }
    _file = -1;
    const std::filesystem::path original{_name};
    for (unsigned int index = 0; index < 10000; ++index) {
        const auto name = index == 0 ? _name
            : original.stem().string() + " (" + std::to_string(index) + ")" + original.extension().string();
        const auto destination = _directory / name;
        if (::link(_temporary.c_str(), destination.c_str()) == 0) {
            if (::unlink(_temporary.c_str()) == 0) _temporary.clear();
            return destination;
        }
        if (errno != EEXIST) break;
    }
    _failed = true;
    return {};
}
