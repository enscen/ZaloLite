#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <windowsx.h>
#include <shellapi.h>
#include <shlobj.h>
#include <tlhelp32.h>
#include <wrl.h>
#include <string>
#include <vector>
#include <fstream>
#include <sstream>
#include <algorithm>
#include <psapi.h>
#include <dwmapi.h>
#include <gdiplus.h>

#include "WebView2.h"
#include "WebView2EnvironmentOptions.h"
#include "resource.h"

#pragma comment(lib, "user32.lib")
#pragma comment(lib, "gdi32.lib")
#pragma comment(lib, "shell32.lib")
#pragma comment(lib, "advapi32.lib")
#pragma comment(lib, "ole32.lib")
#pragma comment(lib, "shlwapi.lib")
#pragma comment(lib, "psapi.lib")
#pragma comment(lib, "dwmapi.lib")
#pragma comment(lib, "gdiplus.lib")

using namespace Microsoft::WRL;

// Constants
const wchar_t* CLASS_NAME = L"ZaloLite_MainWindowClass";
const wchar_t* WINDOW_TITLE = L"Zalo";
const wchar_t* AUTOSTART_REG_KEY = L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
const wchar_t* AUTOSTART_VAL_NAME = L"ZaloLite";
const int TAB_BAR_HEIGHT = 38;

// Account Representation
struct Account {
    std::wstring id;
    std::wstring displayTitle;
    std::wstring rawTitle;
    std::wstring unreadBadge;
    ComPtr<ICoreWebView2Controller> controller;
    ComPtr<ICoreWebView2> webView;
    ComPtr<ICoreWebView2_19> webView19;
};

// Global state
HINSTANCE g_hInstance = NULL;
HWND g_hWnd = NULL;
NOTIFYICONDATAW g_nid = {};
bool g_bForceQuit = false;
bool g_bBalloonShown = false;
UINT_PTR g_trimTimerId = 1;

std::vector<Account> g_accounts;
int g_activeAccount = 0;

// Tab hit-testing & UI state
struct TabHitArea {
    RECT tabRect;
    RECT closeRect;
};
std::vector<TabHitArea> g_tabHitAreas;
RECT g_plusBtnRect = { 0, 0, 0, 0 };
RECT g_btnMinRect = { 0, 0, 0, 0 };
RECT g_btnMaxRect = { 0, 0, 0, 0 };
RECT g_btnCloseRect = { 0, 0, 0, 0 };

int g_hoveredTabIndex = -1;
int g_hoveredCloseIndex = -1;
bool g_hoveredPlusBtn = false;

enum WinBtnHover {
    BTN_NONE = 0,
    BTN_MIN,
    BTN_MAX,
    BTN_CLOSE
};
WinBtnHover g_hoveredWinBtn = BTN_NONE;
bool g_trackingMouse = false;

// Forward Declarations
void InitAccountWebView(HWND hWnd, size_t accIndex);
void SwitchToAccount(HWND hWnd, int accIndex);
void AddNewAccount(HWND hWnd);
void CloseAccount(HWND hWnd, int accIndex);
void SaveAccounts();
void LoadAccounts();


// Helper: Load embedded text/script resource
std::wstring LoadResourceString(int resourceId) {
    HRSRC hRes = FindResourceW(GetModuleHandleW(NULL), MAKEINTRESOURCEW(resourceId), MAKEINTRESOURCEW(10));
    if (!hRes) return L"";
    HGLOBAL hData = LoadResource(GetModuleHandleW(NULL), hRes);
    if (!hData) return L"";
    DWORD size = SizeofResource(GetModuleHandleW(NULL), hRes);
    const char* data = (const char*)LockResource(hData);
    if (!data || size == 0) return L"";
    int wlen = MultiByteToWideChar(CP_UTF8, 0, data, size, NULL, 0);
    if (wlen <= 0) return L"";
    std::wstring result(wlen, 0);
    MultiByteToWideChar(CP_UTF8, 0, data, size, &result[0], wlen);
    return result;
}

// Helper: Trim working set of our process and all descendant processes
void TrimWorkingSet() {
    EmptyWorkingSet(GetCurrentProcess());

    DWORD currentPid = GetCurrentProcessId();
    std::vector<DWORD> pids;
    pids.push_back(currentPid);

    HANDLE hSnapshot = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (hSnapshot != INVALID_HANDLE_VALUE) {
        PROCESSENTRY32W pe = { sizeof(PROCESSENTRY32W) };
        std::vector<PROCESSENTRY32W> allProcs;
        if (Process32FirstW(hSnapshot, &pe)) {
            do {
                allProcs.push_back(pe);
            } while (Process32NextW(hSnapshot, &pe));
        }
        CloseHandle(hSnapshot);

        bool added = true;
        while (added) {
            added = false;
            for (const auto& proc : allProcs) {
                bool parentInList = false;
                for (DWORD pid : pids) {
                    if (proc.th32ParentProcessID == pid) {
                        parentInList = true;
                        break;
                    }
                }
                if (parentInList) {
                    bool alreadyHas = false;
                    for (DWORD pid : pids) {
                        if (proc.th32ProcessID == pid) {
                            alreadyHas = true;
                            break;
                        }
                    }
                    if (!alreadyHas) {
                        pids.push_back(proc.th32ProcessID);
                        added = true;
                    }
                }
            }
        }

        for (DWORD pid : pids) {
            if (pid != currentPid) {
                HANDLE hChild = OpenProcess(PROCESS_SET_QUOTA | PROCESS_QUERY_INFORMATION, FALSE, pid);
                if (hChild) {
                    EmptyWorkingSet(hChild);
                    CloseHandle(hChild);
                }
            }
        }
    }
}

// Helper: Perform aggressive memory cleanup
void AggressiveMemoryCleanup() {
    for (auto& acc : g_accounts) {
        if (acc.webView) {
            acc.webView->ExecuteScript(L"if (window.gc) { window.gc(); }", nullptr);
        }
        if (acc.webView19) {
            acc.webView19->put_MemoryUsageTargetLevel(COREWEBVIEW2_MEMORY_USAGE_TARGET_LEVEL_LOW);
        }
    }
    TrimWorkingSet();
}

// Helper: Check if AutoStart with Windows is enabled
bool IsAutoStartEnabled() {
    HKEY hKey;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, AUTOSTART_REG_KEY, 0, KEY_READ, &hKey) == ERROR_SUCCESS) {
        DWORD type = 0;
        DWORD size = 0;
        LONG res = RegQueryValueExW(hKey, AUTOSTART_VAL_NAME, NULL, &type, NULL, &size);
        RegCloseKey(hKey);
        return (res == ERROR_SUCCESS && size > 0);
    }
    return false;
}

// Helper: Enable/Disable AutoStart with Windows
void SetAutoStart(bool enable) {
    HKEY hKey;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, AUTOSTART_REG_KEY, 0, KEY_SET_VALUE, &hKey) == ERROR_SUCCESS) {
        if (enable) {
            wchar_t path[MAX_PATH];
            GetModuleFileNameW(NULL, path, MAX_PATH);
            std::wstring quotedPath = L"\"";
            quotedPath += path;
            quotedPath += L"\"";
            RegSetValueExW(hKey, AUTOSTART_VAL_NAME, 0, REG_SZ,
                (const BYTE*)quotedPath.c_str(), (DWORD)((quotedPath.length() + 1) * sizeof(wchar_t)));
        } else {
            RegDeleteValueW(hKey, AUTOSTART_VAL_NAME);
        }
        RegCloseKey(hKey);
    }
}

// Get root data folder: %LOCALAPPDATA%\ZaloLite
std::wstring GetRootDataDirectory() {
    wchar_t localAppData[MAX_PATH];
    if (SUCCEEDED(SHGetFolderPathW(NULL, CSIDL_LOCAL_APPDATA, NULL, 0, localAppData))) {
        std::wstring dir = localAppData;
        dir += L"\\ZaloLite";
        CreateDirectoryW(dir.c_str(), NULL);
        return dir;
    }
    return L"";
}

// Get user data folder for a specific account ID
std::wstring GetAccountDataDirectory(const std::wstring& id) {
    std::wstring root = GetRootDataDirectory();
    if (root.empty()) return L"";

    if (id == L"default") {
        std::wstring dir = root + L"\\Data";
        CreateDirectoryW(dir.c_str(), NULL);
        return dir;
    }

    std::wstring profRoot = root + L"\\Profiles";
    CreateDirectoryW(profRoot.c_str(), NULL);
    std::wstring dir = profRoot + L"\\" + id;
    CreateDirectoryW(dir.c_str(), NULL);
    return dir;
}

