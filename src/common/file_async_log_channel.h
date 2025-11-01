#ifndef FILE_ASYNC_LOG_CHANNEL_H
#define FILE_ASYNC_LOG_CHANNEL_H

#include "logger.h"
#include <vector>
#include <thread>
#include <atomic>
#include <mutex>
#include <fstream>
#include <chrono>
#include <memory>
#include <queue>

// 无锁队列实现（固定大小循环队列）
template <typename T>
class LockFreeQueue {
public:
    explicit LockFreeQueue(size_t capacity)
        : capacity_(capacity + 1),
          queue_(new T[capacity + 1]),
          head_(0),
          tail_(0) {}

    ~LockFreeQueue() {
        delete[] queue_;
    }

    // 入队操作
    bool Enqueue(const T& item) {
        size_t tail = tail_.load(std::memory_order_relaxed);
        size_t next_tail = (tail + 1) % capacity_;
        
        // 检查队列是否已满
        if (next_tail == head_.load(std::memory_order_acquire)) {
            return false;
        }
        
        queue_[tail] = item;
        tail_.store(next_tail, std::memory_order_release);
        return true;
    }

    // 出队操作
    bool Dequeue(T& item) {
        size_t head = head_.load(std::memory_order_relaxed);
        
        // 检查队列是否为空
        if (head == tail_.load(std::memory_order_acquire)) {
            return false;
        }
        
        item = queue_[head];
        head_.store((head + 1) % capacity_, std::memory_order_release);
        return true;
    }

    // 获取队列大小
    size_t Size() const {
        size_t head = head_.load(std::memory_order_acquire);
        size_t tail = tail_.load(std::memory_order_acquire);
        
        if (tail >= head) {
            return tail - head;
        }
        return capacity_ - (head - tail);
    }

    // 检查队列是否已满
    bool IsFull() const {
        size_t tail = tail_.load(std::memory_order_relaxed);
        size_t next_tail = (tail + 1) % capacity_;
        return next_tail == head_.load(std::memory_order_acquire);
    }

    // 检查队列是否为空
    bool IsEmpty() const {
        return head_.load(std::memory_order_acquire) == tail_.load(std::memory_order_acquire);
    }

private:
    const size_t capacity_;      // 队列容量（实际可用容量为capacity_-1）
    T* queue_;                   // 队列存储
    std::atomic<size_t> head_;   // 队头指针
    std::atomic<size_t> tail_;   // 队尾指针
};

// 异步文件日志通道类
class FileAsyncLogChannel : public LogChannel {
public:
    FileAsyncLogChannel();
    ~FileAsyncLogChannel() override;

    bool Init(const LogChannelConfig& config) override;
    bool WriteLog(LogLevel level, const std::string& formatted_msg) override;
    void Flush() override;
    void SetLogLevel(LogLevel min_level) override;
    LogLevel GetLogLevel() const override;
    void Enable(bool enable) override;
    bool IsEnabled() const override;
    LogChannelType GetChannelType() const override;

private:
    // 日志消息结构体
    struct LogMsg {
        LogLevel level;
        std::string msg;
        LogMsg(LogLevel lvl, const std::string& m) : level(lvl), msg(m) {}
    };

    using LogMsgPtr = std::shared_ptr<LogMsg>;
    using LogQueue = LockFreeQueue<LogMsgPtr>;

    // 工作线程函数
    void WorkerThread();
    
    // 检查是否需要分割日志文件
    bool NeedRotateLog() const;
    
    // 执行日志文件分割
    bool RotateLog();
    
    // 获取按时间分割的日志文件名
    std::string GetRotatedLogFilename() const;
    
    // 清理旧日志文件
    void CleanupOldLogs();

private:
    LogChannelConfig config_;
    LogLevel min_level_ = LogLevel::INFO;
    bool enabled_ = true;
    
    std::ofstream log_file_;
    std::string current_log_filename_;
    uint64_t current_file_size_ = 0;
    std::chrono::system_clock::time_point last_rotate_time_;
    
    LogQueue queue_;                      // 无锁日志队列
    std::vector<std::thread> workers_;    // 工作线程池
    std::atomic<bool> stop_flag_;         // 停止标志
    
    std::mutex file_mutex_;               // 文件操作互斥量
    size_t batch_size_;                   // 批处理大小
    size_t max_queue_size_;               // 最大队列大小
    size_t num_worker_threads_;           // 工作线程数量
};

#endif // FILE_ASYNC_LOG_CHANNEL_H