#include "ui.h"
#include "rpc_client.h"
#include "resource.h"
#include "logging.h"
#include <shellapi.h>
#include <shobjidl.h>
#include <wincred.h>
#include <vector>
#include <thread>

#pragma comment(lib, "Credui.lib")
#pragma comment(lib, "Advapi32.lib")

static NOTIFYICONDATAW nid = { 0 };
static HWND hMainWnd = NULL;
static UINT uTaskbarRestartMsg = 0;

// Глобальные элементы управления (контролы)
static HWND hLblUser, hLblLicInfo;
static HWND hLblUserHint, hLblPassHint, hEditUser, hEditPass, hBtnLogin, hBtnLogout;
static HWND hLblKey, hEditKey, hBtnActivate, hBtnScan;
static HWND hBtnScanDir, hLblDbInfo, hBtnScanAll;
static HWND hChkAho;

static HBRUSH hBrushGreen = NULL;
static HBRUSH hBrushRed = NULL;
static HBRUSH hBrushGray = NULL;

// Глобальное состояние
std::wstring g_Username = L"";
bool g_IsAuthenticated = false;
bool g_HasLicense = false;

void AddTrayIcon(HWND hwnd) {
    memset(&nid, 0, sizeof(nid));
    nid.cbSize = sizeof(NOTIFYICONDATAW);
    nid.hWnd = hwnd;
    nid.uID = IDI_APP_ICON;
    nid.uFlags = NIF_ICON | NIF_MESSAGE | NIF_TIP;
    nid.uCallbackMessage = WM_TRAYICON;
    nid.hIcon = LoadIconW(GetModuleHandle(NULL), MAKEINTRESOURCEW(IDI_APP_ICON));
    wcscpy_s(nid.szTip, L"avz-client");

    Shell_NotifyIconW(NIM_ADD, &nid);
}

void ShowContextMenu(HWND hwnd) {
    POINT pt;
    GetCursorPos(&pt);
    HMENU hMenu = LoadMenuW(GetModuleHandle(NULL), MAKEINTRESOURCEW(IDR_TRAY_MENU));
    if (hMenu) {
        HMENU hSubMenu = GetSubMenu(hMenu, 0);
        SetForegroundWindow(hwnd);
        TrackPopupMenu(hSubMenu, TPM_BOTTOMALIGN | TPM_LEFTALIGN, pt.x, pt.y, 0, hwnd, NULL);
        DestroyMenu(hMenu);
    }
}

// Функция создания всех кнопок и полей ввода
void CreateControls(HWND hwnd) {
    HFONT hFont = (HFONT)GetStockObject(DEFAULT_GUI_FONT);

    // Топ панель: Юзер слева, Логаут справа
    hLblUser = CreateWindowW(L"STATIC", L"User: Not Authenticated", WS_VISIBLE | WS_CHILD, 15, 14, 280, 20, hwnd, NULL, NULL, NULL);
    hBtnLogout = CreateWindowW(L"BUTTON", L"Logout", WS_CHILD, 300, 10, 70, 25, hwnd, (HMENU)IDC_BTN_LOGOUT, NULL, NULL);

    // Блок статуса (цветной)
    hLblLicInfo = CreateWindowW(L"STATIC", L"  License: Awaiting Authentication", WS_VISIBLE | WS_CHILD, 15, 45, 355, 22, hwnd, NULL, NULL, NULL);

    // Блок Авторизации
    hLblUserHint = CreateWindowW(L"STATIC", L"Username:", WS_CHILD, 60, 90, 80, 20, hwnd, NULL, NULL, NULL);
    hEditUser = CreateWindowW(L"EDIT", L"", WS_CHILD | WS_BORDER | ES_AUTOHSCROLL, 140, 90, 160, 20, hwnd, (HMENU)IDC_EDIT_USER, NULL, NULL);
    hLblPassHint = CreateWindowW(L"STATIC", L"Password:", WS_CHILD, 60, 120, 80, 20, hwnd, NULL, NULL, NULL);
    hEditPass = CreateWindowW(L"EDIT", L"", WS_CHILD | WS_BORDER | ES_PASSWORD | ES_AUTOHSCROLL, 140, 120, 160, 20, hwnd, (HMENU)IDC_EDIT_PASS, NULL, NULL);
    hBtnLogin = CreateWindowW(L"BUTTON", L"Login", WS_CHILD, 125, 160, 150, 25, hwnd, (HMENU)IDC_BTN_LOGIN, NULL, NULL);

    // Блок Активации
    hLblKey = CreateWindowW(L"STATIC", L"License Key:", WS_CHILD, 30, 100, 100, 20, hwnd, NULL, NULL, NULL);
    hEditKey = CreateWindowW(L"EDIT", L"", WS_CHILD | WS_BORDER | ES_AUTOHSCROLL, 130, 100, 200, 20, hwnd, (HMENU)IDC_EDIT_KEY, NULL, NULL);
    hBtnActivate = CreateWindowW(L"BUTTON", L"Activate", WS_CHILD, 125, 140, 150, 25, hwnd, (HMENU)IDC_BTN_ACTIVATE, NULL, NULL);

    // Блок Антивируса (пересчитан)
    hLblDbInfo = CreateWindowW(L"STATIC", L"Databases: Unknown", WS_CHILD | SS_CENTER, 10, 80, 360, 20, hwnd, NULL, NULL, NULL);

    // Кнопки сканирования
    hBtnScan = CreateWindowW(L"BUTTON", L"Scan File", WS_CHILD, 30, 110, 150, 30, hwnd, (HMENU)IDC_BTN_SCAN, NULL, NULL);
    hBtnScanDir = CreateWindowW(L"BUTTON", L"Scan Folder", WS_CHILD, 200, 110, 150, 30, hwnd, (HMENU)IDC_BTN_SCAN_DIR, NULL, NULL);
    hBtnScanAll = CreateWindowW(L"BUTTON", L"Full System Scan", WS_CHILD, 30, 150, 320, 30, hwnd, (HMENU)IDC_BTN_SCAN_ALL, NULL, NULL);

    // Чекбокс движка
    hChkAho = CreateWindowW(L"BUTTON", L"Use Aho-Corasick Engine (Fast Scan)", WS_CHILD | BS_AUTOCHECKBOX, 30, 190, 320, 20, hwnd, (HMENU)IDC_CHK_AHO, NULL, NULL);
    SendMessage(hChkAho, BM_SETCHECK, BST_CHECKED, 0); // По умолчанию включен!

    std::vector<HWND> controls = { hLblUser, hLblLicInfo, hLblUserHint, hEditUser, hLblPassHint, hEditPass, hBtnLogin, hBtnLogout, hLblKey, hEditKey, hBtnActivate, hLblDbInfo, hBtnScan, hBtnScanDir, hBtnScanAll, hChkAho };
    for (HWND ctrl : controls) SendMessage(ctrl, WM_SETFONT, (WPARAM)hFont, TRUE);
}