void CleanTitle(std::wstring& title) {
    const std::wstring pfx = L"Zalo - ";
    if (title.rfind(pfx, 0) == 0) {
        title = title.substr(pfx.length());
    }
    const std::wstring sfx = L" - Zalo";
    if (title.length() >= sfx.length() && title.compare(title.length() - sfx.length(), sfx.length(), sfx) == 0) {
        title = title.substr(0, title.length() - sfx.length());
    }
    while (!title.empty() && (title.front() == L' ' || title.front() == L'\t')) title.erase(0, 1);
    while (!title.empty() && (title.back() == L' ' || title.back() == L'\t')) title.pop_back();
}

std::string WideToUtf8(const std::wstring& wstr) {
    if (wstr.empty()) return "";
    int size = WideCharToMultiByte(CP_UTF8, 0, wstr.data(), (int)wstr.size(), NULL, 0, NULL, NULL);
    std::string str(size, 0);
    WideCharToMultiByte(CP_UTF8, 0, wstr.data(), (int)wstr.size(), &str[0], size, NULL, NULL);
    return str;
}

std::wstring Utf8ToWide(const std::string& str) {
    if (str.empty()) return L"";
    int size = MultiByteToWideChar(CP_UTF8, 0, str.data(), (int)str.size(), NULL, 0);
    std::wstring wstr(size, 0);
    MultiByteToWideChar(CP_UTF8, 0, str.data(), (int)str.size(), &wstr[0], size);
    return wstr;
}

// Save accounts list
void SaveAccounts() {
    std::wstring path = GetRootDataDirectory() + L"\\accounts.txt";
    std::ofstream f(path, std::ios::binary);
    if (f.is_open()) {
        for (const auto& acc : g_accounts) {
            std::string line = WideToUtf8(acc.id) + "|" + WideToUtf8(acc.displayTitle) + "\r\n";
            f.write(line.data(), line.size());
        }
        f.close();
    }
}

// Load accounts list
void LoadAccounts() {
    g_accounts.clear();
    std::wstring path = GetRootDataDirectory() + L"\\accounts.txt";
    std::ifstream f(path, std::ios::binary);
    if (f.is_open()) {
        std::string line;
        while (std::getline(f, line)) {
            while (!line.empty() && (line.back() == '\r' || line.back() == '\n')) line.pop_back();
            size_t sep = line.find('|');
            if (sep != std::string::npos) {
                Account acc;
                acc.id = Utf8ToWide(line.substr(0, sep));
                acc.displayTitle = Utf8ToWide(line.substr(sep + 1));
                if (!acc.id.empty()) {
                    g_accounts.push_back(acc);
                }
            }
        }
        f.close();
    }

    if (g_accounts.empty()) {
        Account acc;
        acc.id = L"default";
        acc.displayTitle = L"T\u00E0i kho\u1EA3n 1";
        g_accounts.push_back(acc);
        SaveAccounts();
    }
}

void SaveActiveAccountIndex() {
    std::wstring path = GetRootDataDirectory() + L"\\active_account.txt";
    std::ofstream f(path);
    if (f.is_open()) {
        f << g_activeAccount << "\n";
        f.close();
    }
}

void LoadActiveAccountIndex() {
    std::wstring path = GetRootDataDirectory() + L"\\active_account.txt";
    std::ifstream f(path);
    if (f.is_open()) {
        int idx = 0;
        if (f >> idx) {
            if (idx >= 0 && idx < (int)g_accounts.size()) {
                g_activeAccount = idx;
            }
        }
        f.close();
    }
}

// System Tray Setup
void SetupTrayIcon(HWND hWnd) {
    ZeroMemory(&g_nid, sizeof(g_nid));
    g_nid.cbSize = sizeof(NOTIFYICONDATAW);
    g_nid.hWnd = hWnd;
    g_nid.uID = 1;
    g_nid.uFlags = NIF_MESSAGE | NIF_ICON | NIF_TIP;
    g_nid.uCallbackMessage = WM_TRAYICON;
    g_nid.hIcon = (HICON)LoadImageW(g_hInstance, MAKEINTRESOURCEW(IDI_APP_ICON), IMAGE_ICON,
                                  GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON), LR_DEFAULTCOLOR);
    if (!g_nid.hIcon) {
        g_nid.hIcon = LoadIcon(NULL, IDI_APPLICATION);
    }
    wcscpy_s(g_nid.szTip, L"Zalo Lite");
    Shell_NotifyIconW(NIM_ADD, &g_nid);
}

void RemoveTrayIcon() {
    Shell_NotifyIconW(NIM_DELETE, &g_nid);
}

void ShowTrayContextMenu(HWND hWnd) {
    POINT pt;
    GetCursorPos(&pt);

    HMENU hMenu = CreatePopupMenu();
    InsertMenuW(hMenu, -1, MF_BYPOSITION | MF_STRING, ID_TRAY_OPEN, L"Mở Zalo");
    InsertMenuW(hMenu, -1, MF_BYPOSITION | MF_SEPARATOR, 0, NULL);

    for (size_t i = 0; i < g_accounts.size(); ++i) {
        UINT flags = MF_BYPOSITION | MF_STRING;
        if ((int)i == g_activeAccount) flags |= MF_CHECKED;
        std::wstring accLabel = g_accounts[i].unreadBadge.empty()
            ? g_accounts[i].displayTitle
            : (g_accounts[i].unreadBadge + L" " + g_accounts[i].displayTitle);
        InsertMenuW(hMenu, -1, flags, ID_TRAY_ACCOUNT_BASE + (UINT)i, accLabel.c_str());
    }
    InsertMenuW(hMenu, -1, MF_BYPOSITION | MF_STRING, ID_TRAY_ADD_ACCOUNT, L"➕ Mở thêm tài khoản mới");
    InsertMenuW(hMenu, -1, MF_BYPOSITION | MF_SEPARATOR, 0, NULL);

    InsertMenuW(hMenu, -1, MF_BYPOSITION | MF_STRING, ID_TRAY_SYNC, L"🔄 Đồng bộ tin nhắn từ điện thoại (Ctrl+S)");
    InsertMenuW(hMenu, -1, MF_BYPOSITION | MF_STRING, ID_TRAY_RELOAD, L"Tải lại trang (F5)");
    InsertMenuW(hMenu, -1, MF_BYPOSITION | MF_STRING, ID_TRAY_DEVTOOLS, L"Công cụ phát triển (DevTools)");
    InsertMenuW(hMenu, -1, MF_BYPOSITION | MF_SEPARATOR, 0, NULL);

    UINT autoStartFlags = MF_BYPOSITION | MF_STRING;
    if (IsAutoStartEnabled()) {
        autoStartFlags |= MF_CHECKED;
    }
    InsertMenuW(hMenu, -1, autoStartFlags, ID_TRAY_AUTOSTART, L"Khởi động cùng Windows");
    InsertMenuW(hMenu, -1, MF_BYPOSITION | MF_SEPARATOR, 0, NULL);
    InsertMenuW(hMenu, -1, MF_BYPOSITION | MF_STRING, ID_TRAY_EXIT, L"Thoát Zalo");

    SetMenuDefaultItem(hMenu, ID_TRAY_OPEN, FALSE);
    SetForegroundWindow(hWnd);
    TrackPopupMenu(hMenu, TPM_RIGHTBUTTON | TPM_NOANIMATION, pt.x, pt.y, 0, hWnd, NULL);
    PostMessageW(hWnd, WM_NULL, 0, 0);
    DestroyMenu(hMenu);
}

