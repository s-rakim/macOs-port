// Mac Island, standalone: runs the island of "Mac Island & Dock" (caliberda,
// GPL-3.0) without Windhawk. This file stands in for Windhawk: the island's
// settings come from the "island" section of the shared config.json (the
// dock's file, so both share one set of settings), with the mod's defaults
// and the values Windhawk had as the base; the island's saved values live in
// the registry; the program's start and end run the island's tool-mod entry
// points.
//
// Copyright (C) 2026. Released under the GNU General Public License v3.

#include <windows.h>
#include <shellapi.h>
#include <shlobj.h>
#include <knownfolders.h>

#include <atomic>
#include <cstdio>
#include <cwchar>
#include <map>
#include <string>
#include <vector>

#include "../shim/windhawk_api.h"

// The island's entry points (in mac-island-dock.wh.cpp).
BOOL WhTool_ModInit();
void WhTool_ModUninit();
void WhTool_ModSettingsChanged();
void OpenIslandSettingsFromPanel();
extern HANDLE g_toolModProcessMutex;

struct ShimKV {
    const wchar_t* key;
    const wchar_t* value;
};
struct ShimStoredValue {
    const wchar_t* name;
    int kind;  // 1 int, 2 string
    int intValue;
    const wchar_t* stringValue;
};
#include "defaults.inc"
#include "seed.inc"

namespace {

constexpr wchar_t kStorageKey[] = L"Software\\MacIslandDock\\LocalStorage";
constexpr wchar_t kHostClass[] = L"MacIslandDock.IslandHost";
constexpr wchar_t kInstanceMutex[] = L"Local\\MacIslandDock.Island";

std::wstring g_configPath;   // the shared config.json
std::wstring g_localDir;     // %LOCALAPPDATA%\MacIslandDock
std::wstring g_storageDir;   // ...\storage (Wh_GetModStoragePath)
std::wstring g_logPath;
std::atomic<bool> g_logEnabled{false};
SRWLOCK g_logLock = SRWLOCK_INIT;

SRWLOCK g_settingsLock = SRWLOCK_INIT;
std::map<std::wstring, std::wstring> g_settings;
// The dock's theme ("appearance" in config.json), which the island follows
// until a theme is picked in the island itself (see ThemeOverride).
std::wstring g_appearance;
HWND g_hostWnd;
bool g_islandStarted;

std::wstring KnownFolder(REFKNOWNFOLDERID id) {
    PWSTR path = nullptr;
    std::wstring result;
    if (SUCCEEDED(SHGetKnownFolderPath(id, KF_FLAG_CREATE, nullptr, &path))) {
        result = path;
    }
    CoTaskMemFree(path);
    return result;
}

// ---------------------------------------------------------------------------
// A small JSON reader: enough for config.json (objects, arrays, strings,
// numbers, true/false/null), flattening the "island" object the way Windhawk
// names settings ("key", "group.key", "key[i]").

struct JsonReader {
    const std::wstring& s;
    size_t i = 0;
    bool ok = true;

    explicit JsonReader(const std::wstring& text) : s(text) {}

