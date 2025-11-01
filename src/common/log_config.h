#ifndef LOG_CONFIG_H
#define LOG_CONFIG_H

#include <string>
#include <vector>
#include <unordered_map>
#include <cstdint>

// 日志级别枚举
enum class LogLevel {
    ERROR = 0,
    WARN = 1,
    INFO = 2,
    DEBUG = 3
};

// 日志通道类型枚举
enum class LogChannelType {
    CONSOLE = 0,
    FILE_SYNC = 1,
    FILE_ASYNC = 2,
    NET_TCP = 3
};

// 日志通道配置结构
struct LogChannelConfig {
    LogChannelType type;
    LogLevel min_level;
    std::string target;  // 目标: 文件名或网络地址
    bool enabled;        // 是否启用该通道
    
    // 文件日志特定配置
    uint64_t max_file_size;  // 最大文件大小(字节)
    int max_files;           // 最大保留文件数
    bool auto_flush;         // 是否自动刷新
    std::string log_pattern; // 日志格式模板
    
    // 网络日志特定配置
    int reconnect_interval;  // 重连间隔(秒)
    int heartbeat_interval;  // 心跳间隔(秒)
    std::string encryption_key; // 加密密钥
    
    LogChannelConfig() : 
        type(LogChannelType::CONSOLE),
        min_level(LogLevel::INFO),
        enabled(true),
        max_file_size(1024 * 1024 * 100),  // 100MB
        max_files(10),
        auto_flush(false),
        reconnect_interval(5),
        heartbeat_interval(30) {}
};

// 日志全局配置结构
struct LogConfig {
    std::string logger_name;
    LogLevel global_min_level;  // 全局最小日志级别
    bool enable_thread_id;      // 是否显示线程ID
    bool enable_file_line;      // 是否显示文件行号
    bool enable_timestamp;      // 是否显示时间戳
    std::vector<LogChannelConfig> channels;  // 多个日志通道
    std::unordered_map<std::string, std::string>脱敏规则;  // 敏感信息脱敏规则
    std::vector<std::string> allowed_ips;    // 允许访问日志的IP列表
    
    LogConfig() : 
        logger_name("DefaultLogger"),
        global_min_level(LogLevel::INFO),
        enable_thread_id(true),
        enable_file_line(true),
        enable_timestamp(true) {}
};

// 将日志级别转换为字符串
std::string LogLevelToString(LogLevel level);

// 将字符串转换为日志级别
LogLevel StringToLogLevel(const std::string& level_str);

// 将通道类型转换为字符串
std::string LogChannelTypeToString(LogChannelType type);

// 将字符串转换为通道类型
LogChannelType StringToLogChannelType(const std::string& type_str);

#endif // LOG_CONFIG_H