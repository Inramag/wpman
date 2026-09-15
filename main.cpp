#include <algorithm>
#include <cctype>
#include <fileapi.h>
#include <functional>
#include <initializer_list>
#include <namedpipeapi.h>
#include <processthreadsapi.h>
#include <random>
#include <synchapi.h>
#include <unordered_set>
#include <windows.h>
#include <filesystem>

#include <logs.hpp>
#include <cfg.hpp>
#include <wingdi.h>
#include <winnt.h>
#include <winscard.h>


enum ID : uint8_t {
  PREW = 1, NEXT, SHUFFLE,
  RELOAD_CONFIG, RELOAD_WALLPAPERS,
  EXIT
};


HANDLE job;

HWND hwnd;
HMENU menu;

HANDLE hmpv = nullptr, pmpv = nullptr;

bool isvideo = false;
int timer = 0;

// program directory / mpv.exe path / wallpapers dir
std::filesystem::path pdir, mpv, wd;
std::vector<std::string> wallpapers;
int id = 30000, curr = -1;

void request(std::string req) {
  if (!pmpv) return;
  DWORD written;
  req = "{" + req + "}\n";
  WriteFile(pmpv, req.data(), req.length(), &written, nullptr);
  logs::log("mpv request: " + req);
}

void change_wallpaper() {
  if (wallpapers.empty()) return;
  
  std::string path = (wd / wallpapers[curr]).string();
  std::replace(path.begin(), path.end(), '\\', '/');
  
  request(R"("command":["loadfile",")" + path + R"(","replace"])");
  timer = id;
}

void prew() {
  curr--;
  if (curr == -1) curr = wallpapers.size() - 1;
  change_wallpaper();
}
void next() {
  curr++;
  if (curr == wallpapers.size()) curr = 0;
  change_wallpaper();
}

void shuffle() {
  curr = -1;
  std::shuffle(wallpapers.begin(), wallpapers.end(), std::mt19937(std::random_device{}()));
  next();
}

std::string executable(std::string command) {
  HANDLE rp, wp;

  if (!CreatePipe(&rp, &wp, nullptr, 0)) {
    logs::error("failed to create pipe with command '" + command + "'.");
    exit(1);
  }

  SetHandleInformation(wp, HANDLE_FLAG_INHERIT, HANDLE_FLAG_INHERIT);

  STARTUPINFOA si{};
  si.cb = sizeof(si);
  si.dwFlags = STARTF_USESTDHANDLES;
  si.hStdOutput = wp;
  si.hStdError = wp;

  PROCESS_INFORMATION pi{};

  if (!CreateProcessA(nullptr, command.data(), nullptr, nullptr, TRUE, 0, nullptr, nullptr, &si, &pi)) {
    logs::error("failed to create process with command '" + command + "'.");
    exit(1);
  }
  AssignProcessToJobObject(job, pi.hProcess);

  CloseHandle(wp);

  std::string output;
  char buffer[4096];
  DWORD rbytes;

  while (ReadFile(rp, buffer, sizeof(buffer), &rbytes, nullptr) && rbytes > 0)
    output.append(buffer, rbytes);

  CloseHandle(rp);
  CloseHandle(pi.hThread);
  WaitForSingleObject(pi.hProcess, INFINITE);
  CloseHandle(pi.hProcess);

  return output;
}