// Initialize WebView2 for an account
void InitAccountWebView(HWND hWnd, size_t accIndex) {
    if (accIndex >= g_accounts.size()) return;
    std::wstring userDataFolder = GetAccountDataDirectory(g_accounts[accIndex].id);

    auto options = Make<CoreWebView2EnvironmentOptions>();
    // Safe memory saving flags without breaking media/photos/rasterization
    options->put_AdditionalBrowserArguments(
        L"--remote-debugging-port=9222 "
        L"--enable-features=MemorySaverMode "
        L"--js-flags=\"--expose-gc\""
    );

    CreateCoreWebView2EnvironmentWithOptions(
        nullptr,
        userDataFolder.empty() ? nullptr : userDataFolder.c_str(),
        options.Get(),
        Callback<ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler>(
            [hWnd, accIndex](HRESULT result, ICoreWebView2Environment* env) -> HRESULT {
                if (FAILED(result) || !env) {
                    wchar_t msg[256];
                    swprintf_s(msg, L"Không thể khởi tạo WebView2 Environment cho tài khoản (0x%08X).", result);
                    MessageBoxW(hWnd, msg, L"Lỗi Zalo Lite", MB_ICONERROR | MB_OK);
                    return result;
                }

                env->CreateCoreWebView2Controller(hWnd,
                    Callback<ICoreWebView2CreateCoreWebView2ControllerCompletedHandler>(
                        [hWnd, env, accIndex](HRESULT result, ICoreWebView2Controller* controller) -> HRESULT {
                            if (FAILED(result) || !controller || accIndex >= g_accounts.size()) {
                                return result;
                            }

                            auto& acc = g_accounts[accIndex];
                            acc.controller = controller;
                            acc.controller->get_CoreWebView2(&acc.webView);
                            acc.webView.As(&acc.webView19);

                            // Initial bounds
                            RECT bounds;
                            GetClientRect(hWnd, &bounds);
                            RECT webBounds = { 0, TAB_BAR_HEIGHT, bounds.right, bounds.bottom };
                            acc.controller->put_Bounds(webBounds);
                            acc.controller->put_IsVisible((int)accIndex == g_activeAccount ? TRUE : FALSE);

                            // Settings
                            ComPtr<ICoreWebView2Settings> settings;
                            acc.webView->get_Settings(&settings);
                            if (settings) {
                                settings->put_IsScriptEnabled(TRUE);
                                settings->put_AreDefaultScriptDialogsEnabled(TRUE);
                                settings->put_IsWebMessageEnabled(TRUE);
                                settings->put_AreDevToolsEnabled(TRUE);
                                settings->put_IsStatusBarEnabled(FALSE);
                                settings->put_AreDefaultContextMenusEnabled(TRUE);
                            }

                            if (acc.webView19) {
                                acc.webView19->put_MemoryUsageTargetLevel(COREWEBVIEW2_MEMORY_USAGE_TARGET_LEVEL_LOW);
                            }

                            EventRegistrationToken permToken;
                            acc.webView->add_PermissionRequested(
                                Callback<ICoreWebView2PermissionRequestedEventHandler>(
                                    [](ICoreWebView2* sender, ICoreWebView2PermissionRequestedEventArgs* args) -> HRESULT {
                                        COREWEBVIEW2_PERMISSION_KIND kind;
                                        args->get_PermissionKind(&kind);
                                        if (kind == COREWEBVIEW2_PERMISSION_KIND_NOTIFICATIONS ||
                                            kind == COREWEBVIEW2_PERMISSION_KIND_MICROPHONE ||
                                            kind == COREWEBVIEW2_PERMISSION_KIND_CAMERA ||
                                            kind == COREWEBVIEW2_PERMISSION_KIND_CLIPBOARD_READ) {
                                            args->put_State(COREWEBVIEW2_PERMISSION_STATE_ALLOW);
                                        }
                                        return S_OK;
                                    }).Get(), &permToken);

                            EventRegistrationToken newWinToken;
                            acc.webView->add_NewWindowRequested(
                                Callback<ICoreWebView2NewWindowRequestedEventHandler>(
                                    [](ICoreWebView2* sender, ICoreWebView2NewWindowRequestedEventArgs* args) -> HRESULT {
                                        LPWSTR uri = nullptr;
                                        args->get_Uri(&uri);
                                        if (uri) {
                                            if (_wcsnicmp(uri, L"http://", 7) == 0 ||
                                                _wcsnicmp(uri, L"https://", 8) == 0) {
                                                bool isZalo = (wcsstr(uri, L"zalo.me") != nullptr ||
                                                               wcsstr(uri, L"zaloapp.com") != nullptr ||
                                                               wcsstr(uri, L"zalopay.vn") != nullptr ||
                                                               wcsstr(uri, L"zadn.vn") != nullptr ||
                                                               wcsstr(uri, L"zdn.vn") != nullptr);
                                                if (!isZalo) {
                                                    ShellExecuteW(NULL, L"open", uri, NULL, NULL, SW_SHOWNORMAL);
                                                    args->put_Handled(TRUE);
                                                }
                                            } else {
                                                // Suppress rogue about:blank or unknown protocol popups
                                                args->put_Handled(TRUE);
                                            }
                                            CoTaskMemFree(uri);
                                        }
                                        return S_OK;
                                    }).Get(), &newWinToken);

                            EventRegistrationToken titleToken;
                            acc.webView->add_DocumentTitleChanged(
                                Callback<ICoreWebView2DocumentTitleChangedEventHandler>(
                                    [hWnd, accIndex](ICoreWebView2* sender, IUnknown* args) -> HRESULT {
                                        if (accIndex >= g_accounts.size()) return S_OK;
                                        LPWSTR title = nullptr;
                                        sender->get_DocumentTitle(&title);
                                        if (title) {
                                            auto& currentAcc = g_accounts[accIndex];
                                            currentAcc.rawTitle = title;
                                            std::wstring wtitle = title;

                                            if (!wtitle.empty() && wtitle[0] == L'(') {
                                                size_t closeParen = wtitle.find(L')');
                                                if (closeParen != std::wstring::npos) {
                                                    currentAcc.unreadBadge = wtitle.substr(0, closeParen + 1);
                                                    currentAcc.displayTitle = wtitle.substr(closeParen + 1);
                                                } else {
                                                    currentAcc.unreadBadge = L"";
                                                    currentAcc.displayTitle = wtitle;
                                                }
                                            } else {
                                                currentAcc.unreadBadge = L"";
                                                currentAcc.displayTitle = wtitle;
                                            }

                                            CleanTitle(currentAcc.displayTitle);
                                            if (currentAcc.displayTitle.empty() ||
                                                currentAcc.displayTitle == L"Zalo" ||
                                                currentAcc.displayTitle == L"Zalo Web") {
                                                currentAcc.displayTitle = L"T\u00E0i kho\u1EA3n " + std::to_wstring(accIndex + 1);
                                            }

                                            if ((int)accIndex == g_activeAccount) {
                                                SetWindowTextW(hWnd, title);
                                            }

                                            if (!currentAcc.unreadBadge.empty() && GetForegroundWindow() != hWnd) {
                                                FLASHWINFO fwi = { sizeof(fwi) };
                                                fwi.hwnd = hWnd;
                                                fwi.dwFlags = FLASHW_TRAY | FLASHW_TIMERNOFG;
                                                fwi.uCount = 3;
                                                fwi.dwTimeout = 0;
                                                FlashWindowEx(&fwi);
                                            }

                                            RECT tabRc = { 0, 0, 3000, TAB_BAR_HEIGHT };
                                            InvalidateRect(hWnd, &tabRc, FALSE);

                                            CoTaskMemFree(title);
                                        }
                                        return S_OK;
                                    }).Get(), &titleToken);

                            acc.webView->AddScriptToExecuteOnDocumentCreated(
                                L"setInterval(() => { if (window.gc) { window.gc(); } }, 30000);",
                                nullptr
                            );

                            // Script 1: Anti-Seen & Anti-Typing network interceptor
                            acc.webView->AddScriptToExecuteOnDocumentCreated(
                                LR"raw(
(function() {
    const getSetting = (k, def) => localStorage.getItem(k) !== null ? localStorage.getItem(k) === 'true' : def;

    // Hook fetch an toan, khong lam hong upload anh
    const _origFetch = window.fetch;
    window.fetch = function(input, init) {
        const url = (typeof input === 'string') ? input : (input && input.url ? input.url : '');
        if (getSetting('zl_antiseen', true) && (url.includes('/mark-seen') || url.includes('/update-seen'))) {
            return new Response(JSON.stringify({ error_code: 0, data: {} }), { status: 200, headers: { 'Content-Type': 'application/json' } });
        }
        if (getSetting('zl_antityping', true) && url.includes('chat/typing')) {
            return new Response(JSON.stringify({ error_code: 0, data: {} }), { status: 200, headers: { 'Content-Type': 'application/json' } });
        }
        return _origFetch.apply(this, arguments);
    };

    // Hook XHR giu nguyen prototype & upload stream
    const _origXhrOpen = XMLHttpRequest.prototype.open;
    const _origXhrSend = XMLHttpRequest.prototype.send;
    XMLHttpRequest.prototype.open = function(method, url) {
        this._zl_u = (typeof url === 'string') ? url : '';
        return _origXhrOpen.apply(this, arguments);
    };
    XMLHttpRequest.prototype.send = function() {
        if (getSetting('zl_antiseen', true) && this._zl_u && (this._zl_u.includes('/mark-seen') || this._zl_u.includes('/update-seen'))) return;
        if (getSetting('zl_antityping', true) && this._zl_u && this._zl_u.includes('chat/typing')) return;
        return _origXhrSend.apply(this, arguments);
    };

    // Hook truc tiep WebSocket.prototype.send - khong ghi de constructor de tranh mat hang so WebSocket.OPEN
    if (window.WebSocket && window.WebSocket.prototype) {
        const _origWsSend = window.WebSocket.prototype.send;
        window.WebSocket.prototype.send = function(data) {
            if (typeof data === 'string' && getSetting('zl_antityping', true) && data.includes('"typing"')) {
                return;
            }
            return _origWsSend.apply(this, arguments);
        };
    }
})();
)raw",
                                nullptr
                            );

                            // Script 2: Anti-Revoke & Persistent Message Cache via .message-frame
                            acc.webView->AddScriptToExecuteOnDocumentCreated(
                                LR"raw(
(function() {
    const getSetting = (k, def) => localStorage.getItem(k) !== null ? localStorage.getItem(k) === 'true' : def;
    function getStore() {
        try { return JSON.parse(localStorage.getItem('zl_saved_msgs') || '{}'); } catch(e) { return {}; }
    }
    function saveStore(st) {
        try { localStorage.setItem('zl_saved_msgs', JSON.stringify(st)); } catch(e) {}
    }

    // Chuyen doi ma bieu tuong cam xuc Zalo thanh emoji that
    function parseZaloEmojis(text) {
        if (!text) return '';
        const map = {
            '/-strong': '\uD83D\uDC4D',
            '/-heart': '\u2764\uFE0F',
            '/-break': '\uD83D\uDC94',
            '/-rose': '\uD83C\uDF39',
            '/-fade': '\uD83E\uDD40',
            '/-thanks': '\uD83D\uDE4F',
            '/-coffee': '\u2615',
            '/-cake': '\uD83C\uDF82',
            '/-beer': '\uD83C\uDF7A',
            '/-bome': '\uD83D\uDCA3',
            ':-((': '\uD83D\uDE2D',
            ':-h': '\uD83D\uDE21',
            ':>': '\uD83D\uDE06',
            ':o': '\uD83D\uDE2E',
            ':O': '\uD83D\uDE2E',
            ':-(': '\uD83D\uDE1E',
            ':)': '\uD83D\uDE42',
            ':-)': '\uD83D\uDE42',
            ':(': '\uD83D\uDE41',
            ':D': '\uD83D\uDE00',
            ':-D': '\uD83D\uDE00',
            ';)': '\uD83D\uDE09',
            ';-)': '\uD83D\uDE09',
            ':-*': '\uD83D\uDE18',
            ':P': '\uD83D\uDE1B',
            ':-P': '\uD83D\uDE1B',
            ':-/': '\uD83D\uDE15',
            'B-)': '\uD83D\uDE0E',
            '(y)': '\uD83D\uDC4D',
            '(heart)': '\u2764\uFE0F',
            '(star)': '\u2B50'
        };
        let res = text;
        const sortedKeys = Object.keys(map).sort((a, b) => b.length - a.length);
        for (const k of sortedKeys) {
            res = res.split(k).join(map[k]);
        }
        return res;
    }
)raw"
LR"raw(
    // Quet frame tin nhan chuan xac theo .message-frame
    function scanFrames() {
        if (!getSetting('zl_antirevoke', true)) return;
        const store = getStore();
        let changed = false;

        document.querySelectorAll('.message-frame').forEach(frame => {
            if (!frame.id) return;
            const isUndo = !!frame.querySelector('.undo-message');

            if (!isUndo) {
                const clone = frame.cloneNode(true);
                clone.querySelectorAll('[id*="tk_"], [class*="reaction"], [class*="time"], .zl-auto-revoked').forEach(el => el.remove());
                let text = (clone.innerText || '').trim();

                if (text.length > 0 && !text.includes('thu hồi') && store[frame.id] !== text) {
                    store[frame.id] = text;
                    changed = true;
                }
            } else {
                let orig = store[frame.id];
                if (!orig) {
                    const num = frame.id.replace('message-frame_', '');
                    for (const [k, v] of Object.entries(store)) {
                        if (k.includes(num)) { orig = v; break; }
                    }
                }

                if (orig && !frame.querySelector('.zl-auto-revoked')) {
                    const cleanOrig = orig.replace(/(\s*(\/-strong|\/-heart|:>|:o|:-\(\(|:-h|\uD83D\uDC4D|\u2764\uFE0F|\uD83D\uDE06|\uD83D\uDE2E|\uD83D\uDE2D|\uD83D\uDE21)){3,}/g, '').trim();
                    const parsed = parseZaloEmojis(cleanOrig);
                    const box = document.createElement('div');
                    box.className = 'zl-auto-revoked';
                    box.style.cssText = 'margin-top:4px;padding-top:4px;border-top:1px dashed rgba(0,0,0,0.1);';
                    box.innerHTML = '<div class="zl-lock-btn" title="Nh\u00E1y chu\u1ED9t 1 l\u1EA7n \u0111\u1EC3 xem tin thu h\u1ED3i" style="display:inline-flex;align-items:center;gap:5px;cursor:pointer;padding:3px 8px;border-radius:4px;background:rgba(0,104,255,0.08);color:#0068ff;font-size:12px;font-weight:600;user-select:none;"><svg width="14" height="14" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="2.5" stroke-linecap="round" stroke-linejoin="round" style="flex-shrink:0;"><rect x="3" y="11" width="18" height="11" rx="2" ry="2"></rect><path d="M7 11V7a5 5 0 0 1 10 0v4"></path></svg><span style="font-size:11px;">Xem tin</span></div><div class="zl-reveal-content" title="Nh\u00E1y \u0111\u00FAp \u0111\u1EC3 \u0111\u00F3ng" style="display:none;margin-top:6px;padding:6px 10px;background:rgba(0,0,0,0.04);border-radius:6px;font-size:13px;border-left:3px solid #0068ff;"><div style="display:flex;justify-content:space-between;align-items:center;margin-bottom:3px;user-select:none;"><span style="font-size:10px;color:#64748b;font-weight:600;">\u0110\u00C3 THU H\u1ED2I:</span><button class="zl-copy-btn" style="background:#0068ff;color:#fff;border:none;border-radius:3px;padding:2px 8px;font-size:11px;cursor:pointer;">Copy</button></div><div class="zl-text-body" style="color:inherit;user-select:text;-webkit-user-select:text;cursor:text;word-break:break-word;line-height:1.4;">' + parsed + '</div></div>';
                    
                    const lockBtn = box.querySelector('.zl-lock-btn');
                    const content = box.querySelector('.zl-reveal-content');
                    const copyBtn = box.querySelector('.zl-copy-btn');

                    // Nhay chuot 1 lan mo tin thu hoi
                    lockBtn.onclick = (e) => {
                        e.stopPropagation();
                        content.style.display = content.style.display === 'none' ? 'block' : 'none';
                    };

                    // Nhay dup tat phan doc tin thu hoi
                    content.ondblclick = (e) => {
                        e.stopPropagation();
                        content.style.display = 'none';
                    };

                    // Copy noi dung tin nhan
                    copyBtn.onclick = (e) => {
                        e.stopPropagation();
                        navigator.clipboard.writeText(parsed).then(() => {
                            copyBtn.innerText = 'Đã copy!';
                            setTimeout(() => { copyBtn.innerText = 'Copy'; }, 2000);
                        });
                    };

                    frame.appendChild(box);
                }
            }
        });

        if (changed) saveStore(store);
    }

    function init() {
        scanFrames();
        const targetNode = document.body || document.documentElement;
        if (targetNode) {
            const obs = new MutationObserver(scanFrames);
            obs.observe(targetNode, { childList: true, subtree: true, characterData: true });
        }
        setInterval(scanFrames, 600);
    }

    if (document.readyState === 'loading') {
        document.addEventListener('DOMContentLoaded', init);
    } else {
        init();
    }

    // Xu ly nhan giu (Long-press) & double click
    function handleAction(target, isDbl) {
        const frame = target.closest('.message-frame');
        if (!frame) return;

        const isUndo = !!frame.querySelector('.undo-message');
        if (isUndo) {
            const content = frame.querySelector('.zl-reveal-content');
            if (content) {
                if (isDbl) {
                    content.style.display = 'none';
                } else {
                    content.style.display = 'block';
                }
            }
        } else {
            if (isDbl && getSetting('zl_tempedit', true)) {
                const current = (frame.innerText || '').trim();
                const n = prompt('✏️ Sửa tin nhắn tạm thời trên giao diện (Offline):', current);
                if (n !== null) {
                    const textNode = frame.querySelector('.text, [class*="content"]') || frame;
                    textNode.innerText = n;
                }
            }
        }
    }

    let pressTimer = null;
    let startX = 0, startY = 0;
    let downTarget = null;

    window.addEventListener('mousedown', (e) => {
        if (e.button !== 0) return;
        startX = e.clientX;
        startY = e.clientY;
        downTarget = e.target;
        clearTimeout(pressTimer);
        pressTimer = setTimeout(() => {
            if (downTarget) handleAction(downTarget, false);
            downTarget = null;
        }, 350);
    }, true);

    window.addEventListener('mousemove', (e) => {
        if (Math.hypot(e.clientX - startX, e.clientY - startY) > 15) {
            clearTimeout(pressTimer);
            downTarget = null;
        }
    }, true);

    window.addEventListener('mouseup', () => {
        clearTimeout(pressTimer);
        downTarget = null;
    }, true);

    window.addEventListener('dblclick', (e) => {
        handleAction(e.target, true);
    }, true);
})();
)raw",
                                nullptr
                            );

                                                                                    // Script 3: Custom Ringtone, Sync, Banner Purge & zBusiness Pro Suite (Embedded RCDATA)
                            static std::wstring s_zbizJs = LoadResourceString(IDR_ZBIZ_JS);
                            if (!s_zbizJs.empty()) {
                                acc.webView->AddScriptToExecuteOnDocumentCreated(s_zbizJs.c_str(), nullptr);
                            }

                            acc.webView->Navigate(L"https://chat.zalo.me/");
                            return S_OK;
                        }).Get());
                return S_OK;
            }).Get());
}

