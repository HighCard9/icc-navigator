#pragma once
#include <chrono>
#include <cstdio>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <string>

// Rolling on-disk log next to the executable: logs/navigator-YYYYMMDD.log
class NavigatorLog {
  std::mutex mu_;
  std::filesystem::path dir_;
  std::string day_;
  std::ofstream out_;

  static std::string today() {
    const auto now = std::chrono::system_clock::now();
    const std::time_t t = std::chrono::system_clock::to_time_t(now);
    std::tm tm{};
#ifdef _WIN32
    localtime_s(&tm, &t);
#else
    localtime_r(&t, &tm);
#endif
    char buf[16];
    std::snprintf(buf, sizeof(buf), "%04d%02d%02d", tm.tm_year + 1900,
                  tm.tm_mon + 1, tm.tm_mday);
    return buf;
  }
  void ensureOpen() {
    const std::string day = today();
    if (out_.is_open() && day == day_)
      return;
    if (out_.is_open())
      out_.close();
    day_ = day;
    if (dir_.empty())
      return;
    std::error_code ec;
    std::filesystem::create_directories(dir_, ec);
    out_.open(dir_ / ("navigator-" + day_ + ".log"),
              std::ios::out | std::ios::app);
  }

public:
  void setDirectory(std::filesystem::path dir) {
    std::lock_guard<std::mutex> lock(mu_);
    dir_ = std::move(dir);
    day_.clear();
    if (out_.is_open())
      out_.close();
  }
  void write(const std::string &event, const std::string &reason) {
    std::lock_guard<std::mutex> lock(mu_);
    ensureOpen();
    if (!out_)
      return;
    const auto now = std::chrono::system_clock::now();
    const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(
                        now.time_since_epoch())
                        .count() %
                    1000;
    const std::time_t t = std::chrono::system_clock::to_time_t(now);
    std::tm tm{};
#ifdef _WIN32
    localtime_s(&tm, &t);
#else
    localtime_r(&t, &tm);
#endif
    char stamp[32];
    std::snprintf(stamp, sizeof(stamp), "%02d:%02d:%02d.%03d", tm.tm_hour,
                  tm.tm_min, tm.tm_sec, int(ms));
    out_ << stamp << " " << event << " " << reason << "\n";
    out_.flush();
  }
};

inline NavigatorLog &navigatorLog() {
  static NavigatorLog log;
  return log;
}
