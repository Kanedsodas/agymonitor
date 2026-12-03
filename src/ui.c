#include "ui.h"
#include "startup.h"
#include "logger.h"
#include "usage.h"
#include <shellapi.h>
#include <stdio.h>
#include <string.h>
#include <math.h>

static HICON g_icons[3] = {NULL, NULL, NULL};
static HICON g_dynamic_icon = NULL;
static HWND g_popup = NULL;
static HFONT g_font_title = NULL;
static HFONT g_font_body = NULL;
static HFONT g_font_small = NULL;
static HFONT g_font_bold = NULL;
static HBRUSH g_bg_brush = NULL;
static AppState *g_state = NULL;
static HWND g_main_hwnd = NULL;

static HWND g_btn_close = NULL;
static HWND g_btn_check = NULL;
static HWND g_btn_s1h = NULL;
static HWND g_btn_s4h = NULL;
static HWND g_btn_sreset = NULL;
static HWND g_btn_errlog = NULL;
static HWND g_hover_btn = NULL;
static WNDPROC g_orig_btn_proc = NULL;

static HICON create_status_icon(COLORREF fill_rgb) {
    const int size = 16;
    BITMAPV5HEADER bi = {0};
    bi.bV5Size = sizeof(bi);
    bi.bV5Width = size;
    bi.bV5Height = -size;
    bi.bV5Planes = 1;
    bi.bV5BitCount = 32;
    bi.bV5Compression = BI_BITFIELDS;
    bi.bV5RedMask = 0x00FF0000;
    bi.bV5GreenMask = 0x0000FF00;
    bi.bV5BlueMask = 0x000000FF;
    bi.bV5AlphaMask = 0xFF000000;

    HDC hdc = GetDC(NULL);
    DWORD *pixels = NULL;
    HBITMAP hbm_color = CreateDIBSection(hdc, (BITMAPINFO *)&bi, DIB_RGB_COLORS,
                                         (void **)&pixels, NULL, 0);
    ReleaseDC(NULL, hdc);
    if (!hbm_color || !pixels) return NULL;

    BYTE fr = GetRValue(fill_rgb);
    BYTE fg = GetGValue(fill_rgb);
    BYTE fb = GetBValue(fill_rgb);

    double cx = 7.5, cy = 7.5;
    for (int y = 0; y < size; y++) {
        for (int x = 0; x < size; x++) {
            double dx = x - cx;
            double dy = y - cy;
            double dist = sqrt(dx * dx + dy * dy);
            DWORD argb = 0;
            if (dist <= 5.6) {
                argb = (0xFFu << 24) | ((DWORD)fr << 16) | ((DWORD)fg << 8) | (DWORD)fb;
            } else if (dist <= 6.8) {
                /* Dark outline for visibility on light & dark taskbars */
                argb = 0xFF18181Bu;
            } else if (dist <= 7.4) {
                argb = 0x6618181Bu;
            }
            pixels[y * size + x] = argb;
        }
    }

    HBITMAP hbm_mask = CreateBitmap(size, size, 1, 1, NULL);
    ICONINFO ii = {0};
    ii.fIcon = TRUE;
    ii.hbmMask = hbm_mask;
    ii.hbmColor = hbm_color;
    HICON icon = CreateIconIndirect(&ii);

    DeleteObject(hbm_color);
    DeleteObject(hbm_mask);
    return icon;
}

static const unsigned char *get_glyph_4x7(wchar_t ch) {
    /* 4-bit wide x 7-row bitmap font for razor-sharp 16x16 tray icons */
    static const unsigned char g_0[7] = {0x6, 0x9, 0x9, 0x9, 0x9, 0x9, 0x6};
    static const unsigned char g_1[7] = {0x2, 0x6, 0x2, 0x2, 0x2, 0x2, 0x7};
    static const unsigned char g_2[7] = {0x6, 0x9, 0x1, 0x2, 0x4, 0x8, 0xF};
    static const unsigned char g_3[7] = {0xE, 0x1, 0x1, 0x6, 0x1, 0x1, 0xE};
    static const unsigned char g_4[7] = {0x9, 0x9, 0x9, 0xF, 0x1, 0x1, 0x1};
    static const unsigned char g_5[7] = {0xF, 0x8, 0x8, 0xE, 0x1, 0x1, 0xE};
    static const unsigned char g_6[7] = {0x6, 0x8, 0x8, 0xE, 0x9, 0x9, 0x6};
    static const unsigned char g_7[7] = {0xF, 0x1, 0x2, 0x2, 0x4, 0x4, 0x4};
    static const unsigned char g_8[7] = {0x6, 0x9, 0x9, 0x6, 0x9, 0x9, 0x6};
    static const unsigned char g_9[7] = {0x6, 0x9, 0x9, 0x7, 0x1, 0x1, 0x6};
    static const unsigned char g_plus[7]  = {0x0, 0x2, 0x2, 0xF, 0x2, 0x2, 0x0};
    static const unsigned char g_minus[7] = {0x0, 0x0, 0x0, 0xF, 0x0, 0x0, 0x0};
    static const unsigned char g_dot[7]   = {0x0, 0x0, 0x0, 0x0, 0x0, 0x6, 0x6};
    static const unsigned char g_E[7]     = {0xF, 0x8, 0x8, 0xE, 0x8, 0x8, 0xF};
    static const unsigned char g_R[7]     = {0xE, 0x9, 0x9, 0xE, 0xC, 0xA, 0x9};

    switch (ch) {
        case L'0': return g_0;
        case L'1': return g_1;
        case L'2': return g_2;
        case L'3': return g_3;
        case L'4': return g_4;
        case L'5': return g_5;
        case L'6': return g_6;
        case L'7': return g_7;
        case L'8': return g_8;
        case L'9': return g_9;
        case L'+': return g_plus;
        case L'-': return g_minus;
        case L'.': return g_dot;
        case L'E': return g_E;
        case L'R': return g_R;
        default: return NULL;
    }
}

