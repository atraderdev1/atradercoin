#include "logger.h"
#include "log_config.h"
#include <chrono>
#include <thread>
#include <sstream>
#include <iomanip>
#include <mutex>
#include <algorithm>
#include <regex>
#include <memory>
#include <unordered_map>

// 实现日志级别转换函数
std::string LogLevelToString(LogLevel level) {
    switch (level) {
        case LogLevel::ERROR: return "ERROR";
        case LogLevel::WARN: return "WARN";
        case LogLevel::INFO: return "INFO";
        case LogLevel::DEBUG: return "DEBUG";
        default: return "UNKNOWN";
    }
}

// 实现字符串转日志级别函数
LogLevel StringToLogLevel(const std::string& level_str) {
    std::string upper_str = level_str;
    std::transform(upper_str.begin(), upper_str.end(), upper_str.begin(), ::toupper);
    
    if (upper_str == "ERROR") return LogLevel::ERROR;
    if (upper_str == "WARN" || upper_str == "WARNING") return LogLevel::WARN;
    if (upper_str == "INFO") return LogLevel::INFO;
    if (upper_str == "DEBUG") return LogLevel::DEBUG;
    return LogLevel::INFO; // 默认INFO级别
}

// 实现通道类型转换函数
std::string LogChannelTypeToString(LogChannelType type) {
    switch (type) {
        case LogChannelType::CONSOLE: return "CONSOLE";
        case LogChannelType::FILE_SYNC: return "FILE_SYNC";
        case LogChannelType::FILE_ASYNC: return "FILE_ASYNC";
        case LogChannelType::NET_TCP: return "NET_TCP";
        default: return "UNKNOWN";
    }
}

// 实现字符串转通道类型函数
LogChannelType StringToLogChannelType(const std::string& type_str) {
    std::string upper_str = type_str;
    std::transform(upper_str.begin(), upper_str.end(), upper_str.begin(), ::toupper);
    
    if (upper_str == "CONSOLE") return LogChannelType::CONSOLE;
    if (upper_str == "FILE_SYNC") return LogChannelType::FILE_SYNC;
    if (upper_str == "FILE_ASYNC") return LogChannelType::FILE_ASYNC;
    if (upper_str == "NET_TCP") return LogChannelType::NET_TCP;
    return LogChannelType::CONSOLE; // 默认控制台通道
}

// 匿名命名空间，存储通道创建器注册表
namespace {
    std::unordered_map<LogChannelType, std::function<std::shared_ptr<LogChannel>()>> g_channel_creators;
    std::mutex g_creators_mutex;
}

// 日志记录器实现类
class Logger : public ILogger {
public:
    Logger() = default;
    ~Logger() override { FlushLogger(); }

    bool Init(const LogConfig& config) override {
        std::lock_guard<std::mutex> lock(mutex_);
        config_ = config;

        // 清理现有通道
        channels_.clear();

        // 创建并初始化各个通道
        for (const auto& channel_config : config.channels) {
            auto channel = CreateChannel(channel_config.type);
            if (!channel) {
                continue; // 跳过不支持的通道类型
            }

            if (channel->Init(channel_config)) {
                channels_.emplace_back(std::move(channel));
            }
        }

        return !channels_.empty();
    }

    void LogAppend(LogLevel level, const std::string& filename, int line, const std::string& msg) override {
        if (level > config_.global_min_level) {
            return; // 低于全局最低级别，直接忽略
        }

        // 格式化日志消息
        std::string formatted_msg = FormatLogMessage(level, filename, line, msg);

        // 应用脱敏规则
        ApplyDesensitization(formatted_msg);

        std::lock_guard<std::mutex> lock(mutex_);

        // 发送到所有符合条件的通道
        for (auto& channel : channels_) {
            if (channel->IsEnabled() && level >= channel->GetLogLevel()) {
                channel->WriteLog(level, formatted_msg);
            }
        }
    }

    void FlushLogger() override {
        std::lock_guard<std::mutex> lock(mutex_);
        for (auto& channel : channels_) {
            channel->Flush();
        }
    }

    bool SetChannelLogLevel(LogChannelType channel_type, LogLevel min_level) override {
        std::lock_guard<std::mutex> lock(mutex_);
        bool found = false;
        for (auto& channel : channels_) {
            if (channel->GetChannelType() == channel_type) {
                channel->SetLogLevel(min_level);
                found = true;
            }
        }
        return found;
    }