    void Space() {
        while (i < s.size() && iswspace(s[i])) {
            i++;
        }
    }
    bool Eat(wchar_t c) {
        Space();
        if (i < s.size() && s[i] == c) {
            i++;
            return true;
        }
        return false;
    }
    std::wstring String() {
        std::wstring out;
        if (!Eat(L'"')) {
            ok = false;
            return out;
        }
        while (i < s.size() && s[i] != L'"') {
            wchar_t c = s[i++];
            if (c == L'\\' && i < s.size()) {
                wchar_t e = s[i++];
                switch (e) {
                    case L'n': out += L'\n'; break;
                    case L't': out += L'\t'; break;
                    case L'r': out += L'\r'; break;
                    case L'b': out += L'\b'; break;
                    case L'f': out += L'\f'; break;
                    case L'u':
                        if (i + 4 <= s.size()) {
                            out += (wchar_t)wcstoul(s.substr(i, 4).c_str(), nullptr, 16);
                            i += 4;
                        }
                        break;
                    default: out += e; break;
                }
            } else {
                out += c;
            }
        }
        if (i < s.size()) {
            i++;
        } else {
            ok = false;
        }
        return out;
    }
    // Reads a value; adds it (flattened under `prefix`) when `out` is set.
    void Value(const std::wstring& prefix,
               std::map<std::wstring, std::wstring>* out) {
        Space();
        if (i >= s.size()) {
            ok = false;
            return;
        }
        wchar_t c = s[i];
        if (c == L'{') {
            i++;
            if (Eat(L'}')) {
                return;
            }
            do {
                std::wstring key = String();
                if (!ok || !Eat(L':')) {
                    ok = false;
                    return;
                }
                Value(prefix.empty() ? key : prefix + L"." + key, out);
                if (!ok) {
                    return;
                }
            } while (Eat(L','));
            if (!Eat(L'}')) {
                ok = false;
            }
        } else if (c == L'[') {
            i++;
            if (Eat(L']')) {
                return;
            }
            int index = 0;
            do {
                Value(prefix + L"[" + std::to_wstring(index++) + L"]", out);
                if (!ok) {
                    return;
                }
            } while (Eat(L','));
            if (!Eat(L']')) {
                ok = false;
            }
        } else if (c == L'"') {
            std::wstring v = String();
            if (out) {
                (*out)[prefix] = v;
            }
        } else {
            size_t start = i;
            while (i < s.size() && !wcschr(L",}] \t\r\n", s[i])) {
                i++;
            }
            std::wstring v = s.substr(start, i - start);
            if (v == L"true") {
                v = L"1";
            } else if (v == L"false" || v == L"null") {
                v = L"0";
            } else if (v.find(L'.') != std::wstring::npos) {
                v = std::to_wstring((long long)_wtof(v.c_str()));
            }
            if (out) {
                (*out)[prefix] = v;
            }
        }
    }
};

std::wstring ReadUtf8File(const std::wstring& path) {
    HANDLE file = CreateFileW(path.c_str(), GENERIC_READ,
                              FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                              nullptr, OPEN_EXISTING, 0, nullptr);
    if (file == INVALID_HANDLE_VALUE) {
        return {};
    }
    std::string bytes;
    LARGE_INTEGER size{};
    if (GetFileSizeEx(file, &size) && size.QuadPart > 0 && size.QuadPart < (64 << 20)) {
        bytes.resize((size_t)size.QuadPart);
        DWORD read = 0;
        if (!ReadFile(file, bytes.data(), (DWORD)bytes.size(), &read, nullptr)) {
            read = 0;
        }
        bytes.resize(read);
    }
    CloseHandle(file);
    if (bytes.size() >= 3 && (unsigned char)bytes[0] == 0xEF) {
        bytes.erase(0, 3);
    }
    int chars = MultiByteToWideChar(CP_UTF8, 0, bytes.data(), (int)bytes.size(), nullptr, 0);
    std::wstring text(chars, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, bytes.data(), (int)bytes.size(), text.data(), chars);
    return text;
}

// ---------------------------------------------------------------------------
// Windhawk's copy of the mod, taken over once: its settings are kept in
// HKCU\Software\MacIslandDock\WindhawkSettings (read under config.json's
// "island" section), and its saved values become ours (see SeedStorage). So
// the island starts where the mod left off, and Windhawk can then go.

constexpr wchar_t kWindhawkSettingsKey[] =
    L"SOFTWARE\\Windhawk\\Engine\\Mods\\mac-island-dock\\Settings";
constexpr wchar_t kWindhawkStorageKey[] =
    L"SOFTWARE\\Windhawk\\Engine\\ModsWritable\\mac-island-dock\\LocalStorage";
constexpr wchar_t kImportedKey[] = L"Software\\MacIslandDock\\WindhawkSettings";

void ImportWindhawkSettings() {
    HKEY existing = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, kImportedKey, 0, KEY_READ, &existing) ==
        ERROR_SUCCESS) {
        RegCloseKey(existing);
        return;
    }
    HKEY dest = nullptr;
    if (RegCreateKeyExW(HKEY_CURRENT_USER, kImportedKey, 0, nullptr, 0, KEY_WRITE, nullptr,
                        &dest, nullptr) != ERROR_SUCCESS) {
        return;
    }
    HKEY src = nullptr;
    if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, kWindhawkSettingsKey, 0,
                      KEY_READ | KEY_WOW64_64KEY, &src) == ERROR_SUCCESS) {
        for (DWORD i = 0;; i++) {
            WCHAR name[512];
            DWORD nameChars = ARRAYSIZE(name);
            BYTE data[8192];
            DWORD type = 0, size = sizeof(data) - sizeof(WCHAR);
            LONG r = RegEnumValueW(src, i, name, &nameChars, nullptr, &type, data, &size);
            if (r == ERROR_NO_MORE_ITEMS) {
                break;
            }
            if (r != ERROR_SUCCESS) {
                continue;
            }
            std::wstring value;
            if (type == REG_DWORD && size == sizeof(DWORD)) {
                value = std::to_wstring((int)*(DWORD*)data);
            } else if (type == REG_SZ || type == REG_EXPAND_SZ) {
                data[size] = 0;
                data[size + 1] = 0;
                value = (const wchar_t*)data;
            } else {
                continue;
            }
            RegSetValueExW(dest, name, 0, REG_SZ, (const BYTE*)value.c_str(),
                           (DWORD)((value.size() + 1) * sizeof(WCHAR)));
        }
        RegCloseKey(src);
    }
    RegCloseKey(dest);
}

