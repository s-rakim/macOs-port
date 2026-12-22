// Stand-in for Windhawk's windhawk_api.h, so a Windhawk tool mod builds into
// a standalone program. Same names and signatures as Windhawk's API; the
// work is done by src/app/runtime.cpp (settings from a file, storage in the
// registry, a log file). Function hooking isn't offered: the island doesn't
// hook anything, and the parts that do (Windows 11's taskbar) never start.
#pragma once

#include <windows.h>
#include <stdarg.h>
#include <stddef.h>

#ifndef WH_MOD_ID
#define WH_MOD_ID L"mac-island-dock"
#endif
#ifndef WH_MOD_VERSION
#define WH_MOD_VERSION L"3.5.0"
#endif

typedef struct tagWH_FIND_SYMBOL_OPTIONS {
    size_t optionsSize;
    PCWSTR symbolServer;
    BOOL noUndecoratedSymbols;
} WH_FIND_SYMBOL_OPTIONS;

typedef struct tagWH_FIND_SYMBOL {
    void* address;
    PCWSTR symbol;
    PCWSTR symbolDecorated;
} WH_FIND_SYMBOL;

typedef struct tagWH_HOOK_SYMBOLS_OPTIONS {
    size_t optionsSize;
    PCWSTR symbolServer;
    BOOL noUndecoratedSymbols;
    PCWSTR onlineCacheUrl;
} WH_HOOK_SYMBOLS_OPTIONS;

typedef struct tagWH_DISASM_RESULT {
    size_t length;
    char text[96];
} WH_DISASM_RESULT;

typedef struct tagWH_GET_URL_CONTENT_OPTIONS {
    size_t optionsSize;
    PCWSTR targetFilePath;
} WH_GET_URL_CONTENT_OPTIONS;

typedef struct tagWH_URL_CONTENT {
    const char* data;
    size_t length;
    int statusCode;
} WH_URL_CONTENT;

#ifdef __cplusplus
extern "C" {
#endif
BOOL Shim_IsLogEnabled(void);
void Shim_Log(PCWSTR format, ...);
int Shim_GetIntValue(PCWSTR valueName, int defaultValue);
BOOL Shim_SetIntValue(PCWSTR valueName, int value);
size_t Shim_GetStringValue(PCWSTR valueName, PWSTR buffer, size_t bufferChars);
BOOL Shim_SetStringValue(PCWSTR valueName, PCWSTR value);
size_t Shim_GetBinaryValue(PCWSTR valueName, void* buffer, size_t bufferSize);
BOOL Shim_SetBinaryValue(PCWSTR valueName, const void* buffer, size_t bufferSize);
BOOL Shim_DeleteValue(PCWSTR valueName);
size_t Shim_GetModStoragePath(PWSTR pathBuffer, size_t bufferChars);
int Shim_GetIntSettingV(PCWSTR valueName, va_list args);
PCWSTR Shim_GetStringSettingV(PCWSTR valueName, va_list args);
void Shim_FreeStringSetting(PCWSTR string);
#ifdef __cplusplus
}
#endif

#define Wh_Log(message, ...)                                          \
    do {                                                              \
        if (Shim_IsLogEnabled()) {                                    \
            Shim_Log(L"[%d:%S]: " message, __LINE__, __FUNCTION__,    \
                     ##__VA_ARGS__);                                  \
        }                                                             \
    } while (0)

inline int Wh_GetIntValue(PCWSTR valueName, int defaultValue) {
    return Shim_GetIntValue(valueName, defaultValue);
}
inline BOOL Wh_SetIntValue(PCWSTR valueName, int value) {
    return Shim_SetIntValue(valueName, value);
}
inline size_t Wh_GetStringValue(PCWSTR valueName,
                                PWSTR stringBuffer,
                                size_t bufferChars) {
    return Shim_GetStringValue(valueName, stringBuffer, bufferChars);
}
inline BOOL Wh_SetStringValue(PCWSTR valueName, PCWSTR value) {
    return Shim_SetStringValue(valueName, value);
}
inline size_t Wh_GetBinaryValue(PCWSTR valueName,
                                void* buffer,
                                size_t bufferSize) {
    return Shim_GetBinaryValue(valueName, buffer, bufferSize);
}
inline BOOL Wh_SetBinaryValue(PCWSTR valueName,
                              const void* buffer,
                              size_t bufferSize) {
    return Shim_SetBinaryValue(valueName, buffer, bufferSize);
}
inline BOOL Wh_DeleteValue(PCWSTR valueName) {
    return Shim_DeleteValue(valueName);
}
inline size_t Wh_GetModStoragePath(PWSTR pathBuffer, size_t bufferChars) {
    return Shim_GetModStoragePath(pathBuffer, bufferChars);
}
inline int Wh_GetIntSetting(PCWSTR valueName, ...) {
    va_list args;
    va_start(args, valueName);
    int result = Shim_GetIntSettingV(valueName, args);
    va_end(args);
    return result;
}
inline PCWSTR Wh_GetStringSetting(PCWSTR valueName, ...) {
    va_list args;
    va_start(args, valueName);
    PCWSTR result = Shim_GetStringSettingV(valueName, args);
    va_end(args);
    return result;
}
inline void Wh_FreeStringSetting(PCWSTR string) {
    Shim_FreeStringSetting(string);
}

// Hooking and symbols: not available outside Windhawk.
inline BOOL Wh_SetFunctionHook(void*, void*, void**) {
    return FALSE;
}
inline BOOL Wh_RemoveFunctionHook(void*) {
    return FALSE;
}
inline BOOL Wh_ApplyHookOperations() {
    return FALSE;
}
inline HANDLE Wh_FindFirstSymbol(HMODULE,
                                 PCWSTR,
                                 WH_FIND_SYMBOL*) {
    return nullptr;
}
inline HANDLE Wh_FindFirstSymbol2(HMODULE,
                                  const WH_FIND_SYMBOL_OPTIONS*,
                                  WH_FIND_SYMBOL*) {
    return nullptr;
}
inline BOOL Wh_FindNextSymbol(HANDLE, WH_FIND_SYMBOL*) {
    return FALSE;
}
inline void Wh_FindCloseSymbol(HANDLE) {}
inline BOOL Wh_Disasm(void*, WH_DISASM_RESULT*) {
    return FALSE;
}
inline const WH_URL_CONTENT* Wh_GetUrlContent(
    PCWSTR,
    const WH_GET_URL_CONTENT_OPTIONS*) {
    return nullptr;
}
inline void Wh_FreeUrlContent(const WH_URL_CONTENT*) {}
