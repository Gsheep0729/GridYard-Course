/**
* @file    InstanceRegistry.cpp
* @version 1.1.0
* @date    2026-11-24
* @author  GridYard Team
* @brief   本机实例运行期注册表实现
*
* 条目与请求都是单行 JSON，由本模块独占读写。读取只认自己写出的键序与
* 类型，任何不符整条丢弃，避免把半截内容当成有效实例。
*/

#include "InstanceRegistry.h"

#include <algorithm>
#include <charconv>
#include <cstdlib>
#include <ctime>
#include <fstream>
#include <iterator>
#include <string_view>
#include <system_error>
#include <utility>

#include <unistd.h>

#include "codec/json_writer_detail.h"

namespace {

constexpr std::size_t kMaxFileBytes = 4096;  // 条目与请求都是单行小文件

// 模块自己生成的标识都是 ASCII，逐字节提升即可，不做转码
std::u16string toUtf16(const std::string &text)
{
    std::u16string result;
    result.reserve(text.size());
    for (const char value : text) {
        result.push_back(static_cast<char16_t>(static_cast<unsigned char>(value)));
    }
    return result;
}

// 读取完整小文件，超过上限按读取失败处理
bool readTextFile(const std::filesystem::path &path, std::string &text)
{
    std::ifstream in{path, std::ios::binary};
    if (!in) return false;
    std::string content{std::istreambuf_iterator<char>{in}, std::istreambuf_iterator<char>{}};
    if (content.size() > kMaxFileBytes) return false;
    text = std::move(content);
    return true;
}

// 原子写入：先写临时文件再改名，避免读到写了一半的条目
bool writeTextFile(const std::filesystem::path &target, const std::string &content)
{
    auto temporary = target;
    temporary += ".tmp";
    {
        std::ofstream out{temporary, std::ios::trunc | std::ios::binary};
        if (!out) return false;
        out << content;
        out.close();
        if (!out) {
            std::error_code ignored;
            std::filesystem::remove(temporary, ignored);
            return false;
        }
    }
    std::error_code error;
    std::filesystem::rename(temporary, target, error);
    if (error) {
        std::error_code ignored;
        std::filesystem::remove(temporary, ignored);
        return false;
    }
    return true;
}

// 单行 JSON 的顺序读取器，只认本模块的键名、键序与值类型
class LineReader {
public:
    explicit LineReader(const std::string &text)
        : _text{text}
    {
    }

    // 匹配固定文本
    bool literal(std::string_view expected)
    {
        if (_text.compare(_pos, expected.size(), expected) != 0) return false;
        _pos += expected.size();
        return true;
    }

    // 读取不带前导零的十进制整数
    bool integer(std::int64_t &value)
    {
        std::size_t end = _pos;
        if (end < _text.size() && _text[end] == '-') ++end;
        const std::size_t digits = end;
        while (end < _text.size() && _text[end] >= '0' && _text[end] <= '9') ++end;
        if (end == digits) return false;
        const auto result = std::from_chars(_text.data() + _pos, _text.data() + end, value);
        if (result.ec != std::errc{} || result.ptr != _text.data() + end) return false;
        _pos = end;
        return true;
    }

    // 读取不含转义与控制字符的引号字符串
    bool string(std::string &value)
    {
        if (_pos >= _text.size() || _text[_pos] != '"') return false;
        const std::size_t begin = ++_pos;
        while (_pos < _text.size() && _text[_pos] != '"') {
            const auto unit = static_cast<unsigned char>(_text[_pos]);
            if (unit == '\\' || unit < 0x20) return false;
            ++_pos;
        }
        if (_pos >= _text.size()) return false;
        value.assign(_text, begin, _pos - begin);
        ++_pos;
        return true;
    }

    // 只允许结尾空白，其余内容都算格式不符
    bool finish()
    {
        while (_pos < _text.size()) {
            const char value = _text[_pos];
            if (value != ' ' && value != '\t' && value != '\r' && value != '\n') return false;
            ++_pos;
        }
        return true;
    }

private:
    const std::string &_text;  // 待解析行
    std::size_t _pos{0};  // 当前读取位置
};

// 条目目录中以 .json 结尾的文件名
bool isEntryFile(const std::filesystem::path &path)
{
    return path.extension() == ".json";
}

}

