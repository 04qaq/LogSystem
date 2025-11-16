#pragma once
/**
 * sunshine 日志库（YAML 热更新 + 无 fmt 实现）
 *
 * 特点：
 *  - 不使用 fmt 库，使用可移植的 vsnprintf 双遍策略做格式化
 *  - 支持 YAML 配置热加载（LogManager::startWatch）
 *  - 支持流式写法与 printf 风格写法（LOG_FMT_*）
 *  - 提供异步 appender wrapper（AsyncLogAppender）
 *
 * 依赖：
 *  - yaml-cpp（YAML 解析）
 *
 * 把此文件放到 include/sunshine/log.h
 */

#include <string>
#include <memory>
#include <sstream>
#include <vector>
#include <list>
#include <atomic>
#include <mutex>
#include <shared_mutex>
#include <unordered_map>
#include <functional>
#include <ctime>
#include <thread>
#include <deque>
#include <condition_variable>
#include <filesystem>
#include <cstdarg>
#include <cstdio>
#include <iostream>
#include <fstream>

#include <yaml-cpp/yaml.h>

namespace sunshine {

class Logger;
class LogFormatter;
class LogAppender;

/*************************
 * LogLevel
 *************************/
class LogLevel {
public:
    enum Level { UNKNOW = 0,
                 DEBUG = 1,
                 INFO = 2,
                 WARN = 3,
                 ERROR = 4,
                 FATAL = 5 };

    static const char *ToString(Level level) {
        switch (level) {
#define XX(name) \
    case LogLevel::name: return #name;
            XX(DEBUG);
            XX(INFO);
            XX(WARN);
            XX(ERROR);
            XX(FATAL);
#undef XX
        default: return "UNKNOW";
        }
    }

    static Level FromString(const std::string &s) {
        if (s == "debug" || s == "DEBUG") return DEBUG;
        if (s == "info" || s == "INFO") return INFO;
        if (s == "warn" || s == "WARN") return WARN;
        if (s == "error" || s == "ERROR") return ERROR;
        if (s == "fatal" || s == "FATAL") return FATAL;
        return UNKNOW;
    }
};

/*************************
 * LogEvent
 *
 * 提供：
 *  - 流式写（getSS）
 *  - printf 风格格式化（format(fmt, ...)）
 *
 * 格式化实现：使用 vsnprintf 两次调用以确定缓冲大小（跨平台）
 *************************/
class LogEvent {
public:
    using ptr = std::shared_ptr<LogEvent>;
    LogEvent(std::shared_ptr<Logger> logger,
             LogLevel::Level level,
             const char *file, int32_t line,
             uint32_t elapse,
             uint32_t thread_id,
             uint32_t fiber_id,
             uint64_t time,
             std::string thread_name = "");

    // accessors
    const char *getFile() const {
        return m_file;
    }
    int32_t getLine() const {
        return m_line;
    }
    uint32_t getElapse() const {
        return m_elapse;
    }
    uint32_t getThreadId() const {
        return m_threadId;
    }
    uint32_t getFiberId() const {
        return m_fiberId;
    }
    uint64_t getTime() const {
        return m_time;
    }
    const std::string &getThreadName() const {
        return m_threadName;
    }
    std::string getContent() const {
        return m_ss.str();
    }
    std::shared_ptr<Logger> getLogger() const {
        return m_logger;
    }
    LogLevel::Level getLevel() const {
        return m_level;
    }
    std::ostream &getSS() {
        return m_ss;
    }

    // printf 风格格式化（可变参数）
    void format(const char *fmt, ...);
    void format(const char *fmt, va_list al);

private:
    const char *m_file = nullptr;
    int32_t m_line = 0;
    uint32_t m_elapse = 0;
    uint32_t m_threadId = 0;
    uint32_t m_fiberId = 0;
    uint64_t m_time = 0;
    std::string m_threadName;
    std::stringstream m_ss;
    std::shared_ptr<Logger> m_logger;
    LogLevel::Level m_level = LogLevel::UNKNOW;
};

/*************************
 * LogEventWrap (RAII): 析构时自动提交日志到 logger
 *************************/
class LogEventWrap {
public:
    LogEventWrap(std::shared_ptr<Logger> logger, LogEvent::ptr e);
    ~LogEventWrap() noexcept;

    // 禁拷贝，允许移动
    LogEventWrap(const LogEventWrap &) = delete;
    LogEventWrap &operator=(const LogEventWrap &) = delete;
    LogEventWrap(LogEventWrap &&) noexcept = default;
    LogEventWrap &operator=(LogEventWrap &&) noexcept = default;

