#include "lyriccore/log.hpp"
namespace lyriccore {
void Logger::log(LogLevel level, std::string event, std::string detail) {
  entries_.push_back({level, std::move(event), std::move(detail)});
  while (entries_.size() > kMaxEntries) entries_.pop_front();
}
}
