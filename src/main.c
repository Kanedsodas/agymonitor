#include "types.h"
#include "config.h"
#include "usage.h"
#include "logger.h"
#include "presence.h"
#include "startup.h"
#include "ui.h"

#include <wtsapi32.h>
#include <shellapi.h>
#include <stdlib.h>
#include <stdio.h>

#define TIMER_POLL 1
#define TIMER_PRESENCE 2
#define TIMER_AUTO_HIDE 3

static AppState g_app = {0};
static HINSTANCE g_hInst = NULL;
static UINT g_wm_taskbar_created = 0;

static void init_paths(AppState *app) {
    GetModuleFileNameW(NULL, app->exe_path, MAX_PATH);
    wcsncpy(app->exe_dir, app->exe_path, MAX_PATH - 1);
    app->exe_dir[MAX_PATH - 1] = L'\0';
    wchar_t *last_slash = wcsrchr(app->exe_dir, L'\\');
    if (last_slash) {
        *last_slash = L'\0';
    }
}

typedef struct {
    HWND hwnd;
    AppConfig cfg;
} WorkerArgs;

static DWORD WINAPI worker_thread_proc(LPVOID param) {
    WorkerArgs *args = (WorkerArgs *)param;
    HWND hwnd = args->hwnd;
    AppConfig cfg = args->cfg;
    free(args);

    UsageSnapshot *snap = (UsageSnapshot *)calloc(1, sizeof(UsageSnapshot));
    if (snap) {
        fetch_and_parse_usage(&cfg, snap);
        PostMessageW(hwnd, WM_CHECK_DONE, 0, (LPARAM)snap);
    }
    return 0;
}

static void start_check(HWND hwnd) {
    if (g_app.check_in_progress) return;
    config_load_or_create(g_app.exe_dir, &g_app.cfg);
    g_app.check_in_progress = true;
    ui_refresh_popup(&g_app);

    WorkerArgs *args = (WorkerArgs *)malloc(sizeof(WorkerArgs));
    if (!args) {
        g_app.check_in_progress = false;
        return;
    }
    args->hwnd = hwnd;
    args->cfg = g_app.cfg;

    HANDLE th = CreateThread(NULL, 0, worker_thread_proc, args, 0, NULL);
    if (th) {
        CloseHandle(th);
    } else {
        free(args);
        g_app.check_in_progress = false;
    }
}

static void schedule_next_check(HWND hwnd, int interval_sec) {
    g_app.next_interval_sec = interval_sec;
    g_app.next_check_utc = time(NULL) + interval_sec;
    SetTimer(hwnd, TIMER_POLL, (UINT)interval_sec * 1000u, NULL);
}

static void update_presence_timer(HWND hwnd) {
    if (g_app.pending_alert_popup || g_app.pending_error_popup || ui_is_popup_visible()) {
        SetTimer(hwnd, TIMER_PRESENCE, 5000, NULL);
    } else {
        KillTimer(hwnd, TIMER_PRESENCE);
    }
}

static void open_logs_folder(void) {
    wchar_t logs_dir[MAX_PATH];
    ensure_logs_dir(g_app.exe_dir, logs_dir, MAX_PATH);
    ShellExecuteW(NULL, L"open", logs_dir, NULL, NULL, SW_SHOWNORMAL);
}

static void open_error_log(void) {
    wchar_t logs_dir[MAX_PATH], err_path[MAX_PATH];
    ensure_logs_dir(g_app.exe_dir, logs_dir, MAX_PATH);
    _snwprintf(err_path, MAX_PATH, L"%s\\errors.log", logs_dir);
    err_path[MAX_PATH - 1] = L'\0';
    if (GetFileAttributesW(err_path) == INVALID_FILE_ATTRIBUTES) {
        ShellExecuteW(NULL, L"open", logs_dir, NULL, NULL, SW_SHOWNORMAL);
    } else {
        ShellExecuteW(NULL, L"open", err_path, NULL, NULL, SW_SHOWNORMAL);
    }
}

