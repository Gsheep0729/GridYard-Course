/**
* @file    TransferService.cpp
* @version 0.2.1
* @date    2026-11-14
* @author  GridYard Team
* @brief   单文件会话与 TCP 帧路由
*
* 网络事件与投递任务都在归属线程串行处理，阻塞文件任务交执行器。
*/

#include "TransferService.h"

#include "TransferTimeout.h"
#include "ReceiveSession.h"
#include "SendSession.h"
#include "TcpListener.h"
#include "codec/data_chunk_codec_core.h"
#include "codec/frame_codec_core.h"
#include "codec/transfer_control_parser.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <deque>
#include <optional>
#include <future>
#include <map>
#include <mutex>
#include <set>
#include <string_view>
#include <thread>
#include <utility>
#include <vector>

namespace {
constexpr std::uint32_t requestType = 0x0101;
constexpr std::uint32_t responseType = 0x0102;
constexpr std::uint32_t chunkType = 0x0201;
constexpr std::uint32_t receiptType = 0x0301;
constexpr std::uint32_t cancelType = 0x0401;
}

struct TransferService::Impl {
    using PeerId = TcpListener::PeerId;
    std::filesystem::path directory;  // 下一次接收使用的目录
    OfferCallback offer;  // 接收请求通知
    ResultCallback result;  // 单笔终态通知
    TerminalCallback terminalCallback;  // 即时终态通知
    HistoryCallback historyCallback;  // 大小确定后的历史通知
    ProgressCallback progressCallback;  // 字节进度通知
    StageCallback stageCallback;  // 发送准备阶段通知
    ReceiptSender receiptSender;  // 回执发送策略
    OpenDispatcher openDispatcher;  // 连接打开通知派发策略
    Terminal terminal;  // 当前会话的历史元数据
    struct HistoryItem {
        Terminal terminal;  // 原任务终态
        bool ready{false};  // 元数据是否已确定
        bool sizeKnown{false};  // 是否取得真实大小
    };
    struct SizeState {
        bool started{false};  // 是否已有文件任务负责取大小
        bool resolved{false};  // 取值是否已经返回
        std::optional<std::uint64_t> size;  // 无值表示无法取得大小
        std::shared_ptr<HistoryItem> pending;  // 等待大小的原会话终态
    };
    std::map<std::u16string, std::deque<std::shared_ptr<HistoryItem>>> histories;  // 同会话按终态顺序写入
    std::shared_ptr<SizeState> sizeState;  // 当前发送的大小状态
    struct Peer {
        std::unique_ptr<gy::core::FrameCodecCore> codec;  // 流式帧解码器
        std::array<std::uint8_t, 8> header{};  // 等待校验的帧头
        std::size_t headerSize{0};  // 已收到的帧头长度
        std::size_t remaining{0};  // 当前载荷剩余字节
    };
    std::map<PeerId, Peer> peers;  // 各连接的帧边界及解码器
    std::set<PeerId> closing;  // 已结束且等待关闭的连接
    std::shared_ptr<SendSession> sending;  // 当前发送会话
    std::shared_ptr<ReceiveSession> receiving;  // 当前接收会话
    std::uint64_t generation{0};  // 每次准入使用不同代次
    bool preparingReceive{false};  // 接收文件正在创建
    std::shared_ptr<std::atomic_bool> cancelPreparation;  // 当前摘要准备的取消标记
    BlockingTaskRunner blockingRunner;  // 阻塞文件任务执行器，空表示同线程
    std::vector<std::uint8_t> pending;  // 等待写队列空位的数据帧
    std::uint64_t pendingBytes{0};  // 待入队的数据字节数
    PeerId active{0};  // 当前任务的连接
    std::atomic_bool busy{false};  // 准备、连接及传输期间均占用
    std::mutex admissionMutex;  // 关窗和新任务准入共用的闸门
    bool paused{false};  // 清缓存期间拒绝新任务，由准入锁保护
    bool cancelling{false};  // 等待取消确认或保存回执
    using Clock = std::chrono::steady_clock;
    std::chrono::milliseconds idleTimeout;  // 无进展的最长等待时间
    std::optional<Clock::time_point> deadline;  // 归属线程持有的无进展时限
    std::mutex queueMutex;  // 保护业务任务队列
    std::deque<std::pair<Clock::time_point, std::function<void()>>> queue;  // 按到达时间处理的任务
    struct FileFailure {
        std::function<void()> task;  // 预先准备的失败通知
        std::shared_ptr<FileFailure> next;  // 无分配移交的后继
        Clock::time_point at;  // 通知进入队列的时间
    };
    std::shared_ptr<FileFailure> failureHead;  // 文件任务失败队列首项
    FileFailure *failureTail{nullptr};  // 文件任务失败队列末项
    std::atomic_bool stopping{false};  // 停机期间禁止建立新连接
    using ThreadId = decltype(std::this_thread::get_id());  // 归属线程标识
    std::atomic<ThreadId> owner{};  // 会话状态归属线程（默认序）
    TcpListener listener;  // 事件泵、监听器与全部连接

