#include "console_log_test.h"
#include <iostream>
#include <sstream>
#include <chrono>

TEST(ConsoleLogTest, BasicFunctionality) {
    // 创建日志配置
    LogConfig config;
    config.logger_name = "ConsoleTestLogger";
    config.global_min_level = LogLevel::DEBUG;
    
    // 添加控制台通道
    LogChannelConfig console_config;
    console_config.type = LogChannelType::CONSOLE;
    console_config.min_level = LogLevel::DEBUG;
    console_config.enabled = true;
    config.channels.push_back(console_config);
    
    // 初始化全局日志器
    ASSERT_TRUE(InitGlobalLogger(config));
    
    // 测试不同级别的日志
    LOG_ERROR("Console error message");
    LOG_WARN("Console warning message");
    LOG_INFO("Console info message");
    LOG_DEBUG("Console debug message");
    
    // 刷新日志
    g_global_logger->FlushLogger();
    
    // 关闭日志器
    ShutdownGlobalLogger();
}

TEST(ConsoleLogTest, LogLevelFiltering) {
    // 创建日志配置
    LogConfig config;
    config.logger_name = "ConsoleLevelTestLogger";
    config.global_min_level = LogLevel::DEBUG;
    
    // 添加控制台通道，只输出ERROR和WARN级别
    LogChannelConfig console_config;
    console_config.type = LogChannelType::CONSOLE;
    console_config.min_level = LogLevel::WARN;
    console_config.enabled = true;
    config.channels.push_back(console_config);
    
    // 初始化全局日志器
    ASSERT_TRUE(InitGlobalLogger(config));
    
    // 这些日志应该被输出
    LOG_ERROR("This error should be visible");
    LOG_WARN("This warning should be visible");
    
    // 这些日志不应该被输出
    LOG_INFO("This info should NOT be visible");
    LOG_DEBUG("This debug should NOT be visible");
    
    // 刷新日志
    g_global_logger->FlushLogger();
    
    // 关闭日志器
    ShutdownGlobalLogger();
}