// 默认按环境变量解析运行目录，供调用方省略参数
InstanceRegistry::InstanceRegistry(std::filesystem::path runtimeRoot)
    : _root{runtimeRoot.empty() ? std::filesystem::path{} : runtimeRoot / "GridYard"}
    , _available{!runtimeRoot.empty()}
{
    if (_available) {
        _instances = _root / "instances";
        _requests = _root / "requests";
    }
}

// 环境目录全缺时停用，界面照常工作
bool InstanceRegistry::available() const { return _available; }
// 条目目录只读暴露
const std::filesystem::path &InstanceRegistry::instanceDirectory() const { return _instances; }
// 请求目录只读暴露
const std::filesystem::path &InstanceRegistry::requestDirectory() const { return _requests; }

// 编号限定在界面可见的 0 至 9，超出直接拒绝
bool InstanceRegistry::writeEntry(const RegistryEntry &entry)
{
    if (!_available || entry.instance < 0 || entry.instance > 9) return false;
    std::error_code error;
    std::filesystem::create_directories(_instances, error);
    if (error) return false;
    std::string line;
    line.append("{\"instance\":");
    gy::core::detail::appendInt(line, entry.instance);
    line.append(",\"pid\":");
    gy::core::detail::appendInt64(line, static_cast<std::int64_t>(entry.pid));
    line.append(",\"procStart\":");
    gy::core::detail::appendInt64(line, static_cast<std::int64_t>(entry.procStart));
    line.append(",\"bootId\":");
    gy::core::detail::appendQuoted(line, toUtf16(entry.bootId));
    line.append(",\"name\":");
    gy::core::detail::appendQuoted(line, toUtf16(entry.name));
    line.append(",\"port\":");
    gy::core::detail::appendInt(line, entry.port);
    line.append(",\"startedAt\":");
    gy::core::detail::appendInt64(line, entry.startedAt);
    line.append("}\n");
    return writeTextFile(_instances / (std::to_string(entry.instance) + ".json"), line);
}

// 读取全部可解析条目，按编号排序方便界面稳定显示
std::vector<RegistryEntry> InstanceRegistry::readAll() const
{
    std::vector<RegistryEntry> entries;
    if (!_available) return entries;
    std::error_code error;
    std::filesystem::directory_iterator iterator{_instances, error};
    if (error) return entries;
    for (const auto &item : iterator) {
        if (!isEntryFile(item.path())) continue;
        std::string text;
        if (!readTextFile(item.path(), text)) continue;
        RegistryEntry entry;
        if (!parseEntry(text, entry)) continue;
        entries.push_back(std::move(entry));
    }
    std::sort(entries.begin(), entries.end(), [](const auto &left, const auto &right) {
        return left.instance < right.instance;
    });
    return entries;
}

// 删除条目只动表项，实例数据由其他入口处理
bool InstanceRegistry::removeEntry(int instance)
{
    if (!_available || instance < 0 || instance > 9) return false;
    std::error_code error;
    return std::filesystem::remove(_instances / (std::to_string(instance) + ".json"), error);
}

// 仅无条目或可核实进程已退出时允许继续检查编号锁
bool InstanceRegistry::confirmedStopped(int instance) const
{
    if (!_available || instance < 0 || instance > 9) return false;
    const auto path = _instances / (std::to_string(instance) + ".json");
    std::error_code error;
    const auto status = std::filesystem::symlink_status(path, error);
    if (error == std::errc::no_such_file_or_directory) return true;
    if (error || !std::filesystem::is_regular_file(status)) return false;
    std::string text;
    RegistryEntry entry;
    return readTextFile(path, text) && parseEntry(text, entry) && entry.instance == instance
        && entry.pid != currentPid() && !isAlive(entry);
}

// 自身条目不算“其他实例”，避免把自己列进本机测试段
bool InstanceRegistry::isAlive(const RegistryEntry &entry) const
{
    if (entry.pid == currentPid()) return false;
    return isProcessAlive(entry.pid, entry.procStart, entry.bootId);
}