// 2, 4, 5, 7: Логика отображения нужных контролов
void UpdateUIState() {
    std::wstring username;
    bool isAuthenticated = CheckAuthStatus(username);
    
    std::wstring expiration, productName;
    bool hasLicense = CheckLicenseStatus(expiration, productName);
    
    static bool wasAuthenticated = false;
    g_IsAuthenticated = isAuthenticated;

    ShowWindow(hLblLicInfo, SW_SHOW);
    if (!hasLicense) {
        SetWindowTextW(hLblLicInfo, L"  License: Not Activated / Expired");
    } else {
        std::wstring licText = L"  License: Active (Expires: " + expiration + L")";
        SetWindowTextW(hLblLicInfo, licText.c_str());
    }
    InvalidateRect(hLblLicInfo, NULL, TRUE);

    if (!isAuthenticated) {
        // STATE 1: Not Authenticated
        SetWindowTextW(hLblUser, L"User: Not Authenticated");
        SetWindowTextW(hLblLicInfo, L"License: Awaiting Authentication");
        g_HasLicense = false;

        if (wasAuthenticated) {
            SetWindowTextW(hEditUser, L"");
            SetWindowTextW(hEditPass, L"");
        }

        ShowWindow(hBtnLogout, SW_HIDE);
        ShowWindow(hLblUserHint, SW_SHOW); 
        ShowWindow(hEditUser, SW_SHOW);
        ShowWindow(hLblPassHint, SW_SHOW); 
        ShowWindow(hEditPass, SW_SHOW); 
        ShowWindow(hBtnLogin, SW_SHOW);
        ShowWindow(hLblKey, SW_HIDE); 
        ShowWindow(hEditKey, SW_HIDE); 
        ShowWindow(hBtnActivate, SW_HIDE);
        ShowWindow(hBtnScan, SW_HIDE);
        ShowWindow(hLblDbInfo, SW_HIDE);
        ShowWindow(hBtnScanDir, SW_HIDE);
        ShowWindow(hBtnScanAll, SW_HIDE);
        ShowWindow(hChkAho, SW_HIDE);
    } else {
        // 4. Аутентифицирован
        std::wstring expiration, productName;
        g_HasLicense = CheckLicenseStatus(expiration, productName);

        std::wstring userText = L"User: " + username;
        SetWindowTextW(hLblUser, userText.c_str());

        ShowWindow(hBtnLogout, SW_SHOW);
        ShowWindow(hLblUserHint, SW_HIDE); 
        ShowWindow(hEditUser, SW_HIDE);
        ShowWindow(hLblPassHint, SW_HIDE); 
        ShowWindow(hEditPass, SW_HIDE); 
        ShowWindow(hBtnLogin, SW_HIDE);
        ShowWindow(hLblDbInfo, SW_HIDE);
        ShowWindow(hBtnScanDir, SW_HIDE);
        ShowWindow(hBtnScanAll, SW_HIDE);
        ShowWindow(hChkAho, SW_HIDE);

        if (!g_HasLicense) {
            // 5. STATE 2: Auth, but No License
            SetWindowTextW(hLblLicInfo, L"License: Not Activated / Expired");
            ShowWindow(hLblKey, SW_SHOW); 
            ShowWindow(hEditKey, SW_SHOW); 
            ShowWindow(hBtnActivate, SW_SHOW);
            ShowWindow(hBtnScan, SW_HIDE);
            ShowWindow(hLblDbInfo, SW_HIDE);
            ShowWindow(hBtnScanDir, SW_HIDE);
            ShowWindow(hBtnScanAll, SW_HIDE);
            ShowWindow(hChkAho, SW_HIDE);
        } else {
            // 7. STATE 3: Protected
            std::wstring licText = L"  License: Active (Expires: " + expiration + L")";
            SetWindowTextW(hLblLicInfo, licText.c_str());

            // Требование 1: Показываем инфу о базах
            int records = 0; std::wstring dbDate;
            if (GetDatabaseInfo(records, dbDate)) {
                std::wstring dbText = L"Databases: " + dbDate + L" | Records: " + std::to_wstring(records);
                SetWindowTextW(hLblDbInfo, dbText.c_str());
            }

            ShowWindow(hLblKey, SW_HIDE); ShowWindow(hEditKey, SW_HIDE); ShowWindow(hBtnActivate, SW_HIDE);
            ShowWindow(hLblDbInfo, SW_SHOW); ShowWindow(hBtnScan, SW_SHOW); ShowWindow(hBtnScanDir, SW_SHOW);
            ShowWindow(hBtnScanAll, SW_SHOW); ShowWindow(hChkAho, SW_SHOW);
        }
    }

    InvalidateRect(hLblLicInfo, NULL, TRUE);
    wasAuthenticated = isAuthenticated;
}