void loadcfg() {
  auto cf = pdir / ".cfg";

  if (std::filesystem::exists(cf) && std::filesystem::is_regular_file(cf)) {
    auto params = cfg::load(cf.string(), {"mpv"}, {"wd", {"id", cfg::ValueType::UInt}});

    mpv = params["mpv"];
    if (params.find("wd") != params.end()) wd = params["wd"];
    if (params.find("id") != params.end()) id = std::stoi(params["id"]) * 1000;
    else if (id == -1) id = 30000;
  } else logs::log(".cfg isn't exists.");

  if (mpv == "" || (!std::filesystem::exists(mpv) || !std::filesystem::is_regular_file(mpv))) {
    logs::log("mpv isn't exists in config.");

    std::string _mpv = executable("where mpv.exe");
    _mpv = _mpv.substr(0, _mpv.find_first_of("\r\n"));
    
    mpv = _mpv;
    logs::log("cmd where mpv.exe > \"" + _mpv + "\".");
  }

  if (!std::filesystem::exists(mpv)) {
    logs::error("mpv isn't exists.");
    exit(1);
  }

  bool valid = false;

  std::istringstream stream(executable(mpv.string() + " --version"));
  std::string line;
  
  while (std::getline(stream, line)) {
    if (line.compare(0, 4, "mpv ") == 0) {
      valid = true;
      break;
    }
  }

  if (!valid) {
    logs::error("'" + mpv.string() + "' isn't mpv.");
    exit(0);
  }
}

const std::unordered_set<std::string> extensions {
  ".png", ".jpg", ".jpeg", ".bmp",
  ".mp4", ".mkv", ".avi", ".mov", "webm"
};

void getwallpapers() {
  wallpapers.clear();
  
  if (std::filesystem::exists(wd) && std::filesystem::is_directory(wd)) {
    for (const auto& w : std::filesystem::directory_iterator(wd)) {
      if (std::filesystem::is_regular_file(w)) {
        std::string ext = w.path().extension().string();

        std::transform(ext.begin(), ext.end(), ext.begin(), ::tolower);

        std::string name = w.path().filename().string();
        if (extensions.find(ext) == extensions.end()) {
          logs::warning("skipping unsupported file type: " + name);
        } else {
          logs::log("valid wallpaper found: " + name);
          wallpapers.push_back(name);
        }
      }
    }
  }

  logs::log("found " + std::to_string(wallpapers.size()) + " valid wallpapers.");
}

LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wparam, LPARAM lparam) {
  switch (msg) {
    case WM_APP + 1:
      if (lparam == WM_RBUTTONUP) {
        POINT p;
        GetCursorPos(&p);

        SetForegroundWindow(hwnd);

        TrackPopupMenu(menu, TPM_RIGHTBUTTON, p.x, p.y, 0, hwnd, nullptr);
      }
      return 0;
    case WM_COMMAND:
      switch (LOWORD(wparam)) {
        case ID::PREW: prew(); break;
        case ID::NEXT: next(); break;
        case ID::SHUFFLE: shuffle(); break;
        case ID::RELOAD_CONFIG: loadcfg(); break;
        case ID::RELOAD_WALLPAPERS: getwallpapers(); break;
        case ID::EXIT: PostQuitMessage(0); break;
      }
      return 0;
  }

  return DefWindowProcW(hwnd, msg, wparam, lparam);
}

