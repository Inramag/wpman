#include <algorithm>
#include <processthreadsapi.h>
#include <synchapi.h>
#include <windows.h>
#include <filesystem>

#include <logs.hpp>
#include <cfg.hpp>
#include <winscard.h>


constexpr UINT ID_EXIT = 1;


HWND hwnd;
HMENU menu;

// program directory / mpv.exe path / wallpapers dir
std::filesystem::path pdir, mpv, wd;
std::vector<std::string> wallpapers;
int id = -1, curr = 0;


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
        case ID_EXIT:
          PostQuitMessage(0);
          break;
      }
      return 0;
  }

  return DefWindowProcW(hwnd, msg, wparam, lparam);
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
    if (params.find("id") != params.end()) id = std::stoi(params["id"]);
    else if (id == -1) id = 30;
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

void getwallpapers() {
  if (std::filesystem::exists(wd) && std::filesystem::is_directory(wd)) {
    STARTUPINFOA si{};
    si.cb = sizeof(si);
    PROCESS_INFORMATION pi{};
    
    if (!CreateProcessA(nullptr, (mpv.string() + " --no-config --vo=null --ao=null --idle=yes --input-ipc-server=\\\\.\\pipe\\wpman-test").data(), nullptr, nullptr, FALSE, 0, nullptr, nullptr, &si, &pi)) {
      logs::error("failed to start test mpv.");
      return;
    }
    
    while (!WaitNamedPipe(R"(\\.\pipe\wpman-test)", 500));
    HANDLE pipe = CreateFileW(LR"(\\.\pipe\wpman-test)", GENERIC_READ | GENERIC_WRITE, 0, nullptr, OPEN_EXISTING, 0, nullptr);

    
    for (const auto& w : std::filesystem::directory_iterator(wd)) {
      if (std::filesystem::is_regular_file(w)) {
        logs::log("checking wallpapers in: " + wd.string());

        std::string path = w.path().string();
        std::replace(path.begin(), path.end(), '\\', '/');
        
        
        std::string command = R"({"command":["loadfile",")" + path + R"(","replace"],"request_id":1})" "\n";

        DWORD writen;
        WriteFile(pipe, command.data(), command.length(), &writen, nullptr);

        std::string response;
        char buffer[4096];
        DWORD bytes;

        while (ReadFile(pipe, buffer, sizeof(buffer) - 1, &bytes, nullptr) && bytes > 0) {
          response.append(buffer, bytes);

          auto pos = response.find('\n');
          if (pos != std::string::npos) {
            response.resize(pos);
            break;
          }
        }

        std::string name = w.path().filename().string();
        
        if (response.find("\"error\":\"success\"") != std::string::npos) {
          logs::log("valid wallpaper: " + name);
          wallpapers.push_back(name);
        } else {
          logs::warning("invalid wallpaper: " + name);
          logs::error("mpv response: " + response);
        }
      }
    }

    CloseHandle(pipe);

    TerminateProcess(pi.hProcess, 0);

    logs::log("waiting for test mpv to exit.");

    WaitForSingleObject(pi.hProcess, INFINITE);

    logs::log("test mpv exited.");
    
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
  } else wallpapers.clear();

  logs::log("found " + std::to_string(wallpapers.size()) + " valid wallpapers.");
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

  loadcfg();
  getwallpapers();

  WNDCLASSW wc {};
  wc.lpfnWndProc = WndProc;
  wc.hInstance = hinstance;
  wc.lpszClassName = L"wpman-class";

  if (!RegisterClassW(&wc)) logs::error("failed to register window class.");

  hwnd = CreateWindowExW(
    0, L"wpman-class", nullptr, 0, 0, 0, 0, 0,
    HWND_MESSAGE, nullptr, hinstance, nullptr); 

  if (!hwnd) logs::error("failed to create window.");

  menu = CreatePopupMenu();

  AppendMenuW(menu, MF_STRING, ID_EXIT, L"Exit");

  NOTIFYICONDATAW nid {
    sizeof(nid), hwnd, 1,
    NIF_ICON | NIF_MESSAGE | NIF_TIP,
    WM_APP + 1, LoadIconW(nullptr, MAKEINTRESOURCEW(32512))
  };

  wcscpy(nid.szTip, L"wpman");

  Shell_NotifyIconW(NIM_ADD, &nid);

  MSG msg;

  while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
    TranslateMessage(&msg);
    DispatchMessageW(&msg);
  }

  DestroyMenu(menu);
  Shell_NotifyIconW(NIM_DELETE, &nid);
  
  return 0;
}
