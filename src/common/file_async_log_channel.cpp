#include "file_async_log_channel.h"
#include <iostream>
#include <filesystem>
#include <vector>
#include <algorithm>
#include <ctime>
#include <functional>
#include <stdexcept>
#include <sstream>
#include <iomanip>

namespace fs = std::filesystem;

FileAsyncLogChannel::FileAsyncLogChannel()
    : queue_(1024 * 1024),  // 默认队列大小1MB
      stop_flag_(false),
      batch_size_(100),     // 默认批处理大小100条
      max_queue_size_(1024 * 1024),  // 最大队列大小1MB
      num_worker_threads_(std::thread::hardware_concurrency()) {
    // 如果无法获取硬件并发数，默认使用4个线程
    if (num_worker_threads_ == 0) {
        num_worker_threads_ = 4;
    }
}

FileAsyncLogChannel::~FileAsyncLogChannel() {
    stop_flag_ = true;
    
    // 等待所有工作线程退出
    for (auto& worker : workers_) {
        if (worker.joinable()) {
            worker.join();
        }
    }
    
    // 处理队列中剩余的日志消息
    Flush();
    
    std::lock_guard<std::mutex> lock(file_mutex_);
    if (log_file_.is_open()) {
        log_file_.flush();
        log_file_.close();
    }
}

bool FileAsyncLogChannel::Init(const LogChannelConfig& config) {
    std::lock_guard<std::mutex> lock(file_mutex_);
    
    config_ = config;
    min_level_ = config.min_level;
    enabled_ = config.enabled;
    
    // 检查日志目录是否存在，如果不存在则创建
    fs::path log_path(config.target);
    if (!log_path.has_parent_path() || log_path.parent_path().empty()) {
        log_path = fs::current_path() / log_path;
    }
    
    fs::path log_dir = log_path.parent_path();
    if (!fs::exists(log_dir)) {
        try {
            if (!fs::create_directories(log_dir)) {
                return false;
            }
        } catch (const fs::filesystem_error& e) {
            return false;
        }
    }
    
    current_log_filename_ = log_path.string();
    
    // 打开日志文件（追加模式，断点续写）
    log_file_.open(current_log_filename_, std::ios::out | std::ios::app);
    if (!log_file_.is_open()) {
        return false;
    }
    
    // 获取当前文件大小
    log_file_.seekg(0, std::ios::end);
    current_file_size_ = static_cast<uint64_t>(log_file_.tellg());
    
    last_rotate_time_ = std::chrono::system_clock::now();
    
    // 清理旧日志文件
    CleanupOldLogs();
    
    // 启动工作线程
    for (size_t i = 0; i < num_worker_threads_; ++i) {
        workers_.emplace_back(std::bind(&FileAsyncLogChannel::WorkerThread, this));
    }
    
    return true;
}

bool FileAsyncLogChannel::WriteLog(LogLevel level, const std::string& formatted_msg) {
    if (!enabled_ || level < min_level_) {
        return false;
    }
    
    // 创建日志消息对象
    auto log_msg = std::make_shared<LogMsg>(level, formatted_msg);
    
    // 尝试将消息放入队列，最多尝试3次
    int retry_count = 0;
    const int max_retries = 3;
    
    while (retry_count < max_retries) {
        if (queue_.Enqueue(log_msg)) {
            return true;
        }
        
        // 队列满，短暂休眠后重试
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
        retry_count++;
    }
    
    // 队列满且重试失败，触发超时熔断保护
    // 可以在这里添加告警逻辑
    return false;
}