static void handle_check_done(HWND hwnd, UsageSnapshot *snap) {
    g_app.check_in_progress = false;
    if (!snap) return;

    if (g_app.current.valid) {
        g_app.previous = g_app.current;
        g_app.has_previous = true;
    }
    g_app.current = *snap;
    free(snap);

    time_t now_utc = time(NULL);
    bool present = is_user_present(&g_app);

    if (!g_app.current.valid) {
        g_app.icon_state = ICON_STATE_ERROR;
        log_error_message(g_app.exe_dir, g_app.current.error_msg, g_app.current.raw_output);
        if (present) {
            g_app.pending_error_popup = false;
            ui_show_popup(g_hInst, hwnd, &g_app, false);
        } else {
            g_app.pending_error_popup = true;
        }
    } else {
        g_app.pending_error_popup = false;
        log_usage_snapshot(g_app.exe_dir, &g_app.current);

        for (int i = 0; i < g_app.current.count; i++) {
            g_app.has_change[i] = logger_get_quota_change(
                g_app.exe_dir, &g_app.current.entries[i],
                g_app.current.fetched_utc, g_app.cfg.change_window_sec,
                &g_app.change_pct[i], &g_app.change_sec[i]);
        }

        bool any_below = false;
        for (int i = 0; i < g_app.current.count; i++) {
            if (g_app.current.entries[i].is_weekly && g_app.current.entries[i].below_baseline) {
                any_below = true;
                break;
            }
        }
        g_app.icon_state = any_below ? ICON_STATE_WARN : ICON_STATE_OK;

        if (has_unsnoozed_alert(&g_app, now_utc)) {
            g_app.show_launch_popup = false;
            g_app.launch_popup_close_utc = 0;
            KillTimer(hwnd, TIMER_AUTO_HIDE);
            if (present) {
                g_app.pending_alert_popup = false;
                ui_show_popup(g_hInst, hwnd, &g_app, false);
            } else {
                g_app.pending_alert_popup = true;
            }
        } else {
            g_app.pending_alert_popup = false;
            if (g_app.show_launch_popup) {
                g_app.show_launch_popup = false;
                if (g_app.cfg.startup_popup_sec > 0 && present) {
                    g_app.launch_popup_close_utc = time(NULL) + g_app.cfg.startup_popup_sec;
                    ui_show_popup(g_hInst, hwnd, &g_app, false);
                    SetTimer(hwnd, TIMER_AUTO_HIDE, 1000, NULL);
                }
            }
        }
    }

    int next_sec = compute_next_interval_sec(&g_app.current, &g_app.previous,
                                             g_app.has_previous, present, &g_app.cfg);
    schedule_next_check(hwnd, next_sec);
    ui_update_tray(hwnd, &g_app);
    ui_refresh_popup(&g_app);
    update_presence_timer(hwnd);
}

