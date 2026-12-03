# Agy Quota Monitor (`agymonitor`)

A lightweight, zero-dependency Win32 C11 system tray utility that monitors your `agy usage` quota, alerts you when weekly usage drops below a linear 7-day baseline, and logs quota history to CSV files.

## Features

- **Minimal Resource Footprint**: Pure Win32 API + C11 (~37 KB binary, no external runtime dependencies).
- **Adaptive Polling**: Polls `agy usage` every **5–30 minutes** based on how fast your quota is dropping (and slows down to >=15 min when you're away).
- **7-Day Linear Baseline Alerts**: Calculates `(time_until_reset / 7 days) * 100%` for weekly quotas and pops up a tray-adjacent status window if remaining quota falls below baseline.
- **Presence-Aware & Snoozable**: Uses Windows idle detection (`GetLastInputInfo`, 3 min threshold) and session lock notifications (`WTSRegisterSessionNotification`) so popups wait until you're back. Includes **Snooze 1h**, **Snooze 4h**, and **Until Reset** buttons.
- **Visible Error Reporting**: If `agy usage` fails, times out, or changes output format, the tray icon turns red, the popup displays the error and raw output snippet, and details are written to `logs/errors.log`.
- **Per-Window CSV Logging**: Appends snapshots to `logs/<reset_utc>__<model>__<limit_type>.csv` next to `agymonitor.exe`, keeping separate files when a quota window resets.
- **Tray Controls**: Left-click to toggle the status popup; right-click for **Show Status**, **Check Now**, **Open Logs Folder**, **Open Config (INI)**, **Delta Text Tray Icon**, **Start with Windows** (`HKCU\...\Run`), **Clear Snoozes**, and **Exit**.
- **Configurable via `agymonitor.ini`**: Created automatically next to `agymonitor.exe` on first run and reloaded automatically on each check:
  - `[polling]`: `min_poll_sec` (300), `max_poll_sec` (1800), `away_min_poll_sec` (900), `agy_timeout_ms` (20000)
  - `[presence]`: `idle_away_sec` (180)
  - `[snooze]`: `snooze_1_sec` (3600), `snooze_2_sec` (14400)
  - `[quota]`: `weekly_window_sec` (604800), `change_window_sec` (3600 — lookback for the change indicator in the popup)
  - `[tray]`: `icon_mode` (`circle` or `delta`), `show_sign` (`1` or `0` — omit `+/-` for larger 2-digit rendering), `track` (`weekly`, `five_hour`, `all`, or filter text; default `gemini weekly`), `bg_color` (`#18181B` or `transparent`), `color_ok` (`#22C55E`), `color_warn` (`#F59E0B`), `color_err` (`#EF4444`), `startup_popup_sec` (`4`, set `0` to disable brief launch popup)

## Requirements

- Windows 10 / 11
- `agy` CLI available in `PATH`
- CMake 3.16+ and a C11 compiler (MSVC / Visual Studio Build Tools or MinGW) to build from source

## Building

```powershell
cmake -B build -G "Visual Studio 17 2022" -A x64
cmake --build build --config Release
```

Run the parser & scheduler tests:

```powershell
.\build\Release\test_parser.exe
```

Launch `build\Release\agymonitor.exe` (or copy it to your preferred folder; logs are created in `logs\` alongside the executable).