    // 排空已就绪任务，按时间顺序合并普通队列与失败队列
    std::size_t drainQueue()
    {
        std::vector<std::pair<Clock::time_point, std::function<void()>>> tasks;
        {
            std::lock_guard lock{queueMutex};
            tasks.reserve(queue.size());
            auto it = queue.begin();
            FileFailure *failure = failureHead.get();
            while (it != queue.end() || failure) {
                if (failure && (it == queue.end() || failure->at < it->first)) {
                    tasks.emplace_back(failure->at, std::move(failure->task));
                    failure = failure->next.get();
                } else {
                    tasks.push_back(std::move(*it));
                    ++it;
                }
            }
            queue.clear();
            failureHead.reset();
            failureTail = nullptr;
        }
        for (auto &[at, task] : tasks) {
            (void)at;
            if (!task) continue;
            try {
                task();
            } catch (...) {
                // 单条投递任务异常不终止归属线程
            }
        }
        return tasks.size();
    }

    // 向归属线程投递短任务
    bool post(std::function<void()> task, bool requireRunning = false)
    {
        std::lock_guard lock{queueMutex};
        if (requireRunning && stopping.load()) return false;
        queue.emplace_back(Clock::now(), std::move(task));
        return true;
    }

    // 同步查询会话状态，归属线程内允许直接调用
    void call(std::function<void()> task)
    {
        if (stopping.load()) return;
        if (std::this_thread::get_id() == owner.load()) {
            task();
            return;
        }
        auto completion = std::make_shared<std::promise<void>>();
        auto done = completion->get_future();
        const bool queued = post([this, task = std::move(task), completion] {
            try {
                if (!stopping.load()) task();
                completion->set_value();
            } catch (...) {
                completion->set_exception(std::current_exception());
            }
        }, true);
        if (queued) done.get();
    }

    // 递交阻塞文件任务，任务异常经失败队列回到归属线程
    void startFileTask(std::function<void()> task, std::function<void()> onFailure)
    {
        auto failure = std::make_shared<FileFailure>();
        failure->task = std::move(onFailure);
        auto work = [this, task = std::move(task), failure] {
            try {
                task();
            } catch (...) {
                enqueueFailure(failure);
            }
        };
        try {
            auto runner = blockingRunner;  // 拷贝一份，避免归属线程切换时撕裂
            if (!runner) {
                work();  // 单线程托管：直接执行
                return;
            }
            runner(std::move(work));
        } catch (...) {
            enqueueFailure(failure);
        }
    }

    // 将文件任务失败通知按到达时间追加到队列
    void enqueueFailure(const std::shared_ptr<FileFailure> &failure)
    {
        {
            std::lock_guard lock{queueMutex};
            failure->at = Clock::now();
            if (failureTail) failureTail->next = failure;
            else failureHead = failure;
            failureTail = failure.get();
        }
    }

    // 同一会话按终态发生顺序通知历史，不阻塞其他会话
    void flushHistory(std::u16string session)
    {
        for (;;) {
            const auto it = histories.find(session);
            if (it == histories.end() || it->second.empty() || !it->second.front()->ready) return;
            auto item = std::move(it->second.front());
            it->second.pop_front();
            if (it->second.empty()) histories.erase(it);
            if (historyCallback) historyCallback(item->terminal, item->sizeKnown);
        }
    }

