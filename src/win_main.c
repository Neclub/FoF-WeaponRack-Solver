#include "app_internal.h"

static int copy_clipboard(const char *text) {
    int n;
    int wn;
    wchar_t *wide;
    HGLOBAL hansi;
    HGLOBAL hwide;
    char *pa;
    wchar_t *pw;
    int opened = 0;
    if (!text) text = "";
    n = (int)strlen(text);
    wide = (wchar_t *)malloc(((size_t)n + 1) * sizeof(wchar_t));
    if (!wide) return 0;
    wn = MultiByteToWideChar(CP_ACP, 0, text, n + 1, wide, n + 1);
    if (wn <= 0) {
        free(wide);
        return 0;
    }
    for (int i = 0; i < 10; i++) {
        if (OpenClipboard(g_hwnd)) {
            opened = 1;
            break;
        }
        Sleep(15);
    }
    if (!opened) {
        free(wide);
        return 0;
    }
    EmptyClipboard();
    hansi = GlobalAlloc(GMEM_MOVEABLE, (SIZE_T)n + 1);
    hwide = GlobalAlloc(GMEM_MOVEABLE, (SIZE_T)wn * sizeof(wchar_t));
    if (!hansi || !hwide) {
        if (hansi) GlobalFree(hansi);
        if (hwide) GlobalFree(hwide);
        CloseClipboard();
        free(wide);
        return 0;
    }
    pa = (char *)GlobalLock(hansi);
    memcpy(pa, text, (size_t)n + 1);
    GlobalUnlock(hansi);
    pw = (wchar_t *)GlobalLock(hwide);
    memcpy(pw, wide, (size_t)wn * sizeof(wchar_t));
    GlobalUnlock(hwide);
    free(wide);
    if (!SetClipboardData(CF_UNICODETEXT, hwide)) {
        GlobalFree(hwide);
        GlobalFree(hansi);
        CloseClipboard();
        return 0;
    }
    if (!SetClipboardData(CF_TEXT, hansi)) GlobalFree(hansi);
    CloseClipboard();
    return 1;
}

int copy_solution(int automatic) {
    if (!g_has_result || !g_result.paste[0]) {
        if (!automatic) set_error("Nothing to copy.");
        return 0;
    }
    if (!copy_clipboard(g_result.paste)) {
        if (!automatic) set_error("Could not copy to clipboard.");
        return 0;
    }
    log_write("copy", automatic ? "solution (auto)" : "solution");
    if (!automatic) set_error("");
    return 1;
}

void board_totals(int out[3]) {
    out[0] = out[1] = out[2] = 0;
    for (int r = 0; r < 4; r++) {
        for (int s = 0; s < 4; s++) {
            uint8_t c = g_board[r][s];
            if (c >= 1 && c <= 3) out[c - 1]++;
        }
    }
}

int counts_ready(char *status, size_t cap) {
    int t[3];
    const char *names[3] = {"Swords", "Spears", "Axes"};
    int ok;
    board_totals(t);
    ok = t[0] == 4 && t[1] == 4 && t[2] == 4;
    if (!status || cap == 0) return ok;
    if (g_solving) {
        snprintf(status, cap, "Solving");
        return ok;
    }
    if (ok) {
        char key[32];
        vk_to_name(g_hotkeys[HK_SOLVE], key, sizeof(key));
        snprintf(status, cap, "Ready - press %s", key);
        return 1;
    }
    status[0] = 0;
    for (int i = 0; i < 3; i++) {
        char piece[48];
        if (t[i] == 4) continue;
        snprintf(piece, sizeof(piece), "%s%s %d/4", status[0] ? "  |  " : "", names[i], t[i]);
        append_text(status, cap, piece);
    }
    return 0;
}

void hide_result(void) {
    g_has_result = 0;
}

void set_error(const char *msg) {
    copy_str(g_error, sizeof(g_error), msg ? msg : "");
    if (g_hwnd) InvalidateRect(g_hwnd, NULL, FALSE);
}

