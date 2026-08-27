#include <logs.hpp>

#include <fstream>
#include <filesystem>

static std::ofstream lfile;

std::string gettime() {
  std::time_t time = std::chrono::system_clock::to_time_t(std::chrono::system_clock::now());

  std::tm tm;
  localtime_s(&tm, &time);

  std::ostringstream ss;
  ss << std::put_time(&tm, "%Y.%m.%d %H-%M-%S");

  return ss.str();
}

static void print(std::string msg) {
  lfile << msg << '\n';
  lfile.flush();
}

void logs::init(const wchar_t* path) {
  std::filesystem::path logs(path);

  logs = logs.parent_path() / "logs";
  
  std::filesystem::create_directory(logs);

  lfile = std::ofstream(logs / (gettime() + ".txt"));

  print("[WPMAN]");
}

void logs::log(std::string msg) {
  print("[LOG " + gettime() + "] " + msg);
}

void logs::warning(std::string msg) {
  print("[WARNING " + gettime() + "] " + msg);
}

void logs::error(std::string msg) {
  print("[ERROR " + gettime() + "] " + msg);
}
