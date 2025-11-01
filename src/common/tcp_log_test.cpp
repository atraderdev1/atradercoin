#include "tcp_log_test.h"
#include <iostream>
#include <string>
#include <thread>
#include <chrono>
#include <atomic>
#include <vector>
#include <asio.hpp>

using namespace asio;
using namespace asio::ip;

// 简单的TCP日志服务器，用于测试
class TestTcpLogServer {
public:
    TestTcpLogServer(int port)
        : io_context_(),
          acceptor_(io_context_, tcp::endpoint(tcp::v4(), port)),
          running_(false),
          port_(port)
    {}

    ~TestTcpLogServer() {
        Stop();
    }

    void Start() {
        running_ = true;
        server_thread_ = std::thread([this]() {
            AcceptConnections();
        });
        // 等待服务器启动
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
    }

    void Stop() {
        running_ = false;
        io_context_.stop();
        if (server_thread_.joinable()) {
            server_thread_.join();
        }
    }

    std::vector<std::string> GetReceivedLogs() const {
        std::lock_guard<std::mutex> lock(mutex_);
        return received_logs_;
    }

    int GetConnectionCount() const {
        return connection_count_.load();
    }

    int GetPort() const {
        return port_;
    }

private:
    void AcceptConnections() {
        try {
            while (running_) {
                tcp::socket socket(io_context_);
                acceptor_.async_accept(socket, [this, &socket](const std::error_code& error) {
                    if (!error && running_) {
                        connection_count_++;
                        HandleConnection(std::move(socket));
                        AcceptConnections(); // 继续接受新连接
                    }
                });

                // 运行IO上下文直到有连接或停止
                io_context_.restart();
                io_context_.run_one();
            }
        } catch (const std::exception& e) {
            std::cerr << "Test server error: " << e.what() << std::endl;
        }
    }

    void HandleConnection(tcp::socket socket) {
        try {
            char buffer[1024];
            std::string message;

            while (running_) {
                std::error_code error;
                size_t length = socket.read_some(buffer(buffer), error);

                if (error == asio::error::eof) {
                    break; // 连接关闭
                } else if (error) {
                    throw std::system_error(error);
                }

                message.append(buffer, length);

                // 处理完整的日志消息（假设每行一条日志）
                size_t pos = 0;
                while ((pos = message.find('\n')) != std::string::npos) {
                    std::string log_line = message.substr(0, pos);
                    message = message.substr(pos + 1);

                    std::lock_guard<std::mutex> lock(mutex_);
                    received_logs_.push_back(log_line);
                }
            }
        } catch (const std::exception& e) {
            std::cerr << "Connection handling error: " << e.what() << std::endl;
        }

        connection_count_--;
    }

    asio::io_context io_context_;
    tcp::acceptor acceptor_;
    std::thread server_thread_;
    std::atomic<bool> running_;
    std::atomic<int> connection_count_ = 0;
    mutable std::mutex mutex_;
    std::vector<std::string> received_logs_;
    int port_;
};

TEST(TcpLogTest, BasicFunctionality) {
    const int test_port = 55555;
    TestTcpLogServer server(test_port);
    server.Start();

    // 创建日志配置
    LogConfig config;
    config.logger_name = "TcpTestLogger";
    config.global_min_level = LogLevel::DEBUG;

    // 添加TCP通道
    LogChannelConfig tcp_config;
    tcp_config.type = LogChannelType::NET_TCP;
    tcp_config.min_level = LogLevel::DEBUG;
    tcp_config.enabled = true;
    tcp_config.target = "127.0.0.1:" + std::to_string(test_port);
    tcp_config.encryption_key = "test_encryption_key_123456";
    config.channels.push_back(tcp_config);

    // 初始化全局日志器
    ASSERT_TRUE(InitGlobalLogger(config));

    // 等待TCP连接建立
    std::this_thread::sleep_for(std::chrono::milliseconds(200));
    ASSERT_EQ(server.GetConnectionCount(), 1);

    // 发送测试日志
    const int log_count = 10;
    for (int i = 0; i < log_count; ++i) {
        LOG_INFO_FMT("TCP log entry %d: This is a test message to verify TCP logging functionality.", i);
    }

    // 等待日志发送
    std::this_thread::sleep_for(std::chrono::milliseconds(500));

    // 检查服务器是否收到日志
    auto received_logs = server.GetReceivedLogs();
    ASSERT_GE(received_logs.size(), log_count);

    // 验证日志内容
    for (int i = 0; i < log_count; ++i) {
        ASSERT_NE(received_logs[i].find("TCP log entry " + std::to_string(i)), std::string::npos);
    }

    // 关闭日志器
    ShutdownGlobalLogger();

    // 等待连接关闭
    std::this_thread::sleep_for(std::chrono::milliseconds(100));
    ASSERT_EQ(server.GetConnectionCount(), 0);

    server.Stop();
}

TEST(TcpLogTest, Reconnection) {
    const int test_port = 55556;
    TestTcpLogServer server(test_port);

    // 创建日志配置
    LogConfig config;
    config.logger_name = "TcpReconnectTestLogger";
    config.global_min_level = LogLevel::DEBUG;

    // 添加TCP通道
    LogChannelConfig tcp_config;
    tcp_config.type = LogChannelType::NET_TCP;
    tcp_config.min_level = LogLevel::DEBUG;
    tcp_config.enabled = true;
    tcp_config.target = "127.0.0.1:" + std::to_string(test_port);
    config.channels.push_back(tcp_config);

    // 初始化全局日志器（此时服务器未启动，连接应该失败）
    ASSERT_TRUE(InitGlobalLogger(config));

    // 启动服务器
    server.Start();

    // 等待TCP连接建立
    std::this_thread::sleep_for(std::chrono::milliseconds(500));
    ASSERT_EQ(server.GetConnectionCount(), 1);

    // 发送测试日志
    LOG_INFO("TCP log after reconnection");

    // 等待日志发送
    std::this_thread::sleep_for(std::chrono::milliseconds(200));

    // 检查服务器是否收到日志
    auto received_logs = server.GetReceivedLogs();
    ASSERT_EQ(received_logs.size(), 1);
    ASSERT_NE(received_logs[0].find("TCP log after reconnection"), std::string::npos);

    // 关闭服务器
    server.Stop();

    // 等待连接关闭
    std::this_thread::sleep_for(std::chrono::milliseconds(100));

    // 重新启动服务器
    server.Start();

    // 等待TCP连接重新建立
    std::this_thread::sleep_for(std::chrono::milliseconds(500));
    ASSERT_EQ(server.GetConnectionCount(), 1);

    // 发送另一条测试日志
    LOG_INFO("TCP log after second reconnection");

    // 等待日志发送
    std::this_thread::sleep_for(std::chrono::milliseconds(200));

    // 检查服务器是否收到日志
    received_logs = server.GetReceivedLogs();
    ASSERT_EQ(received_logs.size(), 2);
    ASSERT_NE(received_logs[1].find("TCP log after second reconnection"), std::string::npos);

    // 关闭日志器
    ShutdownGlobalLogger();

    server.Stop();
}