void place_weapon(uint8_t cell) {
    if (cell >= 1 && cell <= 3) {
        int totals[3];
        uint8_t current = g_board[g_sel_r][g_sel_s];
        const char *names[3] = {"Swords", "Spears", "Axes"};
        board_totals(totals);
        if (totals[cell - 1] >= 4 && current != cell) {
            char msg[48];
            snprintf(msg, sizeof(msg), "Already have 4 %s", names[cell - 1]);
            set_error(msg);
            if (g_hwnd) InvalidateRect(g_hwnd, NULL, FALSE);
            return;
        }
    }
    g_board[g_sel_r][g_sel_s] = cell;
    g_log_rack_mask = 0;
    if (g_sel_s < 3)
        g_sel_s++;
    else if (g_sel_r < 3) {
        g_sel_r++;
        g_sel_s = 0;
    }
    g_board_gen++;
    hide_result();
    set_error("");
    if (g_auto_solve) start_solve(1);
}

void undo_cell(void) {
    if (g_board[g_sel_r][g_sel_s] != 0) {
        g_board[g_sel_r][g_sel_s] = 0;
    } else {
        if (g_sel_s > 0)
            g_sel_s--;
        else if (g_sel_r > 0) {
            g_sel_r--;
            g_sel_s = 3;
        }
        g_board[g_sel_r][g_sel_s] = 0;
    }
    g_log_rack_mask = 0;
    g_board_gen++;
    hide_result();
    set_error("");
    if (g_auto_solve) start_solve(1);
}

void clear_board(void) {
    memset(g_board, 0, sizeof(g_board));
    g_sel_r = 0;
    g_sel_s = 0;
    g_log_rack_mask = 0;
    g_board_gen++;
    hide_result();
    set_error("");
    log_write("clear", "Board cleared");
    if (g_codes_hwnd && IsWindow(g_codes_hwnd)) InvalidateRect(g_codes_hwnd, NULL, FALSE);
}

void app_title_text(char *out, size_t cap) {
    snprintf(out, cap, "%s %s", APP_TITLE, APP_VERSION);
}