// Switch active account tab
void SwitchToAccount(HWND hWnd, int accIndex) {
    if (accIndex < 0 || accIndex >= (int)g_accounts.size()) return;
    if (accIndex == g_activeAccount) return;

    if (g_activeAccount >= 0 && g_activeAccount < (int)g_accounts.size()) {
        if (g_accounts[g_activeAccount].controller) {
            g_accounts[g_activeAccount].controller->put_IsVisible(FALSE);
        }
    }

    g_activeAccount = accIndex;
    SaveActiveAccountIndex();

    auto& acc = g_accounts[g_activeAccount];
    if (acc.controller) {
        RECT bounds;
        GetClientRect(hWnd, &bounds);
        RECT webBounds = { 0, TAB_BAR_HEIGHT, bounds.right, bounds.bottom };
        acc.controller->put_Bounds(webBounds);
        acc.controller->put_IsVisible(TRUE);
    } else {
        InitAccountWebView(hWnd, g_activeAccount);
    }

    if (!acc.rawTitle.empty()) {
        SetWindowTextW(hWnd, acc.rawTitle.c_str());
    } else {
        SetWindowTextW(hWnd, acc.displayTitle.c_str());
    }

    RECT tabRc = { 0, 0, 3000, TAB_BAR_HEIGHT };
    InvalidateRect(hWnd, &tabRc, FALSE);
}