    // 将大小结果交还原任务，必要时完成其延迟历史通知
    void completeSize(const std::shared_ptr<SizeState> &state, std::optional<std::uint64_t> size)
    {
        if (state->resolved) return;
        state->resolved = true;
        state->size = size;
        if (sizeState == state && busy && terminal.outgoing && size) {
            terminal.size = *size;
            if (!sending && stageCallback) stageCallback(terminal.session, SendStage::Preparing, 0, *size);
            if (progressCallback) progressCallback(terminal.session, 0, *size);
        }
        if (state->pending) {
            auto item = std::move(state->pending);
            item->ready = true;
            item->sizeKnown = size.has_value();
            if (size) item->terminal.size = *size;
            flushHistory(item->terminal.session);
        }
    }

    // 建立网络回调到归属线程的事件投递
    Impl(std::uint16_t port, std::filesystem::path path, OfferCallback onOffer, ResultCallback onResult,
         std::filesystem::path logPath, std::chrono::milliseconds timeout)
        : directory{std::move(path)}, offer{std::move(onOffer)}, result{std::move(onResult)},
          idleTimeout{timeout}
    {
        (void)logPath;  // 连接日志由客户端注入出口，核心层不写文件
        owner.store(std::this_thread::get_id());
        listener.listen(port, false);
        listener.setCallbacks(
            [this](PeerId id, const std::string &, bool outgoing) {
                post([this, id, outgoing] { opened(id, outgoing); });
            },
            [this](PeerId id, std::vector<std::uint8_t> bytes) {
                const auto at = Clock::now();
                listener.setReadPaused(id, true);
                post([this, id, at, bytes = std::move(bytes)] {
                    if (!bytes.empty()) activity(id, at);
                    read(id, bytes);
                    listener.setReadPaused(id, false);
                });
            },
            [this](PeerId id) { post([this, id] { closed(id); }); },
            [this](PeerId id) {
                const auto at = Clock::now();
                post([this, id, at] {
                    activity(id, at);
                    if (id == active) pump();
                });
            });
    }

    // 活跃传输或取消等待开始时建立无进展窗口
    void startDeadline()
    {
        deadline = TransferTimeout::begin(Clock::now(), idleTimeout);
    }

    // 只接受当前连接在窗口内发生的真实网络进展
    void activity(PeerId id, Clock::time_point at)
    {
        if (id != active || !busy || !deadline) return;
        if (TransferTimeout::advance(deadline, idleTimeout, at) == TransferTimeout::Activity::Expired) expire();
    }

    // 中止滞留连接并发布唯一超时终态
    void expire()
    {
        if (!busy || !deadline) return;
        listener.closePeer(active);
        finish(Result::TimedOut, {});
    }

    // 将完整载荷封装为协议帧并放入有界队列
    bool write(PeerId id, std::uint32_t type, const std::string &payload)
    {
        const auto bytes = gy::core::FrameCodecCore::build(type,
            reinterpret_cast<const std::uint8_t *>(payload.data()), payload.size());
        return !bytes.empty() && listener.write(id, bytes);
    }

    // 建立连接时设置独立的分片组装器
    void opened(PeerId id, bool outgoing)
    {
        auto &peer = peers[id];
        peer.codec = std::make_unique<gy::core::FrameCodecCore>(
            [this, id](std::uint32_t type, std::vector<std::uint8_t> payload) {
                frame(id, type, std::move(payload));
            },
            [this, id](const std::string &) { failPeer(id); });
        if (outgoing) {
            if (!busy || !sending || active != 0) {
                closing.insert(id);
                listener.closePeer(id);
                return;
            }
            active = id;
            if (!write(id, requestType, sending->request())) finish(Result::Failed, {});
            else if (stageCallback) stageCallback(terminal.session, SendStage::WaitingConfirm, 0, terminal.size);
        }
    }