static void layout_main(HWND hwnd, HDC hdc) {
    RECT client;
    int pad, gap, width, y, row_h;
    char logline[96];
    char eq[128];
    int totals[3];
    int ready;
    int hint_h;
    int slot_h;
    int solve_on;
    GetClientRect(hwnd, &client);
    g_nhits = 0;
    g_hit_hwnd = hwnd;
    pad = S(16);
    gap = S(10);
    width = client.right - pad * 2;
    if (width < S(240)) width = S(240);
    y = pad - g_scroll;

    row_h = S(32);
    {
        int settings_w = S(96);
        int top_w = S(90);
        int title_w = width - settings_w - top_w - S(16);
        RECT title = rect_xywh(pad, y, title_w > S(80) ? title_w : S(80), S(34));
        int cy = y + (S(34) - row_h) / 2;
        {
            char titled[96];
            app_title_text(titled, sizeof(titled));
            draw_text(hdc, title, titled, COL_TEXT, g_font_title, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
        }
        draw_check(hdc, hwnd, rect_xywh(pad + width - settings_w - gap - top_w, cy, top_w, row_h), "On top", g_topmost,
                   HIT_TOP);
        draw_button(hdc, hwnd, rect_xywh(pad + width - settings_w, cy, settings_w, row_h), "Settings", HIT_SETTINGS, 0, 1,
                    0);
        y += S(36);
    }

    hint_h = draw_hint(hdc, pad, y, width);
    if (hint_h < S(22)) hint_h = S(22);
    y += hint_h + S(8);

    {
        int scan_w = S(114);
        int bx = pad + width;
        int check_w = pad;
        if (g_eq_log_path[0]) {
            bx -= scan_w;
            draw_button(hdc, hwnd, rect_xywh(bx, y, scan_w, row_h), "Scan recent", HIT_SCAN, 0, 1, 0);
        }
        {
            const char *labels[3] = {"Auto solve", "Auto demo", "Auto codes"};
            int states[3] = {g_auto_solve, g_auto_demo, g_auto_codes};
            int ids[3] = {HIT_AUTO, HIT_AUTODEMO, HIT_AUTOCODES};
            for (int i = 0; i < 3; i++) {
                int w = S(16) + S(8) + text_span(hdc, g_font, labels[i]) + S(4);
                if (check_w + w > bx - gap) w = bx - gap - check_w;
                if (w < S(20)) break;
                draw_check(hdc, hwnd, rect_xywh(check_w, y, w, row_h), labels[i], states[i], ids[i]);
                check_w += w + S(12);
            }
        }
        y += row_h + S(6);
    }

    snprintf(logline, sizeof(logline), "Log: %s", g_paths.log_name);
    visible_eq_status(eq, sizeof(eq));
    {
        int half = width / 2;
        RECT left = rect_xywh(pad, y, half, S(18));
        RECT right = rect_xywh(pad + half, y, width - half, S(18));
        draw_text(hdc, left, logline, COL_MUTED, g_font_small, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
        draw_text(hdc, right, eq, COL_FOCUS, g_font_small, DT_RIGHT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
        y += S(20);
    }

    board_totals(totals);
    ready = totals[0] == 4 && totals[1] == 4 && totals[2] == 4;
    {
        const char *names[3] = {"Sw", "Sp", "Ax"};
        COLORREF accents[3] = {COL_SW, COL_SP, COL_AX};
        int chip_w = S(88);
        int chip_h = S(28);
        for (int i = 0; i < 3; i++) {
            char chip[24];
            RECT cr = rect_xywh(pad + i * (chip_w + S(8)), y, chip_w, chip_h);
            COLORREF border = COL_BORDER;
            if (totals[i] == 4) border = COL_OK;
            else if (totals[i] > 4) border = COL_BAD;
            else border = blend_color(COL_BORDER, accents[i], 140);
            snprintf(chip, sizeof(chip), "%s %d/4", names[i], totals[i]);
            fill_round(hdc, cr, S(8), COL_PANEL, border);
            draw_text(hdc, cr, chip, COL_TEXT, g_font_bold, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        }
        y += chip_h + gap;
    }

    {
        int gutter = S(18);
        int side_w = (width - gutter) / 2;
        int left_x = pad;
        int right_x = pad + side_w + gutter;
        int div_x = pad + side_w + gutter / 2;
        int racks_h;
        RECT left_cap = rect_xywh(left_x, y, side_w, S(20));
        RECT right_cap = rect_xywh(right_x, y, side_w, S(20));
        draw_text(hdc, left_cap, "Puzzle", COL_TEXT, g_font_bold, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
        draw_text(hdc, right_cap, "Solved", COL_TEXT, g_font_bold, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
        y += S(22);

        slot_h = S(50);
        racks_h = S(22) + S(5) + slot_h * 4 + S(6) * 3 + S(5);
        draw_racks(hdc, hwnd, left_x, y, side_w, slot_h, g_board, 1, 0);
        if (g_has_result) {
            draw_racks(hdc, hwnd, right_x, y, side_w, slot_h, g_result.final_board, 0, 1);
        } else {
            uint8_t empty[4][4] = {0};
            draw_racks(hdc, hwnd, right_x, y, side_w, slot_h, empty, 0, 0);
        }
        {
            HPEN pen = CreatePen(PS_SOLID, S(2) > 0 ? S(2) : 1, COL_FOCUS);
            HPEN old = (HPEN)SelectObject(hdc, pen);
            MoveToEx(hdc, div_x, y, NULL);
            LineTo(hdc, div_x, y + racks_h);
            SelectObject(hdc, old);
            DeleteObject(pen);
        }
        y += racks_h + gap;
    }

    {
        const char *labels[7] = {"Axe", "Sword", "Spear", "Gap", "Undo", "Clear", "Solve"};
        int ids[7] = {HIT_AXE, HIT_SWORD, HIT_SPEAR, HIT_GAP, HIT_UNDO, HIT_CLEAR, HIT_SOLVE};
        COLORREF accents[7] = {blend_color(COL_BORDER, COL_AX, 170), blend_color(COL_BORDER, COL_SW, 170),
                               blend_color(COL_BORDER, COL_SP, 170), 0, 0, 0, 0};
        int cluster = S(16);
        int inner = gap;
        int usable = width - cluster * 2 - inner * 4;
        int bw = usable / 7;
        int x = pad;
        solve_on = ready && !g_solving;
        for (int i = 0; i < 7; i++) {
            /* The last button absorbs the rounding remainder so the row ends flush with the racks. */
            RECT br = rect_xywh(x, y, i == 6 ? pad + width - x : bw, row_h);
            int primary = i == 6;
            int enabled = i == 6 ? solve_on : 1;
            draw_button(hdc, hwnd, br, labels[i], ids[i], primary, enabled, accents[i]);
            x += bw;
            if (i == 2 || i == 5)
                x += cluster;
            else if (i < 6)
                x += inner;
        }
        y += row_h + gap;
    }

    if (g_solving) {
        RECT banner = rect_xywh(pad, y, width, S(26));
        draw_text(hdc, banner, "Solving - please wait...", COL_FOCUS, g_font_bold,
                  DT_LEFT | DT_VCENTER | DT_SINGLELINE);
        y += S(30);
    }

    if (g_error[0]) {
        int eh = text_height(hdc, g_font, g_error, width, DT_WORDBREAK);
        RECT er = rect_xywh(pad, y, width, eh);
        draw_text(hdc, er, g_error, COL_BAD, g_font, DT_LEFT | DT_TOP | DT_WORDBREAK);
        y += eh + gap;
    }

    if (!g_has_result && !g_solving && !g_error[0]) {
        /* Placeholder where the result panel will appear; it only uses room the window already has. */
        int full_h = S(12) + row_h + S(6) + S(16) + S(12);
        int compact_h = S(8) + row_h + S(8);
        int room = client.bottom - pad - gap - (y + g_scroll);
        int card_h = room >= full_h ? full_h : (room >= compact_h ? compact_h : 0);
        if (card_h > 0) {
            char status[128];
            char key[32];
            char hint[160];
            int is_ready = counts_ready(status, sizeof(status));
            RECT card = rect_xywh(pad, y, width, card_h);
            RECT tr = rect_xywh(pad + S(12), y + (card_h == full_h ? S(10) : S(8)), width / 2, row_h);
            RECT sr = rect_xywh(pad + width / 2, tr.top, width - width / 2 - S(12), row_h);
            fill_round(hdc, card, S(10), blend_color(COL_BG, COL_PANEL, 150), blend_color(COL_BORDER, COL_BG, 90));
            draw_text(hdc, tr, is_ready ? "Ready to solve" : "Waiting for weapons", is_ready ? COL_OK : COL_MUTED,
                      g_font_bold, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
            draw_text(hdc, sr, status, is_ready ? COL_TEXT : COL_MUTED, g_font_small,
                      DT_RIGHT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
            if (card_h == full_h) {
                RECT hint_r = rect_xywh(pad + S(12), tr.bottom + S(4), width - S(24), S(16));
                vk_to_name(g_hotkeys[HK_SOLVE], key, sizeof(key));
                if (g_auto_solve)
                    copy_str(hint, sizeof(hint), "Auto solve is on - solving starts once all 12 weapons are placed.");
                else
                    snprintf(hint, sizeof(hint), "Place weapons or import racks from the log, then press %s to solve.",
                             key);
                draw_text(hdc, hint_r, hint, COL_MUTED, g_font_small, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
            }
            y += card_h + gap;
        }
    }

    if (g_has_result) {
        char title[128];
        char timing[48];
        const char *paste = g_result.paste[0] ? g_result.paste : "(no moves)";
        int paste_max = S(36);
        int paste_h = text_height(hdc, g_font_small, paste, width - S(24), DT_WORDBREAK);
        int panel_h;
        RECT panel;
        int btn_w = S(86);
        int inner_y;
        int code_btns = g_result.move_count > 0 ? 2 : 0;
        if (paste_h < S(16)) paste_h = S(16);
        if (paste_h > paste_max) paste_h = paste_max;
        if (g_result.solve_ms < 1000.0)
            snprintf(timing, sizeof(timing), "%.1f ms", g_result.solve_ms);
        else
            snprintf(timing, sizeof(timing), "%.2f s", g_result.solve_ms / 1000.0);
        if (g_result.move_count == 0)
            snprintf(title, sizeof(title), "Already solved - %s", timing);
        else
            snprintf(title, sizeof(title), "%d move%s - %s", g_result.move_count,
                     g_result.move_count == 1 ? "" : "s", timing);
        panel_h = S(12) + row_h + S(6) + paste_h + S(12);
        g_result_y = y + g_scroll;
        panel = rect_xywh(pad, y, width, panel_h);
        fill_round(hdc, panel, S(10), COL_PANEL, COL_BORDER);
        inner_y = y + S(8);
        {
            RECT tr = rect_xywh(pad + S(12), inner_y, width - btn_w * (1 + code_btns) - S(12) - S(8) * code_btns, row_h);
            draw_text(hdc, tr, title, COL_TEXT, g_font_bold, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
            if (g_result.move_count > 0) {
                RECT codes_r = rect_xywh(pad + width - S(12) - btn_w * 3 - S(16), inner_y, btn_w, row_h);
                RECT dr = rect_xywh(pad + width - S(12) - btn_w * 2 - S(8), inner_y, btn_w, row_h);
                draw_button(hdc, hwnd, codes_r, "Codes", HIT_CODES, 0, 1, 0);
                draw_button(hdc, hwnd, dr, "Demo", HIT_DEMO, 0, 1, 0);
            }
            {
                RECT cr = rect_xywh(pad + width - S(12) - btn_w, inner_y, btn_w, row_h);
                draw_button(hdc, hwnd, cr, "Copy", HIT_COPY, 1, g_result.paste[0] ? 1 : 0, 0);
            }
        }
        inner_y += row_h + S(4);
        {
            RECT tr = rect_xywh(pad + S(12), inner_y, width - S(24), paste_h);
            draw_text(hdc, tr, paste, COL_MUTED, g_font_small,
                      DT_LEFT | DT_TOP | DT_WORDBREAK | DT_END_ELLIPSIS);
        }
        y += panel_h + gap;
    }

    g_content_h = y + g_scroll + pad;
    if (g_content_h < client.bottom) g_content_h = client.bottom;
}

static void clamp_scroll(HWND hwnd) {
    RECT rc;
    int maxs;
    GetClientRect(hwnd, &rc);
    maxs = g_content_h - rc.bottom;
    if (maxs < 0) maxs = 0;
    if (g_scroll > maxs) g_scroll = maxs;
    if (g_scroll < 0) g_scroll = 0;
}

static void update_scrollbar(HWND hwnd) {
    RECT rc;
    SCROLLINFO si;
    GetClientRect(hwnd, &rc);
    clamp_scroll(hwnd);
    memset(&si, 0, sizeof(si));
    si.cbSize = sizeof(si);
    si.fMask = SIF_RANGE | SIF_PAGE | SIF_POS | SIF_DISABLENOSCROLL;
    si.nMin = 0;
    si.nMax = g_content_h > 0 ? g_content_h - 1 : 0;
    si.nPage = (UINT)(rc.bottom > 0 ? rc.bottom : 1);
    si.nPos = g_scroll;
    SetScrollInfo(hwnd, SB_VERT, &si, TRUE);
}

static void prepare_main_hits(HWND hwnd) {
    HDC hdc = GetDC(hwnd);
    ensure_fonts(hwnd);
    g_draw = 0;
    layout_main(hwnd, hdc);
    ReleaseDC(hwnd, hdc);
}

void paint_main(HWND hwnd) {
    PAINTSTRUCT ps;
    HDC hdc;
    RECT rc;
    HDC mem;
    HBITMAP bmp;
    HBITMAP old;
    int saved_scroll;
    hdc = BeginPaint(hwnd, &ps);
    GetClientRect(hwnd, &rc);
    if (rc.right <= 0 || rc.bottom <= 0) {
        EndPaint(hwnd, &ps);
        return;
    }
    ensure_fonts(hwnd);
    mem = CreateCompatibleDC(hdc);
    bmp = CreateCompatibleBitmap(hdc, rc.right, rc.bottom);
    old = (HBITMAP)SelectObject(mem, bmp);
    saved_scroll = g_scroll;
    g_draw = 0;
    layout_main(hwnd, mem);
    if (g_scroll_result) {
        g_scroll = g_result_y - S(8);
        g_scroll_result = 0;
    }
    clamp_scroll(hwnd);
    if (g_scroll != saved_scroll) {
        g_draw = 0;
        layout_main(hwnd, mem);
        clamp_scroll(hwnd);
    }
    update_scrollbar(hwnd);
    FillRect(mem, &rc, g_br_bg);
    g_draw = 1;
    layout_main(hwnd, mem);
    BitBlt(hdc, 0, 0, rc.right, rc.bottom, mem, 0, 0, SRCCOPY);
    SelectObject(mem, old);
    DeleteObject(bmp);
    DeleteDC(mem);
    EndPaint(hwnd, &ps);
}

static void toggle_flag(int which) {
    if (which == HIT_TOP) g_topmost = !g_topmost;
    if (which == HIT_AUTO) g_auto_solve = !g_auto_solve;
    if (which == HIT_AUTODEMO) g_auto_demo = !g_auto_demo;
    if (which == HIT_AUTOCODES) g_auto_codes = !g_auto_codes;
    save_settings(g_hwnd);
    if (which == HIT_TOP) apply_topmost();
    if (g_hwnd) InvalidateRect(g_hwnd, NULL, FALSE);
}

static void on_main_click(int id) {
    if (id >= HIT_SLOT0 && id < HIT_SLOT0 + 16) {
        g_sel_r = (id - HIT_SLOT0) / 4;
        g_sel_s = (id - HIT_SLOT0) % 4;
        if (g_hwnd) InvalidateRect(g_hwnd, NULL, FALSE);
        return;
    }
    switch (id) {
    case HIT_TOP:
    case HIT_AUTO:
    case HIT_AUTODEMO:
    case HIT_AUTOCODES: toggle_flag(id); break;
    case HIT_SCAN: do_scan(g_eq_log_path); break;
    case HIT_SETTINGS: open_settings(); break;
    case HIT_AXE: place_weapon(3); break;
    case HIT_SWORD: place_weapon(1); break;
    case HIT_SPEAR: place_weapon(2); break;
    case HIT_GAP: place_weapon(4); break;
    case HIT_UNDO: undo_cell(); break;
    case HIT_CLEAR: clear_board(); break;
    case HIT_SOLVE: start_solve(0); break;
    case HIT_COPY: copy_solution(0); break;
    case HIT_DEMO: open_demo(); break;
    case HIT_CODES: open_codes(); break;
    default: break;
    }
}

static void move_selection(int key) {
    if (key == VK_RIGHT) {
        if (g_sel_s < 3)
            g_sel_s++;
        else if (g_sel_r < 3) {
            g_sel_r++;
            g_sel_s = 0;
        }
    } else if (key == VK_LEFT) {
        if (g_sel_s > 0)
            g_sel_s--;
        else if (g_sel_r > 0) {
            g_sel_r--;
            g_sel_s = 3;
        }
    } else if (key == VK_DOWN) {
        if (g_sel_s < 3) g_sel_s++;
    } else if (key == VK_UP) {
        if (g_sel_s > 0) g_sel_s--;
    }
    if (g_hwnd) InvalidateRect(g_hwnd, NULL, FALSE);
}

static int on_main_key(UINT vk) {
    if (GetKeyState(VK_CONTROL) & 0x8000) return 0;
    if (GetKeyState(VK_MENU) & 0x8000) return 0;
    if (vk == g_hotkeys[HK_SOLVE]) {
        start_solve(0);
        return 1;
    }
    if (vk == g_hotkeys[HK_UNDO]) {
        undo_cell();
        return 1;
    }
    if (vk == g_hotkeys[HK_GAP]) {
        place_weapon(4);
        return 1;
    }
    if (vk == VK_RIGHT || vk == VK_LEFT || vk == VK_DOWN || vk == VK_UP) {
        move_selection((int)vk);
        return 1;
    }
    if (vk == g_hotkeys[HK_SWORD]) {
        place_weapon(1);
        return 1;
    }
    if (vk == g_hotkeys[HK_SPEAR]) {
        place_weapon(2);
        return 1;
    }
    if (vk == g_hotkeys[HK_AXE]) {
        place_weapon(3);
        return 1;
    }
    if (vk == g_hotkeys[HK_RACK1] || vk == g_hotkeys[HK_RACK2] || vk == g_hotkeys[HK_RACK3] ||
        vk == g_hotkeys[HK_RACK4]) {
        if (vk == g_hotkeys[HK_RACK1]) g_sel_r = 0;
        if (vk == g_hotkeys[HK_RACK2]) g_sel_r = 1;
        if (vk == g_hotkeys[HK_RACK3]) g_sel_r = 2;
        if (vk == g_hotkeys[HK_RACK4]) g_sel_r = 3;
        g_sel_s = 0;
        if (g_hwnd) InvalidateRect(g_hwnd, NULL, FALSE);
        return 1;
    }
    return 0;
}

LRESULT CALLBACK main_proc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
    case WM_CREATE:
        g_hwnd = hwnd;
        dark_title(hwnd);
        dark_scrollbar(hwnd);
        set_icon(hwnd);
        ensure_fonts(hwnd);
        if (g_topmost) SetTimer(hwnd, ID_TIMER_TOPMOST, TOPMOST_MS, NULL);
        eq_log_start_monitor();
        pull_matches();
        start_update_check(hwnd);
        return 0;
    case WM_PAINT:
        paint_main(hwnd);
        return 0;
    case WM_ERASEBKGND: return 1;
    case WM_LBUTTONDOWN:
        SetFocus(hwnd);
        prepare_main_hits(hwnd);
        on_main_click(hit_test(GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)));
        return 0;
    case WM_MOUSEMOVE: {
        int id;
        prepare_main_hits(hwnd);
        id = hit_test(GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam));
        if (id != g_hover || g_hover_hwnd != hwnd) {
            g_hover = id;
            g_hover_hwnd = hwnd;
            InvalidateRect(hwnd, NULL, FALSE);
        }
        {
            TRACKMOUSEEVENT tme;
            tme.cbSize = sizeof(tme);
            tme.dwFlags = TME_LEAVE;
            tme.hwndTrack = hwnd;
            tme.dwHoverTime = 0;
            TrackMouseEvent(&tme);
        }
        return 0;
    }
    case WM_MOUSELEAVE:
        g_hover = 0;
        g_hover_hwnd = NULL;
        InvalidateRect(hwnd, NULL, FALSE);
        return 0;
    case WM_SETCURSOR:
        if (LOWORD(lParam) == HTCLIENT) {
            POINT pt;
            GetCursorPos(&pt);
            ScreenToClient(hwnd, &pt);
            if (g_hit_hwnd == hwnd && hit_test(pt.x, pt.y)) {
                SetCursor(LoadCursor(NULL, IDC_HAND));
                return TRUE;
            }
        }
        break;
    case WM_MOUSEWHEEL: {
        int delta = GET_WHEEL_DELTA_WPARAM(wParam);
        g_scroll -= (delta / WHEEL_DELTA) * S(56);
        clamp_scroll(hwnd);
        update_scrollbar(hwnd);
        InvalidateRect(hwnd, NULL, FALSE);
        return 0;
    }
    case WM_VSCROLL: {
        RECT rc;
        int pos = g_scroll;
        int line = S(40);
        int page;
        GetClientRect(hwnd, &rc);
        page = rc.bottom - line;
        if (page < line) page = line;
        switch (LOWORD(wParam)) {
        case SB_TOP: pos = 0; break;
        case SB_BOTTOM: pos = g_content_h; break;
        case SB_LINEUP: pos -= line; break;
        case SB_LINEDOWN: pos += line; break;
        case SB_PAGEUP: pos -= page; break;
        case SB_PAGEDOWN: pos += page; break;
        case SB_THUMBTRACK:
        case SB_THUMBPOSITION: {
            SCROLLINFO si;
            memset(&si, 0, sizeof(si));
            si.cbSize = sizeof(si);
            si.fMask = SIF_TRACKPOS;
            GetScrollInfo(hwnd, SB_VERT, &si);
            pos = si.nTrackPos;
            break;
        }
        default: break;
        }
        g_scroll = pos;
        clamp_scroll(hwnd);
        update_scrollbar(hwnd);
        InvalidateRect(hwnd, NULL, FALSE);
        return 0;
    }
    case WM_KEYDOWN:
        if (on_main_key((UINT)wParam)) return 0;
        break;
    case WM_TIMER:
        if (wParam == ID_TIMER_TOPMOST) {
            if (g_topmost) push_zorder();
        } else if (wParam == ID_TIMER_LOGMON) {
            eq_log_poll();
            pull_matches();
        }
        return 0;
    case WM_APP_SOLVED:
        apply_solve_result((SolveJob *)lParam);
        return 0;
    case WM_APP_UPDATE:
        apply_update_result((UpdateJob *)lParam);
        return 0;
    case WM_SIZE:
        InvalidateRect(hwnd, NULL, FALSE);
        return 0;
    case WM_DPICHANGED: {
        RECT *r = (RECT *)lParam;
        icons_free_scaled();
        ensure_fonts(hwnd);
        SetWindowPos(hwnd, NULL, r->left, r->top, r->right - r->left, r->bottom - r->top, SWP_NOZORDER | SWP_NOACTIVATE);
        InvalidateRect(hwnd, NULL, FALSE);
        return 0;
    }
    case WM_EXITSIZEMOVE: save_settings(hwnd); return 0;
    case WM_GETMINMAXINFO: {
        MINMAXINFO *mm = (MINMAXINFO *)lParam;
        int dpi = (int)GetDpiForWindow(hwnd);
        int minw, minh;
        MONITORINFO mi;
        HMONITOR mon = MonitorFromWindow(hwnd, MONITOR_DEFAULTTONEAREST);
        if (dpi < 96) dpi = 96;
        minw = MulDiv(560, dpi, 96);
        minh = MulDiv(440, dpi, 96);
        if (minw < 720) minw = 720;
        if (minh < 560) minh = 560;
        mi.cbSize = sizeof(mi);
        if (mon && GetMonitorInfoA(mon, &mi)) {
            int work_w = mi.rcWork.right - mi.rcWork.left;
            int work_h = mi.rcWork.bottom - mi.rcWork.top;
            if (minw > work_w) minw = work_w;
            if (minh > work_h) minh = work_h;
        }
        mm->ptMinTrackSize.x = minw;
        mm->ptMinTrackSize.y = minh;
        return 0;
    }
    case WM_CLOSE:
        if (g_demo_hwnd) DestroyWindow(g_demo_hwnd);
        if (g_codes_hwnd) DestroyWindow(g_codes_hwnd);
        if (g_discord_hwnd) DestroyWindow(g_discord_hwnd);
        if (g_settings_hwnd) DestroyWindow(g_settings_hwnd);
        save_settings(hwnd);
        eq_log_stop_monitor();
        DestroyWindow(hwnd);
        return 0;
    case WM_DESTROY:
        log_write("session_end", "Window closed");
        free_fonts();
        g_hwnd = NULL;
        PostQuitMessage(0);
        return 0;
    default: break;
    }
    return DefWindowProcA(hwnd, msg, wParam, lParam);
}