// 三项身份同时匹配才算存活，读不到启动时刻的条目按无法确认处理
bool InstanceRegistry::isProcessAlive(long pid, unsigned long long procStart, const std::string &bootId) const
{
    if (pid <= 0 || procStart == 0 || bootId.empty()) return false;
    if (bootId != currentBootId()) return false;
    char state = 0;
    unsigned long long start = 0;
    if (!readProcessStat(pid, state, start)) return false;
    if (state == 'Z') return false;
    return start == procStart;
}

// 清理过期与损坏条目；自身条目留给正常退出删除
std::size_t InstanceRegistry::pruneExpired()
{
    if (!_available) return 0;
    std::size_t removed = 0;
    std::error_code error;
    std::filesystem::directory_iterator iterator{_instances, error};
    if (error) return 0;
    for (const auto &item : iterator) {
        if (!isEntryFile(item.path())) continue;
        RegistryEntry entry;
        std::string text;
        bool expired = true;
        if (readTextFile(item.path(), text) && parseEntry(text, entry)) {
            if (entry.pid == currentPid()) continue;
            expired = !isAlive(entry);
        }
        if (!expired) continue;
        std::error_code ignored;
        if (std::filesystem::remove(item.path(), ignored)) ++removed;
    }
    return removed;
}

// 请求文件带 pid 与启动时刻，多个实例同时请求也不会互相覆盖
bool InstanceRegistry::writeOpenRequest()
{
    if (!_available) return false;
    const long pid = currentPid();
    const auto start = processStart(pid);
    OpenRequest request;
    request.pid = pid;
    request.procStart = start;
    request.bootId = currentBootId();
    request.at = static_cast<std::int64_t>(std::time(nullptr));
    std::error_code error;
    std::filesystem::create_directories(_requests, error);
    if (error) return false;
    std::string line;
    line.append("{\"pid\":");
    gy::core::detail::appendInt64(line, static_cast<std::int64_t>(request.pid));
    line.append(",\"procStart\":");
    gy::core::detail::appendInt64(line, static_cast<std::int64_t>(request.procStart));
    line.append(",\"bootId\":");
    gy::core::detail::appendQuoted(line, toUtf16(request.bootId));
    line.append(",\"at\":");
    gy::core::detail::appendInt64(line, request.at);
    line.append("}\n");
    const auto name = "open-" + std::to_string(request.pid) + "-" + std::to_string(request.procStart) + ".json";
    return writeTextFile(_requests / name, line);
}

// 读取全部请求，损坏内容整条丢弃
std::vector<OpenRequest> InstanceRegistry::readOpenRequests() const
{
    std::vector<OpenRequest> requests;
    if (!_available) return requests;
    std::error_code error;
    std::filesystem::directory_iterator iterator{_requests, error};
    if (error) return requests;
    for (const auto &item : iterator) {
        if (!isEntryFile(item.path())) continue;
        std::string text;
        if (!readTextFile(item.path(), text)) continue;
        OpenRequest request;
        if (!parseRequest(text, request)) continue;
        request.path = item.path();
        requests.push_back(std::move(request));
    }
    return requests;
}

// 删除请求文件，失败时由调用方下轮再试
bool InstanceRegistry::removeOpenRequest(const OpenRequest &request)
{
    if (!_available) return false;
    auto path = request.path;
    if (path.empty()) {
        const auto name = "open-" + std::to_string(request.pid) + "-" + std::to_string(request.procStart) + ".json";
        path = _requests / name;
    }
    std::error_code error;
    return std::filesystem::remove(path, error);
}

// 当前进程号，未额外判断平台
long InstanceRegistry::currentPid() { return static_cast<long>(::getpid()); }

// 读 /proc 下的启动时刻字段，进程不存在时返回 0
unsigned long long InstanceRegistry::processStart(long pid)
{
    char state = 0;
    unsigned long long start = 0;
    if (!readProcessStat(pid, state, start)) return 0;
    return start;
}

// 内核 boot id 用于识别重启后残留的条目
std::string InstanceRegistry::currentBootId()
{
    std::string text;
    if (!readTextFile("/proc/sys/kernel/random/boot_id", text)) return {};
    while (!text.empty() && (text.back() == '\n' || text.back() == '\r' || text.back() == ' ')) {
        text.pop_back();
    }
    return text;
}