#define IDC_SET_HOST 4001
#define IDC_SET_PORT 4002
#define IDC_SET_SAVE 4003
#define IDC_CHK_AHO 2007

LRESULT CALLBACK SettingsWindowProc(HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam) {
    static HWND hEditHost, hEditPort;

    switch (uMsg) {
    case WM_CREATE: {
        HFONT hFont = (HFONT)GetStockObject(DEFAULT_GUI_FONT);
        CreateWindowW(L"STATIC", L"API Host (IP/Domain):", WS_CHILD | WS_VISIBLE, 10, 10, 200, 20, hwnd, NULL, NULL, NULL);
        hEditHost = CreateWindowW(L"EDIT", L"", WS_CHILD | WS_VISIBLE | WS_BORDER | ES_AUTOHSCROLL, 10, 30, 200, 20, hwnd, (HMENU)IDC_SET_HOST, NULL, NULL);

        CreateWindowW(L"STATIC", L"API Port:", WS_CHILD | WS_VISIBLE, 220, 10, 60, 20, hwnd, NULL, NULL, NULL);
        hEditPort = CreateWindowW(L"EDIT", L"", WS_CHILD | WS_VISIBLE | WS_BORDER | ES_NUMBER, 220, 30, 60, 20, hwnd, (HMENU)IDC_SET_PORT, NULL, NULL);

        HWND hBtn = CreateWindowW(L"BUTTON", L"Save Configuration", WS_CHILD | WS_VISIBLE, 10, 60, 270, 30, hwnd, (HMENU)IDC_SET_SAVE, NULL, NULL);

        SendMessage(hEditHost, WM_SETFONT, (WPARAM)hFont, TRUE);
        SendMessage(hEditPort, WM_SETFONT, (WPARAM)hFont, TRUE);
        SendMessage(hBtn, WM_SETFONT, (WPARAM)hFont, TRUE);

        std::wstring currHost; int currPort = 0;
        if (SendGetServerConfig(currHost, currPort)) {
            SetWindowTextW(hEditHost, currHost.c_str());
            SetWindowTextW(hEditPort, std::to_wstring(currPort).c_str());
        }
        break;
    }
    case WM_COMMAND:
        if (LOWORD(wParam) == IDC_SET_SAVE) {
            wchar_t host[256], port[256];
            GetWindowTextW(hEditHost, host, 256);
            GetWindowTextW(hEditPort, port, 256);
            int iPort = _wtoi(port);

            long status = SendSetServerConfig(host, iPort);

            if (status == 5) {
                std::vector<wchar_t> exePath(MAX_PATH);
                GetModuleFileNameW(NULL, exePath.data(), MAX_PATH);

                std::wstring params = L"--set-config \"" + std::wstring(host) + L"\" " + std::to_wstring(iPort);

                SHELLEXECUTEINFOW sei = { sizeof(sei) };
                sei.fMask = SEE_MASK_NOCLOSEPROCESS;
                sei.hwnd = hwnd;
                sei.lpVerb = L"runas";
                sei.lpFile = exePath.data();
                sei.lpParameters = params.c_str();
                sei.nShow = SW_HIDE;

                if (ShellExecuteExW(&sei)) {
                    WaitForSingleObject(sei.hProcess, INFINITE);
                    DWORD exitCode = 0;
                    GetExitCodeProcess(sei.hProcess, &exitCode);
                    CloseHandle(sei.hProcess);
                    if (exitCode == 0) status = 0;
                }
            }

            if (status == 0) {
                MessageBoxW(hwnd, L"Configuration saved successfully.", L"Success", MB_OK | MB_ICONINFORMATION);
                DestroyWindow(hwnd);
            } else {
                MessageBoxW(hwnd, L"Failed to save configuration or cancelled.", L"Error", MB_OK | MB_ICONERROR);
            }
        }
        break;
    case WM_CLOSE: DestroyWindow(hwnd); break;
    default: return DefWindowProcW(hwnd, uMsg, wParam, lParam);
    }
    return 0;
}

