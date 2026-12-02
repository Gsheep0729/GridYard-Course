/**
* @file    ReceiveSession.h
* @version 0.2.1
* @date    2026-11-14
* @author  GridYard Team
* @brief   单文件接收会话
*
* 准入后等待用户决定，再检查数据块并在保存成功后生成回执。
* 临时文件 IncomingFile 是单次接收的操作级资源句柄：由文件 Worker 创建，
* 经 shared_ptr 作为跨线程交接令牌交给本会话；本会话接管后是唯一逻辑所有者，
* 关闭与删除随会话在传输线程执行，其他线程不再共享访问。
*/

#pragma once

#include <cstdint>
#include <filesystem>
#include <memory>
#include <span>
#include <string>
#include <string_view>

class IncomingFile;

// 单笔会话的处理阶段
class ReceiveSession {
public:
    enum class State { Waiting, Receiving, Saved, Rejected, Failed };
    // 解析并校验单文件请求
    ReceiveSession(std::string_view request, std::filesystem::path directory);
    // 未完成的接收随会话销毁清理
    ~ReceiveSession();
    ReceiveSession(const ReceiveSession &) = delete;
    ReceiveSession &operator=(const ReceiveSession &) = delete;

    // 返回当前会话状态
    State state() const;
    // 返回已校验的会话标识
    const std::u16string &session() const;
    // 返回已校验的来源名称
    const std::u16string &sender() const;
    // 返回已校验的文件名
    const std::u16string &name() const;
    // 返回声明的文件大小
    std::uint64_t size() const;
    // 返回成功写入的字节数
    std::uint64_t received() const;
    // 返回成功保存后的实际路径
    const std::filesystem::path &savedPath() const;
    // 接受或拒绝请求，返回发送给对端的响应载荷
    std::string decide(bool accept);
    // 按冻结的请求信息准备临时文件
    std::shared_ptr<IncomingFile> prepareFile() const;
    // 接管准备结果后生成响应
    std::string decidePrepared(std::shared_ptr<IncomingFile> file);
    // 忙时结束请求并返回关联会话的失败响应
    std::string unavailable();
    // 消费数据块载荷，最后一块或失败时返回确认载荷
    std::string chunk(std::span<const std::uint8_t> payload);
    // 连接终止时清除半成品
    void disconnected();

private:
    // 构造含会话标识的确认载荷
    std::string receipt(bool saved) const;

    State _state{State::Failed};  // 当前阶段
    std::filesystem::path _directory;  // 本次接收目录
    std::filesystem::path _savedPath;  // 发布后的实际路径
    std::u16string _session;  // 请求中的会话标识
    std::u16string _sender;  // 请求中的发送方名称
    std::u16string _name;  // 请求中的单文件名
    std::string _fileName;  // 编码为 UTF-8 的文件名
    std::string _digest;  // 声明的摘要
    std::uint64_t _size{0};  // 声明字节数
    std::uint64_t _received{0};  // 已写入字节数
    std::shared_ptr<IncomingFile> _file;  // 跨线程交接令牌，接管后为唯一逻辑所有者
};

// 发送端严格核对保存回执的会话、文件和成功标志
bool validSaveReceipt(std::string_view payload, std::u16string_view session);
