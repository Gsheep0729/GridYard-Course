/**
* @file    TransferService.cpp
* @version 0.2.1
* @date    2026-11-14
* @author  GridYard Team
* @brief   单文件会话与 TCP 帧路由
*
* 网络线程投递事件，业务线程串行处理会话和文件读写。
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
#include <condition_variable>
#include <deque>
#include <optional>
#include <future>
#include <map>
#include <mutex>
#include <new>
#include <set>
#include <system_error>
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
    ReceiptSender receiptSender;  // 回执发送策略
    OpenDispatcher openDispatcher;  // 连接打开通知派发策略
    Terminal terminal;  // 当前会话的历史元数据
    struct HistoryItem {
        Terminal terminal;  // 原任务终态
        bool ready{false};  // 元数据是否已确定
        bool sizeKnown{false};  // 是否取得真实大小
    };
    struct SizeState {
        bool started{false};  // 是否已有文件线程负责取大小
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
    struct FileTask {
        std::thread thread;  // 文件任务线程
        std::shared_ptr<std::atomic_bool> finished;  // 线程已完成文件任务
    };
    std::vector<FileTask> fileTasks;  // 尚未汇合的文件任务
    std::vector<std::uint8_t> pending;  // 等待写队列空位的数据帧
    std::uint64_t pendingBytes{0};  // 待入队的数据字节数
    PeerId active{0};  // 当前任务的连接
    std::atomic_bool busy{false};  // 准备、连接及传输期间均占用
    std::mutex admissionMutex;  // 关窗和新任务准入共用的闸门
    bool cancelling{false};  // 等待取消确认或保存回执
    using Clock = std::chrono::steady_clock;
    std::chrono::milliseconds idleTimeout;  // 无进展的最长等待时间
    std::optional<Clock::time_point> deadline;  // 业务线程持有的无进展时限
    std::mutex queueMutex;  // 保护业务任务队列
    std::condition_variable queueReady;  // 唤醒业务线程
    std::deque<std::pair<Clock::time_point, std::function<void()>>> queue;  // 按到达时间处理的任务
    struct FileFailure {
        std::function<void()> task;  // 预先准备的失败通知
        std::shared_ptr<FileFailure> next;  // 无分配移交的后继
        Clock::time_point at;  // 通知进入队列的时间
    };
    std::shared_ptr<FileFailure> failureHead;  // 文件任务失败队列首项
    FileFailure *failureTail{nullptr};  // 文件任务失败队列末项
    bool queueStopped{false};  // 禁止继续投递
    std::atomic_bool stopping{false};  // 停机期间禁止建立新连接
    std::thread worker;  // 会话和文件处理线程
    TcpListener listener;  // 独立网络线程与监听器，先于业务状态销毁

    // 业务线程按顺序执行已投递的任务
    void run()
    {
        for (;;) {
            std::function<void()> task;
            {
                std::unique_lock lock{queueMutex};
                if (deadline) {
                    queueReady.wait_until(lock, *deadline, [this] { return queueStopped || !queue.empty() || failureHead; });
                } else {
                    queueReady.wait(lock, [this] { return queueStopped || !queue.empty() || failureHead; });
                }
                if (queue.empty() && !failureHead && queueStopped) return;
                if (failureHead && (queue.empty() || failureHead->at < queue.front().first)
                    && (!deadline || failureHead->at < *deadline)) {
                    auto failure = std::move(failureHead);
                    failureHead = std::move(failure->next);
                    if (!failureHead) failureTail = nullptr;
                    task = std::move(failure->task);
                } else if (!queue.empty() && (!deadline || queue.front().first < *deadline)) {
                    task = std::move(queue.front().second);
                    queue.pop_front();
                }
            }
            if (task) task();
            else if (deadline && Clock::now() >= *deadline) expire();
        }
    }

    // 向业务线程投递短任务
    void post(std::function<void()> task)
    {
        {
            std::lock_guard lock{queueMutex};
            if (queueStopped) return;
            queue.emplace_back(Clock::now(), std::move(task));
        }
        queueReady.notify_one();
    }

    // 同步查询业务状态，业务线程内允许直接调用
    void call(std::function<void()> task)
    {
        if (std::this_thread::get_id() == worker.get_id()) {
            task();
            return;
        }
        auto completion = std::make_shared<std::promise<void>>();
        auto done = completion->get_future();
        post([task = std::move(task), completion] {
            try {
                task();
                completion->set_value();
            } catch (...) {
                completion->set_exception(std::current_exception());
            }
        });
        done.get();
    }

    // 回收已结束的文件任务后启动新任务
    bool startFileTask(std::function<void()> task, std::function<void()> onFailure)
    {
        for (auto it = fileTasks.begin(); it != fileTasks.end();) {
            if (it->finished->load()) {
                it->thread.join();
                it = fileTasks.erase(it);
            } else ++it;
        }
        try {
            auto finished = std::make_shared<std::atomic_bool>(false);
            auto failure = std::make_shared<FileFailure>();
            failure->task = std::move(onFailure);
            fileTasks.emplace_back();
            auto &entry = fileTasks.back();
            entry.finished = finished;
            try {
                entry.thread = std::thread([this, task = std::move(task), failure = std::move(failure), finished] {
                    try {
                        task();
                    } catch (...) {
                        {
                            std::lock_guard lock{queueMutex};
                            failure->at = Clock::now();
                            if (failureTail) failureTail->next = failure;
                            else failureHead = failure;
                            failureTail = failure.get();
                        }
                        queueReady.notify_one();
                    }
                    finished->store(true);
                });
            } catch (...) {
                fileTasks.pop_back();
                throw;
            }
            return true;
        } catch (const std::system_error &) {
            return false;
        } catch (const std::bad_alloc &) {
            return false;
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

    // 建立网络线程到业务线程的事件投递
    Impl(std::uint16_t port, std::filesystem::path path, OfferCallback onOffer, ResultCallback onResult,
         std::filesystem::path logPath, std::chrono::milliseconds timeout)
        : directory{std::move(path)}, offer{std::move(onOffer)}, result{std::move(onResult)},
          idleTimeout{timeout}, listener{port, std::move(logPath)}
    {
        worker = std::thread([this] { run(); });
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

    // 处理请求、响应、数据与回执四类帧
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
                if (!stopping.load() && !busy) {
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
        while (sending && active != 0 && !cancelling && !stopping.load()) {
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
            return;
        }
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
                    if (!startFileTask([this, size, source, measured] {
                        std::error_code ec;
                        const auto value = std::filesystem::file_size(source, ec);
                        if (!ec) *measured = value;
                        post([this, size, value, ec] {
                            completeSize(size, ec ? std::nullopt : std::optional<std::uint64_t>{value});
                        });
                    }, [this, size, measured] { completeSize(size, *measured); })) completeSize(size, std::nullopt);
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

// 停止网络事件投递，排空业务线程并清理会话
TransferService::~TransferService()
{
    _impl->stopping.store(true);
    _impl->listener.stopConnections();
    std::vector<Impl::FileTask> fileTasks;
    _impl->call([impl = _impl.get(), &fileTasks] {
        impl->offer = {};
        impl->result = {};
        if (impl->sending) impl->sending->disconnected();
        if (impl->receiving) impl->receiving->disconnected();
        if (impl->busy) impl->finish(Result::Failed, {});
        impl->terminalCallback = {};
        impl->sending.reset();
        impl->receiving.reset();
        impl->peers.clear();
        fileTasks = std::move(impl->fileTasks);
    });
    for (auto &task : fileTasks) task.thread.join();
    _impl->call([impl = _impl.get()] { impl->historyCallback = {}; });
    {
        std::lock_guard lock{_impl->queueMutex};
        _impl->queueStopped = true;
    }
    _impl->queueReady.notify_one();
    _impl->worker.join();
}

// 返回监听失败说明
const std::string &TransferService::error() const { return _impl->listener.error(); }
// 返回实际监听端口
std::uint16_t TransferService::port() const { return _impl->listener.port(); }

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

// 先占用单笔任务，再在业务线程计算摘要并连接
bool TransferService::send(const std::string &address, std::uint16_t port, const std::filesystem::path &file,
                           std::u16string session, std::u16string senderId, std::u16string senderName)
{
    bool admitted = false;
    std::uint64_t generation = 0;
    _impl->call([impl = _impl.get(), &admitted, &generation, &session, &file, &address] {
        std::lock_guard lock{impl->admissionMutex};
        if (!impl->stopping.load() && !impl->busy && impl->listener.error().empty()) {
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
        if (!impl->startFileTask([impl, address, port, file, session, senderId, senderName, generation, cancelled, sizeState, measured] {
            std::error_code ec;
            const auto size = std::filesystem::file_size(file, ec);
            if (!ec) *measured = size;
            impl->post([impl, sizeState, size, ec] {
                impl->completeSize(sizeState, ec ? std::nullopt : std::optional<std::uint64_t>{size});
            });
            auto prepared = std::make_shared<SendSession>(file, session, senderId, senderName, cancelled.get());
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
        })) {
            sizeState->started = false;
            impl->finish(Result::Failed, {});
        }
    });
    return true;
}

// 在业务线程更新终态通知入口
void TransferService::setTerminalCallback(TerminalCallback callback)
{
    _impl->call([impl = _impl.get(), callback = std::move(callback)]() mutable {
        impl->terminalCallback = std::move(callback);
    });
}

// 在业务线程更新历史通知入口
void TransferService::setHistoryCallback(HistoryCallback callback)
{
    _impl->call([impl = _impl.get(), callback = std::move(callback)]() mutable {
        impl->historyCallback = std::move(callback);
    });
}

// 在业务线程更新进度通知入口
void TransferService::setProgressCallback(ProgressCallback callback)
{
    _impl->call([impl = _impl.get(), callback = std::move(callback)]() mutable {
        impl->progressCallback = std::move(callback);
    });
}

// 在业务线程更新回执发送策略
void TransferService::setReceiptSender(ReceiptSender sender)
{
    _impl->call([impl = _impl.get(), sender = std::move(sender)]() mutable {
        impl->receiptSender = std::move(sender);
    });
}

// 在业务线程更新连接打开通知的派发策略
void TransferService::setOpenDispatcher(OpenDispatcher dispatcher)
{
    _impl->call([impl = _impl.get(), dispatcher = std::move(dispatcher)]() mutable {
        impl->openDispatcher = std::move(dispatcher);
    });
}

// 通过独立连接探测端点，不参与传输会话
void TransferService::connectToHost(const std::string &address, std::uint16_t port,
                                    std::function<void(const std::string &)> callback)
{
    _impl->listener.connectToHost(address, port, std::move(callback), false);
}

// 排队的接收通知只展示仍在等待确认的原任务
bool TransferService::currentOffer(std::uint64_t generation)
{
    bool current = false;
    _impl->call([impl = _impl.get(), generation, &current] {
        current = !impl->stopping.load() && impl->busy && impl->generation == generation
            && impl->receiving && !impl->preparingReceive && !impl->cancelling
            && impl->receiving->state() == ReceiveSession::State::Waiting;
    });
    return current;
}

// 将用户决定投递到会话所属线程
bool TransferService::decide(bool accept)
{
    bool applied = false;
    _impl->call([impl = _impl.get(), accept, &applied] {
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
        if (!impl->startFileTask([impl, receiver, generation, id] {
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
        })) {
            const auto response = receiver->decidePrepared({});
            impl->write(id, responseType, response);
            impl->finish(Result::Failed, {});
        }
    });
    return applied;
}

// 在业务线程取消指定会话并等待对端结果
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

// 保留当前会话目录，仅更新后续请求的目录
void TransferService::setDirectory(std::filesystem::path directory)
{
    _impl->post([impl = _impl.get(), directory = std::move(directory)]() mutable {
        impl->directory = std::move(directory);
    });
}