void ReadImportedSettings(std::map<std::wstring, std::wstring>* settings) {
    HKEY key = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, kImportedKey, 0, KEY_READ, &key) != ERROR_SUCCESS) {
        return;
    }
    for (DWORD i = 0;; i++) {
        WCHAR name[512];
        DWORD nameChars = ARRAYSIZE(name);
        WCHAR data[4096];
        DWORD type = 0, size = sizeof(data) - sizeof(WCHAR);
        LONG r = RegEnumValueW(key, i, name, &nameChars, nullptr, &type, (BYTE*)data, &size);
        if (r == ERROR_NO_MORE_ITEMS) {
            break;
        }
        if (r == ERROR_SUCCESS && type == REG_SZ) {
            data[size / sizeof(WCHAR)] = L'\0';
            (*settings)[name] = data;
        }
    }
    RegCloseKey(key);
}

// The island's settings: the mod's defaults, then what Windhawk had (built in,
// then taken over at the first start), then the "island" section of
// config.json.
std::map<std::wstring, std::wstring> ReadSettings(std::wstring* appearance) {
    std::map<std::wstring, std::wstring> settings;
    for (const ShimKV& kv : kIslandDefaults) {
        settings[kv.key] = kv.value;
    }
    for (const ShimKV& kv : kSeedSettings) {
        if (kv.key) {
            settings[kv.key] = kv.value;
        }
    }
    ReadImportedSettings(&settings);
    std::wstring text = ReadUtf8File(g_configPath);
    if (!text.empty()) {
        std::map<std::wstring, std::wstring> all;
        JsonReader reader(text);
        reader.Value(L"", &all);
        if (reader.ok) {
            const std::wstring prefix = L"island.";
            if (auto it = all.find(L"appearance"); it != all.end()) {
                *appearance = it->second;
            }
            for (auto& [key, value] : all) {
                if (key.compare(0, prefix.size(), prefix) == 0) {
                    settings[key.substr(prefix.size())] = value;
                }
            }
        }
    }
    // The dock is Mac Island & Dock's own (muelle.exe) on Windows 10 and 11
    // alike: the mod's Windows 11 dock stays off, or there would be two.
    settings[L"taskbarMode"] = L"windows";
    return settings;
}