    std::ostream &getSS() {
        return m_event->getSS();
    }
    LogEvent::ptr getEvent() const {
        return m_event;
    }

private:
    LogEvent::ptr m_event;
    std::shared_ptr<Logger> m_logger;
};

/*************************
 * LogFormatter：pattern 解析 %d %p %c %m %n %T %f %l %t %F %N %r
 *************************/
class LogFormatter {
public:
    using ptr = std::shared_ptr<LogFormatter>;
    explicit LogFormatter(const std::string &pattern = "%d{%Y-%m-%d %H:%M:%S} %T %t %T %N %T %F [%p] %c %f:%l %m%n");

    std::string format(std::shared_ptr<Logger> logger, LogLevel::Level level, LogEvent::ptr event);
    std::ostream &format(std::ostream &ofs, std::shared_ptr<Logger> logger, LogLevel::Level level, LogEvent::ptr event);

    void init();
    bool isError() const {
        return m_error;
    }
    const std::string &getPattern() const {
        return m_pattern;
    }

    class FormatItem {
    public:
        using ptr = std::shared_ptr<FormatItem>;
        virtual ~FormatItem() = default;
        virtual void format(std::ostream &os, std::shared_ptr<Logger> logger, LogLevel::Level level, LogEvent::ptr event) = 0;
    };

private:
    std::string m_pattern;
    std::vector<FormatItem::ptr> m_items;
    bool m_error = false;
};

/*************************
 * LogAppender 抽象：Stdout / File / Async wrapper
 *************************/
class LogAppender {
public:
    using ptr = std::shared_ptr<LogAppender>;
    virtual ~LogAppender() = default;

    virtual void log(std::shared_ptr<Logger> logger, LogLevel::Level level, LogEvent::ptr event) = 0;

    void setFormatter(LogFormatter::ptr val) {
        std::lock_guard<std::mutex> lk(m_mutex);
        m_formatter = val;
        m_hasFormatter = (bool)val;
    }
    LogFormatter::ptr getFormatter() const {
        std::lock_guard<std::mutex> lk(m_mutex);
        return m_formatter;
    }

    void setLevel(LogLevel::Level level) {
        m_level.store(level, std::memory_order_relaxed);
    }
    LogLevel::Level getLevel() const {
        return m_level.load(std::memory_order_relaxed);
    }

protected:
    mutable std::mutex m_mutex;
    std::atomic<LogLevel::Level> m_level{LogLevel::DEBUG};
    LogFormatter::ptr m_formatter;
    bool m_hasFormatter = false;
};

class StdoutLogAppender : public LogAppender {
public:
    using ptr = std::shared_ptr<StdoutLogAppender>;
    void log(std::shared_ptr<Logger> logger, LogLevel::Level level, LogEvent::ptr event) override;
};

class FileLogAppender : public LogAppender {
public:
    using ptr = std::shared_ptr<FileLogAppender>;
    explicit FileLogAppender(const std::string &filename);
    ~FileLogAppender();

    bool reopen();
    void log(std::shared_ptr<Logger> logger, LogLevel::Level level, LogEvent::ptr event) override;

private:
    std::string m_filename;
    std::ofstream m_filestream;
    std::mutex m_file_mutex;
    uint64_t m_last_reopen_time = 0;
};

class AsyncLogAppender : public LogAppender {
public:
    using ptr = std::shared_ptr<AsyncLogAppender>;
    explicit AsyncLogAppender(LogAppender::ptr underlying, size_t max_queue = 16384);
    ~AsyncLogAppender();

    void log(std::shared_ptr<Logger> logger, LogLevel::Level level, LogEvent::ptr event) override;
    void stop();

private:
    void run();

private:
    LogAppender::ptr m_underlying;
    std::deque<std::tuple<std::shared_ptr<Logger>, LogLevel::Level, LogEvent::ptr>> m_queue;
    std::mutex m_queue_mutex;
    std::condition_variable m_cv;
    std::thread m_worker;
    std::atomic<bool> m_running{true};
    size_t m_max_queue = 16384;
};

/*************************
 * Logger
 *************************/
class Logger : public std::enable_shared_from_this<Logger> {
public:
    using ptr = std::shared_ptr<Logger>;
    explicit Logger(const std::string &name = "root");

    void log(LogLevel::Level level, LogEvent::ptr event);

    void debug(LogEvent::ptr e) {
        log(LogLevel::DEBUG, e);
    }
    void info(LogEvent::ptr e) {
        log(LogLevel::INFO, e);
    }
    void warn(LogEvent::ptr e) {
        log(LogLevel::WARN, e);
    }
    void error(LogEvent::ptr e) {
        log(LogLevel::ERROR, e);
    }
    void fatal(LogEvent::ptr e) {
        log(LogLevel::FATAL, e);
    }

