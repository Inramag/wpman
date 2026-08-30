#pragma once

#include <filesystem>
#include <string>

namespace logs {
  void set_dir(const std::filesystem::path& path);

  void log(std::string msg);
  void warning(std::string msg);
  void error(std::string msg);
}