constexpr wchar_t kFollowValue[] = L"themeFollowsDock";

int RawGetInt(PCWSTR name, int fallback);
void RawSetInt(PCWSTR name, int value);

bool LoadSettings() {
    std::wstring appearance;
    auto settings = ReadSettings(&appearance);
    AcquireSRWLockExclusive(&g_settingsLock);
    bool changed = settings != g_settings;
    // The dock's theme changed: the island takes it again (the last theme
    // chosen anywhere wins).
    bool themeChanged = appearance != g_appearance;
    if (themeChanged && !g_appearance.empty()) {
        RawSetInt(kFollowValue, 1);
    }
    g_appearance = appearance;
    g_settings = std::move(settings);
    ReleaseSRWLockExclusive(&g_settingsLock);
    return changed || themeChanged;
}

// The island's look for the dock's theme: {islandTheme, islandLiquidGlass}.
// Island themes: 0 Black, 1 Graphite, 2 Light, 3 Accent, 4 Glass, 5 Auto.
bool ThemeForAppearance(const std::wstring& appearance, int* theme, int* glass) {
    struct Map {
        PCWSTR appearance;
        int theme;
        int glass;
    };
    static const Map kMap[] = {
        {L"auto", 5, 0},  {L"light", 2, 0}, {L"dark", 1, 0},
        {L"frosted", 4, 0}, {L"clear", 4, 0}, {L"liquidGlass", 5, 1},
    };
    for (const Map& m : kMap) {
        if (_wcsicmp(m.appearance, appearance.c_str()) == 0) {
            *theme = m.theme;
            *glass = m.glass;
            return true;
        }
    }
    return false;
}

// The value the island reads for its theme while it follows the dock's.
bool ThemeOverride(PCWSTR name, int* value) {
    bool isTheme = _wcsicmp(name, L"islandTheme") == 0;
    bool isGlass = _wcsicmp(name, L"islandLiquidGlass") == 0;
    if (!isTheme && !isGlass) {
        return false;
    }
    AcquireSRWLockShared(&g_settingsLock);
    std::wstring appearance = g_appearance;
    ReleaseSRWLockShared(&g_settingsLock);
    int theme, glass;
    if (appearance.empty() || !RawGetInt(kFollowValue, 1) ||
        !ThemeForAppearance(appearance, &theme, &glass)) {
        return false;
    }
    *value = isTheme ? theme : glass;
    return true;
}

std::wstring FormatName(PCWSTR name, va_list args) {
    WCHAR buffer[512];
    vswprintf(buffer, ARRAYSIZE(buffer), name, args);
    return buffer;
}

// ---------------------------------------------------------------------------
// Saved values: the registry (HKCU), seeded once from Windhawk's.

HKEY OpenStorage(bool write) {
    HKEY key = nullptr;
    if (write) {
        RegCreateKeyExW(HKEY_CURRENT_USER, kStorageKey, 0, nullptr, 0,
                        KEY_READ | KEY_WRITE, nullptr, &key, nullptr);
    } else {
        RegOpenKeyExW(HKEY_CURRENT_USER, kStorageKey, 0, KEY_READ, &key);
    }
    return key;
}