    void addAppender(LogAppender::ptr appender);
    void delAppender(LogAppender::ptr appender);
    void clearAppenders();

    void setFormatter(LogFormatter::ptr val) {
        std::unique_lock<std::shared_mutex> ul(m_mutex);
        m_formatter = val;
    }
    LogFormatter::ptr getFormatter() const {
        std::shared_lock<std::shared_mutex> sl(m_mutex);
        return m_formatter;
    }

    void setLevel(LogLevel::Level v) {
        m_level.store(v, std::memory_order_relaxed);
    }
    LogLevel::Level getLevel() const {
        return m_level.load(std::memory_order_relaxed);
    }

    const std::string &getName() const {
        return m_name;
    }

private:
    std::string m_name;
    std::list<LogAppender::ptr> m_appenders;
    LogFormatter::ptr m_formatter;
    mutable std::shared_mutex m_mutex;
    std::atomic<LogLevel::Level> m_level{LogLevel::DEBUG};
};

/*************************
 * LogManager：YAML 配置与热更新
 *************************/
class LogManager {
public:
    using ptr = std::shared_ptr<LogManager>;
    static LogManager &GetInstance();

    bool loadConfigFromFile(const std::string &path);
    void startWatch(const std::string &path, std::chrono::milliseconds interval = std::chrono::milliseconds(1000));
    void stopWatch();

    std::shared_ptr<Logger> getLogger(const std::string &name);
    std::shared_ptr<Logger> getRoot() {
        return m_root;
    }

private:
    LogManager();
    ~LogManager();

    void applyConfig(const YAML::Node &node);

private:
    std::unordered_map<std::string, std::shared_ptr<Logger>> m_loggers;
    std::shared_ptr<Logger> m_root;
    mutable std::shared_mutex m_mutex;

    std::thread m_watcher;
    std::atomic<bool> m_watch_running{false};
    std::filesystem::file_time_type m_last_write_time;
    std::string m_config_path;
    std::chrono::milliseconds m_watch_interval{1000};
};

//
// macros
//
#define LOG_EVENT(logger_ptr, level)         \
    if ((logger_ptr)->getLevel() <= (level)) \
    sunshine::LogEventWrap((logger_ptr), std::make_shared<sunshine::LogEvent>((logger_ptr), (level), __FILE__, __LINE__, 0, static_cast<uint32_t>(std::hash<std::thread::id>()(std::this_thread::get_id())), 0, static_cast<uint64_t>(time(nullptr)), std::string())).getSS()

#define LOG_DEBUG(logger) LOG_EVENT(logger, sunshine::LogLevel::DEBUG)
#define LOG_INFO(logger) LOG_EVENT(logger, sunshine::LogLevel::INFO)
#define LOG_WARN(logger) LOG_EVENT(logger, sunshine::LogLevel::WARN)
#define LOG_ERROR(logger) LOG_EVENT(logger, sunshine::LogLevel::ERROR)
#define LOG_FATAL(logger) LOG_EVENT(logger, sunshine::LogLevel::FATAL)

// printf-style macros (use LogEvent::format)
#define LOG_FMT(logger, level, fmtstr, ...)                                                                                                                                                                                                   \
    if ((logger)->getLevel() <= (level)) {                                                                                                                                                                                                    \
        auto __evt = std::make_shared<sunshine::LogEvent>((logger), (level), __FILE__, __LINE__, 0, static_cast<uint32_t>(std::hash<std::thread::id>()(std::this_thread::get_id())), 0, static_cast<uint64_t>(time(nullptr)), std::string()); \
        sunshine::LogEventWrap((logger), __evt).getEvent()->format((fmtstr), ##__VA_ARGS__);                                                                                                                                                  \
    }

#define LOG_FMT_DEBUG(logger, fmtstr, ...) LOG_FMT(logger, sunshine::LogLevel::DEBUG, fmtstr, ##__VA_ARGS__)
#define LOG_FMT_INFO(logger, fmtstr, ...) LOG_FMT(logger, sunshine::LogLevel::INFO, fmtstr, ##__VA_ARGS__)
#define LOG_FMT_WARN(logger, fmtstr, ...) LOG_FMT(logger, sunshine::LogLevel::WARN, fmtstr, ##__VA_ARGS__)
#define LOG_FMT_ERROR(logger, fmtstr, ...) LOG_FMT(logger, sunshine::LogLevel::ERROR, fmtstr, ##__VA_ARGS__)
#define LOG_FMT_FATAL(logger, fmtstr, ...) LOG_FMT(logger, sunshine::LogLevel::FATAL, fmtstr, ##__VA_ARGS__)

} // namespace sunshine
