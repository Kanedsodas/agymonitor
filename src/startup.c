#include "startup.h"
#include <stdio.h>

#define RUN_SUBKEY L"Software\\Microsoft\\Windows\\CurrentVersion\\Run"
#define RUN_VALUENAME L"AgyMonitor"

bool is_startup_enabled(void) {
    HKEY hkey = NULL;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, RUN_SUBKEY, 0, KEY_READ, &hkey) != ERROR_SUCCESS) {
        return false;
    }
    DWORD type = 0, size = 0;
    LONG res = RegQueryValueExW(hkey, RUN_VALUENAME, NULL, &type, NULL, &size);
    RegCloseKey(hkey);
    return (res == ERROR_SUCCESS && (type == REG_SZ || type == REG_EXPAND_SZ) && size > 0);
}

bool set_startup_enabled(const wchar_t *exe_path, bool enable) {
    HKEY hkey = NULL;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, RUN_SUBKEY, 0, KEY_WRITE, &hkey) != ERROR_SUCCESS) {
        return false;
    }
    LONG res;
    if (enable) {
        wchar_t quoted[MAX_PATH + 4];
        _snwprintf(quoted, MAX_PATH + 4, L"\"%s\"", exe_path);
        quoted[MAX_PATH + 3] = L'\0';
        DWORD bytes = (DWORD)((wcslen(quoted) + 1) * sizeof(wchar_t));
        res = RegSetValueExW(hkey, RUN_VALUENAME, 0, REG_SZ, (const BYTE *)quoted, bytes);
    } else {
        res = RegDeleteValueW(hkey, RUN_VALUENAME);
        if (res == ERROR_FILE_NOT_FOUND) res = ERROR_SUCCESS;
    }
    RegCloseKey(hkey);
    return (res == ERROR_SUCCESS);
}