void SeedStorage() {
    HKEY existing = OpenStorage(false);
    if (existing) {
        RegCloseKey(existing);
        return;
    }
    HKEY key = OpenStorage(true);
    if (!key) {
        return;
    }
    // Windhawk's saved values, when the mod is there: all of them, as they are.
    HKEY windhawk = nullptr;
    bool fromWindhawk = false;
    if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, kWindhawkStorageKey, 0, KEY_READ | KEY_WOW64_64KEY,
                      &windhawk) == ERROR_SUCCESS) {
        fromWindhawk = RegCopyTreeW(windhawk, nullptr, key) == ERROR_SUCCESS;
        RegCloseKey(windhawk);
    }
    // Faísca and her care start on (both off in the mod), unless they were
    // chosen in Windhawk.
    for (PCWSTR name : {L"islandPet", L"islandPetCare"}) {
        if (RegQueryValueExW(key, name, nullptr, nullptr, nullptr, nullptr) != ERROR_SUCCESS) {
            DWORD on = 1;
            RegSetValueExW(key, name, 0, REG_DWORD, (const BYTE*)&on, sizeof(on));
        }
    }
    if (fromWindhawk) {
        RegCloseKey(key);
        return;
    }
    for (const ShimStoredValue& v : kSeedStorage) {
        if (!v.name) {
            continue;
        }
        if (v.kind == 1) {
            DWORD data = (DWORD)v.intValue;
            RegSetValueExW(key, v.name, 0, REG_DWORD, (const BYTE*)&data, sizeof(data));
        } else if (v.kind == 2) {
            RegSetValueExW(key, v.name, 0, REG_SZ, (const BYTE*)v.stringValue,
                           (DWORD)((wcslen(v.stringValue) + 1) * sizeof(WCHAR)));
        }
    }
    RegCloseKey(key);
}

// ---------------------------------------------------------------------------
// The host window: asked to close (by --quit, the dock, or Windows ending the
// session), it ends the island the way Windhawk would.

void Shutdown() {
    static std::atomic<bool> once{false};
    if (once.exchange(true)) {
        return;
    }
    if (g_islandStarted) {
        WhTool_ModUninit();
    }
    ExitProcess(0);
}

// The island's own settings window, opened on the island's thread: a
// message hook for that thread sees our message and opens it there.
UINT g_openSettingsMsg;
HHOOK g_openSettingsHook;

LRESULT CALLBACK OpenSettingsHook(int code, WPARAM wp, LPARAM lp) {
    MSG* m = (MSG*)lp;
    if (code == HC_ACTION && wp == PM_REMOVE && m->message == g_openSettingsMsg) {
        HHOOK hook = g_openSettingsHook;
        g_openSettingsHook = nullptr;
        UnhookWindowsHookEx(hook);
        OpenIslandSettingsFromPanel();
        m->message = WM_NULL;
        return 0;
    }
    return CallNextHookEx(nullptr, code, wp, lp);
}

void OpenIslandSettings() {
    HWND island = FindWindowW(L"WindhawkMacIslandDockIsland", nullptr);
    DWORD thread = island ? GetWindowThreadProcessId(island, nullptr) : 0;
    if (!thread || g_openSettingsHook) {
        return;
    }
    g_openSettingsHook =
        SetWindowsHookExW(WH_GETMESSAGE, OpenSettingsHook, nullptr, thread);
    if (g_openSettingsHook) {
        PostMessageW(island, g_openSettingsMsg, 0, 0);
    }
}

LRESULT CALLBACK HostProc(HWND wnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
        case WM_APP + 1:  // --island-settings
            if (g_islandStarted) {
                OpenIslandSettings();
            }
            return 0;
        case WM_CLOSE:
            Shutdown();
            return 0;
        case WM_QUERYENDSESSION:
            return TRUE;
        case WM_ENDSESSION:
            if (wp) {
                Shutdown();
            }
            return 0;
        case WM_APP:  // settings changed
            if (g_islandStarted) {
                WhTool_ModSettingsChanged();
            }
            return 0;
    }
    return DefWindowProcW(wnd, msg, wp, lp);
}

DWORD WINAPI WatchConfig(LPVOID) {
    size_t slash = g_configPath.find_last_of(L"\\/");
    if (slash == std::wstring::npos) {
        return 0;
    }
    std::wstring dir = g_configPath.substr(0, slash);
    CreateDirectoryW(dir.c_str(), nullptr);
    HANDLE change = FindFirstChangeNotificationW(
        dir.c_str(), FALSE,
        FILE_NOTIFY_CHANGE_LAST_WRITE | FILE_NOTIFY_CHANGE_FILE_NAME | FILE_NOTIFY_CHANGE_SIZE);
    if (change == INVALID_HANDLE_VALUE) {
        return 0;
    }
    while (WaitForSingleObject(change, INFINITE) == WAIT_OBJECT_0) {
        // (Editors and the settings app write in steps: settle first.)
        Sleep(300);
        if (LoadSettings() && g_hostWnd) {
            PostMessageW(g_hostWnd, WM_APP, 0, 0);
        }
        if (!FindNextChangeNotification(change)) {
            break;
        }
    }
    FindCloseChangeNotification(change);
    return 0;
}

