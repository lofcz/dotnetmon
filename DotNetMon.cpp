#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <shellapi.h>
#include <tlhelp32.h>
#include <psapi.h>
#include <string>
#include "resource.h"

constexpr UINT WM_TRAYICON = WM_USER + 1;
constexpr UINT TRAY_ID = 1;
constexpr UINT ID_TRAY_EXIT = 1001;
constexpr SIZE_T MEMORY_THRESHOLD = 2147483648ULL; // 2GB
constexpr DWORD TIME_THRESHOLD_SECONDS = 3600; // 1 hour
constexpr DWORD MONITOR_INTERVAL_MS = 300000; // 5 minutes

HWND g_hwnd = nullptr;
HANDLE g_monitorThread = nullptr;
HANDLE g_shutdownEvent = nullptr;
NOTIFYICONDATAW g_nid = {};

class AutoHandle {
    HANDLE h;
public:
    AutoHandle(HANDLE handle = nullptr) : h(handle) {}
    ~AutoHandle() { if (h && h != INVALID_HANDLE_VALUE) CloseHandle(h); }
    operator HANDLE() const { return h; }
    HANDLE* operator&() { return &h; }
    HANDLE get() const { return h; }
    void reset(HANDLE handle = nullptr) {
        if (h && h != INVALID_HANDLE_VALUE) CloseHandle(h);
        h = handle;
    }
    AutoHandle(const AutoHandle&) = delete;
    AutoHandle& operator=(const AutoHandle&) = delete;
};

// Convert FILETIME to seconds
ULONGLONG FileTimeToSeconds(const FILETIME& ft) {
    ULARGE_INTEGER uli;
    uli.LowPart = ft.dwLowDateTime;
    uli.HighPart = ft.dwHighDateTime;
    return uli.QuadPart / 10000000ULL;
}

static void CheckAndKillProcesses() {
    AutoHandle snapshot(CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0));
    if (snapshot.get() == INVALID_HANDLE_VALUE) return;

    PROCESSENTRY32W pe32 = {};
    pe32.dwSize = sizeof(PROCESSENTRY32W);

    if (!Process32FirstW(snapshot.get(), &pe32)) return;

    FILETIME currentTime;
    GetSystemTimeAsFileTime(&currentTime);
    ULONGLONG currentSeconds = FileTimeToSeconds(currentTime);

    int processCount = 0;
    do {
        if (_wcsnicmp(pe32.szExeFile, L".NET Host", 9) == 0) {
            AutoHandle hProcess(OpenProcess(
                PROCESS_QUERY_LIMITED_INFORMATION | PROCESS_TERMINATE,
                FALSE,
                pe32.th32ProcessID
            ));

            if (hProcess.get()) {
                PROCESS_MEMORY_COUNTERS_EX pmc = {};
                pmc.cb = sizeof(pmc);
                if (GetProcessMemoryInfo(hProcess.get(), (PROCESS_MEMORY_COUNTERS*)&pmc, sizeof(pmc))) {
                    if (pmc.WorkingSetSize > MEMORY_THRESHOLD) {
                        FILETIME createTime, exitTime, kernelTime, userTime;
                        if (GetProcessTimes(hProcess.get(), &createTime, &exitTime, &kernelTime, &userTime)) {
                            ULONGLONG createSeconds = FileTimeToSeconds(createTime);
                            ULONGLONG runningSeconds = currentSeconds - createSeconds;
                            if (runningSeconds > TIME_THRESHOLD_SECONDS) {
                                TerminateProcess(hProcess.get(), 1);
                            }
                        }
                    }
                }
            }
        }

        if (++processCount % 10 == 0) {
            Sleep(0);
        }

    } while (Process32NextW(snapshot.get(), &pe32));
}

static DWORD WINAPI MonitorThreadProc(LPVOID lpParam) {
    while (true) {
        DWORD waitResult = WaitForSingleObject(g_shutdownEvent, MONITOR_INTERVAL_MS);
        
        if (waitResult == WAIT_OBJECT_0) {
            break;
        }

        CheckAndKillProcesses();
    }
    return 0;
}

static bool SetAutostart(bool enable) {
    HKEY hKey;
    LONG result = RegOpenKeyExW(
        HKEY_LOCAL_MACHINE,
        L"SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\Run",
        0,
        KEY_SET_VALUE | KEY_QUERY_VALUE,
        &hKey
    );

    if (result != ERROR_SUCCESS) {
        result = RegOpenKeyExW(
            HKEY_CURRENT_USER,
            L"SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\Run",
            0,
            KEY_SET_VALUE | KEY_QUERY_VALUE,
            &hKey
        );
    }

    if (result != ERROR_SUCCESS) return false;

    bool success = false;
    if (enable) {
        wchar_t exePath[MAX_PATH];
        GetModuleFileNameW(nullptr, exePath, MAX_PATH);
        result = RegSetValueExW(hKey, L"DotNetMon", 0, REG_SZ, 
            (const BYTE*)exePath, (DWORD)((wcslen(exePath) + 1) * sizeof(wchar_t)));
        success = (result == ERROR_SUCCESS);
    } else {
        result = RegDeleteValueW(hKey, L"DotNetMon");
        success = (result == ERROR_SUCCESS || result == ERROR_FILE_NOT_FOUND);
    }

    RegCloseKey(hKey);
    return success;
}

