#include "platform/paths.h"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <unistd.h>

namespace platform {

namespace {

std::string lower(std::string value) {
    std::transform(value.begin(), value.end(), value.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return value;
}

bool hasExtension(const std::string& name, const std::vector<std::string>& extensions) {
    if (extensions.empty()) {
        return true;
    }
    const std::string lower_name = lower(name);
    for (const std::string& ext : extensions) {
        const std::string suffix = ext[0] == '.' ? ext : "." + ext;
        if (lower_name.size() >= suffix.size() &&
            lower_name.compare(lower_name.size() - suffix.size(), suffix.size(), suffix) == 0) {
            return true;
        }
    }
    return false;
}

}  // namespace

std::string env(const char* name) {
    const char* value = std::getenv(name);
    return value ? value : "";
}

bool envFlag(const char* name) {
    const std::string value = lower(env(name));
    return value == "1" || value == "true" || value == "yes" || value == "on";
}

std::string homeDir() {
    const std::string home = env("HOME");
    if (!home.empty()) {
        return home;
    }
    const char* pw = std::getenv("USER");
    if (pw != nullptr) {
        return std::string("/home/") + pw;
    }
    return "/";
}

std::string assetsRoot() {
    const std::string from_env = env("THERMOPRINT_ASSETS");
    if (!from_env.empty()) {
        return from_env;
    }
    std::error_code ec;
    if (std::filesystem::is_directory("assets/fonts", ec)) {
        return "assets";
    }
    char exe[4096] = {0};
    const ssize_t length = readlink("/proc/self/exe", exe, sizeof(exe) - 1);
    if (length > 0) {
        const std::filesystem::path dir = std::filesystem::path(exe).parent_path();
        for (const std::filesystem::path& candidate : {dir.parent_path() / "assets",
                                                       dir / "assets",
                                                       dir.parent_path() / "share" / "thermoprint",
                                                       dir / "share" / "thermoprint",
                                                       std::filesystem::path("/usr/share/APPLaunch/share/thermoprint")}) {
            if (std::filesystem::is_directory(candidate / "fonts", ec)) {
                return candidate.string();
            }
        }
    }
    return "assets";
}

std::string logPath() {
    const std::string state = env("XDG_STATE_HOME");
    if (!state.empty()) {
        return state + "/thermoprint/app.log";
    }
    return homeDir() + "/.local/state/thermoprint/app.log";
}

std::string defaultDataDir() {
    const std::string home = homeDir();
    for (const char* sub : {"/Pictures", "/Documents", "/Downloads", "/DCIM"}) {
        std::error_code ec;
        if (std::filesystem::is_directory(home + sub, ec)) {
            return home + sub;
        }
    }
    return home;
}

std::vector<std::string> sdMounts() {
    std::vector<std::string> result;
    std::ifstream mounts("/proc/mounts");
    std::string line;
    while (std::getline(mounts, line)) {
        std::istringstream parts(line);
        std::string device;
        std::string mountpoint;
        std::string type;
        parts >> device >> mountpoint >> type;
        if (mountpoint.empty()) {
            continue;
        }
        const std::string lower_type = lower(type);
        const std::string lower_mp = lower(mountpoint);
        const bool is_fs = lower_type == "vfat" || lower_type == "exfat" || lower_type == "ext4" ||
                           lower_type == "ext2" || lower_type == "ext3";
        const bool looks_like_sd = lower_mp.find("sd") != std::string::npos ||
                                   lower_mp.find("mmc") != std::string::npos ||
                                   lower_mp.find("media") != std::string::npos ||
                                   lower_mp.find("mnt") != std::string::npos;
        if (is_fs && looks_like_sd && mountpoint != "/" && mountpoint != "/boot" && mountpoint != "/home") {
            result.push_back(mountpoint);
        }
    }
    for (const char* candidate : {"/media/sd", "/mnt/sd", "/run/media", "/sdcard"}) {
        std::error_code ec;
        if (std::filesystem::is_directory(candidate, ec)) {
            result.push_back(candidate);
        }
    }
    std::sort(result.begin(), result.end());
    result.erase(std::unique(result.begin(), result.end()), result.end());
    return result;
}

std::string pickWritableDir(const std::string& preferred) {
    std::error_code ec;
    if (!preferred.empty() && std::filesystem::is_directory(preferred, ec)) {
        return preferred;
    }
    const std::vector<std::string> mounts = sdMounts();
    if (!mounts.empty()) {
        return mounts.front();
    }
    return homeDir();
}

bool readFileBytes(const std::string& path, std::string& out) {
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        return false;
    }
    std::ostringstream buffer;
    buffer << in.rdbuf();
    out = buffer.str();
    return true;
}

std::vector<std::string> listDir(const std::string& path, bool directories,
                                 const std::vector<std::string>& extensions) {
    std::vector<std::string> names;
    std::error_code ec;
    std::filesystem::directory_iterator it(path, std::filesystem::directory_options::skip_permission_denied, ec);
    if (ec) {
        return names;
    }
    for (const auto& entry : it) {
        std::error_code status_ec;
        const bool is_dir = entry.is_directory(status_ec);
        if (is_dir != directories) {
            continue;
        }
        const std::string name = entry.path().filename().string();
        if (name.empty() || name[0] == '.') {
            continue;
        }
        if (!directories && !hasExtension(name, extensions)) {
            continue;
        }
        names.push_back(name);
    }
    std::sort(names.begin(), names.end(), [](const std::string& a, const std::string& b) {
        return lower(a) < lower(b);
    });
    return names;
}

std::string joinPath(const std::string& a, const std::string& b) {
    if (a.empty()) {
        return b;
    }
    if (b.empty()) {
        return a;
    }
    if (a.back() == '/') {
        return a + b;
    }
    return a + "/" + b;
}

std::string baseName(const std::string& path) {
    const size_t slash = path.find_last_of('/');
    return slash == std::string::npos ? path : path.substr(slash + 1);
}

std::string parentPath(const std::string& path) {
    if (path.empty() || path == "/") {
        return "/";
    }
    std::string trimmed = path;
    while (trimmed.size() > 1 && trimmed.back() == '/') {
        trimmed.pop_back();
    }
    const size_t slash = trimmed.find_last_of('/');
    if (slash == std::string::npos) {
        return ".";
    }
    if (slash == 0) {
        return "/";
    }
    return trimmed.substr(0, slash);
}

}  // namespace platform
