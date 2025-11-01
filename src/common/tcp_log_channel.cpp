#include "tcp_log_channel.h"
#include <iostream>
#include <sstream>
#include <iomanip>
#include <chrono>
#include <thread>
#include <algorithm>
#include <cstring>
#include <openssl/aes.h>
#include <openssl/rand.h>
#include <openssl/evp.h>
#include <openssl/sha.h>

// 加密辅助函数：生成随机IV
std::vector<unsigned char> GenerateIV() {
    std::vector<unsigned char> iv(AES_BLOCK_SIZE);
    RAND_bytes(iv.data(), iv.size());
    return iv;
}

// 加密辅助函数：SHA256哈希
std::vector<unsigned char> SHA256Hash(const std::string& data) {
    std::vector<unsigned char> hash(SHA256_DIGEST_LENGTH);
    SHA256(reinterpret_cast<const unsigned char*>(data.data()), data.size(), hash.data());
    return hash;
}

// 加密辅助函数：PKCS7填充
std::vector<unsigned char> PKCS7Padding(const std::vector<unsigned char>& data) {
    int padding_len = AES_BLOCK_SIZE - (data.size() % AES_BLOCK_SIZE);
    std::vector<unsigned char> padded_data(data);
    padded_data.insert(padded_data.end(), padding_len, static_cast<unsigned char>(padding_len));
    return padded_data;
}

// 加密辅助函数：PKCS7去填充
std::vector<unsigned char> PKCS7Unpadding(const std::vector<unsigned char>& data) {
    if (data.empty()) {
        return data;
    }
    int padding_len = static_cast<int>(data.back());
    if (padding_len < 1 || padding_len > AES_BLOCK_SIZE) {
        return data;
    }
    return std::vector<unsigned char>(data.begin(), data.end() - padding_len);
}

TCPLogChannel::TCPLogChannel()
    : socket_(io_context_),
      resolver_(io_context_),
      stop_flag_(false),
      queue_(1024 * 1024) { // 默认队列大小1MB
}

TCPLogChannel::~TCPLogChannel() {
    stop_flag_ = true;
    
    // 关闭socket
    if (socket_.is_open()) {
        try {
            asio::error_code ec;
            socket_.shutdown(asio::ip::tcp::socket::shutdown_both, ec);
            socket_.close(ec);
        } catch (...) {
            // 忽略关闭错误
        }
    }
    
    // 等待工作线程退出
    if (worker_thread_.joinable()) {
        worker_thread_.join();
    }
    
    // 等待心跳线程退出
    if (heartbeat_thread_.joinable()) {
        heartbeat_thread_.join();
    }
    
    // 处理队列中剩余的消息
    Flush();
}

bool TCPLogChannel::Init(const LogChannelConfig& config) {
    std::lock_guard<std::mutex> lock(mutex_);
    
    config_ = config;
    min_level_ = config.min_level;
    enabled_ = config.enabled;
    
    // 解析目标地址和端口
    std::string target = config.target;
    size_t colon_pos = target.find(':');
    if (colon_pos == std::string::npos) {
        return false;
    }
    
    std::string host = target.substr(0, colon_pos);
    std::string port = target.substr(colon_pos + 1);
    
    // 初始化加密密钥
    if (!config.encryption_key.empty()) {
        auto hash = SHA256Hash(config.encryption_key);
        encryption_key_.assign(hash.begin(), hash.begin() + AES_BLOCK_SIZE); // 使用前16字节作为密钥
    } else {
        // 默认密钥（不推荐在生产环境使用）
        encryption_key_ = "default_encryption_key";
        encryption_key_.resize(AES_BLOCK_SIZE, '\0');
    }
    
    // 建立初始连接
    if (!Connect()) {
        return false;
    }
    
    // 启动工作线程和心跳线程
    worker_thread_ = std::thread(&TCPLogChannel::WorkerThread, this);
    heartbeat_thread_ = std::thread(&TCPLogChannel::HeartbeatThread, this);
    
    return true;
}

bool TCPLogChannel::WriteLog(LogLevel level, const std::string& formatted_msg) {
    if (!enabled_ || level < min_level_) {
        return false;
    }
    
    // 尝试将消息放入队列，最多尝试3次
    int retry_count = 0;
    const int max_retries = 3;
    
    while (retry_count < max_retries) {
        if (queue_.Enqueue(formatted_msg)) {
            return true;
        }
        
        // 队列满，短暂休眠后重试
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
        retry_count++;
    }
    
    // 队列满且重试失败，触发超时熔断保护
    return false;
}

