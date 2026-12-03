#ifndef AGYMONITOR_CONFIG_H
#define AGYMONITOR_CONFIG_H

#include "types.h"

void config_set_defaults(AppConfig *cfg);
void config_load_or_create(const wchar_t *exe_dir, AppConfig *cfg);
void config_open_file(const wchar_t *exe_dir);

#endif /* AGYMONITOR_CONFIG_H */