#define IDC_SCHED_HOUR 5001
#define IDC_SCHED_MIN  5002
#define IDC_SCHED_EN   5003
#define IDC_SCHED_SAVE 5004

// Окно Расписания
LRESULT CALLBACK ScheduleWindowProc(HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam) {
    static HWND hEditHour, hEditMin, hChkEn;
    switch (uMsg) {
    case WM_CREATE: {
        HFONT hFont = (HFONT)GetStockObject(DEFAULT_GUI_FONT);
        CreateWindowW(L"STATIC", L"Time (HH:MM):", WS_CHILD | WS_VISIBLE, 10, 10, 100, 20, hwnd, NULL, NULL, NULL);
        hEditHour = CreateWindowW(L"EDIT", L"", WS_CHILD | WS_VISIBLE | WS_BORDER | ES_NUMBER, 110, 10, 30, 20, hwnd, (HMENU)IDC_SCHED_HOUR, NULL, NULL);
        CreateWindowW(L"STATIC", L":", WS_CHILD | WS_VISIBLE, 145, 10, 10, 20, hwnd, NULL, NULL, NULL);
        hEditMin = CreateWindowW(L"EDIT", L"", WS_CHILD | WS_VISIBLE | WS_BORDER | ES_NUMBER, 155, 10, 30, 20, hwnd, (HMENU)IDC_SCHED_MIN, NULL, NULL);

        hChkEn = CreateWindowW(L"BUTTON", L"Enable Daily Scan", WS_CHILD | WS_VISIBLE | BS_AUTOCHECKBOX, 10, 40, 200, 20, hwnd, (HMENU)IDC_SCHED_EN, NULL, NULL);
        HWND hBtn = CreateWindowW(L"BUTTON", L"Save Schedule", WS_CHILD | WS_VISIBLE, 10, 70, 180, 30, hwnd, (HMENU)IDC_SCHED_SAVE, NULL, NULL);

        SendMessage(hEditHour, WM_SETFONT, (WPARAM)hFont, TRUE); SendMessage(hEditMin, WM_SETFONT, (WPARAM)hFont, TRUE);
        SendMessage(hChkEn, WM_SETFONT, (WPARAM)hFont, TRUE); SendMessage(hBtn, WM_SETFONT, (WPARAM)hFont, TRUE);

        // Получаем и красиво форматируем текущее сохраненное время (например 09:05)
        int h = 0, m = 0; bool en = false;
        if (SendGetSchedule(h, m, en)) {
            wchar_t buf[16];
            swprintf_s(buf, L"%02d", h); SetWindowTextW(hEditHour, buf);
            swprintf_s(buf, L"%02d", m); SetWindowTextW(hEditMin, buf);
            SendMessage(hChkEn, BM_SETCHECK, en ? BST_CHECKED : BST_UNCHECKED, 0);
        }
        break;
    }
    case WM_COMMAND:
        if (LOWORD(wParam) == IDC_SCHED_SAVE) {
            wchar_t hr[10], mn[10];
            GetWindowTextW(hEditHour, hr, 10); GetWindowTextW(hEditMin, mn, 10);
            bool en = (SendMessage(hChkEn, BM_GETCHECK, 0, 0) == BST_CHECKED);

            long status = SendSetSchedule(_wtoi(hr), _wtoi(mn), en);

            // Если нужен Админ, просим UAC!
            if (status == 5) {
                std::vector<wchar_t> exePath(MAX_PATH); GetModuleFileNameW(NULL, exePath.data(), MAX_PATH);
                std::wstring params = L"--set-schedule " + std::wstring(hr) + L" " + std::wstring(mn) + L" " + (en ? L"1" : L"0");
                SHELLEXECUTEINFOW sei = { sizeof(sei), 0, hwnd, L"runas", exePath.data(), params.c_str(), NULL, SW_HIDE, NULL, NULL, NULL, NULL, NULL, NULL, NULL };
                sei.fMask = SEE_MASK_NOCLOSEPROCESS;

                if (ShellExecuteExW(&sei)) {
                    WaitForSingleObject(sei.hProcess, INFINITE);
                    DWORD exitCode = 1; GetExitCodeProcess(sei.hProcess, &exitCode);
                    CloseHandle(sei.hProcess);
                    if (exitCode == 0) status = 0;
                }
            }

            if (status == 0) {
                MessageBoxW(hwnd, L"Schedule saved successfully.", L"Success", MB_OK | MB_ICONINFORMATION);
                DestroyWindow(hwnd);
            }
            else {
                MessageBoxW(hwnd, L"Access Denied or Canceled.", L"Error", MB_OK | MB_ICONERROR);
            }
        }
        break;
    case WM_CLOSE: DestroyWindow(hwnd); break;
    default: return DefWindowProcW(hwnd, uMsg, wParam, lParam);
    }
    return 0;
}

