#ifndef CONSOLE_LOG_CHANNEL_H
#define CONSOLE_LOG_CHANNEL_H

#include "logger.h"
#include <mutex>

// 控制台日志通道类
class ConsoleLogChannel : public LogChannel {
public:
    ConsoleLogChannel() = default;
    ~ConsoleLogChannel() override = default;

    bool Init(const LogChannelConfig& config) override;
    bool WriteLog(LogLevel level, const std::string& formatted_msg) override;
    void Flush() override;
    void SetLogLevel(LogLevel min_level) override;
    LogLevel GetLogLevel() const override;
    void Enable(bool enable) override;
    bool IsEnabled() const override;
    LogChannelType GetChannelType() const override;

private:
    // 根据日志级别设置控制台颜色（平台特定实现）
    void SetConsoleColor(LogLevel level);
    
    // 重置控制台颜色（平台特定实现）
    void ResetConsoleColor();

private:
    LogChannelConfig config_;
    LogLevel min_level_ = LogLevel::INFO;
    bool enabled_ = true;
    mutable std::mutex mutex_;
};

#endif // CONSOLE_LOG_CHANNEL_H