// Add a new account
void AddNewAccount(HWND hWnd) {
    if (g_activeAccount >= 0 && g_activeAccount < (int)g_accounts.size()) {
        if (g_accounts[g_activeAccount].controller) {
            g_accounts[g_activeAccount].controller->put_IsVisible(FALSE);
        }
    }

    Account acc;
    acc.id = L"acc_" + std::to_wstring(GetTickCount64());
    acc.displayTitle = L"T\u00E0i kho\u1EA3n " + std::to_wstring(g_accounts.size() + 1);
    g_accounts.push_back(acc);
    SaveAccounts();

    g_activeAccount = (int)g_accounts.size() - 1;
    InitAccountWebView(hWnd, g_activeAccount);

    RECT tabRc = { 0, 0, 3000, TAB_BAR_HEIGHT };
    InvalidateRect(hWnd, &tabRc, FALSE);
}

// Close an account
void CloseAccount(HWND hWnd, int accIndex) {
    if (accIndex < 0 || accIndex >= (int)g_accounts.size()) return;
    if (g_accounts.size() <= 1) {
        MessageBoxW(hWnd, L"Bạn không thể đóng tài khoản duy nhất đang mở.", L"Zalo Lite", MB_ICONINFORMATION | MB_OK);
        return;
    }

    int res = MessageBoxW(hWnd, L"Bạn có chắc muốn đóng tài khoản này không?\n(Dữ liệu đăng nhập vẫn được lưu cho lần sau)",
        L"Đóng tài khoản", MB_YESNO | MB_ICONQUESTION);
    if (res != IDYES) return;

    if (g_accounts[accIndex].controller) {
        g_accounts[accIndex].controller->Close();
        g_accounts[accIndex].controller = nullptr;
        g_accounts[accIndex].webView = nullptr;
        g_accounts[accIndex].webView19 = nullptr;
    }

    g_accounts.erase(g_accounts.begin() + accIndex);
    SaveAccounts();

    if (g_activeAccount >= (int)g_accounts.size()) {
        g_activeAccount = (int)g_accounts.size() - 1;
    }

    if (g_accounts[g_activeAccount].controller) {
        RECT bounds;
        GetClientRect(hWnd, &bounds);
        RECT webBounds = { 0, TAB_BAR_HEIGHT, bounds.right, bounds.bottom };
        g_accounts[g_activeAccount].controller->put_Bounds(webBounds);
        g_accounts[g_activeAccount].controller->put_IsVisible(TRUE);
    } else {
        InitAccountWebView(hWnd, g_activeAccount);
    }

    RECT tabRc = { 0, 0, 3000, TAB_BAR_HEIGHT };
    InvalidateRect(hWnd, &tabRc, FALSE);
}

// Helper to draw anti-aliased rounded rectangle with GDI+
void AddGdiplusRoundedRect(Gdiplus::GraphicsPath& path, Gdiplus::RectF rect, float r) {
    float d = r * 2.0f;
    path.AddArc(rect.X, rect.Y, d, d, 180, 90);
    path.AddArc(rect.GetRight() - d, rect.Y, d, d, 270, 90);
    path.AddArc(rect.GetRight() - d, rect.GetBottom() - d, d, d, 0, 90);
    path.AddArc(rect.X, rect.GetBottom() - d, d, d, 90, 90);
    path.CloseFigure();
}