#define IDC_MON_ADD 6001
#define IDC_MON_CLR 6002
#define IDC_MON_LIST 6003

LRESULT CALLBACK MonitorWindowProc(HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam) {
    static HWND hList;

    auto RefreshList = [&]() {
        SendMessage(hList, LB_RESETCONTENT, 0, 0);
        std::wstring pathsStr;
        if (SendGetMonitorPaths(pathsStr)) {
            size_t pos = 0;
            while ((pos = pathsStr.find(L"\r\n")) != std::wstring::npos) {
                std::wstring singlePath = pathsStr.substr(0, pos);
                SendMessageW(hList, LB_ADDSTRING, 0, (LPARAM)singlePath.c_str());
                pathsStr.erase(0, pos + 2);
            }
        }
        };

    switch (uMsg) {
    case WM_CREATE: {
        HFONT hFont = (HFONT)GetStockObject(DEFAULT_GUI_FONT);
        CreateWindowW(L"STATIC", L"Monitored Folders (Real-time protection):", WS_CHILD | WS_VISIBLE, 10, 10, 280, 20, hwnd, NULL, NULL, NULL);
        HWND hAdd = CreateWindowW(L"BUTTON", L"Add Folder...", WS_CHILD | WS_VISIBLE, 10, 35, 120, 30, hwnd, (HMENU)IDC_MON_ADD, NULL, NULL);
        HWND hClr = CreateWindowW(L"BUTTON", L"Clear All", WS_CHILD | WS_VISIBLE, 140, 35, 120, 30, hwnd, (HMENU)IDC_MON_CLR, NULL, NULL);
        hList = CreateWindowW(L"LISTBOX", NULL, WS_CHILD | WS_VISIBLE | WS_BORDER | WS_VSCROLL | LBS_NOINTEGRALHEIGHT, 10, 75, 275, 100, hwnd, (HMENU)IDC_MON_LIST, NULL, NULL);

        SendMessage(hAdd, WM_SETFONT, (WPARAM)hFont, TRUE); SendMessage(hClr, WM_SETFONT, (WPARAM)hFont, TRUE); SendMessage(hList, WM_SETFONT, (WPARAM)hFont, TRUE);
        RefreshList();
        break;
    }
    case WM_COMMAND:
        if (LOWORD(wParam) == IDC_MON_ADD) {
            IFileOpenDialog* pfd;
            if (SUCCEEDED(CoCreateInstance(CLSID_FileOpenDialog, NULL, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&pfd)))) {
                DWORD dwOptions; pfd->GetOptions(&dwOptions);
                pfd->SetOptions(dwOptions | FOS_PICKFOLDERS);
                if (SUCCEEDED(pfd->Show(hwnd))) {
                    IShellItem* psi;
                    if (SUCCEEDED(pfd->GetResult(&psi))) {
                        PWSTR pszPath;
                        if (SUCCEEDED(psi->GetDisplayName(SIGDN_FILESYSPATH, &pszPath))) {

                            long status = SendAddMonitorPath(pszPath);
                            // UAC Запрос
                            if (status == 5) {
                                std::vector<wchar_t> exePath(MAX_PATH); GetModuleFileNameW(NULL, exePath.data(), MAX_PATH);
                                std::wstring params = L"--add-monitor \"" + std::wstring(pszPath) + L"\"";
                                SHELLEXECUTEINFOW sei = { sizeof(sei), 0, hwnd, L"runas", exePath.data(), params.c_str(), NULL, SW_HIDE, NULL, NULL, NULL, NULL, NULL, NULL, NULL };
                                sei.fMask = SEE_MASK_NOCLOSEPROCESS;
                                if (ShellExecuteExW(&sei)) {
                                    WaitForSingleObject(sei.hProcess, INFINITE);
                                    DWORD exitCode = 1; GetExitCodeProcess(sei.hProcess, &exitCode);
                                    CloseHandle(sei.hProcess);
                                    if (exitCode == 0) status = 0;
                                }
                            }

                            if (status == 0) { RefreshList(); }
                            else { MessageBoxW(hwnd, L"Access Denied or Cancelled.", L"Error", MB_OK | MB_ICONERROR); }

                            CoTaskMemFree(pszPath);
                        }
                        psi->Release();
                    }
                }
                pfd->Release();
            }
        }
        else if (LOWORD(wParam) == IDC_MON_CLR) {
            long status = SendClearMonitorPaths();
            // UAC Запрос
            if (status == 5) {
                std::vector<wchar_t> exePath(MAX_PATH); GetModuleFileNameW(NULL, exePath.data(), MAX_PATH);
                SHELLEXECUTEINFOW sei = { sizeof(sei), 0, hwnd, L"runas", exePath.data(), L"--clear-monitor", NULL, SW_HIDE, NULL, NULL, NULL, NULL, NULL, NULL, NULL };
                sei.fMask = SEE_MASK_NOCLOSEPROCESS;
                if (ShellExecuteExW(&sei)) {
                    WaitForSingleObject(sei.hProcess, INFINITE);
                    DWORD exitCode = 1; GetExitCodeProcess(sei.hProcess, &exitCode);
                    CloseHandle(sei.hProcess);
                    if (exitCode == 0) status = 0;
                }
            }
            if (status == 0) { RefreshList(); }
            else { MessageBoxW(hwnd, L"Access Denied or Cancelled.", L"Error", MB_OK | MB_ICONERROR); }
        }
        break;
    case WM_CLOSE: DestroyWindow(hwnd); break;
    default: return DefWindowProcW(hwnd, uMsg, wParam, lParam);
    }
    return 0;
}