    // 先检查帧头，避免超出单块限制的载荷进入组帧缓冲
    void read(PeerId id, const std::vector<std::uint8_t> &bytes)
    {
        const auto it = peers.find(id);
        if (it == peers.end()) return;
        auto &peer = it->second;
        std::size_t offset = 0;
        while (offset < bytes.size() && !closing.contains(id)) {
            if (peer.headerSize < peer.header.size()) {
                const auto count = std::min(peer.header.size() - peer.headerSize, bytes.size() - offset);
                std::copy_n(bytes.data() + offset, count, peer.header.data() + peer.headerSize);
                peer.headerSize += count;
                offset += count;
                if (peer.headerSize != peer.header.size()) continue;
                const auto header = gy::core::FrameCodecCore::peekHeader(peer.header);
                constexpr std::size_t maxChunk = 8 * 1024 * 1024 + 20;
                if (!header || (header->type != requestType && header->type != responseType
                                && header->type != chunkType && header->type != receiptType
                                && header->type != cancelType)
                    || header->length > (header->type == chunkType ? maxChunk : gy::core::frame::kMaxControlPayload)) {
                    failPeer(id);
                    return;
                }
                peer.remaining = header->length;
                peer.codec->feed(peer.header.data(), peer.header.size());
                if (peer.remaining == 0) peer.headerSize = 0;
            } else {
                const auto count = std::min(peer.remaining, bytes.size() - offset);
                peer.codec->feed(bytes.data() + offset, count);
                offset += count;
                peer.remaining -= count;
                if (peer.remaining == 0) peer.headerSize = 0;
            }
        }
    }

    // 处理请求、响应、数据、回执和取消五类帧
    void frame(PeerId id, std::uint32_t type, std::vector<std::uint8_t> payload)
    {
        if (stopping.load() && id == active) return;
        const std::string_view text{payload.empty() ? "" : reinterpret_cast<const char *>(payload.data()), payload.size()};
        if (type == requestType && id != active) {
            auto candidate = std::make_shared<ReceiveSession>(text, directory);
            if (candidate->state() != ReceiveSession::State::Waiting) {
                closing.insert(id);
                listener.closePeer(id);
                return;
            }
            bool admitted = false;
            {
                std::lock_guard lock{admissionMutex};
                if (!stopping.load() && !paused && !busy) {
                    busy = true;
                    admitted = true;
                }
            }
            if (!admitted) {
                write(id, responseType, candidate->unavailable());
                closing.insert(id);
                listener.finishPeer(id);
                return;
            }
            ++generation;
            active = id;
            receiving = std::move(candidate);
            terminal = {};
            terminal.session = receiving->session();
            terminal.name = receiving->name();
            terminal.peer = receiving->sender();
            terminal.size = receiving->size();
            const Offer value{receiving->sender(), receiving->name(), receiving->size(), receiving->session(), generation};
            auto callback = offer;
            if (callback) callback(value);
            return;
        }
        if (id != active || !busy) {
            closing.insert(id);
            listener.closePeer(id);
            return;
        }
        if (type == cancelType) {
            if (!gy::core::validTransferCancel(text, terminal.session)) {
                finish(Result::Failed, {});
            } else {
                if (!cancelling && !write(id, cancelType, gy::core::encodeTransferCancel(terminal.session, u"取消"))) {
                    finish(Result::Failed, {});
                    return;
                }
                finish(Result::Cancelled, {});
            }
        } else if (cancelling && receiving && type == chunkType) {
            return;
        } else if (sending && type == responseType && sending->state() == SendSession::State::WaitingResponse) {
            sending->response(text);
            if (sending->state() == SendSession::State::Sending) {
                startDeadline();
                pump();
            }
            else if (sending->state() == SendSession::State::Rejected) finish(Result::Rejected, {});
            else finish(Result::Failed, {});
        } else if (sending && type == receiptType && sending->state() == SendSession::State::WaitingReceipt) {
            sending->receipt(text);
            finish(sending->state() == SendSession::State::Saved ? Result::Saved : Result::Failed, {});
        } else if (receiving && type == chunkType && receiving->state() == ReceiveSession::State::Receiving) {
            const auto response = receiving->chunk(payload);
            terminal.processed = receiving->received();
            if (progressCallback) progressCallback(terminal.session, terminal.processed, terminal.size);
            // 已经发布的末块不能因关窗改记失败；未发布的半成品仍按中断清理
            if (stopping.load() && receiving->state() != ReceiveSession::State::Saved) {
                finish(Result::Failed, {});
                return;
            }
            if (!response.empty()) {
                const bool saved = receiving->state() == ReceiveSession::State::Saved;
                const auto path = receiving->savedPath();
                const auto sendReceipt = [this, id, &response] { return write(id, receiptType, response); };
                if (receiptSender) receiptSender(sendReceipt);
                else sendReceipt();
                finish(saved ? Result::Saved : Result::Failed, path);
            }
        } else {
            finish(Result::Failed, {});
        }
    }

