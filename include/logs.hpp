#pragma once

#include <string>

namespace logs {
  void init(const wchar_t* path);

  void log(std::string msg);
  void warning(std::string msg);
  void error(std::string msg);
}