LRESULT CALLBACK WindowProc(HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam) {
    if (uMsg == uTaskbarRestartMsg) { AddTrayIcon(hwnd); return 0; }

    switch (uMsg) {
    case WM_CREATE:
        hBrushGreen = CreateSolidBrush(RGB(200, 255, 200)); // Светло-зеленый
        hBrushRed = CreateSolidBrush(RGB(255, 200, 200));   // Светло-красный
        hBrushGray = CreateSolidBrush(RGB(230, 230, 230));  // Серый

        CreateControls(hwnd);
        UpdateUIState();
        // 8. Периодический опрос состояния (3 сек)
        SetTimer(hwnd, 1, 3000, NULL);
        break;

    case WM_TIMER:
        if (wParam == 1 && IsWindowVisible(hwnd)) UpdateUIState();
        break;

    case WM_CTLCOLORSTATIC: {
        HDC hdcStatic = (HDC)wParam;
        HWND hwndStatic = (HWND)lParam;

        if (hwndStatic == hLblLicInfo) {
            if (g_HasLicense) {
                SetTextColor(hdcStatic, RGB(0, 100, 0));
                SetBkColor(hdcStatic, RGB(200, 255, 200));
                return (LRESULT)hBrushGreen;
            } else {
                SetTextColor(hdcStatic, RGB(150, 0, 0));
                SetBkColor(hdcStatic, RGB(255, 200, 200));
                return (LRESULT)hBrushRed;
            }
        }
        break;
    }

    case WM_TRAYICON:
        if (lParam == WM_LBUTTONUP) { ShowWindow(hwnd, SW_SHOW); SetForegroundWindow(hwnd); }
        else if (lParam == WM_RBUTTONUP) { ShowContextMenu(hwnd); }
        break;

    case WM_COMMAND:
        switch (LOWORD(wParam)) {
        case IDC_BTN_LOGIN: {
            std::vector<wchar_t> user(256);
            std::vector<wchar_t> pass(256);
            GetWindowTextW(hEditUser, user.data(), 256);
            GetWindowTextW(hEditPass, pass.data(), 256);

            Log(LogLevel::Info, L"[UI] Login button clicked.");
            if (!SendLoginRequest(user.data(), pass.data())) {
                MessageBoxW(hwnd, L"Invalid username or password.", L"Login Error", MB_OK + MB_ICONERROR);
            }
            UpdateUIState();
            break;
        }
        case IDC_BTN_LOGOUT:
            Log(LogLevel::Info, L"[UI] Logout button clicked.");
            SendLogoutRequest();
            UpdateUIState();
            break;
        case IDM_FILE_SETTINGS: {
            WNDCLASSW wc = { 0 };
            wc.lpfnWndProc = SettingsWindowProc;
            wc.hInstance = GetModuleHandle(NULL);
            wc.lpszClassName = L"AVZ_Settings_Class";
            wc.hbrBackground = (HBRUSH)(COLOR_WINDOW + 1);
            RegisterClassW(&wc);

            HWND hSettings = CreateWindowExW(WS_EX_DLGMODALFRAME, L"AVZ_Settings_Class", L"Server Configuration",
                WS_VISIBLE | WS_SYSMENU | WS_CAPTION,
                GetSystemMetrics(SM_CXSCREEN) / 2 - 150, GetSystemMetrics(SM_CYSCREEN) / 2 - 75,
                310, 140, hwnd, NULL, GetModuleHandle(NULL), NULL);
            break;
        }
        case IDM_FILE_SCHEDULE: {
            WNDCLASSW wc = { 0 }; wc.lpfnWndProc = ScheduleWindowProc; wc.hInstance = GetModuleHandle(NULL);
            wc.lpszClassName = L"AVZ_Sched_Class"; wc.hbrBackground = (HBRUSH)(COLOR_WINDOW + 1);
            RegisterClassW(&wc);
            CreateWindowExW(WS_EX_DLGMODALFRAME, L"AVZ_Sched_Class", L"Scan Schedule", WS_VISIBLE | WS_SYSMENU | WS_CAPTION,
                GetSystemMetrics(SM_CXSCREEN) / 2 - 100, GetSystemMetrics(SM_CYSCREEN) / 2 - 75, 220, 150, hwnd, NULL, GetModuleHandle(NULL), NULL);
            break;
        }
        case IDM_FILE_MONITOR: {
            WNDCLASSW wc = { 0 }; wc.lpfnWndProc = MonitorWindowProc; wc.hInstance = GetModuleHandle(NULL);
            wc.lpszClassName = L"AVZ_Mon_Class"; wc.hbrBackground = (HBRUSH)(COLOR_WINDOW + 1);
            RegisterClassW(&wc);
            CreateWindowExW(WS_EX_DLGMODALFRAME, L"AVZ_Mon_Class", L"Real-time Monitoring", WS_VISIBLE | WS_SYSMENU | WS_CAPTION,
                GetSystemMetrics(SM_CXSCREEN) / 2 - 150, GetSystemMetrics(SM_CYSCREEN) / 2 - 110, 310, 220, hwnd, NULL, GetModuleHandle(NULL), NULL);
            break;
        }
        case IDC_BTN_ACTIVATE: {
            std::vector<wchar_t> key(256);
            GetWindowTextW(hEditKey, key.data(), 256);

            Log(LogLevel::Info, L"[UI] Activate button clicked.");
            if (SendActivateRequest(key.data())) {
                MessageBoxW(hwnd, L"Activation successful!", L"Success", MB_OK + MB_ICONINFORMATION);
                SetWindowTextW(hEditKey, L"");
            } else {
                MessageBoxW(hwnd, L"Invalid license key or activation failed.", L"Activation Error", MB_OK + MB_ICONERROR);
            }
            UpdateUIState();
            break;
        }
        case IDC_BTN_SCAN: {
            wchar_t filePath[MAX_PATH] = { 0 };
            OPENFILENAMEW ofn = { sizeof(OPENFILENAMEW) };
            ofn.hwndOwner = hwnd;
            ofn.lpstrFilter = L"All Files\0*.*\0";
            ofn.lpstrFile = filePath;
            ofn.nMaxFile = MAX_PATH;
            ofn.Flags = OFN_FILEMUSTEXIST;

            if (GetOpenFileNameW(&ofn)) {
                bool useAho = (SendMessage(hChkAho, BM_GETCHECK, 0, 0) == BST_CHECKED);
                std::wstring threat;
                long status = SendScanFileRequest(filePath, useAho, threat);

                if (status == 1) MessageBoxW(hwnd, (L"VIRUS DETECTED!\nFile: " + std::wstring(filePath) + L"\nThreat: " + threat).c_str(), L"Danger", MB_OK | MB_ICONWARNING);
                else if (status == 0) MessageBoxW(hwnd, L"No threats found.", L"Safe", MB_OK | MB_ICONINFORMATION);
            }
            break;
        }
        case IDC_BTN_SCAN_DIR: {
            IFileOpenDialog* pfd;
            if (SUCCEEDED(CoCreateInstance(CLSID_FileOpenDialog, NULL, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&pfd)))) {
                DWORD dwOptions; pfd->GetOptions(&dwOptions);
                pfd->SetOptions(dwOptions | FOS_PICKFOLDERS);
                if (SUCCEEDED(pfd->Show(hwnd))) {
                    IShellItem* psi;
                    if (SUCCEEDED(pfd->GetResult(&psi))) {
                        PWSTR pszPath;
                        if (SUCCEEDED(psi->GetDisplayName(SIGDN_FILESYSPATH, &pszPath))) {

                            std::wstring pathStr = pszPath;
                            bool useAho = (SendMessage(hChkAho, BM_GETCHECK, 0, 0) == BST_CHECKED);

                            // Блокируем кнопку, чтобы не нажать дважды
                            EnableWindow(hBtnScanDir, FALSE);
                            SetWindowTextW(hBtnScanDir, L"Scanning...");

                            // ЗАПУСК В ФОНОВОМ ПОТОКЕ
                            std::thread([hwnd, pathStr, useAho]() {
                                int scanned = 0, infected = 0;
                                long status = SendScanDirRequest(pathStr, useAho, scanned, infected);

                                // Возвращаем кнопку в исходное состояние
                                EnableWindow(hBtnScanDir, TRUE);
                                SetWindowTextW(hBtnScanDir, L"Scan Folder");

                                if (status == 0) {
                                    std::wstring msg = L"Folder Scan Complete.\nFiles scanned: " + std::to_wstring(scanned) + L"\nThreats found: " + std::to_wstring(infected);
                                    MessageBoxW(hwnd, msg.c_str(), L"Scan Results", MB_OK | MB_ICONINFORMATION);
                                } else if (status == 403) {
                                    MessageBoxW(hwnd, L"Scan blocked. Active license required.", L"Error", MB_OK | MB_ICONERROR);
                                }
                                }).detach(); // Отсоединяем поток

                            CoTaskMemFree(pszPath);
                        }
                        psi->Release();
                    }
                }
                pfd->Release();
            }
            break;
        }
        case IDC_BTN_SCAN_ALL: {
            if (MessageBoxW(hwnd, L"This will scan all drives. Proceed?", L"Full Scan", MB_YESNO | MB_ICONQUESTION) == IDYES) {
                bool useAho = (SendMessage(hChkAho, BM_GETCHECK, 0, 0) == BST_CHECKED);

                // Блокируем кнопку
                EnableWindow(hBtnScanAll, FALSE);
                SetWindowTextW(hBtnScanAll, L"Scanning in progress...");

                // ЗАПУСК В ФОНОВОМ ПОТОКЕ
                std::thread([hwnd, useAho]() {
                    int scanned = 0, infected = 0;
                    long status = SendScanAllDrivesRequest(useAho, scanned, infected);

                    // Возвращаем кнопку
                    EnableWindow(hBtnScanAll, TRUE);
                    SetWindowTextW(hBtnScanAll, L"Full System Scan");

                    if (status == 0) {
                        std::wstring msg = L"Full System Scan Complete.\nFiles scanned: " + std::to_wstring(scanned) + L"\nThreats found: " + std::to_wstring(infected);
                        MessageBoxW(hwnd, msg.c_str(), L"Scan Results", MB_OK | MB_ICONINFORMATION);
                    } else if (status == 403) {
                        MessageBoxW(hwnd, L"Scan blocked. Active license required.", L"Error", MB_OK | MB_ICONERROR);
                    }
                    }).detach();
            }
            break;
        }
        case IDM_OPEN: ShowWindow(hwnd, SW_SHOW); UpdateUIState(); break;
        case IDM_EXIT:
        case IDM_FILE_EXIT:
            long status = SendServiceStopCommand();
            if (status == 5) {
                Log(LogLevel::Info, L"[UI] Access Denied. Invoking modern UAC prompt...");
                std::vector<wchar_t> exePath(MAX_PATH);
                GetModuleFileNameW(NULL, exePath.data(), MAX_PATH);

                SHELLEXECUTEINFOW sei = { sizeof(sei) };
                sei.fMask = SEE_MASK_NOCLOSEPROCESS;
                sei.hwnd = hwnd;
                sei.lpVerb = L"runas";
                sei.lpFile = exePath.data();
                sei.lpParameters = L"--stop-service";
                sei.nShow = SW_HIDE;

                if (ShellExecuteExW(&sei)) {
                    WaitForSingleObject(sei.hProcess, INFINITE);
                    DWORD exitCode = 0;
                    GetExitCodeProcess(sei.hProcess, &exitCode);
                    CloseHandle(sei.hProcess);
                    if (exitCode == 0) status = 0;
                    else return 0;
                } else return 0;
            }
            if (status == 0) DestroyWindow(hwnd);
            else DestroyWindow(hwnd);
            break;
        }
        break;

    case WM_CLOSE: ShowWindow(hwnd, SW_HIDE); return 0;
    case WM_DESTROY:
        KillTimer(hwnd, 1);
        Shell_NotifyIconW(NIM_DELETE, &nid);
        if (hBrushGreen) DeleteObject(hBrushGreen);
        if (hBrushRed) DeleteObject(hBrushRed);
        if (hBrushGray) DeleteObject(hBrushGray);
        PostQuitMessage(0);
        return 0;
    default: return DefWindowProcW(hwnd, uMsg, wParam, lParam);
    }
    return 0;
}

