#pragma once

#include <string>

std::string normalizeTextBytes(const std::string& raw, bool* used_cp1250 = nullptr);
bool loadTextFile(const std::string& path, std::string& out, std::string& error);
bool saveTextFile(const std::string& path, const std::string& utf8, std::string& error);
