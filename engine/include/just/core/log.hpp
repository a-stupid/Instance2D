#pragma once

#include <string>
#include <vector>

namespace just {

enum class LogLevel {
    Info,
    Warn,
    Error,
    Script,
};

struct LogEntry {
    LogLevel level = LogLevel::Info;
    std::string message;
};

class ConsoleLog {
public:
    static ConsoleLog& instance();

    void push(LogLevel level, std::string message);
    void info(std::string message) { push(LogLevel::Info, std::move(message)); }
    void warn(std::string message) { push(LogLevel::Warn, std::move(message)); }
    void error(std::string message) { push(LogLevel::Error, std::move(message)); }
    void script(std::string message) { push(LogLevel::Script, std::move(message)); }

    void clear();
    const std::vector<LogEntry>& entries() const { return entries_; }

private:
    std::vector<LogEntry> entries_;
};

} // namespace just
