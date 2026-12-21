#include "platform/log.h"

#include <chrono>
#include <cstdio>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <sstream>

namespace logging {

namespace {

constexpr size_t kMaxLogBytes = 256 * 1024;
std::mutex g_mutex;
std::string g_path;

std::string timestamp() {
    const auto now = std::chrono::system_clock::now();
    const std::time_t time = std::chrono::system_clock::to_time_t(now);
    std::tm tm{};
    localtime_r(&time, &tm);
    char buffer[32];
    std::strftime(buffer, sizeof(buffer), "%Y-%m-%d %H:%M:%S", &tm);
    return buffer;
}

void writeLine(const char* level, const std::string& message) {
    std::lock_guard<std::mutex> lock(g_mutex);
    const std::string line = timestamp() + " [" + level + "] " + message + "\n";
    std::fwrite(line.data(), 1, line.size(), stderr);
    if (g_path.empty()) {
        return;
    }
    std::error_code ec;
    const std::filesystem::path target(g_path);
    if (target.has_parent_path()) {
        std::filesystem::create_directories(target.parent_path(), ec);
    }
    const bool too_big = std::filesystem::exists(target, ec) &&
                         std::filesystem::file_size(target, ec) > kMaxLogBytes;
    if (too_big) {
        const std::filesystem::path backup = target.string() + ".1";
        std::filesystem::rename(target, backup, ec);
    }
    std::ofstream out(g_path, std::ios::app);
    if (out) {
        out << line;
    }
}

}  // namespace

void init(const std::string& path) {
    std::lock_guard<std::mutex> lock(g_mutex);
    g_path = path;
}

void setPath(const std::string& path) {
    init(path);
}

void info(const std::string& message) { writeLine("INFO", message); }
void warn(const std::string& message) { writeLine("WARN", message); }
void error(const std::string& message) { writeLine("ERROR", message); }

std::vector<std::string> tailLines(int max_lines) {
    std::lock_guard<std::mutex> lock(g_mutex);
    std::vector<std::string> lines;
    if (g_path.empty()) {
        return lines;
    }
    std::ifstream in(g_path);
    std::string line;
    while (std::getline(in, line)) {
        lines.push_back(line);
        if (static_cast<int>(lines.size()) > max_lines) {
            lines.erase(lines.begin());
        }
    }
    return lines;
}

std::string path() {
    std::lock_guard<std::mutex> lock(g_mutex);
    return g_path;
}

}  // namespace logging