int RunUI(HINSTANCE hInstance, int nCmdShow, bool runHidden) {
    CoInitializeEx(NULL, COINIT_APARTMENTTHREADED);
    uTaskbarRestartMsg = RegisterWindowMessageW(L"TaskbarCreated");

    const wchar_t CLASS_NAME[] = L"AVZ_CLIENT_WindowClass";
    WNDCLASSW wc = { 0 };
    wc.lpfnWndProc = WindowProc;
    wc.hInstance = hInstance;
    wc.lpszClassName = CLASS_NAME;
    wc.hIcon = LoadIconW(hInstance, MAKEINTRESOURCEW(IDI_APP_ICON));
    wc.hCursor = LoadCursorW(NULL, IDC_ARROW);
    wc.lpszMenuName = MAKEINTRESOURCEW(IDR_MAIN_MENU);
    wc.hbrBackground = (HBRUSH)(COLOR_WINDOW + 1);

    if (!RegisterClassW(&wc)) return 0;

    DWORD dwStyle = WS_OVERLAPPED + WS_CAPTION + WS_SYSMENU + WS_MINIMIZEBOX;
    hMainWnd = CreateWindowExW(
        0, CLASS_NAME, L"AVZ Client",
        dwStyle,
        GetSystemMetrics(SM_CXSCREEN) / 2 - 200,
        GetSystemMetrics(SM_CYSCREEN) / 2 - 150,
        400, 320, NULL, NULL, hInstance, NULL
    );

    if (!hMainWnd) return 0;

    AddTrayIcon(hMainWnd);

    if (runHidden) ShowWindow(hMainWnd, SW_HIDE);
    else {
        ShowWindow(hMainWnd, SW_SHOWNORMAL);
        SetForegroundWindow(hMainWnd);
        BringWindowToTop(hMainWnd);
    }
    UpdateWindow(hMainWnd);

    MSG msg = { 0 };
    while (GetMessageW(&msg, NULL, 0, 0)) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }

    return (int)msg.wParam;
}