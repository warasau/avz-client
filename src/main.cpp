#include <windows.h>
#include <winsvc.h>
#include <shellapi.h>
#include <string>
#include <fstream>
#include <iostream>
#include <chrono>
#include <iomanip>
#include "resource.h"



NOTIFYICONDATA nid = { 0 };
HWND hMainWnd = NULL;
UINT uTaskbarRestartMsg = 0;

enum class LogLevel { 
    Debug, 
    Info, 
    Error 
};

LRESULT CALLBACK WindowProc(HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam);
void AddTrayIcon(HWND hwnd);
void ShowContextMenu(HWND hwnd);
void Log(LogLevel level, const std::wstring& message);
void CheckAndStartService();


int WINAPI wWinMain(HINSTANCE hInstance, HINSTANCE hPrevInstance, PWSTR pCmdLine, int nCmdShow) {
    UNREFERENCED_PARAMETER(hPrevInstance);
    
    CheckAndStartService();

    Log(LogLevel::Info, L"The application starts.");

    // 10. проверка единственной копии через мьютекс
    HANDLE hMutex = CreateMutex(NULL, TRUE, L"Local\\AVZ_CLIENT_UNIQUE_MUTEX");
    if (hMutex == NULL || GetLastError() == ERROR_ALREADY_EXISTS) {
        if (hMutex) CloseHandle(hMutex);
        Log(LogLevel::Error, L"Restart detected. Finishing.");
        return 0;
    }

    // 6. регистрация сообщения для пересоздания панели задач
    uTaskbarRestartMsg = RegisterWindowMessage(L"TaskbarCreated");

    const wchar_t CLASS_NAME[] = L"AVZ_CLIENT_WindowClass";
    WNDCLASS wc = { 0 };
    wc.lpfnWndProc = WindowProc;
    wc.hInstance = hInstance;
    wc.lpszClassName = CLASS_NAME;
    wc.hIcon = LoadIcon(hInstance, MAKEINTRESOURCE(IDI_APP_ICON));
    wc.hCursor = LoadCursor(NULL, IDC_ARROW);
    wc.lpszMenuName = MAKEINTRESOURCE(IDR_MAIN_MENU);
    wc.hbrBackground = (HBRUSH)(COLOR_WINDOW + 1);

    if (!RegisterClass(&wc)) {
        Log(LogLevel::Error, L"Failed to register window class.");
        return 0;
    }


    hMainWnd = CreateWindowExW(
        0, CLASS_NAME, L"avz-client",
        WS_OVERLAPPEDWINDOW,
        GetSystemMetrics(SM_CXSCREEN)/2, 
        GetSystemMetrics(SM_CYSCREEN)/2, 
        250, 150, NULL, NULL, hInstance, NULL
    );

    if (hMainWnd == NULL) {
        Log(LogLevel::Error, L"Failed to create window.");
        ReleaseMutex(hMutex);
        CloseHandle(hMutex);
        return 0;
    }

    // 1. добавление иконки в трей
    AddTrayIcon(hMainWnd);

    // 7. запуск с флагом --hidden
    std::wstring cmdLine(pCmdLine);
    if (cmdLine.find(L"--hidden") != std::string::npos) {
        Log(LogLevel::Info, L"Run in hidden mode.");
        ShowWindow(hMainWnd, SW_HIDE);
    }
    else {
        Log(LogLevel::Debug, L"Run in common mode.");
        ShowWindow(hMainWnd, nCmdShow);
    }

    MSG msg = { 0 };
    while (GetMessage(&msg, NULL, 0, 0)) {
        TranslateMessage(&msg);
        DispatchMessage(&msg);
    }

    Shell_NotifyIcon(NIM_DELETE, &nid);
    ReleaseMutex(hMutex);
    CloseHandle(hMutex);

    Log(LogLevel::Info, L"The application has completed successfully.");
    return 0;
}