bool HasArg(int argc, wchar_t** argv, PCWSTR name) {
    for (int i = 1; i < argc; i++) {
        if (_wcsicmp(argv[i], name) == 0) {
            return true;
        }
    }
    return false;
}

std::wstring ArgValue(int argc, wchar_t** argv, PCWSTR name) {
    for (int i = 1; i + 1 < argc; i++) {
        if (_wcsicmp(argv[i], name) == 0) {
            return argv[i + 1];
        }
    }
    return {};
}

int RawGetInt(PCWSTR name, int fallback) {
    HKEY key = OpenStorage(false);
    if (!key) {
        return fallback;
    }
    DWORD type = 0, data = 0, size = sizeof(data);
    LONG r = RegQueryValueExW(key, name, nullptr, &type, (BYTE*)&data, &size);
    RegCloseKey(key);
    return r == ERROR_SUCCESS && type == REG_DWORD ? (int)data : fallback;
}

void RawSetInt(PCWSTR name, int value) {
    HKEY key = OpenStorage(true);
    if (!key) {
        return;
    }
    DWORD data = (DWORD)value;
    RegSetValueExW(key, name, 0, REG_DWORD, (const BYTE*)&data, sizeof(data));
    RegCloseKey(key);
}

}  // namespace

// ---------------------------------------------------------------------------
// Windhawk's API, as the island calls it.

