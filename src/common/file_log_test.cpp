#include "file_log_test.h"
#include <iostream>
#include <fstream>
#include <string>
#include <chrono>
#include <filesystem>

namespace fs = std::filesystem;

TEST(FileLogTest, SyncFileLogging) {
    // 创建临时日志目录
    std::string log_dir = "test_logs_sync_" + std::to_string(std::time(nullptr));
    fs::create_directory(log_dir);
    
    // 创建日志配置
    LogConfig config;
    config.logger_name = "SyncFileTestLogger";
    config.global_min_level = LogLevel::DEBUG;
    
    // 添加同步文件通道
    LogChannelConfig file_config;
    file_config.type = LogChannelType::FILE_SYNC;
    file_config.min_level = LogLevel::DEBUG;
    file_config.enabled = true;
    file_config.target = log_dir + "\\test.log";
    file_config.max_file_size = 1024 * 1024; // 1MB
    file_config.max_file_count = 5;
    config.channels.push_back(file_config);
    
    // 初始化全局日志器
    ASSERT_TRUE(InitGlobalLogger(config));
    
    // 写入大量日志以测试文件分割
    const int log_count = 1000;
    for (int i = 0; i < log_count; ++i) {
        LOG_INFO_FMT("Sync file log entry %d: This is a test message to verify file logging functionality.", i);
    }
    
    // 刷新日志
    g_global_logger->FlushLogger();
    
    // 检查日志文件是否创建
    ASSERT_TRUE(fs::exists(file_config.target));
    
    // 关闭日志器
    ShutdownGlobalLogger();
    
    // 清理临时目录
    fs::remove_all(log_dir);
}

TEST(FileLogTest, AsyncFileLogging) {
    // 创建临时日志目录
    std::string log_dir = "test_logs_async_" + std::to_string(std::time(nullptr));
    fs::create_directory(log_dir);
    
    // 创建日志配置
    LogConfig config;
    config.logger_name = "AsyncFileTestLogger";
    config.global_min_level = LogLevel::DEBUG;
    
    // 添加异步文件通道
    LogChannelConfig file_config;
    file_config.type = LogChannelType::FILE_ASYNC;
    file_config.min_level = LogLevel::DEBUG;
    file_config.enabled = true;
    file_config.target = log_dir + "\\test_async.log";
    file_config.max_file_size = 1024 * 1024; // 1MB
    file_config.max_file_count = 5;
    config.channels.push_back(file_config);
    
    // 初始化全局日志器
    ASSERT_TRUE(InitGlobalLogger(config));
    
    // 写入大量日志以测试异步处理
    const int log_count = 1000;
    for (int i = 0; i < log_count; ++i) {
        LOG_INFO_FMT("Async file log entry %d: This is a test message to verify asynchronous file logging functionality.", i);
    }
    
    // 等待异步日志线程处理完所有日志
    std::this_thread::sleep_for(std::chrono::milliseconds(500));
    
    // 刷新日志
    g_global_logger->FlushLogger();
    
    // 检查日志文件是否创建
    ASSERT_TRUE(fs::exists(file_config.target));
    
    // 关闭日志器
    ShutdownGlobalLogger();
    
    // 清理临时目录
    fs::remove_all(log_dir);
}

TEST(FileLogTest, FileRotation) {
    // 创建临时日志目录
    std::string log_dir = "test_logs_rotation_" + std::to_string(std::time(nullptr));
    fs::create_directory(log_dir);
    
    // 创建日志配置，设置较小的文件大小限制以触发分割
    LogConfig config;
    config.logger_name = "FileRotationTestLogger";
    config.global_min_level = LogLevel::DEBUG;
    
    // 添加同步文件通道
    LogChannelConfig file_config;
    file_config.type = LogChannelType::FILE_SYNC;
    file_config.min_level = LogLevel::DEBUG;
    file_config.enabled = true;
    file_config.target = log_dir + "\\test_rotation.log";
    file_config.max_file_size = 1024; // 1KB
    file_config.max_file_count = 3;
    config.channels.push_back(file_config);
    
    // 初始化全局日志器
    ASSERT_TRUE(InitGlobalLogger(config));
    
    // 写入大量日志以触发文件分割
    const int log_count = 100;
    std::string long_message(500, 'a'); // 500字符的长消息
    for (int i = 0; i < log_count; ++i) {
        LOG_INFO_FMT("Log entry %d: %s", i, long_message.c_str());
    }
    
    // 刷新日志
    g_global_logger->FlushLogger();
    
    // 检查是否创建了多个日志文件
    int file_count = 0;
    for (const auto& entry : fs::directory_iterator(log_dir)) {
        if (entry.is_regular_file() && entry.path().extension() == ".log") {
            file_count++;
        }
    }
    ASSERT_GT(file_count, 1); // 至少有两个日志文件（主文件和一个分割文件）
    
    // 关闭日志器
    ShutdownGlobalLogger();
    
    // 清理临时目录
    fs::remove_all(log_dir);
}

TEST(FileLogTest, AppendMode) {
    // 创建临时日志目录
    std::string log_dir = "test_logs_append_" + std::to_string(std::time(nullptr));
    fs::create_directory(log_dir);
    std::string log_file = log_dir + "\\test_append.log";
    
    // 第一次写入日志
    {
        LogConfig config;
        config.logger_name = "AppendTestLogger1";
        config.global_min_level = LogLevel::DEBUG;
        
        LogChannelConfig file_config;
        file_config.type = LogChannelType::FILE_SYNC;
        file_config.min_level = LogLevel::DEBUG;
        file_config.enabled = true;
        file_config.target = log_file;
        config.channels.push_back(file_config);
        
        ASSERT_TRUE(InitGlobalLogger(config));
        LOG_INFO("First session log entry");
        g_global_logger->FlushLogger();
        ShutdownGlobalLogger();
    }
    
    // 检查文件大小
    auto file_size1 = fs::file_size(log_file);
    ASSERT_GT(file_size1, 0);
    
    // 第二次写入日志（应该追加）
    {
        LogConfig config;
        config.logger_name = "AppendTestLogger2";
        config.global_min_level = LogLevel::DEBUG;
        
        LogChannelConfig file_config;
        file_config.type = LogChannelType::FILE_SYNC;
        file_config.min_level = LogLevel::DEBUG;
        file_config.enabled = true;
        file_config.target = log_file;
        config.channels.push_back(file_config);
        
        ASSERT_TRUE(InitGlobalLogger(config));
        LOG_INFO("Second session log entry");
        g_global_logger->FlushLogger();
        ShutdownGlobalLogger();
    }
    
    // 检查文件大小是否增加
    auto file_size2 = fs::file_size(log_file);
    ASSERT_GT(file_size2, file_size1);
    
    // 检查日志内容
    std::ifstream ifs(log_file);
    std::string content((std::istreambuf_iterator<char>(ifs)), std::istreambuf_iterator<char>());
    ASSERT_NE(content.find("First session log entry"), std::string::npos);
    ASSERT_NE(content.find("Second session log entry"), std::string::npos);
    
    // 清理临时目录
    fs::remove_all(log_dir);
}