#include <handleapi.h>
#include <stdexcept>
#include <windef.h>
#include <windows.h>
#include <winuser.h>
#include <winerror.h>
#include <winscard.h>
#include <shellapi.h>

constexpr UINT ID_EXIT = 1;

HWND hwnd;
HMENU menu;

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

int WINAPI WinMain(HINSTANCE hinstance, HINSTANCE _, LPSTR lpCmdLine, int nCmdShow) {
  HANDLE mutex = CreateMutexW(nullptr, true, L"wpmain-single");
  if (GetLastError() == ERROR_ALREADY_EXISTS) {
    CloseHandle(mutex);
    return 0;
  }

  WNDCLASSW wc {};
  wc.lpfnWndProc = WndProc;
  wc.hInstance = hinstance;
  wc.lpszClassName = L"wpman-class";

  if (!RegisterClassW(&wc)) throw std::runtime_error("Failed to register window class.");

  hwnd = CreateWindowExW(
    0, L"wpman-class", nullptr, 0, 0, 0, 0, 0,
    HWND_MESSAGE, nullptr, hinstance, nullptr); 

  if (!hwnd) throw std::runtime_error("Failed to create window.");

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
