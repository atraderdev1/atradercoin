#include "logger_test.h"
#include <iostream>
#include <thread>
#include <chrono>

TEST(LoggerTest, BasicFunctionality) {
    // 创建日志配置
    LogConfig config;
    config.logger_name = "TestLogger";
    config.global_min_level = LogLevel::DEBUG;
    config.enable_thread_id = true;
    config.enable_file_line = true;
    config.enable_timestamp = true;
    
    // 添加控制台通道
    LogChannelConfig console_config;
    console_config.type = LogChannelType::CONSOLE;
    console_config.min_level = LogLevel::INFO;
    console_config.enabled = true;
    config.channels.push_back(console_config);
    
    // 初始化全局日志器
    ASSERT_TRUE(InitGlobalLogger(config));
    
    // 测试日志宏
    LOG_ERROR("This is an error message");
    LOG_WARN("This is a warning message");
    LOG_INFO("This is an info message");
    LOG_DEBUG("This is a debug message");
    
    // 测试格式化日志宏
    LOG_ERROR_FMT("Error code: %d", 404);
    LOG_WARN_FMT("Warning: %s", "low disk space");
    LOG_INFO_FMT("User: %s, Age: %d", "John Doe", 30);
    LOG_DEBUG_FMT("Value: %.2f", 3.14159);
    
    // 测试日志级别检查
    ASSERT_TRUE(LOG_ERROR_ENABLED());
    ASSERT_TRUE(LOG_WARN_ENABLED());
    ASSERT_TRUE(LOG_INFO_ENABLED());
    ASSERT_TRUE(LOG_DEBUG_ENABLED());
    
    // 测试动态调整日志级别
    ASSERT_TRUE(g_global_logger->SetChannelLogLevel(LogChannelType::CONSOLE, LogLevel::ERROR));
    ASSERT_EQ(g_global_logger->GetChannelLogLevel(LogChannelType::CONSOLE), LogLevel::ERROR);
    
    // 测试启用/禁用通道
    ASSERT_TRUE(g_global_logger->EnableChannel(LogChannelType::CONSOLE, false));
    ASSERT_FALSE(g_global_logger->IsChannelEnabled(LogChannelType::CONSOLE));
    
    ASSERT_TRUE(g_global_logger->EnableChannel(LogChannelType::CONSOLE, true));
    ASSERT_TRUE(g_global_logger->IsChannelEnabled(LogChannelType::CONSOLE));
    
    // 刷新日志
    g_global_logger->FlushLogger();
    
    // 关闭日志器
    ShutdownGlobalLogger();
}

TEST(LoggerTest, MultiThreadedLogging) {
    // 创建日志配置
    LogConfig config;
    config.logger_name = "MultiThreadTestLogger";
    config.global_min_level = LogLevel::DEBUG;
    
    // 添加控制台通道
    LogChannelConfig console_config;
    console_config.type = LogChannelType::CONSOLE;
    console_config.min_level = LogLevel::DEBUG;
    console_config.enabled = true;
    config.channels.push_back(console_config);
    
    // 初始化全局日志器
    ASSERT_TRUE(InitGlobalLogger(config));
    
    // 创建多个线程同时记录日志
    const int num_threads = 10;
    const int logs_per_thread = 100;
    
    auto log_thread = [logs_per_thread](int thread_id) {
        for (int i = 0; i < logs_per_thread; ++i) {
            LOG_DEBUG_FMT("Thread %d, Log %d", thread_id, i);
        }
    };
    
    std::vector<std::thread> threads;
    for (int i = 0; i < num_threads; ++i) {
        threads.emplace_back(log_thread, i);
    }
    
    // 等待所有线程完成
    for (auto& thread : threads) {
        thread.join();
    }
    
    // 刷新日志
    g_global_logger->FlushLogger();
    
    // 关闭日志器
    ShutdownGlobalLogger();
}

TEST(LoggerTest, Desensitization) {
    // 创建日志配置
    LogConfig config;
    config.logger_name = "DesensitizationTestLogger";
    config.global_min_level = LogLevel::DEBUG;
    
    // 添加控制台通道
    LogChannelConfig console_config;
    console_config.type = LogChannelType::CONSOLE;
    console_config.min_level = LogLevel::DEBUG;
    console_config.enabled = true;
    config.channels.push_back(console_config);
    
    // 添加脱敏规则
    config.脱敏规则["(\d{3})\d{4}(\d{4})"] = "$1****$2"; // 手机号脱敏
    config.脱敏规则["(\d{4})\d{8}(\d{4})"] = "$1********$2"; // 银行卡号脱敏
    config.脱敏规则["password.*?:.*?(")(.*?)(")"] = "password: \"***\"";
    
    // 初始化全局日志器
    ASSERT_TRUE(InitGlobalLogger(config));
    
    // 测试脱敏功能
    LOG_INFO("User phone: 13812345678");
    LOG_INFO("Bank card: 6222021234567890123");
    LOG_INFO("Login: {\"username\":\"john\",\"password\":\"secret123\"}");
    
    // 刷新日志
    g_global_logger->FlushLogger();
    
    // 关闭日志器
    ShutdownGlobalLogger();
}