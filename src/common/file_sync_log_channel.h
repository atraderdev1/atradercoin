#ifndef FILE_SYNC_LOG_CHANNEL_H
#define FILE_SYNC_LOG_CHANNEL_H

#include "logger.h"
#include <fstream>
#include <mutex>
#include <chrono>

// 同步文件日志通道类
class FileSyncLogChannel : public LogChannel {
public:
    FileSyncLogChannel() = default;
    ~FileSyncLogChannel() override;

    bool Init(const LogChannelConfig& config) override;
    bool WriteLog(LogLevel level, const std::string& formatted_msg) override;
    void Flush() override;
    void SetLogLevel(LogLevel min_level) override;
    LogLevel GetLogLevel() const override;
    void Enable(bool enable) override;
    bool IsEnabled() const override;
    LogChannelType GetChannelType() const override;

private:
    // 检查是否需要分割日志文件
    bool NeedRotateLog() const;
    
    // 执行日志文件分割
    bool RotateLog();
    
    // 获取当前日志文件名
    std::string GetCurrentLogFilename() const;
    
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
    mutable std::mutex mutex_;
};

#endif // FILE_SYNC_LOG_CHANNEL_H