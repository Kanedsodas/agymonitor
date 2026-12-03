#ifndef AGYMONITOR_STARTUP_H
#define AGYMONITOR_STARTUP_H

#include <stdbool.h>
#include <windows.h>

bool is_startup_enabled(void);
bool set_startup_enabled(const wchar_t *exe_path, bool enable);

#endif /* AGYMONITOR_STARTUP_H */