int WINAPI WinMain(HINSTANCE hinstance, HINSTANCE _, LPSTR lpCmdLine, int nCmdShow) {
  cfg::set_error_output([](const std::vector<cfg::Error>& errors) { for (const auto& err : errors) logs::error("[cfg] line " + std::to_string(err.line) + ": " + err.message); });

  {
    wchar_t path[MAX_PATH];
    GetModuleFileNameW(nullptr, path, MAX_PATH);
    pdir = std::filesystem::path {path}.parent_path();
    wd = pdir / "wallpapers";
  }

  logs::set_dir(pdir);

  logs::log("wallpapers dir: " + wd.string());
  HANDLE mutex = CreateMutexW(nullptr, true, L"wpmain-single");
  if (GetLastError() == ERROR_ALREADY_EXISTS) {
    logs::error("wpman is already open.");
    CloseHandle(mutex);
    return 0;
  }

  job = CreateJobObjectW(nullptr, nullptr);

  JOBOBJECT_EXTENDED_LIMIT_INFORMATION ji{};
  ji.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;

  SetInformationJobObject(job, JobObjectExtendedLimitInformation, &ji, sizeof(ji));

  loadcfg();
  getwallpapers();

  WNDCLASSW wc {};
  wc.lpfnWndProc = WndProc;
  wc.hInstance = hinstance;
  wc.lpszClassName = L"wpman-class";
  if (!RegisterClassW(&wc)) logs::error("failed to register window class.");

  hwnd = CreateWindowExW(0, L"wpman-class", nullptr, 0, 0, 0, 0, 0, HWND_MESSAGE, nullptr, hinstance, nullptr);
  if (!hwnd) logs::error("failed to create window.");

  menu = CreatePopupMenu();
  AppendMenuW(menu, MF_STRING, ID::PREW,              L"prew");
  AppendMenuW(menu, MF_STRING, ID::NEXT,              L"next");
  AppendMenuW(menu, MF_STRING, ID::SHUFFLE,           L"shuffle");
  AppendMenuW(menu, MF_STRING, ID::RELOAD_CONFIG,     L"reload config");
  AppendMenuW(menu, MF_STRING, ID::RELOAD_WALLPAPERS, L"reload wallpapers");
  AppendMenuW(menu, MF_STRING, ID::EXIT,              L"exit");

  NOTIFYICONDATAW nid {
    sizeof(nid), hwnd, 1, NIF_ICON | NIF_MESSAGE | NIF_TIP,
    WM_APP + 1, LoadIconW(nullptr, MAKEINTRESOURCEW(32512))
  };
  wcscpy(nid.szTip, L"wpman");
  Shell_NotifyIconW(NIM_ADD, &nid);

  if (!wallpapers.empty()) curr = 0;

  MSG msg;

  while (true) {
    if (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
      if (msg.message == WM_QUIT) break;
      TranslateMessage(&msg);
      DispatchMessageW(&msg);
    }

    if (hmpv && WaitForSingleObject(hmpv, 0) == WAIT_OBJECT_0) {
      CloseHandle(hmpv);
      CloseHandle(pmpv);
      hmpv = nullptr;
    }

    if (!hmpv) {
      STARTUPINFOA si{sizeof(si)};
      PROCESS_INFORMATION pi{};

      if (CreateProcessA(nullptr, (mpv.string() + " --no-config --wid=0 --cache=no --image-display-duration=inf --input-ipc-server=\\\\.\\pipe\\wpman-main").data(), nullptr, nullptr, FALSE, 0, nullptr, nullptr, &si, &pi)) {
        while (!WaitNamedPipeW(LR"(\\.\pipe\wpman-main)", 500));
        pmpv = CreateFileW(LR"(\\.\pipe\wpman-main)", GENERIC_READ | GENERIC_WRITE, 0, nullptr, OPEN_EXISTING, 0, nullptr);

        DWORD written;
        std::string observe_cmd = R"("command":["observe_property",1,"video-format"])";
      
        SetPriorityClass(pi.hProcess, IDLE_PRIORITY_CLASS);

        hmpv = pi.hProcess;
        AssignProcessToJobObject(job, hmpv);
        CloseHandle(pi.hThread);
      } else {
        logs::error("failed to start main mpv.");
        Sleep(1000);
        continue;
      }
    }

    DWORD bytes_available = 0;
    if (pmpv && PeekNamedPipe(pmpv, nullptr, 0, nullptr, &bytes_available, nullptr) && bytes_available > 0) {
      std::string response;
      char buffer[1024];
      DWORD bytes_read;

      if (ReadFile(pmpv, buffer, sizeof(buffer) - 1, &bytes_read, nullptr) && bytes_read > 0) {
        response.append(buffer, bytes_read);

        if (response.find(R"("name":"video-format")") != std::string::npos) {
          isvideo = response.find(R"("data":null)") == std::string::npos;
        }
      }
    }

    if (!isvideo) {
      if (timer <= 0) next();
      timer -= 10;
    }
    
    Sleep(10);
  }

  DestroyMenu(menu);
  Shell_NotifyIconW(NIM_DELETE, &nid);

  CloseHandle(job);
  
  return 0;
}