extern "C" {

BOOL Shim_IsLogEnabled(void) {
    return g_logEnabled.load(std::memory_order_relaxed);
}

void Shim_Log(PCWSTR format, ...) {
    WCHAR line[2048];
    va_list args;
    va_start(args, format);
    vswprintf(line, ARRAYSIZE(line), format, args);
    va_end(args);
    SYSTEMTIME t;
    GetLocalTime(&t);
    WCHAR stamped[2200];
    swprintf(stamped, ARRAYSIZE(stamped), L"%02d:%02d:%02d.%03d %5lu %s\r\n", t.wHour,
             t.wMinute, t.wSecond, t.wMilliseconds, GetCurrentThreadId(), line);
    OutputDebugStringW(stamped);
    AcquireSRWLockExclusive(&g_logLock);
    HANDLE file = CreateFileW(g_logPath.c_str(), FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE,
                              nullptr, OPEN_ALWAYS, 0, nullptr);
    if (file != INVALID_HANDLE_VALUE) {
        char utf8[4400];
        int n = WideCharToMultiByte(CP_UTF8, 0, stamped, -1, utf8, sizeof(utf8), nullptr, nullptr);
        DWORD written;
        if (n > 1) {
            WriteFile(file, utf8, n - 1, &written, nullptr);
        }
        CloseHandle(file);
    }
    ReleaseSRWLockExclusive(&g_logLock);
}

int Shim_GetIntValue(PCWSTR valueName, int defaultValue) {
    int themed;
    if (ThemeOverride(valueName, &themed)) {
        return themed;
    }
    HKEY key = OpenStorage(false);
    if (!key) {
        return defaultValue;
    }
    DWORD type = 0, data = 0, size = sizeof(data);
    LONG r = RegQueryValueExW(key, valueName, nullptr, &type, (BYTE*)&data, &size);
    RegCloseKey(key);
    return r == ERROR_SUCCESS && type == REG_DWORD ? (int)data : defaultValue;
}

BOOL Shim_SetIntValue(PCWSTR valueName, int value) {
    // A theme picked in the island: it stops following the dock's.
    int themed;
    if (ThemeOverride(valueName, &themed) && themed != value) {
        RawSetInt(kFollowValue, 0);
    }
    HKEY key = OpenStorage(true);
    if (!key) {
        return FALSE;
    }
    DWORD data = (DWORD)value;
    LONG r = RegSetValueExW(key, valueName, 0, REG_DWORD, (const BYTE*)&data, sizeof(data));
    RegCloseKey(key);
    return r == ERROR_SUCCESS;
}

size_t Shim_GetStringValue(PCWSTR valueName, PWSTR buffer, size_t bufferChars) {
    if (!buffer || !bufferChars) {
        return 0;
    }
    buffer[0] = L'\0';
    HKEY key = OpenStorage(false);
    if (!key) {
        return 0;
    }
    DWORD type = 0, size = (DWORD)(bufferChars * sizeof(WCHAR));
    LONG r = RegQueryValueExW(key, valueName, nullptr, &type, (BYTE*)buffer, &size);
    RegCloseKey(key);
    if (r != ERROR_SUCCESS || (type != REG_SZ && type != REG_EXPAND_SZ)) {
        buffer[0] = L'\0';
        return 0;
    }
    size_t chars = size / sizeof(WCHAR);
    if (chars >= bufferChars) {
        chars = bufferChars - 1;
    }
    buffer[chars] = L'\0';
    return wcslen(buffer);
}

BOOL Shim_SetStringValue(PCWSTR valueName, PCWSTR value) {
    HKEY key = OpenStorage(true);
    if (!key) {
        return FALSE;
    }
    LONG r = RegSetValueExW(key, valueName, 0, REG_SZ, (const BYTE*)value,
                            (DWORD)((wcslen(value) + 1) * sizeof(WCHAR)));
    RegCloseKey(key);
    return r == ERROR_SUCCESS;
}

size_t Shim_GetBinaryValue(PCWSTR valueName, void* buffer, size_t bufferSize) {
    HKEY key = OpenStorage(false);
    if (!key) {
        return 0;
    }
    DWORD type = 0, size = (DWORD)bufferSize;
    LONG r = RegQueryValueExW(key, valueName, nullptr, &type, (BYTE*)buffer, &size);
    RegCloseKey(key);
    return r == ERROR_SUCCESS && type == REG_BINARY ? size : 0;
}

BOOL Shim_SetBinaryValue(PCWSTR valueName, const void* buffer, size_t bufferSize) {
    HKEY key = OpenStorage(true);
    if (!key) {
        return FALSE;
    }
    LONG r = RegSetValueExW(key, valueName, 0, REG_BINARY, (const BYTE*)buffer, (DWORD)bufferSize);
    RegCloseKey(key);
    return r == ERROR_SUCCESS;
}

BOOL Shim_DeleteValue(PCWSTR valueName) {
    HKEY key = OpenStorage(true);
    if (!key) {
        return FALSE;
    }
    LONG r = RegDeleteValueW(key, valueName);
    RegCloseKey(key);
    return r == ERROR_SUCCESS;
}

size_t Shim_GetModStoragePath(PWSTR pathBuffer, size_t bufferChars) {
    if (!pathBuffer || g_storageDir.size() + 1 > bufferChars) {
        if (pathBuffer && bufferChars) {
            pathBuffer[0] = L'\0';
        }
        return 0;
    }
    wcscpy(pathBuffer, g_storageDir.c_str());
    return g_storageDir.size();
}

int Shim_GetIntSettingV(PCWSTR valueName, va_list args) {
    std::wstring name = FormatName(valueName, args);
    AcquireSRWLockShared(&g_settingsLock);
    auto it = g_settings.find(name);
    int result = it == g_settings.end() ? 0 : _wtoi(it->second.c_str());
    ReleaseSRWLockShared(&g_settingsLock);
    return result;
}

PCWSTR Shim_GetStringSettingV(PCWSTR valueName, va_list args) {
    std::wstring name = FormatName(valueName, args);
    AcquireSRWLockShared(&g_settingsLock);
    auto it = g_settings.find(name);
    PCWSTR result = _wcsdup(it == g_settings.end() ? L"" : it->second.c_str());
    ReleaseSRWLockShared(&g_settingsLock);
    return result;
}

void Shim_FreeStringSetting(PCWSTR string) {
    free((void*)string);
}

}  // extern "C"