LRESULT CALLBACK WindowProc(HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam) {
    // 6. обработка пересоздания панели задач
    if (uMsg == uTaskbarRestartMsg) {
        Log(LogLevel::Debug, L"The taskbar has been recreated.");
        AddTrayIcon(hwnd);
        return 0;
    }

    switch (uMsg) {
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC hdc = BeginPaint(hwnd, &ps);

        RECT rect;
        GetClientRect(hwnd, &rect);
        SetBkMode(hdc, TRANSPARENT);

        HFONT hFont = CreateFont(30,0,0,0,FW_BOLD,FALSE,FALSE,FALSE,DEFAULT_CHARSET,OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,DEFAULT_QUALITY,DEFAULT_PITCH | FF_DONTCARE,L"Arial");
        SelectObject(hdc, hFont);
        DrawText(hdc, L"pz-1 :)", -1, &rect, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        DeleteObject(hFont);

        EndPaint(hwnd, &ps);
        return 0;
    }

    case WM_TRAYICON:
        // 2. клик левой кнопкой - открыть окно
        if (lParam == WM_LBUTTONUP) {
            Log(LogLevel::Debug, L"Opening a window through the tray.");
            ShowWindow(hwnd, SW_SHOW);
            SetForegroundWindow(hwnd);
        }
        // 3. клик правой кнопкой - меню
        else if (lParam == WM_RBUTTONUP) {
            Log(LogLevel::Debug, L"Opening the context menu via the tray.");
            ShowContextMenu(hwnd);
        }
        break;

    case WM_COMMAND:
        switch (LOWORD(wParam)) {
            // 4. "Открыть" в контекстном меню
        case IDM_OPEN:
            ShowWindow(hwnd, SW_SHOW);
            break;
            // 5. "Выход" в контекстном меню
        case IDM_EXIT:
            DestroyWindow(hwnd);
            break;
            // 9. "Файл -> Выход"
        case IDM_FILE_EXIT:
            DestroyWindow(hwnd);
            break;
        }
        break;

        // 8. закрытие окна сворачивает его в трей
    case WM_CLOSE:
        Log(LogLevel::Debug, L"The window was closed by the user.");
        ShowWindow(hwnd, SW_HIDE);
        return 0;

    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;

    default:
        return DefWindowProc(hwnd, uMsg, wParam, lParam);
    }
    return 0;
}

void CheckAndStartService() {
    SC_HANDLE hSCM = OpenSCManager(NULL, NULL, SC_MANAGER_CONNECT);
    if (!hSCM) return;

    SC_HANDLE hService = OpenServiceW(hSCM, L"avz-service", SERVICE_QUERY_STATUS | SERVICE_START);
    if (hService) {
        SERVICE_STATUS_PROCESS ssp;
        DWORD bytesNeeded;
        if (QueryServiceStatusEx(hService, SC_STATUS_PROCESS_INFO, (LPBYTE)&ssp, sizeof(ssp), &bytesNeeded)) {
            if (ssp.dwCurrentState == SERVICE_STOPPED || ssp.dwCurrentState == SERVICE_STOP_PENDING) {
                StartServiceW(hService, 0, NULL);
            }
        }
        CloseServiceHandle(hService);
    }
    CloseServiceHandle(hSCM);
}


void AddTrayIcon(HWND hwnd) {
    memset(&nid, 0, sizeof(nid));
    nid.cbSize = sizeof(NOTIFYICONDATA);
    nid.hWnd = hwnd;
    nid.uID = IDI_APP_ICON;
    nid.uFlags = NIF_ICON | NIF_MESSAGE | NIF_TIP;
    nid.uCallbackMessage = WM_TRAYICON;
    nid.hIcon = LoadIcon(GetModuleHandle(NULL), MAKEINTRESOURCE(IDI_APP_ICON));
    wcscpy_s(nid.szTip, _countof(nid.szTip), L"avz-client");

    Shell_NotifyIcon(NIM_ADD, &nid);
}

void ShowContextMenu(HWND hwnd) {
    POINT pt;
    GetCursorPos(&pt);

    HMENU hMenu = LoadMenu(GetModuleHandle(NULL), MAKEINTRESOURCE(IDR_TRAY_MENU));
    if (hMenu) {
        HMENU hSubMenu = GetSubMenu(hMenu, 0);
        SetForegroundWindow(hwnd);
        TrackPopupMenu(hSubMenu, TPM_BOTTOMALIGN | TPM_LEFTALIGN, pt.x, pt.y, 0, hwnd, NULL);
        DestroyMenu(hMenu);
    }
}

void Log(LogLevel level, const std::wstring& message) {
    wchar_t tempPath[MAX_PATH];
    GetTempPathW(MAX_PATH, tempPath);
    std::wstring logPath = std::wstring(tempPath) + L"avz_client_log.txt";

    std::wofstream logFile(logPath, std::ios::app);
    if (!logFile.is_open()) return;

    auto in_time_t = std::chrono::system_clock::to_time_t(std::chrono::system_clock::now());
    tm bt;
    localtime_s(&bt, &in_time_t);

    const wchar_t* levelStr = L"INFO";
    if (level == LogLevel::Debug) levelStr = L"DEBUG";
    if (level == LogLevel::Error) levelStr = L"ERROR";

    logFile << std::put_time(&bt, L"[%Y-%m-%d %H:%M:%S] ")
        << L"[" << levelStr << L"] " << message << std::endl;
}
