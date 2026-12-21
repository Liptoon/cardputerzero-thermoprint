#pragma once

#include <string>
#include <vector>

namespace logging {

void init(const std::string& path);
void setPath(const std::string& path);
void info(const std::string& message);
void warn(const std::string& message);
void error(const std::string& message);
std::vector<std::string> tailLines(int max_lines);
std::string path();

}  // namespace logging
