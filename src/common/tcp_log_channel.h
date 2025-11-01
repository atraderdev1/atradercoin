#ifndef TCP_LOG_CHANNEL_H
#define TCP_LOG_CHANNEL_H

#include "logger.h"
#include "file_async_log_channel.h" // 使用无锁队列
#include <asio.hpp>
#include <mutex>
#include <atomic>
#include <thread>
#include <chrono>
#include <string>
#include <memory>

// TCP日志通道类
class TCPLogChannel : public LogChannel {
public:
    TCPLogChannel();
    ~TCPLogChannel() override;

    bool Init(const LogChannelConfig& config) override;
    bool WriteLog(LogLevel level, const std::string& formatted_msg) override;
    void Flush() override;
    void SetLogLevel(LogLevel min_level) override;
    LogLevel GetLogLevel() const override;
    void Enable(bool enable) override;
    bool IsEnabled() const override;
    LogChannelType GetChannelType() const override;

private:
    // 工作线程函数
    void WorkerThread();
    
    // 心跳线程函数
    void HeartbeatThread();
    
    // 建立TCP连接
    bool Connect();
    
    // 自动重连
    bool Reconnect();
    
    // 发送消息
    bool SendMessage(const std::string& message);
    
    // 加密消息
    std::string EncryptMessage(const std::string& message) const;
    
    // 解密消息
    std::string DecryptMessage(const std::string& message) const;
    
    // 检查连接是否活跃
    bool IsConnectionActive() const;

private:
    LogChannelConfig config_;
    LogLevel min_level_ = LogLevel::INFO;
    bool enabled_ = true;
    
    asio::io_context io_context_;
    asio::ip::tcp::socket socket_;
    asio::ip::tcp::resolver resolver_;
    
    std::atomic<bool> stop_flag_;
    std::thread worker_thread_;
    std::thread heartbeat_thread_;
    
    std::chrono::steady_clock::time_point last_heartbeat_;
    std::chrono::steady_clock::time_point last_reconnect_;
    
    std::string encryption_key_;
    LockFreeQueue<std::string> queue_; // 无锁消息队列
    
    mutable std::mutex mutex_;
};

#endif // TCP_LOG_CHANNEL_H