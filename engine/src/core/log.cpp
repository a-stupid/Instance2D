#include "just/core/log.hpp"

namespace just {

ConsoleLog& ConsoleLog::instance() {
    static ConsoleLog s_log;
    return s_log;
}

void ConsoleLog::push(LogLevel level, std::string message) {
    constexpr size_t kMaxEntries = 1000;
    if (entries_.size() >= kMaxEntries) {
        entries_.erase(entries_.begin());
    }
    entries_.push_back(LogEntry{level, std::move(message)});
}

void ConsoleLog::clear() {
    entries_.clear();
}

} // namespace just