void TCPLogChannel::WorkerThread() {
    while (!stop_flag_) {
        std::string message;
        
        // 从队列中获取消息
        if (queue_.Dequeue(message)) {
            // 如果连接不活跃，尝试重连
            if (!IsConnectionActive()) {
                if (!Reconnect()) {
                    // 重连失败，短暂休眠后重试
                    std::this_thread::sleep_for(std::chrono::milliseconds(100));
                    continue;
                }
            }
            
            // 发送消息
            if (!SendMessage(message)) {
                // 发送失败，标记连接为不活跃
                try {
                    asio::error_code ec;
                    socket_.shutdown(asio::ip::tcp::socket::shutdown_both, ec);
                    socket_.close(ec);
                } catch (...) {
                    // 忽略关闭错误
                }
            }
        } else {
            // 队列空，短暂休眠后继续
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
    }
    
    // 线程退出前处理剩余的消息
    std::string message;
    while (queue_.Dequeue(message)) {
        if (IsConnectionActive()) {
            SendMessage(message);
        }
    }
}

void TCPLogChannel::HeartbeatThread() {
    while (!stop_flag_) {
        std::this_thread::sleep_for(std::chrono::seconds(config_.heartbeat_interval));
        
        // 如果连接不活跃，尝试重连
        if (!IsConnectionActive()) {
            Reconnect();
            continue;
        }
        
        // 发送心跳消息
        try {
            std::string heartbeat_msg = "HEARTBEAT\r\n";
            asio::write(socket_, asio::buffer(heartbeat_msg));
            last_heartbeat_ = std::chrono::steady_clock::now();
        } catch (...) {
            // 心跳发送失败，标记连接为不活跃
            try {
                asio::error_code ec;
                socket_.shutdown(asio::ip::tcp::socket::shutdown_both, ec);
                socket_.close(ec);
            } catch (...) {
                // 忽略关闭错误
            }
        }
    }
}

bool TCPLogChannel::Connect() {
    try {
        std::string target = config_.target;
        size_t colon_pos = target.find(':');
        if (colon_pos == std::string::npos) {
            return false;
        }
        
        std::string host = target.substr(0, colon_pos);
        std::string port = target.substr(colon_pos + 1);
        
        // 解析地址
        asio::ip::tcp::resolver::results_type endpoints = resolver_.resolve(host, port);
        
        // 尝试连接
        asio::connect(socket_, endpoints);
        
        // 设置超时
        asio::socket_base::keep_alive option(true);
        socket_.set_option(option);
        
        last_heartbeat_ = std::chrono::steady_clock::now();
        last_reconnect_ = std::chrono::steady_clock::now();
        
        return true;
    } catch (...) {
        return false;
    }
}

bool TCPLogChannel::Reconnect() {
    std::lock_guard<std::mutex> lock(mutex_);
    
    // 检查重连间隔
    auto now = std::chrono::steady_clock::now();
    auto elapsed = std::chrono::duration_cast<std::chrono::seconds>(now - last_reconnect_).count();
    if (elapsed < config_.reconnect_interval) {
        return false;
    }
    
    // 关闭旧连接
    if (socket_.is_open()) {
        try {
            asio::error_code ec;
            socket_.shutdown(asio::ip::tcp::socket::shutdown_both, ec);
            socket_.close(ec);
        } catch (...) {
            // 忽略关闭错误
        }
    }
    
    // 尝试重新连接
    bool success = Connect();
    last_reconnect_ = std::chrono::steady_clock::now();
    
    return success;
}

bool TCPLogChannel::SendMessage(const std::string& message) {
    try {
        std::string msg_to_send = message + "\r\n";
        
        // 如果有加密密钥，则加密消息
        if (!encryption_key_.empty()) {
            msg_to_send = EncryptMessage(msg_to_send);
        }
        
        // 发送消息
        asio::write(socket_, asio::buffer(msg_to_send));
        
        return true;
    } catch (...) {
        return false;
    }
}

std::string TCPLogChannel::EncryptMessage(const std::string& message) const {
    try {
        // 生成随机IV
        std::vector<unsigned char> iv = GenerateIV();
        
        // 准备加密上下文
        EVP_CIPHER_CTX* ctx = EVP_CIPHER_CTX_new();
        if (!ctx) {
            return message;
        }
        
        // 初始化加密
        if (EVP_EncryptInit_ex(ctx, EVP_aes_128_cbc(), nullptr, 
            reinterpret_cast<const unsigned char*>(encryption_key_.data()), iv.data()) != 1) {
            EVP_CIPHER_CTX_free(ctx);
            return message;
        }
        
        // 填充数据
        std::vector<unsigned char> padded_data = PKCS7Padding(
            std::vector<unsigned char>(message.begin(), message.end()));
        
        // 加密数据
        std::vector<unsigned char> ciphertext(padded_data.size() + AES_BLOCK_SIZE);
        int len = 0;
        int ciphertext_len = 0;
        
        if (EVP_EncryptUpdate(ctx, ciphertext.data(), &len, padded_data.data(), padded_data.size()) != 1) {
            EVP_CIPHER_CTX_free(ctx);
            return message;
        }
        ciphertext_len = len;
        
        if (EVP_EncryptFinal_ex(ctx, ciphertext.data() + len, &len) != 1) {
            EVP_CIPHER_CTX_free(ctx);
            return message;
        }
        ciphertext_len += len;
        
        EVP_CIPHER_CTX_free(ctx);
        
        // 调整密文大小
        ciphertext.resize(ciphertext_len);
        
        // 组合IV和密文
        std::vector<unsigned char> result;
        result.insert(result.end(), iv.begin(), iv.end());
        result.insert(result.end(), ciphertext.begin(), ciphertext.end());
        
        // 转换为十六进制字符串
        std::ostringstream oss;
        for (unsigned char c : result) {
            oss << std::hex << std::setw(2) << std::setfill('0') << static_cast<int>(c);
        }
        
        return oss.str();
    } catch (...) {
        return message;
    }
}

std::string TCPLogChannel::DecryptMessage(const std::string& message) const {
    try {
        // 转换为二进制数据
        if (message.size() % 2 != 0) {
            return message;
        }
        
        std::vector<unsigned char> binary_data;
        for (size_t i = 0; i < message.size(); i += 2) {
            std::string byte_str = message.substr(i, 2);
            unsigned char byte = static_cast<unsigned char>(std::strtol(byte_str.c_str(), nullptr, 16));
            binary_data.push_back(byte);
        }
        
        // 分离IV和密文
        if (binary_data.size() < AES_BLOCK_SIZE) {
            return message;
        }
        
        std::vector<unsigned char> iv(binary_data.begin(), binary_data.begin() + AES_BLOCK_SIZE);
        std::vector<unsigned char> ciphertext(binary_data.begin() + AES_BLOCK_SIZE, binary_data.end());
        
        // 准备解密上下文
        EVP_CIPHER_CTX* ctx = EVP_CIPHER_CTX_new();
        if (!ctx) {
            return message;
        }
        
        // 初始化解密
        if (EVP_DecryptInit_ex(ctx, EVP_aes_128_cbc(), nullptr, 
            reinterpret_cast<const unsigned char*>(encryption_key_.data()), iv.data()) != 1) {
            EVP_CIPHER_CTX_free(ctx);
            return message;
        }
        
        // 解密数据
        std::vector<unsigned char> plaintext(ciphertext.size());
        int len = 0;
        int plaintext_len = 0;
        
        if (EVP_DecryptUpdate(ctx, plaintext.data(), &len, ciphertext.data(), ciphertext.size()) != 1) {
            EVP_CIPHER_CTX_free(ctx);
            return message;
        }
        plaintext_len = len;
        
        if (EVP_DecryptFinal_ex(ctx, plaintext.data() + len, &len) != 1) {
            EVP_CIPHER_CTX_free(ctx);
            return message;
        }
        plaintext_len += len;
        
        EVP_CIPHER_CTX_free(ctx);
        
        // 去填充
        std::vector<unsigned char> unpadded_data = PKCS7Unpadding(
            std::vector<unsigned char>(plaintext.begin(), plaintext.begin() + plaintext_len));
        
        return std::string(unpadded_data.begin(), unpadded_data.end());
    } catch (...) {
        return message;
    }
}

bool TCPLogChannel::IsConnectionActive() const {
    if (!socket_.is_open()) {
        return false;
    }
    
    // 检查心跳超时
    auto now = std::chrono::steady_clock::now();
    auto elapsed = std::chrono::duration_cast<std::chrono::seconds>(now - last_heartbeat_).count();
    if (elapsed > config_.heartbeat_interval * 3) {
        return false;
    }
    
    return true;
}

void TCPLogChannel::Flush() {
    // 等待队列中的所有消息被处理完毕
    while (!queue_.IsEmpty() && !stop_flag_) {
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
}

void TCPLogChannel::SetLogLevel(LogLevel min_level) {
    std::lock_guard<std::mutex> lock(mutex_);
    min_level_ = min_level;
}

LogLevel TCPLogChannel::GetLogLevel() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return min_level_;
}

void TCPLogChannel::Enable(bool enable) {
    std::lock_guard<std::mutex> lock(mutex_);
    enabled_ = enable;
}

bool TCPLogChannel::IsEnabled() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return enabled_;
}

LogChannelType TCPLogChannel::GetChannelType() const {
    return LogChannelType::NET_TCP;
}

// 注册TCP日志通道
static bool g_tcp_channel_registered = LoggerFactory::RegisterChannel(
    LogChannelType::NET_TCP,
    []() { return std::make_shared<TCPLogChannel>(); }
);