static const unsigned char *get_glyph_6x11(wchar_t ch) {
    /* 6-bit wide x 11-row chunky bitmap font for 1-2 char 16x16 tray icons */
    static const unsigned char g_0[11] = {0x1E, 0x33, 0x33, 0x33, 0x33, 0x33, 0x33, 0x33, 0x33, 0x33, 0x1E};
    static const unsigned char g_1[11] = {0x0C, 0x1C, 0x3C, 0x0C, 0x0C, 0x0C, 0x0C, 0x0C, 0x0C, 0x3F, 0x3F};
    static const unsigned char g_2[11] = {0x1E, 0x33, 0x33, 0x03, 0x06, 0x0C, 0x18, 0x30, 0x30, 0x3F, 0x3F};
    static const unsigned char g_3[11] = {0x3E, 0x3E, 0x03, 0x03, 0x1E, 0x1E, 0x03, 0x03, 0x03, 0x3E, 0x3E};
    static const unsigned char g_4[11] = {0x33, 0x33, 0x33, 0x33, 0x3F, 0x3F, 0x03, 0x03, 0x03, 0x03, 0x03};
    static const unsigned char g_5[11] = {0x3F, 0x3F, 0x30, 0x30, 0x3E, 0x3E, 0x03, 0x03, 0x03, 0x3E, 0x3E};
    static const unsigned char g_6[11] = {0x1E, 0x30, 0x30, 0x30, 0x3E, 0x3E, 0x33, 0x33, 0x33, 0x33, 0x1E};
    static const unsigned char g_7[11] = {0x3F, 0x3F, 0x03, 0x03, 0x06, 0x06, 0x0C, 0x0C, 0x18, 0x18, 0x18};
    static const unsigned char g_8[11] = {0x1E, 0x33, 0x33, 0x33, 0x1E, 0x1E, 0x33, 0x33, 0x33, 0x33, 0x1E};
    static const unsigned char g_9[11] = {0x1E, 0x33, 0x33, 0x33, 0x33, 0x1F, 0x1F, 0x03, 0x03, 0x03, 0x1E};
    static const unsigned char g_plus[11]  = {0x00, 0x00, 0x0C, 0x0C, 0x3F, 0x3F, 0x0C, 0x0C, 0x00, 0x00, 0x00};
    static const unsigned char g_minus[11] = {0x00, 0x00, 0x00, 0x00, 0x3F, 0x3F, 0x00, 0x00, 0x00, 0x00, 0x00};

    switch (ch) {
        case L'0': return g_0;
        case L'1': return g_1;
        case L'2': return g_2;
        case L'3': return g_3;
        case L'4': return g_4;
        case L'5': return g_5;
        case L'6': return g_6;
        case L'7': return g_7;
        case L'8': return g_8;
        case L'9': return g_9;
        case L'+': return g_plus;
        case L'-': return g_minus;
        default: return NULL;
    }
}