    // 队列有空间时继续发送，取出的帧在未入队时保留
    void pump()
    {
        if (!sending || active == 0 || cancelling || stopping.load()) return;
        if (pending.empty()) {
            if (sending->state() != SendSession::State::Sending) return;
            auto chunk = sending->nextChunk();
            if (chunk.empty()) {
                finish(Result::Failed, {});
                return;
            }
            pendingBytes = chunk.size() - gy::core::DataChunkHeaderCodec::kHeaderSize;
            pending = gy::core::FrameCodecCore::build(chunkType, chunk);
            if (pending.empty()) {
                finish(Result::Failed, {});
                return;
            }
        }
        if (!listener.write(active, pending, true)) return;
        terminal.processed += pendingBytes;
        pendingBytes = 0;
        pending.clear();
        if (progressCallback) progressCallback(terminal.session, terminal.processed, terminal.size);
    }

    // 结束单笔任务并让排队的响应或回执先写出
    void finish(Result state, const std::filesystem::path &path)
    {
        if (!busy) return;
        const auto id = active;
        active = 0;
        busy = false;
        cancelling = false;
        preparingReceive = false;
        if (cancelPreparation) cancelPreparation->store(true);
        cancelPreparation.reset();
        deadline.reset();
        pending.clear();
        pendingBytes = 0;
        sending.reset();
        receiving.reset();
        auto completed = std::move(terminal);
        auto size = std::move(sizeState);
        terminal = {};
        completed.result = state;
        completed.completedAt = std::chrono::duration_cast<std::chrono::seconds>(
            std::chrono::system_clock::now().time_since_epoch()).count();
        completed.savedPath = path;
        if (!completed.session.empty() && terminalCallback) terminalCallback(completed);
        if (!completed.session.empty() && historyCallback) {
            auto item = std::make_shared<HistoryItem>();
            item->terminal = completed;
            histories[completed.session].push_back(item);
            if (!completed.outgoing || !size) {
                item->ready = true;
                item->sizeKnown = true;
            } else if (size->resolved) {
                item->ready = true;
                item->sizeKnown = size->size.has_value();
                if (size->size) item->terminal.size = *size->size;
            } else {
                size->pending = item;
                if (!size->started) {
                    size->started = true;
                    const auto source = completed.source;
                    auto measured = std::make_shared<std::optional<std::uint64_t>>();
                    startFileTask([this, size, source, measured] {
                        std::error_code ec;
                        const auto value = std::filesystem::file_size(source, ec);
                        if (!ec) *measured = value;
                        post([this, size, value, ec] {
                            completeSize(size, ec ? std::nullopt : std::optional<std::uint64_t>{value});
                        });
                    }, [this, size, measured] { completeSize(size, *measured); });
                }
            }
            flushHistory(completed.session);
        }
        if (id != 0) {
            closing.insert(id);
            listener.finishPeer(id);
        }
        auto callback = result;
        if (callback) callback(state, path);
    }

    // 协议错误关闭相应连接并结束关联任务
    void failPeer(PeerId id)
    {
        if (id == active && busy) finish(Result::Failed, {});
        else {
            closing.insert(id);
            listener.closePeer(id);
        }
    }

    // 连接终结时释放组帧和未完成会话
    void closed(PeerId id)
    {
        peers.erase(id);
        if (id == active && busy) {
            if (sending) sending->disconnected();
            if (receiving) receiving->disconnected();
            active = 0;
            finish(Result::Disconnected, {});
        }
        closing.erase(id);
    }
};

// 构造时装配网络与接收目录
TransferService::TransferService(std::uint16_t port, std::filesystem::path directory,
                                 OfferCallback offer, ResultCallback result, std::filesystem::path logPath,
                                 std::chrono::milliseconds idleTimeout)
    : _impl{std::make_unique<Impl>(port, std::move(directory), std::move(offer), std::move(result),
                                   std::move(logPath), idleTimeout)}
{
}

// 停止网络并清空会话；调用前须保证文件任务执行器已排空
TransferService::~TransferService()
{
    _impl->listener.requestStop();
    _impl->blockingRunner = {};
    shutdownSession();
    _impl->listener.closeAll();
    _impl->historyCallback = {};
}

