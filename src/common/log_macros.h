#ifndef LOG_MACROS_H
#define LOG_MACROS_H

#include "logger.h"
#include <memory>
#include <string>
#include <stdexcept>

// 日志宏定义

// 全局日志记录器指针
extern std::shared_ptr<ILogger> g_global_logger;

// 初始化全局日志记录器
bool InitGlobalLogger(const LogConfig& config);

// 释放全局日志记录器
void ShutdownGlobalLogger();

// 检查日志记录器是否初始化
#define CHECK_LOGGER_INITIALIZED() \
    do { \
        if (!g_global_logger) { \
            throw std::runtime_error("Logger not initialized"); \
        } \
    } while (0)

// 日志宏定义
#define LOG_ERROR(msg) \
    do { \
        if (g_global_logger) { \
            g_global_logger->LogAppend(LogLevel::ERROR, __FILE__, __LINE__, (msg)); \
        } \
    } while (0)

#define LOG_WARN(msg) \
    do { \
        if (g_global_logger) { \
            g_global_logger->LogAppend(LogLevel::WARN, __FILE__, __LINE__, (msg)); \
        } \
    } while (0)

#define LOG_INFO(msg) \
    do { \
        if (g_global_logger) { \
            g_global_logger->LogAppend(LogLevel::INFO, __FILE__, __LINE__, (msg)); \
        } \
    } while (0)

#define LOG_DEBUG(msg) \
    do { \
        if (g_global_logger) { \
            g_global_logger->LogAppend(LogLevel::DEBUG, __FILE__, __LINE__, (msg)); \
        } \
    } while (0)

// 带格式化的日志宏
#define LOG_ERROR_FMT(fmt, ...) \
    do { \
        if (g_global_logger) { \
            char buffer[1024 * 1024]; // 1MB缓冲区 \
            int len = snprintf(buffer, sizeof(buffer), fmt, __VA_ARGS__); \
            if (len > 0 && len < static_cast<int>(sizeof(buffer))) { \
                g_global_logger->LogAppend(LogLevel::ERROR, __FILE__, __LINE__, std::string(buffer, len)); \
            } else { \
                // 格式化失败，使用原始消息 \
                g_global_logger->LogAppend(LogLevel::ERROR, __FILE__, __LINE__, fmt); \
            } \
        } \
    } while (0)

#define LOG_WARN_FMT(fmt, ...) \
    do { \
        if (g_global_logger) { \
            char buffer[1024 * 1024]; // 1MB缓冲区 \
            int len = snprintf(buffer, sizeof(buffer), fmt, __VA_ARGS__); \
            if (len > 0 && len < static_cast<int>(sizeof(buffer))) { \
                g_global_logger->LogAppend(LogLevel::WARN, __FILE__, __LINE__, std::string(buffer, len)); \
            } else { \
                // 格式化失败，使用原始消息 \
                g_global_logger->LogAppend(LogLevel::WARN, __FILE__, __LINE__, fmt); \
            } \
        } \
    } while (0)

#define LOG_INFO_FMT(fmt, ...) \
    do { \
        if (g_global_logger) { \
            char buffer[1024 * 1024]; // 1MB缓冲区 \
            int len = snprintf(buffer, sizeof(buffer), fmt, __VA_ARGS__); \
            if (len > 0 && len < static_cast<int>(sizeof(buffer))) { \
                g_global_logger->LogAppend(LogLevel::INFO, __FILE__, __LINE__, std::string(buffer, len)); \
            } else { \
                // 格式化失败，使用原始消息 \
                g_global_logger->LogAppend(LogLevel::INFO, __FILE__, __LINE__, fmt); \
            } \
        } \
    } while (0)

#define LOG_DEBUG_FMT(fmt, ...) \
    do { \
        if (g_global_logger) { \
            char buffer[1024 * 1024]; // 1MB缓冲区 \
            int len = snprintf(buffer, sizeof(buffer), fmt, __VA_ARGS__); \
            if (len > 0 && len < static_cast<int>(sizeof(buffer))) { \
                g_global_logger->LogAppend(LogLevel::DEBUG, __FILE__, __LINE__, std::string(buffer, len)); \
            } else { \
                // 格式化失败，使用原始消息 \
                g_global_logger->LogAppend(LogLevel::DEBUG, __FILE__, __LINE__, fmt); \
            } \
        } \
    } while (0)

// 日志级别检查宏
#define LOG_IS_ENABLED(level) \
    (g_global_logger && (level) <= g_global_logger->GetChannelLogLevel(LogChannelType::CONSOLE))

#define LOG_ERROR_ENABLED() LOG_IS_ENABLED(LogLevel::ERROR)
#define LOG_WARN_ENABLED() LOG_IS_ENABLED(LogLevel::WARN)
#define LOG_INFO_ENABLED() LOG_IS_ENABLED(LogLevel::INFO)
#define LOG_DEBUG_ENABLED() LOG_IS_ENABLED(LogLevel::DEBUG)

#endif // LOG_MACROS_H