static HICON create_text_icon(const wchar_t *text, COLORREF text_rgb,
                              bool bg_transparent, COLORREF bg_rgb) {
    int size = GetSystemMetrics(SM_CXSMICON);
    if (size < 16) size = 16;
    if (size > 64) size = 64;

    BITMAPV5HEADER bi = {0};
    bi.bV5Size = sizeof(bi);
    bi.bV5Width = size;
    bi.bV5Height = -size;
    bi.bV5Planes = 1;
    bi.bV5BitCount = 32;
    bi.bV5Compression = BI_BITFIELDS;
    bi.bV5RedMask = 0x00FF0000;
    bi.bV5GreenMask = 0x0000FF00;
    bi.bV5BlueMask = 0x000000FF;
    bi.bV5AlphaMask = 0xFF000000;

    HDC screen_dc = GetDC(NULL);
    DWORD *out_px = NULL;
    HBITMAP hbm_out = CreateDIBSection(screen_dc, (BITMAPINFO *)&bi, DIB_RGB_COLORS,
                                       (void **)&out_px, NULL, 0);
    if (!hbm_out || !out_px) {
        ReleaseDC(NULL, screen_dc);
        return NULL;
    }

    BYTE tr = GetRValue(text_rgb), tg = GetGValue(text_rgb), tb = GetBValue(text_rgb);
    BYTE br = GetRValue(bg_rgb), bg = GetGValue(bg_rgb), bb = GetBValue(bg_rgb);
    DWORD fg_argb = (0xFFu << 24) | ((DWORD)tr << 16) | ((DWORD)tg << 8) | (DWORD)tb;
    DWORD bg_argb = (0xFFu << 24) | ((DWORD)br << 16) | ((DWORD)bg << 8) | (DWORD)bb;

    /* Fill background */
    for (int y = 0; y < size; y++) {
        for (int x = 0; x < size; x++) {
            if (bg_transparent) {
                out_px[y * size + x] = 0;
            } else if ((x == 0 || x == size - 1) && (y == 0 || y == size - 1)) {
                out_px[y * size + x] = 0; /* 1px rounded corners */
            } else {
                out_px[y * size + x] = bg_argb;
            }
        }
    }

    size_t len = wcslen(text);
    if (size <= 24 && len > 0 && len <= 2 &&
        get_glyph_6x11(text[0]) != NULL &&
        (len == 1 || get_glyph_6x11(text[1]) != NULL)) {
        /* Extra chunky 6x11 bitmap font for 1-2 char tray icons */
        int char_w = 6;
        int gap = 2;
        int total_w = (int)len * char_w + ((int)len - 1) * gap;
        int start_x = (size - total_w) / 2;
        int start_y = (size - 11) / 2;

        for (size_t i = 0; i < len; i++) {
            const unsigned char *glyph = get_glyph_6x11(text[i]);
            int gx = start_x + (int)i * (char_w + gap);
            for (int row = 0; row < 11; row++) {
                unsigned char bits = glyph[row];
                for (int col = 0; col < char_w; col++) {
                    if (bits & (1 << (5 - col))) {
                        int px = gx + col;
                        int py = start_y + row;
                        if (px >= 0 && px < size && py >= 0 && py < size) {
                            out_px[py * size + px] = fg_argb;
                        }
                    }
                }
            }
        }
        ReleaseDC(NULL, screen_dc);
    } else if (size <= 24 && len > 0 && len <= 4) {
        /* Crisp pixel-aligned 4x7 bitmap font for 16x16 / 20x20 / 24x24 trays */
        int char_w = (len == 4) ? 3 : 4;
        int gap = 1;
        int total_w = (int)len * char_w + ((int)len - 1) * gap;
        int start_x = (size - total_w) / 2;
        int start_y = (size - 7) / 2;

        for (size_t i = 0; i < len; i++) {
            const unsigned char *glyph = get_glyph_4x7(text[i]);
            if (!glyph) continue;
            int gx = start_x + (int)i * (char_w + gap);
            for (int row = 0; row < 7; row++) {
                unsigned char bits = glyph[row];
                for (int col = 0; col < char_w; col++) {
                    int bit_idx = (char_w == 3) ? (2 - col) : (3 - col);
                    if (bits & (1 << bit_idx)) {
                        int px = gx + col;
                        int py = start_y + row;
                        if (px >= 0 && px < size && py >= 0 && py < size) {
                            out_px[py * size + px] = fg_argb;
                        }
                    }
                }
            }
        }
        ReleaseDC(NULL, screen_dc);
    } else {
        /* High-DPI (>= 25px) anti-aliased Segoe UI */
        HDC mem_dc = CreateCompatibleDC(screen_dc);
        DWORD *text_px = NULL;
        HBITMAP hbm_text = CreateDIBSection(screen_dc, (BITMAPINFO *)&bi, DIB_RGB_COLORS,
                                            (void **)&text_px, NULL, 0);
        ReleaseDC(NULL, screen_dc);

        if (mem_dc && hbm_text && text_px) {
            memset(text_px, 0, (size_t)size * size * sizeof(DWORD));
            HGDIOBJ old_bm = SelectObject(mem_dc, hbm_text);
            int font_h = (len <= 2) ? -(size * 5 / 8) : (len == 3 ? -(size / 2) : -(size * 2 / 5));
            HFONT font = CreateFontW(font_h, 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE,
                                     DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                                     ANTIALIASED_QUALITY, DEFAULT_PITCH, L"Segoe UI");
            HGDIOBJ old_font = SelectObject(mem_dc, font);
            SetBkMode(mem_dc, TRANSPARENT);
            SetTextColor(mem_dc, RGB(255, 255, 255));
            RECT rc = {0, 0, size, size};
            DrawTextW(mem_dc, text, -1, &rc, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
            GdiFlush();
            SelectObject(mem_dc, old_font);
            SelectObject(mem_dc, old_bm);
            DeleteObject(font);

            for (int y = 0; y < size; y++) {
                for (int x = 0; x < size; x++) {
                    if (!bg_transparent && (x == 0 || x == size - 1) && (y == 0 || y == size - 1)) {
                        continue;
                    }
                    DWORD p = text_px[y * size + x];
                    BYTE cov = (BYTE)((p >> 16) & 0xFF);
                    BYTE pg = (BYTE)((p >> 8) & 0xFF);
                    BYTE pb = (BYTE)(p & 0xFF);
                    if (pg > cov) cov = pg;
                    if (pb > cov) cov = pb;
                    if (cov == 0) continue;

                    if (bg_transparent) {
                        BYTE r = (BYTE)((tr * cov) / 255);
                        BYTE g = (BYTE)((tg * cov) / 255);
                        BYTE b = (BYTE)((tb * cov) / 255);
                        out_px[y * size + x] = ((DWORD)cov << 24) | ((DWORD)r << 16) | ((DWORD)g << 8) | (DWORD)b;
                    } else {
                        BYTE r = (BYTE)((tr * cov + br * (255 - cov)) / 255);
                        BYTE g = (BYTE)((tg * cov + bg * (255 - cov)) / 255);
                        BYTE b = (BYTE)((tb * cov + bb * (255 - cov)) / 255);
                        out_px[y * size + x] = (0xFFu << 24) | ((DWORD)r << 16) | ((DWORD)g << 8) | (DWORD)b;
                    }
                }
            }
        }
        if (hbm_text) DeleteObject(hbm_text);
        if (mem_dc) DeleteDC(mem_dc);
    }

    HBITMAP hbm_mask = CreateBitmap(size, size, 1, 1, NULL);
    ICONINFO ii = {0};
    ii.fIcon = TRUE;
    ii.hbmMask = hbm_mask;
    ii.hbmColor = hbm_out;
    HICON icon = CreateIconIndirect(&ii);

    DeleteObject(hbm_out);
    DeleteObject(hbm_mask);
    return icon;
}

static HICON get_active_tray_icon(const AppState *state) {
    if (state->cfg.tray_icon_mode != TRAY_MODE_DELTA) {
        return g_icons[state->icon_state];
    }

    wchar_t label[16] = L"...";
    COLORREF col = RGB(161, 161, 170);

    if (!state->current.valid) {
        if (state->current.error_msg[0] != '\0') {
            wcsncpy(label, L"ERR", ARRAYSIZE(label) - 1);
            col = state->cfg.tray_color_err;
        }
    } else {
        int delta = 0;
        bool found = false;
        compute_tray_delta(&state->current, &state->cfg, &delta, &found);
        if (!found) {
            wcsncpy(label, L"--", ARRAYSIZE(label) - 1);
            col = state->cfg.tray_color_ok;
        } else if (!state->cfg.tray_show_sign) {
            int abs_d = (delta < 0) ? -delta : delta;
            _snwprintf(label, ARRAYSIZE(label), L"%d", abs_d);
            col = (delta < 0) ? state->cfg.tray_color_warn : state->cfg.tray_color_ok;
        } else if (delta >= 100) {
            wcsncpy(label, L"100", ARRAYSIZE(label) - 1);
            col = state->cfg.tray_color_ok;
        } else if (delta > 0) {
            _snwprintf(label, ARRAYSIZE(label), L"+%d", delta);
            col = state->cfg.tray_color_ok;
        } else if (delta == 0) {
            wcsncpy(label, L"0", ARRAYSIZE(label) - 1);
            col = state->cfg.tray_color_ok;
        } else {
            _snwprintf(label, ARRAYSIZE(label), L"%d", delta);
            col = state->cfg.tray_color_warn;
        }
    }
    label[ARRAYSIZE(label) - 1] = L'\0';

    HICON next = create_text_icon(label, col, state->cfg.tray_bg_transparent,
                                  state->cfg.tray_bg_color);
    if (next) {
        if (g_dynamic_icon) DestroyIcon(g_dynamic_icon);
        g_dynamic_icon = next;
        return g_dynamic_icon;
    }
    return g_icons[state->icon_state];
}

static void format_countdown(time_t target_utc, time_t now_utc, char *buf, size_t sz) {
    double diff = difftime(target_utc, now_utc);
    if (diff <= 0) {
        snprintf(buf, sz, "now");
        return;
    }
    long sec = (long)diff;
    long days = sec / 86400;
    long hours = (sec % 86400) / 3600;
    long mins = (sec % 3600) / 60;
    if (days > 0) {
        snprintf(buf, sz, "%ldd %ldh", days, hours);
    } else if (hours > 0) {
        snprintf(buf, sz, "%ldh %ldm", hours, mins);
    } else {
        snprintf(buf, sz, "%ldm", mins);
    }
}

static void add_tray_icon(HWND hwnd, const AppState *state) {
    NOTIFYICONDATAW nid = {0};
    nid.cbSize = sizeof(nid);
    nid.hWnd = hwnd;
    nid.uID = 1;
    nid.uFlags = NIF_MESSAGE | NIF_ICON | NIF_TIP;
    nid.uCallbackMessage = WM_TRAYICON;
    nid.hIcon = get_active_tray_icon(state);
    wcsncpy(nid.szTip, L"Agy Quota Monitor", ARRAYSIZE(nid.szTip) - 1);
    Shell_NotifyIconW(NIM_ADD, &nid);
}

static void draw_popup_contents(HDC hdc, const RECT *rc, const AppState *state) {
    SetBkMode(hdc, TRANSPARENT);

    /* Background */
    HBRUSH bg = CreateSolidBrush(RGB(24, 24, 27));
    FillRect(hdc, rc, bg);
    DeleteObject(bg);

    int pad = 14;
    int w = rc->right - rc->left;

    /* Header */
    SelectObject(hdc, g_font_title);
    SetTextColor(hdc, RGB(244, 244, 245));
    RECT r_title = {pad, 12, w - 90, 36};
    const wchar_t *title_text = (state->launch_popup_close_utc > 0)
                                    ? L"Agy Monitor Started"
                                    : L"Agy Quota Monitor";
    DrawTextW(hdc, title_text, -1, &r_title, DT_LEFT | DT_VCENTER | DT_SINGLELINE);

    /* Status pill */
    wchar_t badge_buf[64];
    const wchar_t *badge = L"OK";
    COLORREF badge_col = RGB(34, 197, 94);
    if (state->icon_state == ICON_STATE_ERROR) {
        badge = L"ERROR";
        badge_col = RGB(239, 68, 68);
    } else if (state->icon_state == ICON_STATE_WARN) {
        badge = L"BELOW BASELINE";
        badge_col = RGB(245, 158, 11);
    } else if (state->launch_popup_close_utc > 0) {
        double rem = difftime(state->launch_popup_close_utc, time(NULL));
        int sec_left = (rem > 0) ? (int)ceil(rem) : 0;
        _snwprintf(badge_buf, ARRAYSIZE(badge_buf), L"RUNNING - closing in %ds", sec_left);
        badge_buf[ARRAYSIZE(badge_buf) - 1] = L'\0';
        badge = badge_buf;
        badge_col = RGB(56, 189, 248); /* Sky blue accent */
    }
    SelectObject(hdc, g_font_small);
    SetTextColor(hdc, badge_col);
    RECT r_badge = {pad, 34, w - 90, 50};
    DrawTextW(hdc, badge, -1, &r_badge, DT_LEFT | DT_SINGLELINE);

    int y = 56;
    time_t now_utc = time(NULL);

    if (!state->current.valid) {
        /* Error card */
        RECT card = {pad, y, w - pad, y + 170};
        HBRUSH err_bg = CreateSolidBrush(RGB(69, 10, 10));
        HPEN err_pen = CreatePen(PS_SOLID, 1, RGB(239, 68, 68));
        SelectObject(hdc, err_bg);
        SelectObject(hdc, err_pen);
        RoundRect(hdc, card.left, card.top, card.right, card.bottom, 8, 8);
        DeleteObject(err_bg);
        DeleteObject(err_pen);

        SelectObject(hdc, g_font_bold);
        SetTextColor(hdc, RGB(254, 202, 202));
        RECT r_eh = {card.left + 10, card.top + 8, card.right - 10, card.top + 28};
        DrawTextW(hdc, L"Failed to read 'agy usage':", -1, &r_eh, DT_LEFT | DT_SINGLELINE);

        wchar_t werr[512];
        MultiByteToWideChar(CP_UTF8, 0,
                            state->current.error_msg[0] ? state->current.error_msg : "Unknown error",
                            -1, werr, ARRAYSIZE(werr));
        SelectObject(hdc, g_font_body);
        SetTextColor(hdc, RGB(254, 226, 226));
        RECT r_em = {card.left + 10, card.top + 30, card.right - 10, card.top + 85};
        DrawTextW(hdc, werr, -1, &r_em, DT_LEFT | DT_WORDBREAK);

        if (state->current.raw_output[0] != '\0') {
            wchar_t wraw[512];
            MultiByteToWideChar(CP_UTF8, 0, state->current.raw_output, -1, wraw, ARRAYSIZE(wraw));
            SelectObject(hdc, g_font_small);
            SetTextColor(hdc, RGB(212, 212, 216));
            RECT r_raw = {card.left + 10, card.top + 90, card.right - 10, card.bottom - 8};
            DrawTextW(hdc, wraw, -1, &r_raw, DT_LEFT | DT_WORDBREAK | DT_END_ELLIPSIS);
        }
        y = card.bottom + 12;
    } else {
        for (int i = 0; i < state->current.count; i++) {
            const QuotaEntry *e = &state->current.entries[i];
            RECT card = {pad, y, w - pad, y + 60};
            COLORREF border_col = e->below_baseline ? RGB(245, 158, 11) : RGB(63, 63, 70);
            HBRUSH cbg = CreateSolidBrush(RGB(39, 39, 42));
            HPEN cpen = CreatePen(PS_SOLID, 1, border_col);
            SelectObject(hdc, cbg);
            SelectObject(hdc, cpen);
            RoundRect(hdc, card.left, card.top, card.right, card.bottom, 8, 8);
            DeleteObject(cbg);
            DeleteObject(cpen);

            char line1[140];
            snprintf(line1, sizeof(line1), "%s - %s", e->model, e->limit_type);
            wchar_t wline1[140];
            MultiByteToWideChar(CP_UTF8, 0, line1, -1, wline1, ARRAYSIZE(wline1));

            SelectObject(hdc, g_font_bold);
            SetTextColor(hdc, RGB(244, 244, 245));
            RECT r_l1 = {card.left + 10, card.top + 6, card.right - 130, card.top + 24};
            DrawTextW(hdc, wline1, -1, &r_l1, DT_LEFT | DT_SINGLELINE | DT_END_ELLIPSIS);

            if (state->has_change[i]) {
                int sec = state->change_sec[i];
                char span[16];
                if (sec >= 86400) {
                    snprintf(span, sizeof(span), "%dd", sec / 86400);
                } else if (sec >= 3600) {
                    snprintf(span, sizeof(span), "%dh", sec / 3600);
                } else {
                    int m = sec / 60;
                    if (m < 1) m = 1;
                    snprintf(span, sizeof(span), "%dm", m);
                }
                char chg[32];
                snprintf(chg, sizeof(chg), "%+d%%/%s", state->change_pct[i], span);
                wchar_t wchg[32];
                MultiByteToWideChar(CP_UTF8, 0, chg, -1, wchg, ARRAYSIZE(wchg));
                SelectObject(hdc, g_font_small);
                SetTextColor(hdc, (state->change_pct[i] < 0) ? RGB(251, 191, 36) : RGB(161, 161, 170));
                RECT r_chg = {card.right - 128, card.top + 7, card.right - 56, card.top + 24};
                DrawTextW(hdc, wchg, -1, &r_chg, DT_RIGHT | DT_SINGLELINE);
            }

            SelectObject(hdc, g_font_bold);
            wchar_t wpct[16];
            _snwprintf(wpct, ARRAYSIZE(wpct), L"%d%%", e->remaining_pct);
            SetTextColor(hdc, e->below_baseline ? RGB(251, 191, 36) : RGB(74, 222, 128));
            RECT r_pct = {card.right - 54, card.top + 6, card.right - 10, card.top + 24};
            DrawTextW(hdc, wpct, -1, &r_pct, DT_RIGHT | DT_SINGLELINE);

            /* Progress bar */
            int bar_l = card.left + 10;
            int bar_r = card.right - 10;
            int bar_t = card.top + 28;
            int bar_b = card.top + 36;
            RECT r_bar_bg = {bar_l, bar_t, bar_r, bar_b};
            HBRUSH bar_bg = CreateSolidBrush(RGB(24, 24, 27));
            FillRect(hdc, &r_bar_bg, bar_bg);
            DeleteObject(bar_bg);

            int fill_w = (int)((bar_r - bar_l) * (e->remaining_pct / 100.0));
            if (fill_w > 0) {
                RECT r_fill = {bar_l, bar_t, bar_l + fill_w, bar_b};
                HBRUSH fbr = CreateSolidBrush(e->below_baseline ? RGB(245, 158, 11) : RGB(34, 197, 94));
                FillRect(hdc, &r_fill, fbr);
                DeleteObject(fbr);
            }
            if (e->is_weekly) {
                int bx = bar_l + (int)((bar_r - bar_l) * (e->baseline_pct / 100.0));
                HPEN bpen = CreatePen(PS_SOLID, 2, RGB(244, 244, 245));
                SelectObject(hdc, bpen);
                MoveToEx(hdc, bx, bar_t - 2, NULL);
                LineTo(hdc, bx, bar_b + 2);
                DeleteObject(bpen);
            }

            /* Sub-info: reset countdown + baseline */
            char cd[32], sub[140];
            if (e->reset_utc == 0) {
                if (e->is_weekly) {
                    snprintf(sub, sizeof(sub), "Baseline: %.1f%% (%+.1f%%)   |   Window not started",
                             e->baseline_pct, e->delta_pct);
                } else {
                    snprintf(sub, sizeof(sub), "Window not started");
                }
            } else {
                format_countdown(e->reset_utc, now_utc, cd, sizeof(cd));
                if (e->is_weekly) {
                    snprintf(sub, sizeof(sub), "Baseline: %.1f%% (%+.1f%%)   |   Resets in %s",
                             e->baseline_pct, e->delta_pct, cd);
                } else {
                    snprintf(sub, sizeof(sub), "Resets in %s", cd);
                }
            }
            wchar_t wsub[140];
            MultiByteToWideChar(CP_UTF8, 0, sub, -1, wsub, ARRAYSIZE(wsub));
            SelectObject(hdc, g_font_small);
            SetTextColor(hdc, e->below_baseline ? RGB(253, 224, 71) : RGB(161, 161, 170));
            RECT r_sub = {card.left + 10, card.top + 40, card.right - 10, card.bottom - 4};
            DrawTextW(hdc, wsub, -1, &r_sub, DT_LEFT | DT_SINGLELINE);

            y += 66;
        }
    }

    /* Footer info */
    char foot[128] = "Waiting for first check...";
    if (state->current.fetched_utc > 0) {
        struct tm tm_loc;
        char tbuf[16] = "--:--:--";
        if (localtime_s(&tm_loc, &state->current.fetched_utc) == 0) {
            strftime(tbuf, sizeof(tbuf), "%H:%M:%S", &tm_loc);
        }
        char ncd[32];
        format_countdown(state->next_check_utc, now_utc, ncd, sizeof(ncd));
        snprintf(foot, sizeof(foot), "Checked: %s  |  Next: %s (%dm)",
                 tbuf, state->check_in_progress ? "running..." : ncd,
                 state->next_interval_sec / 60);
    }
    wchar_t wfoot[128];
    MultiByteToWideChar(CP_UTF8, 0, foot, -1, wfoot, ARRAYSIZE(wfoot));
    SelectObject(hdc, g_font_small);
    SetTextColor(hdc, RGB(161, 161, 170));
    RECT r_foot = {pad, rc->bottom - 62, w - pad, rc->bottom - 44};
    DrawTextW(hdc, wfoot, -1, &r_foot, DT_LEFT | DT_SINGLELINE);
}

static LRESULT CALLBACK btn_subclass_proc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
        case WM_MOUSEMOVE:
            if (g_hover_btn != hwnd) {
                g_hover_btn = hwnd;
                TRACKMOUSEEVENT tme = {0};
                tme.cbSize = sizeof(tme);
                tme.dwFlags = TME_LEAVE;
                tme.hwndTrack = hwnd;
                TrackMouseEvent(&tme);
                InvalidateRect(hwnd, NULL, FALSE);
            }
            break;
        case WM_MOUSELEAVE:
            if (g_hover_btn == hwnd) {
                g_hover_btn = NULL;
                InvalidateRect(hwnd, NULL, FALSE);
            }
            break;
        case WM_SETCURSOR:
            SetCursor(LoadCursorW(NULL, IDC_HAND));
            return TRUE;
    }
    return CallWindowProcW(g_orig_btn_proc, hwnd, msg, wParam, lParam);
}