// 归属线程：排空投递队列、驱动网络一次并检查无进展时限
std::size_t TransferService::poll()
{
    _impl->owner.store(std::this_thread::get_id());
    std::size_t worked = _impl->drainQueue();
    worked += _impl->listener.pollOnce();
    // 网络回调只排队，须在本轮判定超时前按事件时间应用进展
    worked += _impl->drainQueue();
    if (_impl->deadline && std::chrono::steady_clock::now() >= *_impl->deadline) {
        _impl->expire();
        ++worked;
    }
    return worked;
}

// 时限定时器可能先于下一轮网络泵触发，先处理已经到达的通知
void TransferService::checkDeadline(std::chrono::steady_clock::time_point now)
{
    _impl->owner.store(std::this_thread::get_id());
    _impl->drainQueue();
    if (_impl->deadline && now >= *_impl->deadline) _impl->expire();
}

// 归属线程：结束在途会话为失败并清空对外回调与连接表
void TransferService::shutdownSession()
{
    beginClose();
    _impl->offer = {};
    _impl->result = {};
    if (_impl->sending) _impl->sending->disconnected();
    if (_impl->receiving) _impl->receiving->disconnected();
    if (_impl->busy) _impl->finish(Result::Failed, {});
    _impl->terminalCallback = {};
    _impl->stageCallback = {};
    _impl->progressCallback = {};
    _impl->sending.reset();
    _impl->receiving.reset();
    _impl->peers.clear();
    // 已经排队的同步调用必须返回，文件执行器最后的大小回报仍可进入队列。
    // 文件队列排空后，所属线程析构服务会再次进入这里，补齐延迟的历史。
    _impl->drainQueue();
}

// 归属线程：关闭监听与全部连接
void TransferService::closeAll()
{
    _impl->listener.closeAll();
}

// 归属线程：停止反应堆引擎并注销归属
void TransferService::requestStop()
{
    _impl->listener.requestStop();
}

// 归属线程：设置连接日志出口
void TransferService::setLogSink(std::function<void(const std::string &)> sink)
{
    _impl->listener.setLogSink(std::move(sink));
}

// 返回监听失败说明
const std::string &TransferService::error() const { return _impl->listener.error(); }
// 返回实际监听端口
std::uint16_t TransferService::port() const { return _impl->listener.port(); }

// 暂停期间和关窗一样拒绝新任务，当前任务保持原状态
bool TransferService::pauseAdmission()
{
    std::lock_guard lock{_impl->admissionMutex};
    if (_impl->stopping.load() || _impl->busy.load() || _impl->paused) return false;
    _impl->paused = true;
    return true;
}

// 恢复清库前暂时关闭的入口，不改变永久关闭标志
void TransferService::resumeAdmission()
{
    std::lock_guard lock{_impl->admissionMutex};
    _impl->paused = false;
}

// 空闲时原子关闭准入，避免关窗和请求交错
bool TransferService::beginCloseIfIdle()
{
    std::lock_guard lock{_impl->admissionMutex};
    if (_impl->stopping.load()) return true;
    if (_impl->busy.load()) return false;
    _impl->stopping.store(true);
    return true;
}

// 确认退出时阻止后续任务进入
void TransferService::beginClose()
{
    std::lock_guard lock{_impl->admissionMutex};
    _impl->stopping.store(true);
}

