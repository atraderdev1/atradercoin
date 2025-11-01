#include "log_macros.h"
#include "logger.h"

// 全局日志记录器指针定义
std::shared_ptr<ILogger> g_global_logger = nullptr;

bool InitGlobalLogger(const LogConfig& config) {
    if (g_global_logger) {
        // 已经初始化，先关闭
        ShutdownGlobalLogger();
    }
    
    // 创建日志记录器
    g_global_logger = LoggerFactory::CreateLogger(config);
    
    return g_global_logger != nullptr;
}

void ShutdownGlobalLogger() {
    if (g_global_logger) {
        g_global_logger->FlushLogger();
        g_global_logger.reset();
    }
}