    LogLevel GetChannelLogLevel(LogChannelType channel_type) const override {
        std::lock_guard<std::mutex> lock(mutex_);
        for (const auto& channel : channels_) {
            if (channel->GetChannelType() == channel_type) {
                return channel->GetLogLevel();
            }
        }
        return LogLevel::INFO; // 默认INFO级别
    }

    bool EnableChannel(LogChannelType channel_type, bool enable) override {
        std::lock_guard<std::mutex> lock(mutex_);
        bool found = false;
        for (auto& channel : channels_) {
            if (channel->GetChannelType() == channel_type) {
                channel->Enable(enable);
                found = true;
            }
        }
        return found;
    }

    bool IsChannelEnabled(LogChannelType channel_type) const override {
        std::lock_guard<std::mutex> lock(mutex_);
        for (const auto& channel : channels_) {
            if (channel->GetChannelType() == channel_type) {
                return channel->IsEnabled();
            }
        }
        return false;
    }

private:
    std::string FormatLogMessage(LogLevel level, const std::string& filename, int line, const std::string& msg) {
        std::ostringstream oss;

        // 添加时间戳 (yyyymmddHHMMSS.nas(9位))
        if (config_.enable_timestamp) {
            auto now = std::chrono::system_clock::now();
            auto now_ns = std::chrono::time_point_cast<std::chrono::nanoseconds>(now);
            auto epoch_ns = now_ns.time_since_epoch();
            auto epoch_s = std::chrono::duration_cast<std::chrono::seconds>(epoch_ns);
            auto ns = std::chrono::duration_cast<std::chrono::nanoseconds>(epoch_ns - epoch_s);

            std::time_t t = epoch_s.count();
            std::tm tm = *std::localtime(&t);

            oss << std::setfill('0') 
                << std::setw(4) << tm.tm_year + 1900
                << std::setw(2) << tm.tm_mon + 1
                << std::setw(2) << tm.tm_mday
                << std::setw(2) << tm.tm_hour
                << std::setw(2) << tm.tm_min
                << std::setw(2) << tm.tm_sec
                << "." << std::setw(9) << ns.count();
        }

        // 添加日志级别
        oss << "[" << LogLevelToString(level) << "]";

        // 添加线程ID
        if (config_.enable_thread_id) {
            oss << "[" << std::this_thread::get_id() << "]";
        }

        // 添加文件名和行号
        if (config_.enable_file_line && !filename.empty() && line > 0) {
            // 只保留文件名，去掉路径
            size_t pos = filename.find_last_of("/\\");
            std::string file_name = (pos != std::string::npos) ? filename.substr(pos + 1) : filename;
            oss << file_name << "#" << line;
        }

        // 添加日志消息
        oss << ": " << msg;

        return oss.str();
    }

    void ApplyDesensitization(std::string& msg) const {
        for (const auto& [pattern, replacement] : config_.脱敏规则) {
            try {
                std::regex reg(pattern);
                msg = std::regex_replace(msg, reg, replacement);
            } catch (const std::regex_error& e) {
                // 正则表达式错误，跳过该规则
                continue;
            }
        }
    }

    std::shared_ptr<LogChannel> CreateChannel(LogChannelType type) {
        std::lock_guard<std::mutex> lock(g_creators_mutex);
        auto it = g_channel_creators.find(type);
        if (it != g_channel_creators.end()) {
            return it->second();
        }
        return nullptr;
    }

private:
    LogConfig config_;
    std::vector<std::shared_ptr<LogChannel>> channels_;
    mutable std::mutex mutex_; // 可变互斥量，允许const成员函数修改
};

// 实现LoggerFactory类
std::shared_ptr<ILogger> LoggerFactory::CreateLogger(const LogConfig& config) {
    auto logger = std::make_shared<Logger>();
    if (logger->Init(config)) {
        return logger;
    }
    return nullptr;
}

bool LoggerFactory::RegisterChannel(LogChannelType type, 
    std::function<std::shared_ptr<LogChannel>()> creator) {
    std::lock_guard<std::mutex> lock(g_creators_mutex);
    auto [it, inserted] = g_channel_creators.emplace(type, std::move(creator));
    return inserted;
}