// 先占用单笔任务，文件执行器算完摘要后由会话线程连接对端
bool TransferService::send(const std::string &address, std::uint16_t port, const std::filesystem::path &file,
                           std::u16string session, std::u16string senderId, std::u16string senderName)
{
    bool admitted = false;
    std::uint64_t generation = 0;
    _impl->call([impl = _impl.get(), &admitted, &generation, &session, &file, &address] {
        std::lock_guard lock{impl->admissionMutex};
        if (!impl->stopping.load() && !impl->paused && !impl->busy && impl->listener.error().empty()) {
            impl->busy = true;
            generation = ++impl->generation;
            impl->terminal = {};
            impl->terminal.session = session;
            impl->terminal.source = file;
            impl->terminal.peer.assign(address.begin(), address.end());
            impl->terminal.outgoing = true;
            impl->sizeState = std::make_shared<Impl::SizeState>();
            admitted = true;
        }
    });
    if (!admitted) return false;
    _impl->post([impl = _impl.get(), address, port, file, generation, session = std::move(session),
                 senderId = std::move(senderId), senderName = std::move(senderName)] {
        if (impl->stopping.load() || !impl->busy || impl->generation != generation
            || impl->terminal.session != session || !impl->terminal.outgoing) return;
        auto cancelled = std::make_shared<std::atomic_bool>(false);
        impl->cancelPreparation = cancelled;
        auto sizeState = impl->sizeState;
        sizeState->started = true;
        auto measured = std::make_shared<std::optional<std::uint64_t>>();
        impl->startFileTask([impl, address, port, file, session, senderId, senderName, generation, cancelled, sizeState, measured] {
            std::error_code ec;
            const auto size = std::filesystem::file_size(file, ec);
            if (!ec) *measured = size;
            impl->post([impl, sizeState, size, ec] {
                impl->completeSize(sizeState, ec ? std::nullopt : std::optional<std::uint64_t>{size});
            });
            auto onHashProgress = [impl, session, generation](std::uint64_t hashed, std::uint64_t total) {
                impl->post([impl, session, generation, hashed, total] {
                    if (impl->stopping.load() || !impl->busy || impl->generation != generation
                        || impl->terminal.session != session || !impl->terminal.outgoing || impl->sending) return;
                    if (impl->stageCallback) impl->stageCallback(session, SendStage::Preparing, hashed, total);
                });
            };
            auto prepared = std::make_shared<SendSession>(file, session, senderId, senderName, cancelled.get(),
                                                          std::move(onHashProgress));
            impl->post([impl, address, port, session, generation, prepared = std::move(prepared)] {
                if (impl->stopping.load() || !impl->busy || impl->generation != generation
                    || impl->terminal.session != session || !impl->terminal.outgoing) return;
                impl->cancelPreparation.reset();
                if (prepared->state() == SendSession::State::Failed) {
                    impl->finish(Result::Failed, {});
                    return;
                }
                impl->terminal.size = prepared->size();
                impl->sizeState->resolved = true;
                impl->sizeState->size = prepared->size();
                if (impl->stageCallback) impl->stageCallback(session, SendStage::Connecting, 0, impl->terminal.size);
                if (impl->progressCallback) impl->progressCallback(session, 0, impl->terminal.size);
                impl->sending = std::move(prepared);
                impl->listener.connectToHost(address, port, [impl, session, generation](const std::string &error) {
                    if (!error.empty()) {
                        impl->post([impl, session, generation] {
                            if (impl->busy && impl->generation == generation && impl->terminal.session == session)
                                impl->finish(Result::Failed, {});
                        });
                    }
                }, true, [impl, session, generation, dispatcher = impl->openDispatcher](Impl::PeerId id, const std::string &, bool) {
                    auto notify = [impl, id, session, generation] {
                        impl->post([impl, id, session, generation] {
                            if (impl->stopping.load() || !impl->busy || impl->generation != generation
                                || impl->terminal.session != session || !impl->terminal.outgoing) {
                                impl->listener.closePeer(id);
                                return;
                            }
                            impl->opened(id, true);
                        });
                    };
                    if (dispatcher) dispatcher(std::move(notify));
                    else notify();
                });
            });
        }, [impl, sizeState, measured, generation] {
            impl->completeSize(sizeState, *measured);
            if (impl->busy && impl->generation == generation && impl->terminal.outgoing)
                impl->finish(Result::Failed, {});
        });
    });
    return true;
}

// 在归属线程更新终态通知入口
void TransferService::setTerminalCallback(TerminalCallback callback)
{
    _impl->call([impl = _impl.get(), callback = std::move(callback)]() mutable {
        impl->terminalCallback = std::move(callback);
    });
}

// 在归属线程更新历史通知入口
void TransferService::setHistoryCallback(HistoryCallback callback)
{
    _impl->call([impl = _impl.get(), callback = std::move(callback)]() mutable {
        impl->historyCallback = std::move(callback);
    });
}

// 在归属线程更新进度通知入口
void TransferService::setProgressCallback(ProgressCallback callback)
{
    _impl->call([impl = _impl.get(), callback = std::move(callback)]() mutable {
        impl->progressCallback = std::move(callback);
    });
}

// 在归属线程更新发送准备阶段通知入口
void TransferService::setStageCallback(StageCallback callback)
{
    _impl->call([impl = _impl.get(), callback = std::move(callback)]() mutable {
        impl->stageCallback = std::move(callback);
    });
}

