#pragma once

#include <string>
#include <vector>

namespace platform {

std::string env(const char* name);
bool envFlag(const char* name);
std::string homeDir();
std::string assetsRoot();
std::string logPath();
std::string defaultDataDir();
std::vector<std::string> sdMounts();
std::string pickWritableDir(const std::string& preferred);
bool readFileBytes(const std::string& path, std::string& out);
std::vector<std::string> listDir(const std::string& path, bool directories, const std::vector<std::string>& extensions);
std::string joinPath(const std::string& a, const std::string& b);
std::string baseName(const std::string& path);
std::string parentPath(const std::string& path);

}  // namespace platform
