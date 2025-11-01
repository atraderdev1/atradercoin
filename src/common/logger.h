#ifndef LOGGER_H
#define LOGGER_H

#include "log_config.h"
#include <memory>
#include <string>
#include <vector>

// 前置声明
class LogChannel;

// 日志记录器抽象接口类
class ILogger {
public:
    // 虚析构函数
    virtual ~ILogger() = default;
    
    // 初始化日志记录器
    virtual bool Init(const LogConfig& config) = 0;
    
    // 追加日志消息
    virtual void LogAppend(LogLevel level, const std::string& filename, int line, const std::string& msg) = 0;
    
    // 刷新日志缓存
    virtual void FlushLogger() = 0;
    
    // 动态调整日志级别阈值
    virtual bool SetChannelLogLevel(LogChannelType channel_type, LogLevel min_level) = 0;
    
    // 获取当前日志级别阈值
    virtual LogLevel GetChannelLogLevel(LogChannelType channel_type) const = 0;
    
    // 启用/禁用日志通道
    virtual bool EnableChannel(LogChannelType channel_type, bool enable) = 0;
    
    // 检查日志通道是否启用
    virtual bool IsChannelEnabled(LogChannelType channel_type) const = 0;
};

// 日志通道抽象接口类
class LogChannel {
public:
    // 虚析构函数
    virtual ~LogChannel() = default;
    
    // 初始化通道
    virtual bool Init(const LogChannelConfig& config) = 0;
    
    // 写入日志消息
    virtual bool WriteLog(LogLevel level, const std::string& formatted_msg) = 0;
    
    // 刷新通道
    virtual void Flush() = 0;
    
    // 设置日志级别
    virtual void SetLogLevel(LogLevel min_level) = 0;
    
    // 获取日志级别
    virtual LogLevel GetLogLevel() const = 0;
    
    // 启用/禁用通道
    virtual void Enable(bool enable) = 0;
    
    // 检查通道是否启用
    virtual bool IsEnabled() const = 0;
    
    // 获取通道类型
    virtual LogChannelType GetChannelType() const = 0;
};

// 日志记录器工厂类
class LoggerFactory {
public:
    // 创建日志记录器实例
    static std::shared_ptr<ILogger> CreateLogger(const LogConfig& config);
    
    // 注册自定义日志通道
    static bool RegisterChannel(LogChannelType type, 
        std::function<std::shared_ptr<LogChannel>()> creator);
};

#endif // LOGGER_H