// Draw modern Unified Titlebar & Tab Bar with double buffering
void DrawTabBar(HDC hdc, const RECT& rcClient) {
    HDC memDC = CreateCompatibleDC(hdc);
    HBITMAP memBm = CreateCompatibleBitmap(hdc, rcClient.right, TAB_BAR_HEIGHT);
    HGDIOBJ oldBm = SelectObject(memDC, memBm);

    Gdiplus::Graphics g(memDC);
    g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);

    // Titlebar Background: Official Zalo Blue (#0068FF) - merges seamlessly with the sidebar!
    HBRUSH bgBrush = CreateSolidBrush(RGB(0, 104, 255));
    RECT barRc = { 0, 0, rcClient.right, TAB_BAR_HEIGHT };
    FillRect(memDC, &barRc, bgBrush);
    DeleteObject(bgBrush);

    HFONT hFontNormal = CreateFontW(14, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
        DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
        DEFAULT_PITCH | FF_DONTCARE, L"Segoe UI");
    HFONT hFontBold = CreateFontW(14, 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE,
        DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
        DEFAULT_PITCH | FF_DONTCARE, L"Segoe UI");
    HFONT hFontWinBtns = CreateFontW(14, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
        DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
        DEFAULT_PITCH | FF_DONTCARE, L"Segoe UI Symbol");

    SetBkMode(memDC, TRANSPARENT);

    g_tabHitAreas.clear();

    // Window controls on the right (138px total)
    int winControlsWidth = 138;
    g_btnMinRect = { rcClient.right - 138, 0, rcClient.right - 92, TAB_BAR_HEIGHT };
    g_btnMaxRect = { rcClient.right - 92, 0, rcClient.right - 46, TAB_BAR_HEIGHT };
    g_btnCloseRect = { rcClient.right - 46, 0, rcClient.right, TAB_BAR_HEIGHT };

    // Calculate maximum available space for tabs
    int totalAvailableWidth = rcClient.right - winControlsWidth - 50;
    int tabCount = (int)g_accounts.size();
    int tabW = 180;
    if (tabCount > 0 && (tabW * tabCount) > totalAvailableWidth) {
        tabW = totalAvailableWidth / tabCount;
        if (tabW < 90) tabW = 90;
    }

    int curX = 8;
    for (int i = 0; i < tabCount; ++i) {
        bool isActive = (i == g_activeAccount);
        bool isHovered = (i == g_hoveredTabIndex);

        RECT tabRc = { curX, 5, curX + tabW, TAB_BAR_HEIGHT - 5 };
        TabHitArea hit;
        hit.tabRect = tabRc;
        hit.closeRect = { 0, 0, 0, 0 };

        Gdiplus::GraphicsPath tabPath;
        Gdiplus::RectF tabRectF((float)curX, 5.0f, (float)tabW, (float)(TAB_BAR_HEIGHT - 10));
        AddGdiplusRoundedRect(tabPath, tabRectF, 7.0f);

        if (isActive) {
            // Active tab: Crisp White card with soft border
            Gdiplus::SolidBrush tabBrush(Gdiplus::Color(255, 255, 255, 255));
            g.FillPath(&tabBrush, &tabPath);
        } else {
            // Inactive tab: Translucent white pill
            Gdiplus::Color col = isHovered ? Gdiplus::Color(90, 255, 255, 255) : Gdiplus::Color(50, 255, 255, 255);
            Gdiplus::SolidBrush tabBrush(col);
            g.FillPath(&tabBrush, &tabPath);
        }

        // Draw Text
        HGDIOBJ oldFont = SelectObject(memDC, isActive ? hFontBold : hFontNormal);
        SetTextColor(memDC, isActive ? RGB(0, 104, 255) : RGB(255, 255, 255));

        std::wstring label = g_accounts[i].unreadBadge.empty()
            ? g_accounts[i].displayTitle
            : (g_accounts[i].unreadBadge + L" " + g_accounts[i].displayTitle);

        int textMarginRight = (tabCount > 1) ? 26 : 10;
        RECT txtRc = { curX + 12, 5, curX + tabW - textMarginRight, TAB_BAR_HEIGHT - 5 };
        DrawTextW(memDC, label.c_str(), -1, &txtRc, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);

        // Draw close button if more than 1 tab
        if (tabCount > 1) {
            RECT closeRc = { curX + tabW - 24, 10, curX + tabW - 6, 28 };
            hit.closeRect = closeRc;

            if (g_hoveredCloseIndex == i) {
                Gdiplus::GraphicsPath closePath;
                AddGdiplusRoundedRect(closePath, Gdiplus::RectF((float)closeRc.left, (float)closeRc.top, 18.0f, 18.0f), 5.0f);
                Gdiplus::SolidBrush closeHovBrush(Gdiplus::Color(255, 235, 55, 55));
                g.FillPath(&closeHovBrush, &closePath);
                SetTextColor(memDC, RGB(255, 255, 255));
            } else {
                SetTextColor(memDC, isActive ? RGB(0, 104, 255) : RGB(230, 245, 255));
            }
            DrawTextW(memDC, L"\u2715", -1, &closeRc, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        }

        g_tabHitAreas.push_back(hit);
        SelectObject(memDC, oldFont);
        curX += tabW + 4;
    }

    // Plus (+) Button for opening new account
    g_plusBtnRect = { curX + 3, 5, curX + 31, TAB_BAR_HEIGHT - 5 };
    Gdiplus::GraphicsPath plusPath;
    AddGdiplusRoundedRect(plusPath, Gdiplus::RectF((float)g_plusBtnRect.left, (float)g_plusBtnRect.top, 28.0f, 28.0f), 7.0f);
    Gdiplus::SolidBrush plusBrush(g_hoveredPlusBtn ? Gdiplus::Color(90, 255, 255, 255) : Gdiplus::Color(50, 255, 255, 255));
    g.FillPath(&plusBrush, &plusPath);

    SelectObject(memDC, hFontBold);
    SetTextColor(memDC, RGB(255, 255, 255));
    DrawTextW(memDC, L"+", -1, &g_plusBtnRect, DT_CENTER | DT_VCENTER | DT_SINGLELINE);

    // Draw Window Control Buttons on the far right
    // Minimize Button
    if (g_hoveredWinBtn == BTN_MIN) {
        HBRUSH btnHovBrush = CreateSolidBrush(RGB(0, 85, 215));
        FillRect(memDC, &g_btnMinRect, btnHovBrush);
        DeleteObject(btnHovBrush);
    }
    SelectObject(memDC, hFontWinBtns);
    SetTextColor(memDC, RGB(255, 255, 255));
    DrawTextW(memDC, L"\u2014", -1, &g_btnMinRect, DT_CENTER | DT_VCENTER | DT_SINGLELINE);

    // Maximize / Restore Button
    if (g_hoveredWinBtn == BTN_MAX) {
        HBRUSH btnHovBrush = CreateSolidBrush(RGB(0, 85, 215));
        FillRect(memDC, &g_btnMaxRect, btnHovBrush);
        DeleteObject(btnHovBrush);
    }
    bool isMax = IsZoomed(g_hWnd);
    DrawTextW(memDC, isMax ? L"\u2750" : L"\u25A1", -1, &g_btnMaxRect, DT_CENTER | DT_VCENTER | DT_SINGLELINE);

    // Close Button
    if (g_hoveredWinBtn == BTN_CLOSE) {
        HBRUSH closeBrush = CreateSolidBrush(RGB(232, 17, 35));
        FillRect(memDC, &g_btnCloseRect, closeBrush);
        DeleteObject(closeBrush);
    }
    DrawTextW(memDC, L"\u2715", -1, &g_btnCloseRect, DT_CENTER | DT_VCENTER | DT_SINGLELINE);

    DeleteObject(hFontNormal);
    DeleteObject(hFontBold);
    DeleteObject(hFontWinBtns);

    // Blit to screen
    BitBlt(hdc, 0, 0, rcClient.right, TAB_BAR_HEIGHT, memDC, 0, 0, SRCCOPY);
    SelectObject(memDC, oldBm);
    DeleteObject(memBm);
    DeleteDC(memDC);
}