// 运行目录优先取 tmpfs，其次缓存目录，都没有则不落地
std::filesystem::path InstanceRegistry::resolveRuntimeRoot()
{
    const auto fromEnvironment = [](const char *name) {
        const char *value = std::getenv(name);
        return value != nullptr && value[0] != '\0' ? std::filesystem::path{value} : std::filesystem::path{};
    };
    auto root = fromEnvironment("XDG_RUNTIME_DIR");
    if (!root.empty()) return root;
    root = fromEnvironment("XDG_CACHE_HOME");
    if (!root.empty()) return root;
    root = fromEnvironment("HOME");
    if (!root.empty()) return root / ".cache";
    return {};
}

// 条目固定七键，顺序与写出时一致
bool InstanceRegistry::parseEntry(const std::string &line, RegistryEntry &entry)
{
    LineReader reader{line};
    std::int64_t instance = 0;
    std::int64_t pid = 0;
    std::int64_t procStart = 0;
    std::int64_t port = 0;
    std::int64_t startedAt = 0;
    std::string bootId;
    std::string name;
    if (!reader.literal("{\"instance\":") || !reader.integer(instance)) return false;
    if (!reader.literal(",\"pid\":") || !reader.integer(pid)) return false;
    if (!reader.literal(",\"procStart\":") || !reader.integer(procStart)) return false;
    if (!reader.literal(",\"bootId\":") || !reader.string(bootId)) return false;
    if (!reader.literal(",\"name\":") || !reader.string(name)) return false;
    if (!reader.literal(",\"port\":") || !reader.integer(port)) return false;
    if (!reader.literal(",\"startedAt\":") || !reader.integer(startedAt)) return false;
    if (!reader.literal("}") || !reader.finish()) return false;
    if (instance < 0 || instance > 9 || pid <= 0 || procStart < 0) return false;
    if (port < 1 || port > 65535 || startedAt < 0) return false;
    entry.instance = static_cast<int>(instance);
    entry.pid = static_cast<long>(pid);
    entry.procStart = static_cast<unsigned long long>(procStart);
    entry.bootId = std::move(bootId);
    entry.name = std::move(name);
    entry.port = static_cast<std::uint16_t>(port);
    entry.startedAt = startedAt;
    return true;
}

// 请求固定四键
bool InstanceRegistry::parseRequest(const std::string &line, OpenRequest &request)
{
    LineReader reader{line};
    std::int64_t pid = 0;
    std::int64_t procStart = 0;
    std::int64_t at = 0;
    std::string bootId;
    if (!reader.literal("{\"pid\":") || !reader.integer(pid)) return false;
    if (!reader.literal(",\"procStart\":") || !reader.integer(procStart)) return false;
    if (!reader.literal(",\"bootId\":") || !reader.string(bootId)) return false;
    if (!reader.literal(",\"at\":") || !reader.integer(at)) return false;
    if (!reader.literal("}") || !reader.finish()) return false;
    if (pid <= 0 || procStart < 0 || at < 0) return false;
    request.pid = static_cast<long>(pid);
    request.procStart = static_cast<unsigned long long>(procStart);
    request.bootId = std::move(bootId);
    request.at = at;
    return true;
}

// 解析 /proc/<pid>/stat：截掉含空格的 comm 后，第 22 字段即启动时刻
bool InstanceRegistry::readProcessStat(long pid, char &state, unsigned long long &start)
{
    if (pid <= 0) return false;
    std::ifstream in{"/proc/" + std::to_string(pid) + "/stat"};
    if (!in) return false;
    std::string line;
    if (!std::getline(in, line)) return false;
    const auto close = line.rfind(')');
    if (close == std::string::npos) return false;
    std::vector<std::string_view> fields;
    std::string_view rest{line};
    rest.remove_prefix(close + 1);
    std::size_t position = 0;
    while (position < rest.size()) {
        while (position < rest.size() && rest[position] == ' ') ++position;
        const std::size_t begin = position;
        while (position < rest.size() && rest[position] != ' ') ++position;
        if (position > begin) fields.push_back(rest.substr(begin, position - begin));
    }
    // 字段 3 起排列，字段 22 的下标为 19
    if (fields.size() < 20 || fields[0].empty()) return false;
    state = fields[0].front();
    const auto &text = fields[19];
    const auto result = std::from_chars(text.data(), text.data() + text.size(), start);
    return result.ec == std::errc{} && result.ptr == text.data() + text.size();
}