static LRESULT CALLBACK main_wnd_proc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    if (g_wm_taskbar_created != 0 && msg == g_wm_taskbar_created) {
        ui_handle_taskbar_created(hwnd, &g_app);
        return 0;
    }

    switch (msg) {
        case WM_TRAYICON:
            if (lParam == WM_LBUTTONUP || lParam == WM_LBUTTONDBLCLK) {
                KillTimer(hwnd, TIMER_AUTO_HIDE);
                g_app.launch_popup_close_utc = 0;
                if (ui_is_popup_visible()) {
                    ui_hide_popup();
                } else {
                    config_load_or_create(g_app.exe_dir, &g_app.cfg);
                    ui_show_popup(g_hInst, hwnd, &g_app, true);
                }
                update_presence_timer(hwnd);
                return 0;
            } else if (lParam == WM_RBUTTONUP || lParam == WM_CONTEXTMENU) {
                ui_show_context_menu(hwnd, &g_app);
                return 0;
            } else if (wParam == TIMER_AUTO_HIDE) {
                if (g_app.launch_popup_close_utc > 0 && time(NULL) < g_app.launch_popup_close_utc) {
                    ui_refresh_popup(&g_app);
                    return 0;
                }
                KillTimer(hwnd, TIMER_AUTO_HIDE);
                g_app.launch_popup_close_utc = 0;
                ui_hide_popup();
                update_presence_timer(hwnd);
                return 0;
            }
            break;

        case WM_CHECK_DONE:
            handle_check_done(hwnd, (UsageSnapshot *)lParam);
            return 0;

        case WM_TIMER:
            if (wParam == TIMER_POLL) {
                start_check(hwnd);
                return 0;
            } else if (wParam == TIMER_PRESENCE) {
                if ((g_app.pending_alert_popup || g_app.pending_error_popup) &&
                    is_user_present(&g_app)) {
                    g_app.pending_alert_popup = false;
                    g_app.pending_error_popup = false;
                    ui_show_popup(g_hInst, hwnd, &g_app, false);
                }
                ui_refresh_popup(&g_app);
                update_presence_timer(hwnd);
                return 0;
            } else if (wParam == TIMER_AUTO_HIDE) {
                if (g_app.launch_popup_close_utc > 0 && time(NULL) < g_app.launch_popup_close_utc) {
                    ui_refresh_popup(&g_app);
                    return 0;
                }
                KillTimer(hwnd, TIMER_AUTO_HIDE);
                g_app.launch_popup_close_utc = 0;
                ui_hide_popup();
                update_presence_timer(hwnd);
                return 0;
            }
            break;

        case WM_WTSSESSION_CHANGE:
            if (wParam == WTS_SESSION_LOCK) {
                g_app.session_locked = true;
            } else if (wParam == WTS_SESSION_UNLOCK) {
                g_app.session_locked = false;
                if ((g_app.pending_alert_popup || g_app.pending_error_popup) &&
                    is_user_present(&g_app)) {
                    g_app.pending_alert_popup = false;
                    g_app.pending_error_popup = false;
                    ui_show_popup(g_hInst, hwnd, &g_app, false);
                }
                update_presence_timer(hwnd);
            }
            return 0;

        case WM_COMMAND: {
            int id = LOWORD(wParam);
            switch (id) {
                case ID_MENU_SHOW:
                    KillTimer(hwnd, TIMER_AUTO_HIDE);
                    g_app.launch_popup_close_utc = 0;
                    config_load_or_create(g_app.exe_dir, &g_app.cfg);
                    ui_show_popup(g_hInst, hwnd, &g_app, true);
                    update_presence_timer(hwnd);
                    return 0;
                case ID_MENU_CHECK_NOW:
                case ID_BTN_CHECK_NOW:
                    start_check(hwnd);
                    return 0;
                case ID_MENU_OPEN_LOGS:
                    open_logs_folder();
                    return 0;
                case ID_MENU_OPEN_CONFIG:
                    config_open_file(g_app.exe_dir);
                    return 0;
                case ID_MENU_TOGGLE_ICON_MODE:
                    g_app.cfg.tray_icon_mode =
                        (g_app.cfg.tray_icon_mode == TRAY_MODE_DELTA)
                            ? TRAY_MODE_CIRCLE
                            : TRAY_MODE_DELTA;
                    config_save_tray_mode(g_app.exe_dir, g_app.cfg.tray_icon_mode);
                    ui_update_tray(hwnd, &g_app);
                    return 0;
                case ID_BTN_OPEN_ERRLOG:
                    open_error_log();
                    return 0;
                case ID_MENU_STARTUP:
                    set_startup_enabled(g_app.exe_path, !is_startup_enabled());
                    return 0;
                case ID_MENU_CLEAR_SNOOZE:
                    clear_all_snoozes(&g_app);
                    if (has_unsnoozed_alert(&g_app, time(NULL)) && is_user_present(&g_app)) {
                        ui_show_popup(g_hInst, hwnd, &g_app, true);
                    }
                    return 0;
                case ID_BTN_SNOOZE_1H:
                    snooze_below_baseline_quotas(&g_app, g_app.cfg.snooze_1_sec, false);
                    ui_hide_popup();
                    update_presence_timer(hwnd);
                    return 0;
                case ID_BTN_SNOOZE_4H:
                    snooze_below_baseline_quotas(&g_app, g_app.cfg.snooze_2_sec, false);
                    ui_hide_popup();
                    update_presence_timer(hwnd);
                    return 0;
                case ID_BTN_SNOOZE_RESET:
                    snooze_below_baseline_quotas(&g_app, 0, true);
                    ui_hide_popup();
                    update_presence_timer(hwnd);
                    return 0;
                case ID_MENU_EXIT:
                    DestroyWindow(hwnd);
                    return 0;
            }
            break;
        }

        case WM_DESTROY:
            KillTimer(hwnd, TIMER_POLL);
            KillTimer(hwnd, TIMER_PRESENCE);
            KillTimer(hwnd, TIMER_AUTO_HIDE);
            WTSUnRegisterSessionNotification(hwnd);
            ui_cleanup(hwnd);
            PostQuitMessage(0);
            return 0;
    }

    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

int WINAPI wWinMain(HINSTANCE hInstance, HINSTANCE hPrevInstance,
                    LPWSTR lpCmdLine, int nCmdShow) {
    (void)hPrevInstance;
    (void)lpCmdLine;
    (void)nCmdShow;

    HANDLE mutex = CreateMutexW(NULL, TRUE, L"Local\\AgyMonitorSingleInstance");
    if (mutex && GetLastError() == ERROR_ALREADY_EXISTS) {
        CloseHandle(mutex);
        return 0;
    }

    g_hInst = hInstance;
    init_paths(&g_app);
    config_load_or_create(g_app.exe_dir, &g_app.cfg);
    g_app.next_interval_sec = g_app.cfg.min_poll_sec;
    g_app.show_launch_popup = (g_app.cfg.startup_popup_sec > 0);
    g_wm_taskbar_created = RegisterWindowMessageW(L"TaskbarCreated");

    WNDCLASSEXW wc = {0};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = main_wnd_proc;
    wc.hInstance = hInstance;
    wc.lpszClassName = L"AgyMonitorMainClass";
    RegisterClassExW(&wc);

    HWND hwnd = CreateWindowExW(
        0,
        L"AgyMonitorMainClass",
        L"AgyMonitor",
        WS_OVERLAPPED,
        0, 0, 0, 0,
        NULL, NULL, hInstance, NULL
    );

    if (!hwnd) {
        if (mutex) CloseHandle(mutex);
        return 1;
    }

    WTSRegisterSessionNotification(hwnd, NOTIFY_FOR_THIS_SESSION);
    ui_init(hInstance, hwnd, &g_app);
    start_check(hwnd);

    MSG msg;
    while (GetMessageW(&msg, NULL, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }

    if (mutex) CloseHandle(mutex);
    return (int)msg.wParam;
}