static void draw_dark_button(const DRAWITEMSTRUCT *dis) {
    HDC hdc = dis->hDC;
    RECT rc = dis->rcItem;
    bool pressed = (dis->itemState & ODS_SELECTED) != 0;
    bool focused = (dis->itemState & ODS_FOCUS) != 0;
    bool hovered = (dis->hwndItem == g_hover_btn);

    HBRUSH outer_bg = CreateSolidBrush(RGB(24, 24, 27));
    FillRect(hdc, &rc, outer_bg);
    DeleteObject(outer_bg);

    COLORREF fill_col = pressed ? RGB(82, 82, 91)
                                : (hovered ? RGB(54, 54, 62) : RGB(39, 39, 42));
    COLORREF border_col = hovered ? RGB(113, 113, 122)
                                  : (focused ? RGB(96, 96, 106) : RGB(63, 63, 70));
    HBRUSH fill = CreateSolidBrush(fill_col);
    HPEN pen = CreatePen(PS_SOLID, 1, border_col);
    HGDIOBJ old_br = SelectObject(hdc, fill);
    HGDIOBJ old_pen = SelectObject(hdc, pen);
    RoundRect(hdc, rc.left, rc.top, rc.right, rc.bottom, 6, 6);
    SelectObject(hdc, old_br);
    SelectObject(hdc, old_pen);
    DeleteObject(fill);
    DeleteObject(pen);

    wchar_t text[64] = {0};
    GetWindowTextW(dis->hwndItem, text, ARRAYSIZE(text));

    SetBkMode(hdc, TRANSPARENT);
    SetTextColor(hdc, RGB(244, 244, 245));
    SelectObject(hdc, g_font_small);
    DrawTextW(hdc, text, -1, &rc, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
}

static LRESULT CALLBACK popup_wnd_proc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
        case WM_DRAWITEM: {
            const DRAWITEMSTRUCT *dis = (const DRAWITEMSTRUCT *)lParam;
            if (dis && dis->CtlType == ODT_BUTTON) {
                draw_dark_button(dis);
                return TRUE;
            }
            break;
        }
        case WM_PAINT: {
            PAINTSTRUCT ps;
            HDC hdc = BeginPaint(hwnd, &ps);
            RECT rc;
            GetClientRect(hwnd, &rc);
            if (g_state) {
                draw_popup_contents(hdc, &rc, g_state);
            }
            EndPaint(hwnd, &ps);
            return 0;
        }
        case WM_COMMAND: {
            int id = LOWORD(wParam);
            if (id == ID_BTN_CLOSE) {
                if (g_state) g_state->launch_popup_close_utc = 0;
                ui_hide_popup();
                return 0;
            } else if (id == ID_BTN_CHECK_NOW || id == ID_BTN_SNOOZE_1H ||
                       id == ID_BTN_SNOOZE_4H || id == ID_BTN_SNOOZE_RESET ||
                       id == ID_BTN_OPEN_ERRLOG) {
                SendMessageW(g_main_hwnd, WM_COMMAND, wParam, lParam);
                return 0;
            }
            break;
        }
        case WM_KEYDOWN:
            if (wParam == VK_ESCAPE) {
                ui_hide_popup();
                return 0;
            }
            break;
        case WM_CLOSE:
            ui_hide_popup();
            return 0;
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

static void register_popup_class(HINSTANCE hInst) {
    static bool registered = false;
    if (registered) return;
    WNDCLASSEXW wc = {0};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = popup_wnd_proc;
    wc.hInstance = hInst;
    wc.hCursor = LoadCursorW(NULL, IDC_ARROW);
    wc.hbrBackground = g_bg_brush;
    wc.lpszClassName = L"AgyMonitorPopupClass";
    RegisterClassExW(&wc);
    registered = true;
}

static void layout_popup_buttons(int width, int height, const AppState *state) {
    SetWindowPos(g_btn_close, NULL, width - 74, 12, 60, 24, SWP_NOZORDER);
    SetWindowPos(g_btn_check, NULL, 14, height - 36, 90, 26, SWP_NOZORDER);

    bool show_snooze = (state->current.valid && state->icon_state == ICON_STATE_WARN);
    ShowWindow(g_btn_s1h, show_snooze ? SW_SHOW : SW_HIDE);
    ShowWindow(g_btn_s4h, show_snooze ? SW_SHOW : SW_HIDE);
    ShowWindow(g_btn_sreset, show_snooze ? SW_SHOW : SW_HIDE);

    if (show_snooze) {
        SetWindowPos(g_btn_s1h, NULL, 112, height - 36, 76, 26, SWP_NOZORDER);
        SetWindowPos(g_btn_s4h, NULL, 194, height - 36, 76, 26, SWP_NOZORDER);
        SetWindowPos(g_btn_sreset, NULL, 276, height - 36, 90, 26, SWP_NOZORDER);
    }

    bool show_errlog = (!state->current.valid);
    ShowWindow(g_btn_errlog, show_errlog ? SW_SHOW : SW_HIDE);
    if (show_errlog) {
        SetWindowPos(g_btn_errlog, NULL, 112, height - 36, 110, 26, SWP_NOZORDER);
    }
}

static int calc_popup_height(const AppState *state) {
    if (!state->current.valid) {
        return 304;
    }
    int rows = state->current.count > 0 ? state->current.count : 1;
    return 56 + rows * 66 + 70;
}

bool ui_init(HINSTANCE hInst, HWND main_hwnd, AppState *state) {
    g_state = state;
    g_main_hwnd = main_hwnd;

    g_icons[ICON_STATE_OK] = create_status_icon(RGB(34, 197, 94));
    g_icons[ICON_STATE_WARN] = create_status_icon(RGB(245, 158, 11));
    g_icons[ICON_STATE_ERROR] = create_status_icon(RGB(239, 68, 68));

    g_bg_brush = CreateSolidBrush(RGB(24, 24, 27));
    g_font_title = CreateFontW(18, 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE,
                               DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                               CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Segoe UI");
    g_font_bold = CreateFontW(15, 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE,
                              DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                              CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Segoe UI");
    g_font_body = CreateFontW(14, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
                              DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                              CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Segoe UI");
    g_font_small = CreateFontW(13, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
                               DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                               CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Segoe UI");

    register_popup_class(hInst);
    add_tray_icon(main_hwnd, state);
    return true;
}

void ui_cleanup(HWND main_hwnd) {
    NOTIFYICONDATAW nid = {0};
    nid.cbSize = sizeof(nid);
    nid.hWnd = main_hwnd;
    nid.uID = 1;
    Shell_NotifyIconW(NIM_DELETE, &nid);

    if (g_popup) DestroyWindow(g_popup);
    for (int i = 0; i < 3; i++) {
        if (g_icons[i]) DestroyIcon(g_icons[i]);
    }
    if (g_dynamic_icon) {
        DestroyIcon(g_dynamic_icon);
        g_dynamic_icon = NULL;
    }
    if (g_font_title) DeleteObject(g_font_title);
    if (g_font_bold) DeleteObject(g_font_bold);
    if (g_font_body) DeleteObject(g_font_body);
    if (g_font_small) DeleteObject(g_font_small);
    if (g_bg_brush) DeleteObject(g_bg_brush);
}

void ui_handle_taskbar_created(HWND main_hwnd, const AppState *state) {
    add_tray_icon(main_hwnd, state);
    ui_update_tray(main_hwnd, state);
}

void ui_update_tray(HWND main_hwnd, const AppState *state) {
    NOTIFYICONDATAW nid = {0};
    nid.cbSize = sizeof(nid);
    nid.hWnd = main_hwnd;
    nid.uID = 1;
    nid.uFlags = NIF_ICON | NIF_TIP;
    nid.hIcon = get_active_tray_icon(state);

    char tip_utf8[128] = "Agy Quota Monitor";
    if (!state->current.valid) {
        if (state->current.error_msg[0]) {
            snprintf(tip_utf8, sizeof(tip_utf8), "AgyMonitor ERROR: %s", state->current.error_msg);
        } else {
            snprintf(tip_utf8, sizeof(tip_utf8), "AgyMonitor: Checking...");
        }
    } else {
        char buf[128] = "Agy:";
        for (int i = 0; i < state->current.count; i++) {
            const QuotaEntry *e = &state->current.entries[i];
            if (e->is_weekly) {
                char tag[4];
                snprintf(tag, sizeof(tag), "%.3s", e->model);
                char part[32];
                snprintf(part, sizeof(part), " %s %d%%", tag, e->remaining_pct);
                strncat(buf, part, sizeof(buf) - strlen(buf) - 1);
            }
        }
        snprintf(tip_utf8, sizeof(tip_utf8), "%s", buf);
    }

    MultiByteToWideChar(CP_UTF8, 0, tip_utf8, -1, nid.szTip, ARRAYSIZE(nid.szTip));
    nid.szTip[ARRAYSIZE(nid.szTip) - 1] = L'\0';
    Shell_NotifyIconW(NIM_MODIFY, &nid);
}

void ui_show_context_menu(HWND main_hwnd, const AppState *state) {
    HMENU menu = CreatePopupMenu();
    AppendMenuW(menu, MF_STRING, ID_MENU_SHOW, L"Show Status");
    SetMenuDefaultItem(menu, ID_MENU_SHOW, FALSE);
    AppendMenuW(menu, MF_STRING, ID_MENU_CHECK_NOW, L"Check Now");
    AppendMenuW(menu, MF_STRING, ID_MENU_OPEN_LOGS, L"Open Logs Folder");
    AppendMenuW(menu, MF_STRING, ID_MENU_OPEN_CONFIG, L"Open Config (INI)");
    AppendMenuW(menu, MF_STRING | (state->cfg.tray_icon_mode == TRAY_MODE_DELTA ? MF_CHECKED : 0),
                ID_MENU_TOGGLE_ICON_MODE, L"Delta Text Tray Icon");
    AppendMenuW(menu, MF_STRING | (is_startup_enabled() ? MF_CHECKED : 0),
                ID_MENU_STARTUP, L"Start with Windows");
    AppendMenuW(menu, MF_STRING | (state->snooze_count > 0 ? 0 : MF_GRAYED),
                ID_MENU_CLEAR_SNOOZE, L"Clear Snoozes");
    AppendMenuW(menu, MF_SEPARATOR, 0, NULL);
    AppendMenuW(menu, MF_STRING, ID_MENU_EXIT, L"Exit");

    POINT pt;
    GetCursorPos(&pt);
    SetForegroundWindow(main_hwnd);
    TrackPopupMenu(menu, TPM_RIGHTBUTTON | TPM_BOTTOMALIGN, pt.x, pt.y, 0, main_hwnd, NULL);
    PostMessageW(main_hwnd, WM_NULL, 0, 0);
    DestroyMenu(menu);
}

static void format_snooze_label(int sec, wchar_t *buf, size_t cch) {
    if (sec >= 86400 && (sec % 86400) == 0) {
        _snwprintf(buf, cch, L"Snooze %dd", sec / 86400);
    } else if (sec >= 3600 && (sec % 3600) == 0) {
        _snwprintf(buf, cch, L"Snooze %dh", sec / 3600);
    } else {
        int mins = sec / 60;
        if (mins < 1) mins = 1;
        _snwprintf(buf, cch, L"Snooze %dm", mins);
    }
    buf[cch - 1] = L'\0';
}

static void update_snooze_button_labels(const AppState *state) {
    if (!g_btn_s1h || !g_btn_s4h) return;
    wchar_t lbl1[32], lbl2[32];
    format_snooze_label(state->cfg.snooze_1_sec, lbl1, ARRAYSIZE(lbl1));
    format_snooze_label(state->cfg.snooze_2_sec, lbl2, ARRAYSIZE(lbl2));
    SetWindowTextW(g_btn_s1h, lbl1);
    SetWindowTextW(g_btn_s4h, lbl2);
}

void ui_show_popup(HINSTANCE hInst, HWND main_hwnd, AppState *state, bool activate) {
    g_state = state;
    g_main_hwnd = main_hwnd;

    const int width = 406;
    int height = calc_popup_height(state);

    RECT wa;
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &wa, 0);
    int x = wa.right - width - 12;
    int y = wa.bottom - height - 12;

    if (!g_popup) {
        g_popup = CreateWindowExW(
            WS_EX_TOPMOST | WS_EX_TOOLWINDOW,
            L"AgyMonitorPopupClass",
            L"Agy Quota Monitor",
            WS_POPUP | WS_BORDER,
            x, y, width, height,
            main_hwnd, NULL, hInst, NULL
        );

        g_btn_close = CreateWindowW(L"BUTTON", L"Close", WS_CHILD | WS_VISIBLE | BS_OWNERDRAW,
                                    0, 0, 60, 24, g_popup, (HMENU)ID_BTN_CLOSE, hInst, NULL);
        g_btn_check = CreateWindowW(L"BUTTON", L"Check Now", WS_CHILD | WS_VISIBLE | BS_OWNERDRAW,
                                    0, 0, 90, 26, g_popup, (HMENU)ID_BTN_CHECK_NOW, hInst, NULL);
        g_btn_s1h = CreateWindowW(L"BUTTON", L"Snooze 1h", WS_CHILD | BS_OWNERDRAW,
                                  0, 0, 76, 26, g_popup, (HMENU)ID_BTN_SNOOZE_1H, hInst, NULL);
        g_btn_s4h = CreateWindowW(L"BUTTON", L"Snooze 4h", WS_CHILD | BS_OWNERDRAW,
                                  0, 0, 76, 26, g_popup, (HMENU)ID_BTN_SNOOZE_4H, hInst, NULL);
        g_btn_sreset = CreateWindowW(L"BUTTON", L"Until Reset", WS_CHILD | BS_OWNERDRAW,
                                     0, 0, 90, 26, g_popup, (HMENU)ID_BTN_SNOOZE_RESET, hInst, NULL);
        g_btn_errlog = CreateWindowW(L"BUTTON", L"Open Error Log", WS_CHILD | BS_OWNERDRAW,
                                     0, 0, 110, 26, g_popup, (HMENU)ID_BTN_OPEN_ERRLOG, hInst, NULL);

        SendMessageW(g_btn_close, WM_SETFONT, (WPARAM)g_font_small, TRUE);
        SendMessageW(g_btn_check, WM_SETFONT, (WPARAM)g_font_small, TRUE);
        SendMessageW(g_btn_s1h, WM_SETFONT, (WPARAM)g_font_small, TRUE);
        SendMessageW(g_btn_s4h, WM_SETFONT, (WPARAM)g_font_small, TRUE);
        SendMessageW(g_btn_sreset, WM_SETFONT, (WPARAM)g_font_small, TRUE);
        SendMessageW(g_btn_errlog, WM_SETFONT, (WPARAM)g_font_small, TRUE);

        HWND btns[6] = {g_btn_close, g_btn_check, g_btn_s1h, g_btn_s4h, g_btn_sreset, g_btn_errlog};
        for (int i = 0; i < 6; i++) {
            WNDPROC prev = (WNDPROC)SetWindowLongPtrW(btns[i], GWLP_WNDPROC, (LONG_PTR)btn_subclass_proc);
            if (!g_orig_btn_proc) g_orig_btn_proc = prev;
        }
    }

    update_snooze_button_labels(state);
    SetWindowPos(g_popup, HWND_TOPMOST, x, y, width, height,
                 activate ? SWP_SHOWWINDOW : (SWP_SHOWWINDOW | SWP_NOACTIVATE));
    layout_popup_buttons(width, height, state);
    InvalidateRect(g_popup, NULL, TRUE);
    if (activate) {
        SetForegroundWindow(g_popup);
    }
}

void ui_hide_popup(void) {
    if (g_popup) {
        ShowWindow(g_popup, SW_HIDE);
    }
}

void ui_refresh_popup(const AppState *state) {
    if (g_popup && IsWindowVisible(g_popup)) {
        const int width = 382;
        int height = calc_popup_height(state);
        RECT wa;
        SystemParametersInfoW(SPI_GETWORKAREA, 0, &wa, 0);
        int x = wa.right - width - 12;
        int y = wa.bottom - height - 12;
        update_snooze_button_labels(state);
        SetWindowPos(g_popup, HWND_TOPMOST, x, y, width, height, SWP_NOACTIVATE);
        layout_popup_buttons(width, height, state);
        InvalidateRect(g_popup, NULL, TRUE);
    }
}

bool ui_is_popup_visible(void) {
    return (g_popup != NULL && IsWindowVisible(g_popup));
}