// Window Procedure
LRESULT CALLBACK WndProc(HWND hWnd, UINT message, WPARAM wParam, LPARAM lParam) {
    switch (message) {
    case WM_NCCALCSIZE: {
        if (wParam == TRUE) {
            if (IsZoomed(hWnd)) {
                NCCALCSIZE_PARAMS* pParams = (NCCALCSIZE_PARAMS*)lParam;
                HMONITOR hMon = MonitorFromWindow(hWnd, MONITOR_DEFAULTTONEAREST);
                MONITORINFO mi = { sizeof(mi) };
                if (GetMonitorInfoW(hMon, &mi)) {
                    pParams->rgrc[0] = mi.rcWork;
                }
            }
            return 0; // Seamless borderless titlebar, client area covers full top
        }
        break;
    }

    case WM_NCHITTEST: {
        POINT pt = { GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam) };
        RECT rcWindow;
        GetWindowRect(hWnd, &rcWindow);

        // Check resize borders if not zoomed
        const int BORDER_SIZE = 7;
        if (!IsZoomed(hWnd)) {
            if (pt.y < rcWindow.top + BORDER_SIZE) {
                if (pt.x < rcWindow.left + BORDER_SIZE) return HTTOPLEFT;
                if (pt.x > rcWindow.right - BORDER_SIZE) return HTTOPRIGHT;
                return HTTOP;
            }
            if (pt.y > rcWindow.bottom - BORDER_SIZE) {
                if (pt.x < rcWindow.left + BORDER_SIZE) return HTBOTTOMLEFT;
                if (pt.x > rcWindow.right - BORDER_SIZE) return HTBOTTOMRIGHT;
                return HTBOTTOM;
            }
            if (pt.x < rcWindow.left + BORDER_SIZE) return HTLEFT;
            if (pt.x > rcWindow.right - BORDER_SIZE) return HTRIGHT;
        }

        POINT ptClient = pt;
        ScreenToClient(hWnd, &ptClient);

        if (ptClient.y < TAB_BAR_HEIGHT) {
            RECT rcClient;
            GetClientRect(hWnd, &rcClient);

            // Window control buttons area
            if (ptClient.x >= rcClient.right - 138) {
                return HTCLIENT;
            }

            // Tabs hit testing
            for (const auto& hit : g_tabHitAreas) {
                if (PtInRect(&hit.tabRect, ptClient)) {
                    return HTCLIENT;
                }
            }

            // Plus button
            if (PtInRect(&g_plusBtnRect, ptClient)) {
                return HTCLIENT;
            }

            // Empty space on the title bar -> Drag window / Double-click to maximize!
            return HTCAPTION;
        }
        return HTCLIENT;
    }

    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC hdc = BeginPaint(hWnd, &ps);
        RECT rcClient;
        GetClientRect(hWnd, &rcClient);
        DrawTabBar(hdc, rcClient);
        EndPaint(hWnd, &ps);
        return 0;
    }

    case WM_ERASEBKGND:
        return 1;

    case WM_MOUSEMOVE: {
        int x = GET_X_LPARAM(lParam);
        int y = GET_Y_LPARAM(lParam);

        if (!g_trackingMouse) {
            TRACKMOUSEEVENT tme = { sizeof(tme), TME_LEAVE, hWnd, 0 };
            TrackMouseEvent(&tme);
            g_trackingMouse = true;
        }

        int newHoveredTab = -1;
        int newHoveredClose = -1;
        bool newHoveredPlus = false;
        WinBtnHover newWinBtn = BTN_NONE;

        if (y < TAB_BAR_HEIGHT) {
            RECT rcClient;
            GetClientRect(hWnd, &rcClient);

            if (PtInRect(&g_btnCloseRect, POINT{ x, y })) {
                newWinBtn = BTN_CLOSE;
            } else if (PtInRect(&g_btnMaxRect, POINT{ x, y })) {
                newWinBtn = BTN_MAX;
            } else if (PtInRect(&g_btnMinRect, POINT{ x, y })) {
                newWinBtn = BTN_MIN;
            } else {
                for (size_t i = 0; i < g_tabHitAreas.size(); ++i) {
                    if (PtInRect(&g_tabHitAreas[i].closeRect, POINT{ x, y })) {
                        newHoveredClose = (int)i;
                        newHoveredTab = (int)i;
                        break;
                    } else if (PtInRect(&g_tabHitAreas[i].tabRect, POINT{ x, y })) {
                        newHoveredTab = (int)i;
                        break;
                    }
                }
                if (newHoveredTab == -1 && PtInRect(&g_plusBtnRect, POINT{ x, y })) {
                    newHoveredPlus = true;
                }
            }
        }

        if (newHoveredTab != g_hoveredTabIndex ||
            newHoveredClose != g_hoveredCloseIndex ||
            newHoveredPlus != g_hoveredPlusBtn ||
            newWinBtn != g_hoveredWinBtn) {
            g_hoveredTabIndex = newHoveredTab;
            g_hoveredCloseIndex = newHoveredClose;
            g_hoveredPlusBtn = newHoveredPlus;
            g_hoveredWinBtn = newWinBtn;
            RECT tabRc = { 0, 0, 3000, TAB_BAR_HEIGHT };
            InvalidateRect(hWnd, &tabRc, FALSE);
        }
        return 0;
    }

    case WM_MOUSELEAVE: {
        g_trackingMouse = false;
        if (g_hoveredTabIndex != -1 || g_hoveredCloseIndex != -1 || g_hoveredPlusBtn || g_hoveredWinBtn != BTN_NONE) {
            g_hoveredTabIndex = -1;
            g_hoveredCloseIndex = -1;
            g_hoveredPlusBtn = false;
            g_hoveredWinBtn = BTN_NONE;
            RECT tabRc = { 0, 0, 3000, TAB_BAR_HEIGHT };
            InvalidateRect(hWnd, &tabRc, FALSE);
        }
        return 0;
    }

    case WM_LBUTTONDOWN: {
        int x = GET_X_LPARAM(lParam);
        int y = GET_Y_LPARAM(lParam);

        if (y < TAB_BAR_HEIGHT) {
            if (PtInRect(&g_btnCloseRect, POINT{ x, y })) {
                SendMessage(hWnd, WM_CLOSE, 0, 0);
                return 0;
            }
            if (PtInRect(&g_btnMaxRect, POINT{ x, y })) {
                if (IsZoomed(hWnd)) ShowWindow(hWnd, SW_RESTORE);
                else ShowWindow(hWnd, SW_MAXIMIZE);
                return 0;
            }
            if (PtInRect(&g_btnMinRect, POINT{ x, y })) {
                ShowWindow(hWnd, SW_MINIMIZE);
                return 0;
            }
            for (size_t i = 0; i < g_tabHitAreas.size(); ++i) {
                if (PtInRect(&g_tabHitAreas[i].closeRect, POINT{ x, y })) {
                    CloseAccount(hWnd, (int)i);
                    return 0;
                } else if (PtInRect(&g_tabHitAreas[i].tabRect, POINT{ x, y })) {
                    SwitchToAccount(hWnd, (int)i);
                    return 0;
                }
            }
            if (PtInRect(&g_plusBtnRect, POINT{ x, y })) {
                AddNewAccount(hWnd);
                return 0;
            }
        }
        return 0;
    }

    case WM_ACTIVATE:
        if (LOWORD(wParam) == WA_INACTIVE) {
            AggressiveMemoryCleanup();
        }
        return 0;

    case WM_TIMER:
        if (wParam == g_trimTimerId) {
            AggressiveMemoryCleanup();
        }
        return 0;

    case WM_SIZE: {
        if (wParam == SIZE_MINIMIZED) {
            for (auto& acc : g_accounts) {
                if (acc.controller) acc.controller->put_IsVisible(FALSE);
            }
            AggressiveMemoryCleanup();
        } else {
            RECT bounds;
            GetClientRect(hWnd, &bounds);
            RECT webBounds = { 0, TAB_BAR_HEIGHT, bounds.right, bounds.bottom };
            for (size_t i = 0; i < g_accounts.size(); ++i) {
                if (g_accounts[i].controller) {
                    if ((int)i == g_activeAccount) {
                        g_accounts[i].controller->put_IsVisible(TRUE);
                        g_accounts[i].controller->put_Bounds(webBounds);
                    } else {
                        g_accounts[i].controller->put_IsVisible(FALSE);
                    }
                }
            }
            RECT tabRc = { 0, 0, bounds.right, TAB_BAR_HEIGHT };
            InvalidateRect(hWnd, &tabRc, FALSE);
        }
        return 0;
    }

    case WM_CLOSE:
        if (g_bForceQuit) {
            DestroyWindow(hWnd);
        } else {
            ShowWindow(hWnd, SW_HIDE);
            for (auto& acc : g_accounts) {
                if (acc.controller) acc.controller->put_IsVisible(FALSE);
            }
            AggressiveMemoryCleanup();
            if (!g_bBalloonShown) {
                g_bBalloonShown = true;
                g_nid.uFlags |= NIF_INFO;
                wcscpy_s(g_nid.szInfo, L"Zalo vẫn đang chạy ngầm trên khay hệ thống để nhận tin nhắn và cuộc gọi.");
                wcscpy_s(g_nid.szInfoTitle, L"Zalo Lite");
                g_nid.dwInfoFlags = NIIF_INFO;
                Shell_NotifyIconW(NIM_MODIFY, &g_nid);
                g_nid.uFlags &= ~NIF_INFO;
            }
        }
        return 0;

    case WM_DESTROY:
        KillTimer(hWnd, g_trimTimerId);
        RemoveTrayIcon();
        PostQuitMessage(0);
        return 0;

    case WM_ACTIVATE_INSTANCE:
        if (IsIconic(hWnd)) {
            ShowWindow(hWnd, SW_RESTORE);
        } else {
            ShowWindow(hWnd, SW_SHOW);
        }
        if (g_activeAccount >= 0 && g_activeAccount < (int)g_accounts.size()) {
            if (g_accounts[g_activeAccount].controller) {
                g_accounts[g_activeAccount].controller->put_IsVisible(TRUE);
            }
        }
        SetForegroundWindow(hWnd);
        return 0;

    case WM_TRAYICON:
        if (lParam == WM_LBUTTONUP) {
            if (IsWindowVisible(hWnd) && GetForegroundWindow() == hWnd) {
                ShowWindow(hWnd, SW_HIDE);
                for (auto& acc : g_accounts) {
                    if (acc.controller) acc.controller->put_IsVisible(FALSE);
                }
                AggressiveMemoryCleanup();
            } else {
                ShowWindow(hWnd, SW_SHOW);
                if (IsIconic(hWnd)) ShowWindow(hWnd, SW_RESTORE);
                if (g_activeAccount >= 0 && g_activeAccount < (int)g_accounts.size()) {
                    if (g_accounts[g_activeAccount].controller) {
                        g_accounts[g_activeAccount].controller->put_IsVisible(TRUE);
                    }
                }
                SetForegroundWindow(hWnd);
            }
        } else if (lParam == WM_RBUTTONUP) {
            ShowTrayContextMenu(hWnd);
        } else if (lParam == NIN_BALLOONUSERCLICK) {
            ShowWindow(hWnd, SW_SHOW);
            if (g_activeAccount >= 0 && g_activeAccount < (int)g_accounts.size()) {
                if (g_accounts[g_activeAccount].controller) {
                    g_accounts[g_activeAccount].controller->put_IsVisible(TRUE);
                }
            }
            SetForegroundWindow(hWnd);
        }
        return 0;

    case WM_COMMAND: {
        int wmId = LOWORD(wParam);

        if (wmId >= ID_TRAY_ACCOUNT_BASE && wmId < ID_TRAY_ACCOUNT_BASE + (int)g_accounts.size()) {
            int targetIdx = wmId - ID_TRAY_ACCOUNT_BASE;
            ShowWindow(hWnd, SW_SHOW);
            if (IsIconic(hWnd)) ShowWindow(hWnd, SW_RESTORE);
            SwitchToAccount(hWnd, targetIdx);
            SetForegroundWindow(hWnd);
            return 0;
        }

        switch (wmId) {
        case ID_TRAY_OPEN:
            ShowWindow(hWnd, SW_SHOW);
            if (IsIconic(hWnd)) ShowWindow(hWnd, SW_RESTORE);
            if (g_activeAccount >= 0 && g_activeAccount < (int)g_accounts.size()) {
                if (g_accounts[g_activeAccount].controller) {
                    g_accounts[g_activeAccount].controller->put_IsVisible(TRUE);
                }
            }
            SetForegroundWindow(hWnd);
            break;
        case ID_TRAY_ADD_ACCOUNT:
            ShowWindow(hWnd, SW_SHOW);
            if (IsIconic(hWnd)) ShowWindow(hWnd, SW_RESTORE);
            AddNewAccount(hWnd);
            SetForegroundWindow(hWnd);
            break;
        case ID_TRAY_SYNC:
            ShowWindow(hWnd, SW_SHOW);
            if (IsIconic(hWnd)) ShowWindow(hWnd, SW_RESTORE);
            if (g_activeAccount >= 0 && g_activeAccount < (int)g_accounts.size()) {
                if (g_accounts[g_activeAccount].controller) {
                    g_accounts[g_activeAccount].controller->put_IsVisible(TRUE);
                }
                if (g_accounts[g_activeAccount].webView) {
                    g_accounts[g_activeAccount].webView->ExecuteScript(L"if (window.__triggerZaloSync) { window.__triggerZaloSync(); }", nullptr);
                }
            }
            SetForegroundWindow(hWnd);
            break;
        case ID_TRAY_RELOAD:
            if (g_activeAccount >= 0 && g_activeAccount < (int)g_accounts.size()) {
                if (g_accounts[g_activeAccount].webView) g_accounts[g_activeAccount].webView->Reload();
            }
            break;
        case ID_TRAY_DEVTOOLS:
            if (g_activeAccount >= 0 && g_activeAccount < (int)g_accounts.size()) {
                if (g_accounts[g_activeAccount].webView) g_accounts[g_activeAccount].webView->OpenDevToolsWindow();
            }
            break;
        case ID_TRAY_AUTOSTART:
            SetAutoStart(!IsAutoStartEnabled());
            break;
        case ID_TRAY_EXIT:
            g_bForceQuit = true;
            DestroyWindow(hWnd);
            break;
        default:
            return DefWindowProcW(hWnd, message, wParam, lParam);
        }
        return 0;
    }

    case WM_KEYDOWN:
        if (wParam == 'S' && (GetKeyState(VK_CONTROL) & 0x8000)) {
            if (g_activeAccount >= 0 && g_activeAccount < (int)g_accounts.size()) {
                if (g_accounts[g_activeAccount].webView) {
                    g_accounts[g_activeAccount].webView->ExecuteScript(L"if (window.__triggerZaloSync) { window.__triggerZaloSync(); }", nullptr);
                }
            }
            return 0;
        }
        if (wParam == 'T' && (GetKeyState(VK_CONTROL) & 0x8000)) {
            AddNewAccount(hWnd);
            return 0;
        }
        if (wParam == 'W' && (GetKeyState(VK_CONTROL) & 0x8000)) {
            CloseAccount(hWnd, g_activeAccount);
            return 0;
        }
        if (wParam == VK_F5) {
            if (g_activeAccount >= 0 && g_activeAccount < (int)g_accounts.size()) {
                if (g_accounts[g_activeAccount].webView) g_accounts[g_activeAccount].webView->Reload();
            }
            return 0;
        }
        if (wParam == VK_F12) {
            if (g_activeAccount >= 0 && g_activeAccount < (int)g_accounts.size()) {
                if (g_accounts[g_activeAccount].webView) g_accounts[g_activeAccount].webView->OpenDevToolsWindow();
            }
            return 0;
        }
        break;
    }

    return DefWindowProcW(hWnd, message, wParam, lParam);
}