void FileAsyncLogChannel::WorkerThread() {
    std::vector<LogMsgPtr> batch;
    batch.reserve(batch_size_);
    
    while (!stop_flag_) {
        // 批量获取日志消息
        batch.clear();
        
        for (size_t i = 0; i < batch_size_; ++i) {
            LogMsgPtr log_msg;
            if (queue_.Dequeue(log_msg)) {
                batch.emplace_back(std::move(log_msg));
            } else {
                break; // 队列空，退出循环
            }
        }
        
        // 如果获取到日志消息，则写入文件
        if (!batch.empty()) {
            std::lock_guard<std::mutex> lock(file_mutex_);
            
            if (!log_file_.is_open()) {
                // 尝试重新打开日志文件
                log_file_.open(current_log_filename_, std::ios::out | std::ios::app);
                if (!log_file_.is_open()) {
                    // 打开失败，短暂休眠后重试
                    std::this_thread::sleep_for(std::chrono::milliseconds(100));
                    continue;
                }
            }
            
            try {
                // 检查是否需要分割日志
                if (NeedRotateLog()) {
                    RotateLog();
                }
                
                // 批量写入日志
                for (const auto& log_msg : batch) {
                    log_file_ << log_msg->msg << std::endl;
                    current_file_size_ += log_msg->msg.size() + 1; // +1 for newline
                }
                
                // 如果需要自动刷新，则立即刷新
                if (config_.auto_flush) {
                    log_file_.flush();
                }
            } catch (...) {
                // 写入失败，短暂休眠后重试
                std::this_thread::sleep_for(std::chrono::milliseconds(100));
            }
        } else {
            // 队列空，短暂休眠后继续
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
    }
    
    // 线程退出前处理剩余的日志消息
    std::vector<LogMsgPtr> remaining;
    LogMsgPtr log_msg;
    while (queue_.Dequeue(log_msg)) {
        remaining.emplace_back(std::move(log_msg));
    }
    
    if (!remaining.empty()) {
        std::lock_guard<std::mutex> lock(file_mutex_);
        if (log_file_.is_open()) {
            for (const auto& msg : remaining) {
                log_file_ << msg->msg << std::endl;
            }
            log_file_.flush();
        }
    }
}

void FileAsyncLogChannel::Flush() {
    // 等待队列中的所有消息被处理完毕
    while (!queue_.IsEmpty() && !stop_flag_) {
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    
    // 刷新文件缓冲区
    std::lock_guard<std::mutex> lock(file_mutex_);
    if (log_file_.is_open()) {
        log_file_.flush();
    }
}

void FileAsyncLogChannel::SetLogLevel(LogLevel min_level) {
    std::lock_guard<std::mutex> lock(file_mutex_);
    min_level_ = min_level;
}

LogLevel FileAsyncLogChannel::GetLogLevel() const {
    std::lock_guard<std::mutex> lock(file_mutex_);
    return min_level_;
}

void FileAsyncLogChannel::Enable(bool enable) {
    std::lock_guard<std::mutex> lock(file_mutex_);
    enabled_ = enable;
}

bool FileAsyncLogChannel::IsEnabled() const {
    std::lock_guard<std::mutex> lock(file_mutex_);
    return enabled_;
}

LogChannelType FileAsyncLogChannel::GetChannelType() const {
    return LogChannelType::FILE_ASYNC;
}

bool FileAsyncLogChannel::NeedRotateLog() const {
    // 检查文件大小
    if (current_file_size_ >= config_.max_file_size) {
        return true;
    }
    
    // 检查时间周期（每天0点分割）
    auto now = std::chrono::system_clock::now();
    auto now_t = std::chrono::system_clock::to_time_t(now);
    auto last_t = std::chrono::system_clock::to_time_t(last_rotate_time_);
    
    std::tm now_tm = *std::localtime(&now_t);
    std::tm last_tm = *std::localtime(&last_t);
    
    // 如果日期不同，则需要分割
    if (now_tm.tm_year != last_tm.tm_year ||
        now_tm.tm_mon != last_tm.tm_mon ||
        now_tm.tm_mday != last_tm.tm_mday) {
        return true;
    }
    
    return false;
}

bool FileAsyncLogChannel::RotateLog() {
    if (!log_file_.is_open()) {
        return false;
    }
    
    // 刷新并关闭当前日志文件
    log_file_.flush();
    log_file_.close();
    
    // 重命名当前日志文件
    std::string rotated_filename = GetRotatedLogFilename();
    
    try {
        if (fs::exists(rotated_filename)) {
            fs::remove(rotated_filename);
        }
        fs::rename(current_log_filename_, rotated_filename);
    } catch (const fs::filesystem_error& e) {
        // 如果重命名失败，尝试创建新的日志文件
        log_file_.open(current_log_filename_, std::ios::out | std::ios::app);
        return log_file_.is_open();
    }
    
    // 打开新的日志文件
    log_file_.open(current_log_filename_, std::ios::out | std::ios::app);
    if (!log_file_.is_open()) {
        return false;
    }
    
    current_file_size_ = 0;
    last_rotate_time_ = std::chrono::system_clock::now();
    
    // 清理旧日志文件
    CleanupOldLogs();
    
    return true;
}

std::string FileAsyncLogChannel::GetRotatedLogFilename() const {
    auto now = std::chrono::system_clock::now();
    auto now_t = std::chrono::system_clock::to_time_t(now);
    std::tm tm = *std::localtime(&now_t);
    
    std::ostringstream oss;
    oss << current_log_filename_ << "." 
        << std::setfill('0') << std::setw(4) << tm.tm_year + 1900
        << std::setw(2) << tm.tm_mon + 1
        << std::setw(2) << tm.tm_mday
        << "_"
        << std::setw(2) << tm.tm_hour
        << std::setw(2) << tm.tm_min
        << std::setw(2) << tm.tm_sec
        << ".log";
    
    return oss.str();
}

void FileAsyncLogChannel::CleanupOldLogs() {
    if (config_.max_files <= 0) {
        return; // 不限制日志文件数量
    }
    
    try {
        fs::path log_path(current_log_filename_);
        fs::path log_dir = log_path.parent_path();
        std::string log_name = log_path.filename().string();
        
        // 查找所有相关的日志文件
        std::vector<fs::path> log_files;
        for (const auto& entry : fs::directory_iterator(log_dir)) {
            if (entry.is_regular_file()) {
                std::string filename = entry.path().filename().string();
                if (filename.find(log_name) == 0) {
                    log_files.emplace_back(entry.path());
                }
            }
        }
        
        // 如果日志文件数量超过限制，则删除最旧的
        if (log_files.size() > static_cast<size_t>(config_.max_files)) {
            // 按修改时间排序（最旧的在前）
            std::sort(log_files.begin(), log_files.end(), 
                [](const fs::path& a, const fs::path& b) {
                    return fs::last_write_time(a) < fs::last_write_time(b);
                });
            
            // 删除多余的旧日志文件
            size_t files_to_delete = log_files.size() - config_.max_files;
            for (size_t i = 0; i < files_to_delete; ++i) {
                fs::remove(log_files[i]);
            }
        }
    } catch (const fs::filesystem_error& e) {
        // 忽略清理过程中的错误
    }
}

// 注册异步文件日志通道
static bool g_file_async_channel_registered = LoggerFactory::RegisterChannel(
    LogChannelType::FILE_ASYNC,
    []() { return std::make_shared<FileAsyncLogChannel>(); }
);