// ---------------------------------------------------------------------------

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR, int) {
    int argc = 0;
    wchar_t** argv = CommandLineToArgvW(GetCommandLineW(), &argc);

    if (HasArg(argc, argv, L"--quit")) {
        if (HWND host = FindWindowW(kHostClass, nullptr)) {
            PostMessageW(host, WM_CLOSE, 0, 0);
        }
        return 0;
    }
    // From the dock's Settings: the island's own settings window, or the
    // island's settings read again (after its stored values changed).
    if (HasArg(argc, argv, L"--island-settings") || HasArg(argc, argv, L"--reload")) {
        if (HWND host = FindWindowW(kHostClass, nullptr)) {
            AllowSetForegroundWindow(ASFW_ANY);
            PostMessageW(host, HasArg(argc, argv, L"--reload") ? WM_APP : WM_APP + 1, 0, 0);
        }
        return 0;
    }
    g_openSettingsMsg = RegisterWindowMessageW(L"MacIslandDock.OpenSettings");

    HANDLE instanceMutex = CreateMutexW(nullptr, TRUE, kInstanceMutex);
    if (GetLastError() == ERROR_ALREADY_EXISTS) {
        return 0;
    }
    (void)instanceMutex;

    g_localDir = KnownFolder(FOLDERID_LocalAppData) + L"\\MacIslandDock";
    g_storageDir = g_localDir + L"\\storage";
    g_logPath = g_localDir + L"\\island.log";
    SHCreateDirectoryExW(nullptr, g_storageDir.c_str(), nullptr);
    g_configPath = ArgValue(argc, argv, L"--config");
    if (g_configPath.empty()) {
        g_configPath = KnownFolder(FOLDERID_RoamingAppData) + L"\\Muelle\\config.json";
    }
    WCHAR env[8];
    g_logEnabled = HasArg(argc, argv, L"--log") ||
                   (GetEnvironmentVariableW(L"MACISLAND_LOG", env, ARRAYSIZE(env)) && env[0] == L'1');

    // The mod's own copy, in Windhawk, holds the same mutex: one island only.
    // Holding it here also keeps a later Windhawk copy from starting.
    // (--allow-second: for testing next to Windhawk's copy.)
    g_toolModProcessMutex = CreateMutexW(nullptr, TRUE, L"windhawk-tool-mod_" WH_MOD_ID);
    if (!g_toolModProcessMutex ||
        (GetLastError() == ERROR_ALREADY_EXISTS && !HasArg(argc, argv, L"--allow-second"))) {
        Shim_Log(L"The island already runs (in Windhawk?): not starting a second one");
        return 2;
    }

    ImportWindhawkSettings();
    SeedStorage();
    LoadSettings();

    WNDCLASSW wc{};
    wc.lpfnWndProc = HostProc;
    wc.hInstance = instance;
    wc.lpszClassName = kHostClass;
    RegisterClassW(&wc);
    // A hidden top-level window (not message-only: those don't hear about the
    // session ending).
    g_hostWnd = CreateWindowExW(WS_EX_TOOLWINDOW, kHostClass, L"Mac Island", WS_POPUP, 0, 0, 0, 0,
                                nullptr, nullptr, instance, nullptr);

    if (!WhTool_ModInit()) {
        return 1;
    }
    g_islandStarted = true;
    CloseHandle(CreateThread(nullptr, 0, WatchConfig, nullptr, 0, nullptr));

    MSG msg;
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    Shutdown();
    return 0;
}