// 在归属线程更新回执发送策略
void TransferService::setReceiptSender(ReceiptSender sender)
{
    _impl->call([impl = _impl.get(), sender = std::move(sender)]() mutable {
        impl->receiptSender = std::move(sender);
    });
}

// 在归属线程更新连接打开通知的派发策略
void TransferService::setOpenDispatcher(OpenDispatcher dispatcher)
{
    _impl->call([impl = _impl.get(), dispatcher = std::move(dispatcher)]() mutable {
        impl->openDispatcher = std::move(dispatcher);
    });
}

// 在归属线程更新阻塞文件任务执行器
void TransferService::setBlockingTaskRunner(BlockingTaskRunner runner)
{
    _impl->call([impl = _impl.get(), runner = std::move(runner)]() mutable {
        impl->blockingRunner = std::move(runner);
    });
}

// 通过独立连接探测端点，不参与传输会话
void TransferService::connectToHost(const std::string &address, std::uint16_t port,
                                    std::function<void(const std::string &)> callback)
{
    _impl->listener.connectToHost(address, port, std::move(callback), false);
}

// 将用户决定投递到会话所属线程
bool TransferService::decide(bool accept, std::uint64_t expectedGeneration)
{
    bool applied = false;
    _impl->call([impl = _impl.get(), accept, expectedGeneration, &applied] {
        if (expectedGeneration != 0 && impl->generation != expectedGeneration) return;
        if (impl->stopping.load() || !impl->receiving || impl->preparingReceive
            || impl->receiving->state() != ReceiveSession::State::Waiting) return;
        applied = true;
        if (!accept) {
            const auto response = impl->receiving->decide(false);
            if (!impl->write(impl->active, responseType, response)) impl->finish(Result::Failed, {});
            else impl->finish(Result::Rejected, {});
            return;
        }
        impl->preparingReceive = true;
        const auto generation = impl->generation;
        const auto id = impl->active;
        auto receiver = impl->receiving;
        impl->startFileTask([impl, receiver, generation, id] {
            auto file = receiver->prepareFile();
            impl->post([impl, receiver, generation, id, file = std::move(file)] {
                if (impl->stopping.load() || !impl->busy || impl->generation != generation
                    || impl->active != id || impl->receiving != receiver || !impl->preparingReceive
                    || impl->cancelling) return;
                impl->preparingReceive = false;
                const auto response = receiver->decidePrepared(file);
                if (!impl->write(id, responseType, response)) impl->finish(Result::Failed, {});
                else if (receiver->state() == ReceiveSession::State::Failed) impl->finish(Result::Failed, {});
                else if (receiver->state() == ReceiveSession::State::Receiving) impl->startDeadline();
            });
        }, [impl, receiver, generation, id] {
            if (impl->busy && impl->generation == generation && impl->active == id
                && impl->receiving == receiver && impl->preparingReceive)
                impl->finish(Result::Failed, {});
        });
    });
    return applied;
}

// 在归属线程取消指定会话并等待对端结果
void TransferService::cancel(std::u16string session)
{
    _impl->post([impl = _impl.get(), session = std::move(session)] {
        if (!impl->busy || impl->terminal.session != session || impl->cancelling) return;
        if (impl->receiving && !impl->preparingReceive && impl->receiving->state() == ReceiveSession::State::Waiting) {
            const auto response = impl->receiving->decide(false);
            impl->finish(impl->write(impl->active, responseType, response) ? Result::Rejected : Result::Failed, {});
            return;
        }
        if (impl->active == 0) {
            impl->finish(Result::Cancelled, {});
            return;
        }
        const auto payload = gy::core::encodeTransferCancel(session, u"取消");
        if (!impl->write(impl->active, cancelType, payload)) {
            impl->finish(Result::Failed, {});
            return;
        }
        impl->cancelling = true;
        impl->startDeadline();
        impl->pending.clear();
        impl->pendingBytes = 0;
    });
}

// 只更新后续请求的目录，所属线程直接生效以便清库后再恢复准入
void TransferService::setDirectory(std::filesystem::path directory)
{
    if (_impl->owner.load() == std::this_thread::get_id()) {
        _impl->directory = std::move(directory);
        return;
    }
    _impl->post([impl = _impl.get(), directory = std::move(directory)]() mutable {
        impl->directory = std::move(directory);
    });
}