int WINAPI WinMain(HINSTANCE hInstance, HINSTANCE hPrevInstance, LPSTR lpCmdLine, int nCmdShow) {
    g_hInstance = hInstance;

    // Initialize OLE / COM for WebView2 and Drag & Drop
    OleInitialize(NULL);

    // Initialize GDI+
    Gdiplus::GdiplusStartupInput gdiplusStartupInput;
    ULONG_PTR gdiplusToken = 0;
    Gdiplus::GdiplusStartup(&gdiplusToken, &gdiplusStartupInput, NULL);

    // Single-instance enforcement
    HANDLE hMutex = CreateMutexW(NULL, TRUE, L"Local\\ZaloLite_SingleInstance_Mutex_v1");
    if (GetLastError() == ERROR_ALREADY_EXISTS) {
        HWND hExisting = FindWindowW(CLASS_NAME, NULL);
        if (hExisting) {
            PostMessageW(hExisting, WM_ACTIVATE_INSTANCE, 0, 0);
        }
        if (hMutex) CloseHandle(hMutex);
        OleUninitialize();
        return 0;
    }

    // High-DPI Awareness
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);

    // Register Window Class
    WNDCLASSEXW wcex = {};
    wcex.cbSize = sizeof(WNDCLASSEXW);
    wcex.style = CS_HREDRAW | CS_VREDRAW;
    wcex.lpfnWndProc = WndProc;
    wcex.hInstance = hInstance;
    wcex.hIcon = (HICON)LoadImageW(hInstance, MAKEINTRESOURCEW(IDI_APP_ICON), IMAGE_ICON, 0, 0, LR_DEFAULTSIZE | LR_SHARED);
    wcex.hCursor = LoadCursor(NULL, IDC_ARROW);
    wcex.hbrBackground = (HBRUSH)(COLOR_WINDOW + 1);
    wcex.lpszClassName = CLASS_NAME;
    wcex.hIconSm = (HICON)LoadImageW(hInstance, MAKEINTRESOURCEW(IDI_APP_ICON), IMAGE_ICON,
                                    GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON), LR_DEFAULTCOLOR);

    if (!RegisterClassExW(&wcex)) {
        OleUninitialize();
        return 0;
    }

    // Center window on screen
    int screenWidth = GetSystemMetrics(SM_CXSCREEN);
    int screenHeight = GetSystemMetrics(SM_CYSCREEN);
    int winWidth = 1200;
    int winHeight = 820;
    int posX = (screenWidth - winWidth) / 2;
    int posY = (screenHeight - winHeight) / 2;
    if (posX < 0) posX = CW_USEDEFAULT;
    if (posY < 0) posY = CW_USEDEFAULT;

    HWND hWnd = CreateWindowExW(
        0,
        CLASS_NAME,
        WINDOW_TITLE,
        WS_OVERLAPPEDWINDOW,
        posX, posY, winWidth, winHeight,
        NULL, NULL, hInstance, NULL
    );

    if (!hWnd) {
        OleUninitialize();
        return 0;
    }

    g_hWnd = hWnd;

    // Extend DWM frame into client area for shadow and seamless titlebar
    MARGINS margins = { 0, 0, 1, 0 };
    DwmExtendFrameIntoClientArea(hWnd, &margins);
    SetWindowPos(hWnd, NULL, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_FRAMECHANGED);

    SetupTrayIcon(hWnd);

    // Load saved accounts
    LoadAccounts();
    LoadActiveAccountIndex();

    // Timer every 20 seconds for memory trim
    SetTimer(hWnd, g_trimTimerId, 20000, NULL);

    // Initialize first active WebView account
    InitAccountWebView(hWnd, g_activeAccount);

    ShowWindow(hWnd, nCmdShow);
    UpdateWindow(hWnd);

    // Message loop
    MSG msg;
    while (GetMessageW(&msg, NULL, 0, 0)) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }

    if (hMutex) {
        CloseHandle(hMutex);
    }

    Gdiplus::GdiplusShutdown(gdiplusToken);
    OleUninitialize();

    return (int)msg.wParam;
}
