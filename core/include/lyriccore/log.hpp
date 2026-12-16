#pragma once
#include <deque>
#include <string>
namespace lyriccore {
// 日志骨架（Qt 计划 3.3）：内存环形保留最近 1000 条；不记歌词正文/搜索词，
// 调用方只传事件与错误码。落盘与轮转文件在 app/platform 层（Win/Mac 路径差异）。
enum class LogLevel { Info, Warn, Error };
struct LogEntry { LogLevel level; std::string event; std::string detail; };
class Logger {
 public:
  static constexpr size_t kMaxEntries = 1000;
  void log(LogLevel level, std::string event, std::string detail = {});
  const std::deque<LogEntry>& entries() const { return entries_; }
  size_t size() const { return entries_.size(); }
 private:
  std::deque<LogEntry> entries_;
};
}
