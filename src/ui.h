#ifndef AGYMONITOR_UI_H
#define AGYMONITOR_UI_H

#include "types.h"

#define WM_TRAYICON (WM_APP + 1)
#define WM_CHECK_DONE (WM_APP + 2)

#define ID_MENU_SHOW 1001
#define ID_MENU_CHECK_NOW 1002
#define ID_MENU_OPEN_LOGS 1003
#define ID_MENU_OPEN_CONFIG 1004
#define ID_MENU_TOGGLE_ICON_MODE 1005
#define ID_MENU_STARTUP 1006
#define ID_MENU_CLEAR_SNOOZE 1007
#define ID_MENU_EXIT 1008

#define ID_BTN_CLOSE 2001
#define ID_BTN_CHECK_NOW 2002
#define ID_BTN_SNOOZE_1H 2003
#define ID_BTN_SNOOZE_4H 2004
#define ID_BTN_SNOOZE_RESET 2005
#define ID_BTN_OPEN_ERRLOG 2006

bool ui_init(HINSTANCE hInst, HWND main_hwnd, AppState *state);
void ui_cleanup(HWND main_hwnd);
void ui_update_tray(HWND main_hwnd, const AppState *state);
void ui_handle_taskbar_created(HWND main_hwnd, const AppState *state);
void ui_show_context_menu(HWND main_hwnd, const AppState *state);
void ui_show_popup(HINSTANCE hInst, HWND main_hwnd, AppState *state, bool activate);
void ui_hide_popup(void);
void ui_refresh_popup(const AppState *state);
bool ui_is_popup_visible(void);

#endif /* AGYMONITOR_UI_H */