static void InitTrayIcon(HWND hwnd, HINSTANCE hInstance) {
    g_nid.cbSize = sizeof(NOTIFYICONDATAW);
    g_nid.hWnd = hwnd;
    g_nid.uID = TRAY_ID;
    g_nid.uFlags = NIF_ICON | NIF_MESSAGE | NIF_TIP;
    g_nid.uCallbackMessage = WM_TRAYICON;
    g_nid.hIcon = LoadIconW(hInstance, MAKEINTRESOURCEW(IDI_ICON1));
    wcscpy_s(g_nid.szTip, L"DotNetMon - Active");
    Shell_NotifyIconW(NIM_ADD, &g_nid);
}

static void RemoveTrayIcon() {
    Shell_NotifyIconW(NIM_DELETE, &g_nid);
}

void ShowContextMenu(HWND hwnd) {
    POINT pt;
    GetCursorPos(&pt);

    HMENU hMenu = CreatePopupMenu();
    AppendMenuW(hMenu, MF_STRING, ID_TRAY_EXIT, L"Exit");

    SetForegroundWindow(hwnd);
    TrackPopupMenu(hMenu, TPM_BOTTOMALIGN | TPM_LEFTALIGN, pt.x, pt.y, 0, hwnd, nullptr);
    DestroyMenu(hMenu);
}

static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
    case WM_TRAYICON:
        if (lParam == WM_RBUTTONUP) {
            ShowContextMenu(hwnd);
        }
        break;

    case WM_COMMAND:
        if (LOWORD(wParam) == ID_TRAY_EXIT) {
            PostQuitMessage(0);
        }
        break;

    case WM_DESTROY:
        PostQuitMessage(0);
        break;

    default:
        return DefWindowProcW(hwnd, msg, wParam, lParam);
    }
    return 0;
}

static int WINAPI wWinMain(HINSTANCE hInstance, HINSTANCE hPrevInstance, PWSTR pCmdLine, int nCmdShow) {
    if (pCmdLine && wcslen(pCmdLine) > 0) {
        if (_wcsicmp(pCmdLine, L"/install") == 0) {
            SetAutostart(true);
            MessageBoxW(nullptr, L"DotNetMon autostart enabled.", L"DotNetMon", MB_OK | MB_ICONINFORMATION);
            return 0;
        } else if (_wcsicmp(pCmdLine, L"/uninstall") == 0) {
            SetAutostart(false);
            MessageBoxW(nullptr, L"DotNetMon autostart disabled.", L"DotNetMon", MB_OK | MB_ICONINFORMATION);
            return 0;
        }
    }

    g_shutdownEvent = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    if (!g_shutdownEvent) return 1;

    WNDCLASSEXW wc = {};
    wc.cbSize = sizeof(WNDCLASSEXW);
    wc.lpfnWndProc = WndProc;
    wc.hInstance = hInstance;
    wc.lpszClassName = L"DotNetMonClass";
    
    if (!RegisterClassExW(&wc)) {
        CloseHandle(g_shutdownEvent);
        return 1;
    }

    g_hwnd = CreateWindowExW(
        0,
        L"DotNetMonClass",
        L"DotNetMon",
        WS_OVERLAPPEDWINDOW,
        CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT,
        nullptr, nullptr, hInstance, nullptr
    );

    if (!g_hwnd) {
        CloseHandle(g_shutdownEvent);
        return 1;
    }

    InitTrayIcon(g_hwnd, hInstance);

    g_monitorThread = CreateThread(nullptr, 0, MonitorThreadProc, nullptr, 0, nullptr);
    if (!g_monitorThread) {
        RemoveTrayIcon();
        DestroyWindow(g_hwnd);
        CloseHandle(g_shutdownEvent);
        return 1;
    }

    MSG msg;
    while (GetMessageW(&msg, nullptr, 0, 0)) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }

    SetEvent(g_shutdownEvent);
    WaitForSingleObject(g_monitorThread, INFINITE);
    CloseHandle(g_monitorThread);
    CloseHandle(g_shutdownEvent);
    RemoveTrayIcon();

    return (int)msg.wParam;
}
