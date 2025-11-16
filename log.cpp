#include "libs/log.h"
#include <iostream>
#include <iomanip>
#include <cstring>
#include <cassert>

using YAML::Node;

namespace sunshine {

////////////////////////////////////////////////
// LogEvent
////////////////////////////////////////////////
LogEvent::LogEvent(std::shared_ptr<Logger> logger,
                   LogLevel::Level level,
                   const char *file, int32_t line,
                   uint32_t elapse,
                   uint32_t thread_id,
                   uint32_t fiber_id,
                   uint64_t time,
                   std::string thread_name) :
    m_file(file),
    m_line(line), m_elapse(elapse),
    m_threadId(thread_id), m_fiberId(fiber_id),
    m_time(time), m_threadName(std::move(thread_name)),
    m_logger(logger), m_level(level) {
}

void LogEvent::format(const char *fmt, ...) {
    va_list al;
    va_start(al, fmt);
    format(fmt, al);
    va_end(al);
}

void LogEvent::format(const char *fmt, va_list al) {
    // vsnprintf 双遍：先计算长度，然后分配缓冲区
    va_list ap;
    va_copy(ap, al);
    int required = vsnprintf(nullptr, 0, fmt, ap);
    va_end(ap);
    if (required <= 0) return;
    std::vector<char> buf(static_cast<size_t>(required) + 1);
    vsnprintf(buf.data(), buf.size(), fmt, al);
    m_ss << std::string(buf.data(), required);
}

////////////////////////////////////////////////
// LogEventWrap
////////////////////////////////////////////////
LogEventWrap::LogEventWrap(std::shared_ptr<Logger> logger, LogEvent::ptr e) :
    m_event(std::move(e)), m_logger(std::move(logger)) {
}

LogEventWrap::~LogEventWrap() noexcept {
    try {
        if (m_logger && m_event) {
            m_logger->log(m_event->getLevel(), m_event);
        }
    } catch (...) {
        // 不抛异常
    }
}

////////////////////////////////////////////////
// FormatItem 子类（与前一实现一致）
////////////////////////////////////////////////

class MessageFormatItem : public LogFormatter::FormatItem {
public:
    MessageFormatItem(const std::string &fmt = "") {
    }
    void format(std::ostream &os, std::shared_ptr<Logger>, LogLevel::Level, LogEvent::ptr event) override {
        os << event->getContent();
    }
};

class LevelFormatItem : public LogFormatter::FormatItem {
public:
    LevelFormatItem(const std::string &fmt = "") {
    }
    void format(std::ostream &os, std::shared_ptr<Logger>, LogLevel::Level level, LogEvent::ptr) override {
        os << LogLevel::ToString(level);
    }
};

class ElapseFormatItem : public LogFormatter::FormatItem {
public:
    ElapseFormatItem(const std::string &fmt = "") {
    }
    void format(std::ostream &os, std::shared_ptr<Logger>, LogLevel::Level, LogEvent::ptr event) override {
        os << event->getElapse();
    }
};

class NameFormatItem : public LogFormatter::FormatItem {
public:
    NameFormatItem(const std::string &fmt = "") {
    }
    void format(std::ostream &os, std::shared_ptr<Logger> logger, LogLevel::Level, LogEvent::ptr event) override {
        if (logger)
            os << logger->getName();
        else if (event && event->getLogger())
            os << event->getLogger()->getName();
    }
};

class ThreadIdFormatItem : public LogFormatter::FormatItem {
public:
    ThreadIdFormatItem(const std::string &fmt = "") {
    }
    void format(std::ostream &os, std::shared_ptr<Logger>, LogLevel::Level, LogEvent::ptr event) override {
        os << event->getThreadId();
    }
};

class FiberIdFormatItem : public LogFormatter::FormatItem {
public:
    FiberIdFormatItem(const std::string &fmt = "") {
    }
    void format(std::ostream &os, std::shared_ptr<Logger>, LogLevel::Level, LogEvent::ptr event) override {
        os << event->getFiberId();
    }
};

class ThreadNameFormatItem : public LogFormatter::FormatItem {
public:
    ThreadNameFormatItem(const std::string &fmt = "") {
    }
    void format(std::ostream &os, std::shared_ptr<Logger>, LogLevel::Level, LogEvent::ptr event) override {
        os << event->getThreadName();
    }
};

class DateTimeFormatItem : public LogFormatter::FormatItem {
public:
    DateTimeFormatItem(const std::string &format = "%Y-%m-%d %H:%M:%S") :
        m_format(format) {
        if (m_format.empty()) m_format = "%Y-%m-%d %H:%M:%S";
    }
    void format(std::ostream &os, std::shared_ptr<Logger>, LogLevel::Level, LogEvent::ptr event) override {
        time_t t = static_cast<time_t>(event->getTime());
        struct tm tm_;
#if defined(_WIN32) || defined(_WIN64)
        localtime_s(&tm_, &t);
#else
        localtime_r(&t, &tm_);
#endif
        char buf[128];
        size_t s = strftime(buf, sizeof(buf), m_format.c_str(), &tm_);
        os << std::string(buf, s);
    }

private:
    std::string m_format;
};

class FilenameFormatItem : public LogFormatter::FormatItem {
public:
    FilenameFormatItem(const std::string &fmt = "") {
    }
    void format(std::ostream &os, std::shared_ptr<Logger>, LogLevel::Level, LogEvent::ptr event) override {
        os << event->getFile();
    }
};

class LineFormatItem : public LogFormatter::FormatItem {
public:
    LineFormatItem(const std::string &fmt = "") {
    }
    void format(std::ostream &os, std::shared_ptr<Logger>, LogLevel::Level, LogEvent::ptr event) override {
        os << event->getLine();
    }
};

class NewLineFormatItem : public LogFormatter::FormatItem {
public:
    NewLineFormatItem(const std::string &fmt = "") {
    }
    void format(std::ostream &os, std::shared_ptr<Logger>, LogLevel::Level, LogEvent::ptr) override {
        os << std::endl;
    }
};

class StringFormatItem : public LogFormatter::FormatItem {
public:
    explicit StringFormatItem(const std::string &s) :
        m_string(s) {
    }
    void format(std::ostream &os, std::shared_ptr<Logger>, LogLevel::Level, LogEvent::ptr) override {
        os << m_string;
    }

private:
    std::string m_string;
};

class TabFormatItem : public LogFormatter::FormatItem {
public:
    TabFormatItem(const std::string &fmt = "") {
    }
    void format(std::ostream &os, std::shared_ptr<Logger>, LogLevel::Level, LogEvent::ptr) override {
        os << '\t';
    }
};

////////////////////////////////////////////////
// LogFormatter
////////////////////////////////////////////////
LogFormatter::LogFormatter(const std::string &pattern) :
    m_pattern(pattern) {
    init();
}

std::string LogFormatter::format(std::shared_ptr<Logger> logger, LogLevel::Level level, LogEvent::ptr event) {
    std::stringstream ss;
    for (auto &it : m_items) it->format(ss, logger, level, event);
    return ss.str();
}

std::ostream &LogFormatter::format(std::ostream &ofs, std::shared_ptr<Logger> logger, LogLevel::Level level, LogEvent::ptr event) {
    for (auto &it : m_items) it->format(ofs, logger, level, event);
    return ofs;
}

void LogFormatter::init() {
    std::vector<std::tuple<std::string, std::string, int>> parsed;
    std::string nstr;
    for (size_t i = 0; i < m_pattern.size(); ++i) {
        if (m_pattern[i] != '%') {
            nstr.push_back(m_pattern[i]);
            continue;
        }
        if (i + 1 < m_pattern.size() && m_pattern[i + 1] == '%') {
            nstr.push_back('%');
            ++i;
            continue;
        }
        size_t n = i + 1;
        int fmt_status = 0;
        size_t fmt_begin = 0;
        std::string str;
        std::string fmt;
        while (n < m_pattern.size()) {
            unsigned char ch = static_cast<unsigned char>(m_pattern[n]);
            if (!fmt_status && !isalpha(ch) && m_pattern[n] != '{' && m_pattern[n] != '}') {
                str = m_pattern.substr(i + 1, n - i - 1);
                break;
            }
            if (fmt_status == 0) {
                if (m_pattern[n] == '{') {
                    str = m_pattern.substr(i + 1, n - i - 1);
                    fmt_status = 1;
                    fmt_begin = n;
                    ++n;
                    continue;
                }
            } else if (fmt_status == 1) {
                if (m_pattern[n] == '}') {
                    fmt = m_pattern.substr(fmt_begin + 1, n - fmt_begin - 1);
                    fmt_status = 0;
                    ++n;
                    break;
                }
            }
            ++n;
            if (n == m_pattern.size()) {
                if (str.empty()) str = m_pattern.substr(i + 1);
            }
        }
        if (fmt_status == 0) {
            if (!nstr.empty()) {
                parsed.emplace_back(nstr, std::string(), 0);
                nstr.clear();
            }
            if (!str.empty()) parsed.emplace_back(str, fmt, 1);
            i = n - 1;
        } else {
            m_error = true;
            parsed.emplace_back(std::string("<<pattern_error>>"), fmt, 0);
        }
    }
    if (!nstr.empty()) parsed.emplace_back(nstr, std::string(), 0);

    static std::map<std::string, std::function<LogFormatter::FormatItem::ptr(const std::string &)>> s_format_items = {
        {"m", [](const std::string &fmt) { return LogFormatter::FormatItem::ptr(new MessageFormatItem(fmt)); }},
        {"p", [](const std::string &fmt) { return LogFormatter::FormatItem::ptr(new LevelFormatItem(fmt)); }},
        {"r", [](const std::string &fmt) { return LogFormatter::FormatItem::ptr(new ElapseFormatItem(fmt)); }},
        {"c", [](const std::string &fmt) { return LogFormatter::FormatItem::ptr(new NameFormatItem(fmt)); }},
        {"t", [](const std::string &fmt) { return LogFormatter::FormatItem::ptr(new ThreadIdFormatItem(fmt)); }},
        {"n", [](const std::string &fmt) { return LogFormatter::FormatItem::ptr(new NewLineFormatItem(fmt)); }},
        {"d", [](const std::string &fmt) { return LogFormatter::FormatItem::ptr(new DateTimeFormatItem(fmt)); }},
        {"f", [](const std::string &fmt) { return LogFormatter::FormatItem::ptr(new FilenameFormatItem(fmt)); }},
        {"l", [](const std::string &fmt) { return LogFormatter::FormatItem::ptr(new LineFormatItem(fmt)); }},
        {"T", [](const std::string &fmt) { return LogFormatter::FormatItem::ptr(new TabFormatItem(fmt)); }},
        {"F", [](const std::string &fmt) { return LogFormatter::FormatItem::ptr(new FiberIdFormatItem(fmt)); }},
        {"N", [](const std::string &fmt) { return LogFormatter::FormatItem::ptr(new ThreadNameFormatItem(fmt)); }},
    };

    for (auto &t : parsed) {
        if (std::get<2>(t) == 0) {
            m_items.push_back(LogFormatter::FormatItem::ptr(new StringFormatItem(std::get<0>(t))));
        } else {
            auto it = s_format_items.find(std::get<0>(t));
            if (it == s_format_items.end()) {
                m_items.push_back(LogFormatter::FormatItem::ptr(new StringFormatItem("<<error_format %" + std::get<0>(t) + ">>")));
                m_error = true;
            } else {
                m_items.push_back(it->second(std::get<1>(t)));
            }
        }
    }
}

////////////////////////////////////////////////
// Appenders
////////////////////////////////////////////////
void StdoutLogAppender::log(std::shared_ptr<Logger> logger, LogLevel::Level level, LogEvent::ptr event) {
    if (level < getLevel()) return;
    LogFormatter::ptr fmt = getFormatter();
    if (!fmt && logger) fmt = logger->getFormatter();
    std::lock_guard<std::mutex> lk(m_mutex);
    if (fmt) {
        fmt->format(std::cout, logger, level, event);
    } else {
        std::cout << event->getContent() << std::endl;
    }
}

FileLogAppender::FileLogAppender(const std::string &filename) :
    m_filename(filename) {
    reopen();
}

FileLogAppender::~FileLogAppender() {
    std::lock_guard<std::mutex> lk(m_file_mutex);
    if (m_filestream.is_open()) m_filestream.close();
}

bool FileLogAppender::reopen() {
    std::lock_guard<std::mutex> lk(m_file_mutex);
    if (m_filestream.is_open()) m_filestream.close();
    m_filestream.open(m_filename, std::ios::out | std::ios::app);
    return m_filestream.is_open();
}

void FileLogAppender::log(std::shared_ptr<Logger> logger, LogLevel::Level level, LogEvent::ptr event) {
    if (level < getLevel()) return;
    LogFormatter::ptr fmt = getFormatter();
    if (!fmt && logger) fmt = logger->getFormatter();
    std::lock_guard<std::mutex> lk(m_file_mutex);
    if (fmt) {
        fmt->format(m_filestream, logger, level, event);
    } else {
        m_filestream << event->getContent() << std::endl;
    }
    m_filestream.flush();
}

////////////////////////////////////////////////
// AsyncLogAppender
////////////////////////////////////////////////
AsyncLogAppender::AsyncLogAppender(LogAppender::ptr underlying, size_t max_queue) :
    m_underlying(std::move(underlying)), m_max_queue(max_queue) {
    m_running.store(true);
    m_worker = std::thread(&AsyncLogAppender::run, this);
}

AsyncLogAppender::~AsyncLogAppender() {
    stop();
}

void AsyncLogAppender::stop() {
    bool expected = true;
    if (m_running.compare_exchange_strong(expected, false)) {
        m_cv.notify_all();
        if (m_worker.joinable()) m_worker.join();
    }
}

void AsyncLogAppender::log(std::shared_ptr<Logger> logger, LogLevel::Level level, LogEvent::ptr event) {
    if (level < getLevel()) return;
    {
        std::unique_lock<std::mutex> ul(m_queue_mutex);
        if (m_queue.size() >= m_max_queue) {
            // 丢弃策略：队列满则丢弃（可替换为阻塞或其他）
            return;
        }
        m_queue.emplace_back(logger, level, event);
    }
    m_cv.notify_one();
}

void AsyncLogAppender::run() {
    while (m_running.load() || !m_queue.empty()) {
        std::tuple<std::shared_ptr<Logger>, LogLevel::Level, LogEvent::ptr> item;
        {
            std::unique_lock<std::mutex> ul(m_queue_mutex);
            if (m_queue.empty()) {
                m_cv.wait_for(ul, std::chrono::milliseconds(200));
                continue;
            }
            item = std::move(m_queue.front());
            m_queue.pop_front();
        }
        try {
            if (m_underlying) {
                m_underlying->log(std::get<0>(item), std::get<1>(item), std::get<2>(item));
            }
        } catch (...) {
            // 避免线程退出
        }
    }
}

////////////////////////////////////////////////
// Logger
////////////////////////////////////////////////
Logger::Logger(const std::string &name) :
    m_name(name) {
    m_formatter.reset(new LogFormatter());
    m_level.store(LogLevel::DEBUG, std::memory_order_relaxed);
}

void Logger::addAppender(LogAppender::ptr appender) {
    std::unique_lock<std::shared_mutex> ul(m_mutex);
    if (!appender) return;
    if (!appender->getFormatter()) {
        appender->setFormatter(m_formatter);
    }
    m_appenders.push_back(std::move(appender));
}

void Logger::delAppender(LogAppender::ptr appender) {
    std::unique_lock<std::shared_mutex> ul(m_mutex);
    for (auto it = m_appenders.begin(); it != m_appenders.end(); ++it) {
        if (*it == appender) {
            m_appenders.erase(it);
            break;
        }
    }
}

void Logger::clearAppenders() {
    std::unique_lock<std::shared_mutex> ul(m_mutex);
    m_appenders.clear();
}

void Logger::log(LogLevel::Level level, LogEvent::ptr event) {
    if (level < getLevel()) return;
    std::vector<LogAppender::ptr> appenders_snapshot;
    {
        std::shared_lock<std::shared_mutex> sl(m_mutex);
        appenders_snapshot.assign(m_appenders.begin(), m_appenders.end());
    }
    if (!appenders_snapshot.empty()) {
        auto self = shared_from_this();
        for (auto &app : appenders_snapshot) {
            if (!app) continue;
            if (level >= app->getLevel()) {
                app->log(self, level, event);
            }
        }
    } else {
        // no appenders: do nothing
    }
}

////////////////////////////////////////////////
// LogManager (YAML hot reload)
////////////////////////////////////////////////
LogManager &LogManager::GetInstance() {
    static LogManager s_inst;
    return s_inst;
}

LogManager::LogManager() {
    m_root = std::make_shared<Logger>("root");
    auto stdout_app = std::make_shared<StdoutLogAppender>();
    m_root->addAppender(stdout_app);
    {
        std::unique_lock<std::shared_mutex> ul(m_mutex);
        m_loggers.emplace(m_root->getName(), m_root);
    }
}

LogManager::~LogManager() {
    stopWatch();
}

std::shared_ptr<Logger> LogManager::getLogger(const std::string &name) {
    {
        std::shared_lock<std::shared_mutex> sl(m_mutex);
        auto it = m_loggers.find(name);
        if (it != m_loggers.end()) return it->second;
    }
    std::unique_lock<std::shared_mutex> ul(m_mutex);
    auto it2 = m_loggers.find(name);
    if (it2 != m_loggers.end()) return it2->second;
    auto logger = std::make_shared<Logger>(name);
    m_loggers.emplace(name, logger);
    return logger;
}

bool LogManager::loadConfigFromFile(const std::string &path) {
    try {
        YAML::Node root = YAML::LoadFile(path);
        applyConfig(root);
        return true;
    } catch (const std::exception &e) {
        std::cerr << "loadConfigFromFile error: " << e.what() << std::endl;
        return false;
    }
}

void LogManager::applyConfig(const YAML::Node &node) {
    if (!node.IsMap()) return;
    if (!node["loggers"]) return;
    YAML::Node arr = node["loggers"];
    if (!arr.IsSequence()) return;

    // collect new defs
    std::unordered_map<std::string, YAML::Node> new_defs;
    for (auto it = arr.begin(); it != arr.end(); ++it) {
        YAML::Node ln = *it;
        if (!ln["name"]) continue;
        std::string name = ln["name"].as<std::string>();
        new_defs[name] = ln;
    }

    // apply each
    for (auto &p : new_defs) {
        const auto &name = p.first;
        const YAML::Node &ln = p.second;

        auto logger = getLogger(name);
        if (ln["level"]) {
            logger->setLevel(LogLevel::FromString(ln["level"].as<std::string>()));
        }
        if (ln["formatter"]) {
            auto fmt = std::make_shared<LogFormatter>(ln["formatter"].as<std::string>());
            if (!fmt->isError())
                logger->setFormatter(fmt);
            else
                std::cerr << "invalid formatter for " << name << std::endl;
        }
        // rebuild appenders
        logger->clearAppenders();
        if (ln["appenders"] && ln["appenders"].IsSequence()) {
            for (auto ait = ln["appenders"].begin(); ait != ln["appenders"].end(); ++ait) {
                YAML::Node aj = *ait;
                if (!aj["type"]) continue;
                std::string type = aj["type"].as<std::string>();
                if (type == "stdout") {
                    auto ap = std::make_shared<StdoutLogAppender>();
                    if (aj["level"]) ap->setLevel(LogLevel::FromString(aj["level"].as<std::string>()));
                    if (aj["formatter"]) {
                        auto f = std::make_shared<LogFormatter>(aj["formatter"].as<std::string>());
                        if (!f->isError()) ap->setFormatter(f);
                    }
                    if (aj["async"] && aj["async"].as<bool>()) {
                        auto async_ap = std::make_shared<AsyncLogAppender>(ap);
                        logger->addAppender(async_ap);
                    } else {
                        logger->addAppender(ap);
                    }
                } else if (type == "file") {
                    if (!aj["file"]) continue;
                    auto ap = std::make_shared<FileLogAppender>(aj["file"].as<std::string>());
                    if (aj["level"]) ap->setLevel(LogLevel::FromString(aj["level"].as<std::string>()));
                    if (aj["formatter"]) {
                        auto f = std::make_shared<LogFormatter>(aj["formatter"].as<std::string>());
                        if (!f->isError()) ap->setFormatter(f);
                    }
                    if (aj["async"] && aj["async"].as<bool>()) {
                        auto async_ap = std::make_shared<AsyncLogAppender>(ap);
                        logger->addAppender(async_ap);
                    } else {
                        logger->addAppender(ap);
                    }
                } else {
                    std::cerr << "unknown appender type: " << type << std::endl;
                }
            }
        }
    }

    // remove old (not in new_defs) except root
    {
        std::unique_lock<std::shared_mutex> ul(m_mutex);
        for (auto it = m_loggers.begin(); it != m_loggers.end();) {
            if (it->first == "root") {
                ++it;
                continue;
            }
            if (new_defs.find(it->first) == new_defs.end())
                it = m_loggers.erase(it);
            else
                ++it;
        }
    }
}

void LogManager::startWatch(const std::string &path, std::chrono::milliseconds interval) {
    stopWatch();
    m_config_path = path;
    m_watch_interval = interval;
    try {
        m_last_write_time = std::filesystem::last_write_time(path);
    } catch (...) {
        m_last_write_time = std::filesystem::file_time_type::min();
    }
    m_watch_running.store(true);
    m_watcher = std::thread([this]() {
        while (m_watch_running.load()) {
            try {
                auto cur = std::filesystem::last_write_time(m_config_path);
                if (cur != m_last_write_time) {
                    m_last_write_time = cur;
                    if (!loadConfigFromFile(m_config_path)) {
                        std::cerr << "failed to reload log config" << std::endl;
                    } else {
                        std::cout << "log config reloaded: " << m_config_path << std::endl;
                    }
                }
            } catch (...) { /* ignore */
            }
            std::this_thread::sleep_for(m_watch_interval);
        }
    });
}

void LogManager::stopWatch() {
    bool expected = true;
    if (m_watch_running.compare_exchange_strong(expected, false)) {
        if (m_watcher.joinable()) m_watcher.join();
    }
}

} // namespace sunshine
