#include "console_log_channel.h"
#include <iostream>
#include <mutex>

#ifdef _WIN32
#include <windows.h>
#else
#include <unistd.h>
#include <sys/ioctl.h>
#endif

bool ConsoleLogChannel::Init(const LogChannelConfig& config) {
    std::lock_guard<std::mutex> lock(mutex_);
    config_ = config;
    min_level_ = config.min_level;
    enabled_ = config.enabled;
    return true;
}

bool ConsoleLogChannel::WriteLog(LogLevel level, const std::string& formatted_msg) {
    if (!enabled_ || level < min_level_) {
        return false;
    }

    std::lock_guard<std::mutex> lock(mutex_);

    try {
        SetConsoleColor(level);
        std::cout << formatted_msg << std::endl;
        ResetConsoleColor();
        return true;
    } catch (...) {
        return false;
    }
}

void ConsoleLogChannel::Flush() {
    std::lock_guard<std::mutex> lock(mutex_);
    std::cout.flush();
}

void ConsoleLogChannel::SetLogLevel(LogLevel min_level) {
    std::lock_guard<std::mutex> lock(mutex_);
    min_level_ = min_level;
}

LogLevel ConsoleLogChannel::GetLogLevel() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return min_level_;
}

void ConsoleLogChannel::Enable(bool enable) {
    std::lock_guard<std::mutex> lock(mutex_);
    enabled_ = enable;
}

bool ConsoleLogChannel::IsEnabled() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return enabled_;
}

LogChannelType ConsoleLogChannel::GetChannelType() const {
    return LogChannelType::CONSOLE;
}

void ConsoleLogChannel::SetConsoleColor(LogLevel level) {
#ifdef _WIN32
    HANDLE hConsole = GetStdHandle(STD_OUTPUT_HANDLE);
    if (hConsole == INVALID_HANDLE_VALUE) {
        return;
    }

    WORD colorAttr = FOREGROUND_RED | FOREGROUND_GREEN | FOREGROUND_BLUE;

    switch (level) {
        case LogLevel::ERROR:
            colorAttr = FOREGROUND_RED | FOREGROUND_INTENSITY;
            break;
        case LogLevel::WARN:
            colorAttr = FOREGROUND_RED | FOREGROUND_GREEN | FOREGROUND_INTENSITY;
            break;
        case LogLevel::INFO:
            colorAttr = FOREGROUND_GREEN | FOREGROUND_INTENSITY;
            break;
        case LogLevel::DEBUG:
            colorAttr = FOREGROUND_BLUE | FOREGROUND_INTENSITY;
            break;
        default:
            break;
    }

    SetConsoleTextAttribute(hConsole, colorAttr);
#else
    // Linux平台使用ANSI转义序列
    switch (level) {
        case LogLevel::ERROR:
            std::cout << "\033[1;31m";
            break;
        case LogLevel::WARN:
            std::cout << "\033[1;33m";
            break;
        case LogLevel::INFO:
            std::cout << "\033[1;32m";
            break;
        case LogLevel::DEBUG:
            std::cout << "\033[1;36m";
            break;
        default:
            break;
    }
#endif
}

void ConsoleLogChannel::ResetConsoleColor() {
#ifdef _WIN32
    HANDLE hConsole = GetStdHandle(STD_OUTPUT_HANDLE);
    if (hConsole != INVALID_HANDLE_VALUE) {
        SetConsoleTextAttribute(hConsole, FOREGROUND_RED | FOREGROUND_GREEN | FOREGROUND_BLUE);
    }
#else
    std::cout << "\033[0m";
#endif
}

// 注册控制台日志通道
static bool g_console_channel_registered = LoggerFactory::RegisterChannel(
    LogChannelType::CONSOLE,
    []() { return std::make_shared<ConsoleLogChannel>(); }
);