#include "app_internal.h"

static int g_settings_fit;
static int g_settings_need_w;
static int g_settings_need_h;
static int g_discord_fit;
static int g_discord_need_w;
static int g_discord_need_h;

static UINT g_hk_draft[HK_COUNT];
static int g_hk_capture = -1;
static HWND g_settings_hover;
static HWND g_settings_tip;
static WNDPROC g_button_proc;
static WNDPROC g_edit_proc;

static const char *TIP_PARSE =
    "Rack tags and the characters for axe, sword, spear, and a blank. The example is a line the log monitor will match.";
static const char *TIP_SHORTCUTS = "Click a key, then press the new shortcut. Esc cancels.";

static HWND make_ctl(HWND parent, const char *cls, const char *text, DWORD style, DWORD ex, int id) {
    HWND h = CreateWindowExA(ex, cls, text ? text : "", WS_CHILD | WS_VISIBLE | style, 0, 0, 10, 10, parent,
                             (HMENU)(INT_PTR)id, g_inst, NULL);
    if (h && g_font) SendMessageA(h, WM_SETFONT, (WPARAM)g_font, TRUE);
    return h;
}

static void move_ctl(HWND parent, int id, int x, int y, int w, int ht) {
    HWND ctl = GetDlgItem(parent, id);
    if (ctl) MoveWindow(ctl, x, y, w, ht, TRUE);
}

static void refresh_hk_buttons(void) {
    if (!g_settings_hwnd) return;
    for (int i = 0; i < HK_COUNT; i++) {
        char name[32];
        if (g_hk_capture == i)
            copy_str(name, sizeof(name), "Press a key");
        else
            vk_to_name(g_hk_draft[i], name, sizeof(name));
        SetWindowTextA(GetDlgItem(g_settings_hwnd, IDC_HK0 + i), name);
    }
}

static void update_example(HWND hwnd) {
    LmParseConfig cfg;
    char line[256];
    char tags[4][LM_TAG_CAP];
    char chars[4][8];
    int ok = 1;
    if (!hwnd) return;
    memset(&cfg, 0, sizeof(cfg));
    for (int i = 0; i < 4; i++) {
        GetWindowTextA(GetDlgItem(hwnd, IDC_RACK0 + i), tags[i], LM_TAG_CAP);
        trim_inplace(tags[i]);
        copy_str(cfg.rack_tag[i], LM_TAG_CAP, tags[i]);
        if (!tags[i][0]) ok = 0;
    }
    GetWindowTextA(GetDlgItem(hwnd, IDC_AXE), chars[0], 8);
    GetWindowTextA(GetDlgItem(hwnd, IDC_SWORD), chars[1], 8);
    GetWindowTextA(GetDlgItem(hwnd, IDC_SPEAR), chars[2], 8);
    GetWindowTextA(GetDlgItem(hwnd, IDC_BLANK), chars[3], 8);
    if (!chars[0][0] || !chars[1][0] || !chars[2][0] || !chars[3][0]) ok = 0;
    cfg.axe = chars[0][0];
    cfg.sword = chars[1][0];
    cfg.spear = chars[2][0];
    cfg.blank = chars[3][0];
    line[0] = 0;
    if (ok) {
        copy_str(line, sizeof(line), "Example: ");
        for (int i = 0; i < 4; i++) {
            char ex[64];
            lm_format_example(&cfg, i, ex, sizeof(ex));
            if (i) append_text(line, sizeof(line), "    ");
            append_text(line, sizeof(line), ex);
        }
    }
    SetWindowTextA(GetDlgItem(hwnd, IDC_EXAMPLE), line);
}

static void fill_parse_edits(HWND hwnd, const LmParseConfig *cfg) {
    char one[2];
    for (int i = 0; i < 4; i++) SetWindowTextA(GetDlgItem(hwnd, IDC_RACK0 + i), cfg->rack_tag[i]);
    one[1] = 0;
    one[0] = cfg->axe;
    SetWindowTextA(GetDlgItem(hwnd, IDC_AXE), one);
    one[0] = cfg->sword;
    SetWindowTextA(GetDlgItem(hwnd, IDC_SWORD), one);
    one[0] = cfg->spear;
    SetWindowTextA(GetDlgItem(hwnd, IDC_SPEAR), one);
    one[0] = cfg->blank;
    SetWindowTextA(GetDlgItem(hwnd, IDC_BLANK), one);
    update_example(hwnd);
}

static void refresh_settings_status(HWND hwnd) {
    char status[128];
    EnterCriticalSection(&g_lock);
    copy_str(status, sizeof(status), g_eq_status);
    LeaveCriticalSection(&g_lock);
    SetWindowTextA(GetDlgItem(hwnd, IDC_STATUS), status);
}

static void fill_settings_form(HWND hwnd) {
    SendMessageA(GetDlgItem(hwnd, IDC_LOGEN), BM_SETCHECK, g_eq_log_enabled ? BST_CHECKED : BST_UNCHECKED, 0);
    SetWindowTextA(GetDlgItem(hwnd, IDC_PATH), g_eq_log_path);
    fill_parse_edits(hwnd, &g_parse_cfg);
    memcpy(g_hk_draft, g_hotkeys, sizeof(g_hk_draft));
    g_hk_capture = -1;
    refresh_hk_buttons();
    SetWindowTextA(GetDlgItem(hwnd, IDC_ERR), "");
    refresh_settings_status(hwnd);
}

static void fill_discord_form(HWND hwnd) {
    SetWindowTextA(GetDlgItem(hwnd, IDC_DISCORD_URL), g_discord_url);
    SendMessageA(GetDlgItem(hwnd, IDC_DISCORD_PUZZLE), BM_SETCHECK, g_discord_puzzle ? BST_CHECKED : BST_UNCHECKED, 0);
    SendMessageA(GetDlgItem(hwnd, IDC_DISCORD_SOLVE), BM_SETCHECK, g_discord_solve ? BST_CHECKED : BST_UNCHECKED, 0);
    SendMessageA(GetDlgItem(hwnd, IDC_DISCORD_VIDEO), BM_SETCHECK, g_discord_video ? BST_CHECKED : BST_UNCHECKED, 0);
    SendMessageA(GetDlgItem(hwnd, IDC_DISCORD_CODES), BM_SETCHECK, g_discord_codes ? BST_CHECKED : BST_UNCHECKED, 0);
}

static void commit_discord_settings(HWND hwnd) {
    char discord_url[DISCORD_URL_CAP];
    GetWindowTextA(GetDlgItem(hwnd, IDC_DISCORD_URL), discord_url, DISCORD_URL_CAP);
    trim_inplace(discord_url);
    EnterCriticalSection(&g_lock);
    copy_str(g_discord_url, sizeof(g_discord_url), discord_url);
    g_discord_puzzle = SendMessageA(GetDlgItem(hwnd, IDC_DISCORD_PUZZLE), BM_GETCHECK, 0, 0) == BST_CHECKED;
    g_discord_solve = SendMessageA(GetDlgItem(hwnd, IDC_DISCORD_SOLVE), BM_GETCHECK, 0, 0) == BST_CHECKED;
    g_discord_video = SendMessageA(GetDlgItem(hwnd, IDC_DISCORD_VIDEO), BM_GETCHECK, 0, 0) == BST_CHECKED;
    g_discord_codes = SendMessageA(GetDlgItem(hwnd, IDC_DISCORD_CODES), BM_GETCHECK, 0, 0) == BST_CHECKED;
    LeaveCriticalSection(&g_lock);
    save_settings(g_hwnd);
    log_write("discord_settings", "updated");
}

static void show_settings_error(HWND hwnd, const char *msg) {
    SetWindowTextA(GetDlgItem(hwnd, IDC_ERR), msg ? msg : "");
}

static int read_one_char(HWND hwnd, int id, char *out, char *err, size_t err_cap) {
    char buf[8];
    GetWindowTextA(GetDlgItem(hwnd, id), buf, 8);
    if (!buf[0] || buf[1]) {
        snprintf(err, err_cap, "Weapon characters must be a single character");
        return 0;
    }
    *out = buf[0];
    return 1;
}

static int commit_settings(HWND hwnd) {
    char err[256];
    char path[MAX_PATH];
    LmParseConfig parse;
    int enabled;
    int path_changed, enabled_changed, parse_changed;
    err[0] = 0;
    enabled = SendMessageA(GetDlgItem(hwnd, IDC_LOGEN), BM_GETCHECK, 0, 0) == BST_CHECKED;
    GetWindowTextA(GetDlgItem(hwnd, IDC_PATH), path, MAX_PATH);
    trim_inplace(path);
    memset(&parse, 0, sizeof(parse));
    for (int i = 0; i < 4; i++) {
        GetWindowTextA(GetDlgItem(hwnd, IDC_RACK0 + i), parse.rack_tag[i], LM_TAG_CAP);
        trim_inplace(parse.rack_tag[i]);
    }
    if (!read_one_char(hwnd, IDC_AXE, &parse.axe, err, sizeof(err)) ||
        !read_one_char(hwnd, IDC_SWORD, &parse.sword, err, sizeof(err)) ||
        !read_one_char(hwnd, IDC_SPEAR, &parse.spear, err, sizeof(err)) ||
        !read_one_char(hwnd, IDC_BLANK, &parse.blank, err, sizeof(err))) {
        show_settings_error(hwnd, err);
        return 0;
    }
    if (!lm_config_validate(&parse, err, sizeof(err))) {
        show_settings_error(hwnd, err[0] ? err : "Could not save settings");
        return 0;
    }
    for (int i = 0; i < HK_COUNT; i++) {
        if (!g_hk_draft[i]) {
            show_settings_error(hwnd, "Missing shortcut");
            return 0;
        }
    }
    path_changed = strcmp(path, g_eq_log_path) != 0;
    enabled_changed = enabled != g_eq_log_enabled;
    parse_changed = memcmp(&parse, &g_parse_cfg, sizeof(parse)) != 0;
    EnterCriticalSection(&g_lock);
    g_eq_log_enabled = enabled;
    copy_str(g_eq_log_path, sizeof(g_eq_log_path), path);
    g_parse_cfg = parse;
    memcpy(g_hotkeys, g_hk_draft, sizeof(g_hotkeys));
    LeaveCriticalSection(&g_lock);
    save_settings(g_hwnd);
    if (path_changed || enabled_changed || parse_changed) eq_log_start_monitor();
    log_write("settings", "updated");
    pull_matches();
    if (g_hwnd) InvalidateRect(g_hwnd, NULL, FALSE);
    return 1;
}

static void browse_log(HWND owner) {
    char file[MAX_PATH];
    OPENFILENAMEA ofn;
    file[0] = 0;
    GetWindowTextA(GetDlgItem(owner, IDC_PATH), file, MAX_PATH);
    memset(&ofn, 0, sizeof(ofn));
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = owner;
    ofn.lpstrFilter = "EverQuest logs (eqlog_*.txt)\0eqlog_*.txt\0Text files (*.txt)\0*.txt\0All files (*.*)\0*.*\0";
    ofn.lpstrFile = file;
    ofn.nMaxFile = MAX_PATH;
    ofn.lpstrTitle = "EverQuest log file";
    ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;
    if (GetOpenFileNameA(&ofn)) SetWindowTextA(GetDlgItem(owner, IDC_PATH), file);
}

static void paint_settings_control(HWND ctl, HDC hdc) {
    RECT rc;
    RECT box;
    char text[160];
    int id;
    int saved;
    int hot;
    LONG style;
    int kind;
    GetClientRect(ctl, &rc);
    id = GetDlgCtrlID(ctl);
    hot = ctl == g_settings_hover;
    saved = g_draw;
    g_draw = 1;
    FillRect(hdc, &rc, g_br_bg);
    GetWindowTextA(ctl, text, 160);
    if (id == IDC_TIP_PARSE || id == IDC_TIP_HK) {
        int d = rc.bottom - rc.top;
        if (d > rc.right - rc.left) d = rc.right - rc.left;
        box.left = rc.left + (rc.right - rc.left - d) / 2;
        box.top = rc.top + (rc.bottom - rc.top - d) / 2;
        box.right = box.left + d;
        box.bottom = box.top + d;
        fill_round(hdc, box, d, hot ? blend_color(COL_PANEL2, COL_FOCUS, 90) : COL_PANEL2,
                   hot ? COL_FOCUS : COL_BORDER);
        draw_text(hdc, box, "?", hot ? COL_FOCUS : COL_TEXT, g_font_bold, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        g_draw = saved;
        return;
    }
    style = GetWindowLongA(ctl, GWL_STYLE);
    kind = style & BS_TYPEMASK;
    if (kind == BS_AUTOCHECKBOX) {
        int on = SendMessageA(ctl, BM_GETCHECK, 0, 0) == BST_CHECKED;
        int side = S(16);
        int cy = rc.top + ((rc.bottom - rc.top) - side) / 2;
        RECT mark;
        RECT label = rc;
        mark = rect_xywh(rc.left, cy, side, side);
        fill_round(hdc, mark, S(4), on ? COL_OK : COL_PANEL2, on ? COL_OK : (hot ? COL_FOCUS : COL_BORDER));
        if (on) draw_check_mark(hdc, mark);
        label.left = mark.right + S(8);
        draw_text(hdc, label, text, COL_TEXT, g_font, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
    } else {
        int primary = id == IDC_SAVE || id == IDC_DISCORD_SAVE;
        int capture = id >= IDC_HK0 && id < IDC_HK0 + HK_COUNT && g_hk_capture == id - IDC_HK0;
        COLORREF fill = primary ? RGB(58, 99, 224) : COL_PANEL;
        COLORREF border = primary ? RGB(107, 143, 255) : COL_BORDER;
        RECT label = rc;
        if (capture) border = COL_FOCUS;
        if (hot) fill = blend_color(fill, RGB(255, 255, 255), 22);
        fill_round(hdc, rc, S(8), fill, border);
        InflateRect(&label, -S(4), 0);
        draw_text(hdc, label, text, COL_TEXT, g_font_bold, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
    }
    g_draw = saved;
}

static void note_settings_hover(HWND ctl) {
    if (g_settings_hover == ctl) return;
    if (g_settings_hover && IsWindow(g_settings_hover)) InvalidateRect(g_settings_hover, NULL, FALSE);
    g_settings_hover = ctl;
    if (ctl) InvalidateRect(ctl, NULL, FALSE);
}

static LRESULT CALLBACK settings_button_proc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    if (msg == WM_PAINT) {
        PAINTSTRUCT ps;
        HDC hdc = BeginPaint(hwnd, &ps);
        paint_settings_control(hwnd, hdc);
        EndPaint(hwnd, &ps);
        return 0;
    }
    if (msg == WM_ERASEBKGND) return 1;
    if (msg == WM_MOUSEMOVE) {
        TRACKMOUSEEVENT tme;
        note_settings_hover(hwnd);
        tme.cbSize = sizeof(tme);
        tme.dwFlags = TME_LEAVE;
        tme.hwndTrack = hwnd;
        tme.dwHoverTime = 0;
        TrackMouseEvent(&tme);
    } else if (msg == WM_MOUSELEAVE) {
        if (g_settings_hover == hwnd) note_settings_hover(NULL);
    } else if (msg == WM_SETCURSOR) {
        SetCursor(LoadCursor(NULL, IDC_HAND));
        return TRUE;
    } else if (msg == WM_NCDESTROY) {
        if (g_settings_hover == hwnd) g_settings_hover = NULL;
    }
    return CallWindowProcA(g_button_proc, hwnd, msg, wParam, lParam);
}

static LRESULT CALLBACK settings_edit_proc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    if (msg == WM_NCPAINT) {
        HDC hdc;
        RECT rc;
        HBRUSH brush;
        CallWindowProcA(g_edit_proc, hwnd, msg, wParam, lParam);
        hdc = GetWindowDC(hwnd);
        GetWindowRect(hwnd, &rc);
        OffsetRect(&rc, -rc.left, -rc.top);
        brush = CreateSolidBrush(GetFocus() == hwnd ? COL_FOCUS : COL_BORDER);
        FrameRect(hdc, &rc, brush);
        DeleteObject(brush);
        ReleaseDC(hwnd, hdc);
        return 0;
    }
    if (msg == WM_SETFOCUS || msg == WM_KILLFOCUS) {
        LRESULT result = CallWindowProcA(g_edit_proc, hwnd, msg, wParam, lParam);
        RedrawWindow(hwnd, NULL, NULL, RDW_FRAME | RDW_INVALIDATE);
        return result;
    }
    return CallWindowProcA(g_edit_proc, hwnd, msg, wParam, lParam);
}

static void subclass_settings_child(HWND child) {
    char cls[32];
    GetClassNameA(child, cls, 32);
    if (_stricmp(cls, "Button") == 0) {
        SetWindowTheme(child, L"", L"");
        if (!g_button_proc) g_button_proc = (WNDPROC)GetWindowLongPtrA(child, GWLP_WNDPROC);
        SetWindowLongPtrA(child, GWLP_WNDPROC, (LONG_PTR)settings_button_proc);
    } else if (_stricmp(cls, "Edit") == 0) {
        SetWindowTheme(child, L"", L"");
        if (!g_edit_proc) g_edit_proc = (WNDPROC)GetWindowLongPtrA(child, GWLP_WNDPROC);
        SetWindowLongPtrA(child, GWLP_WNDPROC, (LONG_PTR)settings_edit_proc);
    }
}

static void add_settings_tip(HWND parent, int id, const char *text) {
    TOOLINFOA ti;
    HWND ctl = GetDlgItem(parent, id);
    if (!g_settings_tip || !ctl || !text) return;
    memset(&ti, 0, sizeof(ti));
    ti.cbSize = sizeof(ti);
    ti.uFlags = TTF_IDISHWND | TTF_SUBCLASS | TTF_TRANSPARENT;
    ti.hwnd = parent;
    ti.uId = (UINT_PTR)ctl;
    ti.lpszText = (LPSTR)text;
    SendMessageA(g_settings_tip, TTM_ADDTOOLA, 0, (LPARAM)&ti);
}

static void apply_discord_fonts(void) {
    HWND child;
    if (!g_discord_hwnd || !g_font) return;
    child = GetWindow(g_discord_hwnd, GW_CHILD);
    while (child) {
        SendMessageA(child, WM_SETFONT, (WPARAM)g_font, TRUE);
        child = GetWindow(child, GW_HWNDNEXT);
    }
    if (g_font_bold) {
        HWND heading = GetDlgItem(g_discord_hwnd, IDC_LBL_DISCORD);
        if (heading) SendMessageA(heading, WM_SETFONT, (WPARAM)g_font_bold, TRUE);
    }
    InvalidateRect(g_discord_hwnd, NULL, TRUE);
}

void apply_settings_fonts(void) {
    static const int bold_ids[] = {IDC_LBL_LOG, IDC_LBL_PARSE, IDC_LBL_HK};
    HWND child;
    int i;
    if (g_settings_hwnd && g_font) {
        child = GetWindow(g_settings_hwnd, GW_CHILD);
        while (child) {
            SendMessageA(child, WM_SETFONT, (WPARAM)g_font, TRUE);
            child = GetWindow(child, GW_HWNDNEXT);
        }
        for (i = 0; i < 3; i++) {
            HWND heading = GetDlgItem(g_settings_hwnd, bold_ids[i]);
            if (heading && g_font_bold) SendMessageA(heading, WM_SETFONT, (WPARAM)g_font_bold, TRUE);
        }
        if (g_settings_tip && g_font) SendMessageA(g_settings_tip, WM_SETFONT, (WPARAM)g_font, TRUE);
        InvalidateRect(g_settings_hwnd, NULL, TRUE);
    }
    apply_discord_fonts();
}

static void layout_settings(HWND hwnd) {
    RECT rc;
    int pad, gap, row, gutter, shortcuts_w, left_w, x, y, field_w, label_h, rx;
    int path_w, browse_w, path_gap, col_w, btn_w;
    int left_bottom, hk_bottom, by, natural, content_right;
    static const char *const rack_labels[4] = {"Rack 1", "Rack 2", "Rack 3", "Rack 4"};
    static const char *const char_labels[4] = {"Axe", "Sword", "Spear", "Blank"};
    GetClientRect(hwnd, &rc);
    ensure_fonts(hwnd);
    pad = S(16);
    gap = S(10);
    row = S(26);
    gutter = S(28);
    label_h = S(18);
    x = pad;
    field_w = text_px(hwnd, g_font, "WWW") + S(16);
    if (field_w < S(36)) field_w = S(36);
    col_w = field_w;
    for (int i = 0; i < 4; i++) {
        int lw = text_px(hwnd, g_font, rack_labels[i]);
        if (lw > col_w) col_w = lw;
        lw = text_px(hwnd, g_font, char_labels[i]);
        if (lw > col_w) col_w = lw;
    }
    browse_w = S(96);
    path_gap = S(8);
    path_w = text_px(hwnd, g_font, "D:\\Everquest\\Logs\\eqlog_Character_server.txt") + S(24);
    if (path_w < S(180)) path_w = S(180);
    left_w = path_w + path_gap + browse_w;
    {
        int ids = col_w * 4 + gap * 3;
        int example = text_px(hwnd, g_font, "Example: R112`3    R212`3    R312`3    R412`3");
        if (ids > left_w) left_w = ids;
        if (example > left_w) left_w = example;
    }
    btn_w = S(108);
    shortcuts_w = text_px(hwnd, g_font, "Rack 1") + S(16) + btn_w;
    if (shortcuts_w < btn_w + S(48)) shortcuts_w = btn_w + S(48);
    rx = x + left_w + gutter;
    content_right = rx + shortcuts_w;
    y = pad;
    move_ctl(hwnd, IDC_ERR, x, y, content_right - x, S(18));
    y += S(20);
    move_ctl(hwnd, IDC_LBL_LOG, x, y, left_w, label_h);
    y += label_h + S(2);
    move_ctl(hwnd, IDC_PATH, x, y, path_w, row);
    move_ctl(hwnd, IDC_BROWSE, x + path_w + path_gap, y, browse_w, row);
    y += row + gap;
    move_ctl(hwnd, IDC_LOGEN, x, y, S(210), row);
    y += row + S(2);
    move_ctl(hwnd, IDC_STATUS, x, y, left_w, label_h);
    y += label_h + gap;
    {
        int title_w = text_px(hwnd, g_font_bold, "Log search identifiers");
        int token = S(18);
        move_ctl(hwnd, IDC_LBL_PARSE, x, y, title_w + S(4), label_h);
        move_ctl(hwnd, IDC_TIP_PARSE, x + title_w + S(8), y + (label_h - token) / 2, token, token);
    }
    y += label_h + S(4);
    {
        int fx = x;
        int row_y = y;
        for (int i = 0; i < 4; i++) {
            move_ctl(hwnd, IDC_LBL_RACK0 + i, fx, row_y, col_w, label_h);
            move_ctl(hwnd, IDC_RACK0 + i, fx, row_y + label_h + S(2), field_w, row);
            fx += col_w + gap;
        }
        row_y += label_h + S(2) + row + gap;
        fx = x;
        for (int i = 0; i < 4; i++) {
            move_ctl(hwnd, IDC_LBL_CHAR0 + i, fx, row_y, col_w, label_h);
            move_ctl(hwnd, IDC_AXE + i, fx, row_y + label_h + S(2), field_w, row);
            fx += col_w + gap;
        }
        y = row_y + label_h + S(2) + row + S(6);
    }
    move_ctl(hwnd, IDC_EXAMPLE, x, y, left_w, S(20));
    left_bottom = y + S(20);

    y = pad + S(20);
    {
        int title_w = text_px(hwnd, g_font_bold, "App shortcuts");
        int token = S(18);
        move_ctl(hwnd, IDC_LBL_HK, rx, y, title_w + S(4), label_h);
        move_ctl(hwnd, IDC_TIP_HK, rx + title_w + S(8), y + (label_h - token) / 2, token, token);
    }
    y += label_h + gap;
    for (int i = 0; i < HK_COUNT; i++) {
        move_ctl(hwnd, IDC_LBL_HK0 + i, rx, y, shortcuts_w - btn_w - S(8), row);
        move_ctl(hwnd, IDC_HK0 + i, rx + shortcuts_w - btn_w, y, btn_w, row);
        y += row + S(4);
    }
    hk_bottom = y;
    natural = (left_bottom > hk_bottom ? left_bottom : hk_bottom) + gap;
    move_ctl(hwnd, IDC_OPEN_DISCORD, pad, natural, S(160), row);
    by = natural + row + S(8);
    {
        int limit = rc.bottom - pad - row;
        if (by > limit) by = limit;
    }
    move_ctl(hwnd, IDC_RESET_PARSE, pad, by, S(160), row);
    move_ctl(hwnd, IDC_RESET_HK, pad + S(168), by, S(150), row);
    move_ctl(hwnd, IDC_SAVE, content_right - S(150), by, S(150), row);
    {
        RECT wr;
        int extra_w, extra_h, need_w, need_h;
        need_w = content_right + pad;
        need_h = by + row + pad;
        GetWindowRect(hwnd, &wr);
        extra_w = (wr.right - wr.left) - rc.right;
        extra_h = (wr.bottom - wr.top) - rc.bottom;
        if (extra_w < 0) extra_w = 0;
        if (extra_h < 0) extra_h = 0;
        g_settings_need_w = need_w + extra_w;
        g_settings_need_h = need_h + extra_h;
        if (g_settings_fit) {
            g_settings_fit = 0;
            if (rc.right != need_w || rc.bottom != need_h)
                SetWindowPos(hwnd, NULL, 0, 0, g_settings_need_w, g_settings_need_h,
                             SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
        }
    }
}

static void create_settings_controls(HWND hwnd) {
    const char *chars[4] = {"Axe", "Sword", "Spear", "Blank"};
    HWND edit;
    make_ctl(hwnd, "STATIC", "", SS_LEFT | SS_NOPREFIX, 0, IDC_ERR);
    make_ctl(hwnd, "STATIC", "EQ log file", SS_LEFT | SS_NOPREFIX, 0, IDC_LBL_LOG);
    edit = make_ctl(hwnd, "EDIT", "", WS_TABSTOP | ES_AUTOHSCROLL | WS_BORDER, 0, IDC_PATH);
    SendMessageA(edit, EM_SETLIMITTEXT, MAX_PATH - 1, 0);
    make_ctl(hwnd, "BUTTON", "Browse...", BS_PUSHBUTTON | WS_TABSTOP, 0, IDC_BROWSE);
    make_ctl(hwnd, "BUTTON", "Enable log monitor", BS_AUTOCHECKBOX | WS_TABSTOP, 0, IDC_LOGEN);
    make_ctl(hwnd, "STATIC", "", SS_LEFT | SS_NOPREFIX, 0, IDC_STATUS);
    make_ctl(hwnd, "STATIC", "Log search identifiers", SS_LEFT | SS_NOPREFIX | SS_NOTIFY, 0, IDC_LBL_PARSE);
    make_ctl(hwnd, "BUTTON", "?", BS_PUSHBUTTON, 0, IDC_TIP_PARSE);
    for (int i = 0; i < 4; i++) {
        char label[16];
        snprintf(label, sizeof(label), "Rack %d", i + 1);
        make_ctl(hwnd, "STATIC", label, SS_LEFT | SS_NOPREFIX, 0, IDC_LBL_RACK0 + i);
        edit = make_ctl(hwnd, "EDIT", "", WS_TABSTOP | ES_AUTOHSCROLL | WS_BORDER, 0, IDC_RACK0 + i);
        SendMessageA(edit, EM_SETLIMITTEXT, 12, 0);
    }
    for (int i = 0; i < 4; i++) {
        make_ctl(hwnd, "STATIC", chars[i], SS_LEFT | SS_NOPREFIX, 0, IDC_LBL_CHAR0 + i);
        edit = make_ctl(hwnd, "EDIT", "", WS_TABSTOP | ES_AUTOHSCROLL | ES_CENTER | WS_BORDER, 0, IDC_AXE + i);
        SendMessageA(edit, EM_SETLIMITTEXT, 1, 0);
    }
    make_ctl(hwnd, "STATIC", "", SS_LEFT | SS_NOPREFIX, 0, IDC_EXAMPLE);
    make_ctl(hwnd, "STATIC", "App shortcuts", SS_LEFT | SS_NOPREFIX | SS_NOTIFY, 0, IDC_LBL_HK);
    make_ctl(hwnd, "BUTTON", "?", BS_PUSHBUTTON, 0, IDC_TIP_HK);
    for (int i = 0; i < HK_COUNT; i++) {
        make_ctl(hwnd, "STATIC", HK_LABELS[i], SS_LEFT | SS_NOPREFIX | SS_CENTERIMAGE, 0, IDC_LBL_HK0 + i);
        make_ctl(hwnd, "BUTTON", "?", BS_PUSHBUTTON | WS_TABSTOP, 0, IDC_HK0 + i);
    }
    make_ctl(hwnd, "BUTTON", "Reset identifiers", BS_PUSHBUTTON | WS_TABSTOP, 0, IDC_RESET_PARSE);
    make_ctl(hwnd, "BUTTON", "Reset shortcuts", BS_PUSHBUTTON | WS_TABSTOP, 0, IDC_RESET_HK);
    make_ctl(hwnd, "BUTTON", "Discord webhook...", BS_PUSHBUTTON | WS_TABSTOP, 0, IDC_OPEN_DISCORD);
    make_ctl(hwnd, "BUTTON", "Save and Close", BS_DEFPUSHBUTTON | WS_TABSTOP, 0, IDC_SAVE);
    {
        HWND child = GetWindow(hwnd, GW_CHILD);
        while (child) {
            HWND next = GetWindow(child, GW_HWNDNEXT);
            subclass_settings_child(child);
            child = next;
        }
    }
    g_settings_tip = CreateWindowExA(WS_EX_TOPMOST, TOOLTIPS_CLASSA, NULL, WS_POPUP | TTS_ALWAYSTIP | TTS_NOPREFIX,
                                     CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT, hwnd, NULL, g_inst,
                                     NULL);
    if (g_settings_tip) {
        SetWindowTheme(g_settings_tip, L"", L"");
        SendMessageA(g_settings_tip, TTM_SETTIPBKCOLOR, COL_PANEL2, 0);
        SendMessageA(g_settings_tip, TTM_SETTIPTEXTCOLOR, COL_TEXT, 0);
        SendMessageA(g_settings_tip, TTM_SETMAXTIPWIDTH, 0, S(280));
        if (g_font) SendMessageA(g_settings_tip, WM_SETFONT, (WPARAM)g_font, TRUE);
        add_settings_tip(hwnd, IDC_LBL_PARSE, TIP_PARSE);
        add_settings_tip(hwnd, IDC_TIP_PARSE, TIP_PARSE);
        add_settings_tip(hwnd, IDC_LBL_HK, TIP_SHORTCUTS);
        add_settings_tip(hwnd, IDC_TIP_HK, TIP_SHORTCUTS);
    }
}

LRESULT CALLBACK settings_proc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
    case WM_CREATE:
        g_settings_hwnd = hwnd;
        dark_title(hwnd);
        set_icon(hwnd);
        create_settings_controls(hwnd);
        if (g_topmost) push_zorder();
        SetTimer(hwnd, ID_TIMER_STATUS, 1000, NULL);
        return 0;
    case WM_SIZE: layout_settings(hwnd); return 0;
    case WM_ERASEBKGND: {
        RECT rc;
        GetClientRect(hwnd, &rc);
        FillRect((HDC)wParam, &rc, g_br_bg);
        return 1;
    }
    case WM_CTLCOLORSTATIC:
    case WM_CTLCOLORBTN:
    case WM_CTLCOLOREDIT: {
        HDC dc = (HDC)wParam;
        int id = GetDlgCtrlID((HWND)lParam);
        int muted = id == IDC_EXAMPLE || (id >= IDC_LBL_RACK0 && id < IDC_LBL_RACK0 + 4) ||
                    (id >= IDC_LBL_CHAR0 && id < IDC_LBL_CHAR0 + 4);
        SetBkMode(dc, OPAQUE);
        SetBkColor(dc, msg == WM_CTLCOLOREDIT ? COL_PANEL2 : COL_BG);
        if (id == IDC_ERR)
            SetTextColor(dc, COL_BAD);
        else if (id == IDC_STATUS)
            SetTextColor(dc, COL_FOCUS);
        else if (muted)
            SetTextColor(dc, COL_MUTED);
        else
            SetTextColor(dc, COL_TEXT);
        return (LRESULT)(msg == WM_CTLCOLOREDIT ? g_br_edit : g_br_bg);
    }
    case WM_COMMAND: {
        int id = LOWORD(wParam);
        int code = HIWORD(wParam);
        if (code == EN_CHANGE && ((id >= IDC_RACK0 && id < IDC_RACK0 + 4) || (id >= IDC_AXE && id <= IDC_BLANK))) {
            update_example(hwnd);
            return 0;
        }
        if (code == EN_SETFOCUS) {
            g_hk_capture = -1;
            refresh_hk_buttons();
            return 0;
        }
        if (code == BN_CLICKED && id >= IDC_HK0 && id < IDC_HK0 + HK_COUNT) {
            g_hk_capture = id - IDC_HK0;
            refresh_hk_buttons();
            SetFocus(hwnd);
            return 0;
        }
        if (code == BN_CLICKED && id == IDC_BROWSE) {
            browse_log(hwnd);
            return 0;
        }
        if (code == BN_CLICKED && id == IDC_RESET_PARSE) {
            LmParseConfig defaults;
            lm_config_defaults(&defaults);
            fill_parse_edits(hwnd, &defaults);
            return 0;
        }
        if (code == BN_CLICKED && id == IDC_RESET_HK) {
            hotkeys_set_defaults(g_hk_draft);
            g_hk_capture = -1;
            refresh_hk_buttons();
            return 0;
        }
        if (code == BN_CLICKED && id == IDC_OPEN_DISCORD) {
            open_discord();
            return 0;
        }
        if (code == BN_CLICKED && id == IDC_SAVE) {
            if (commit_settings(hwnd)) DestroyWindow(hwnd);
            return 0;
        }
        break;
    }
    case WM_KEYDOWN:
    case WM_SYSKEYDOWN:
        if (g_hk_capture >= 0) {
            UINT vk = (UINT)wParam;
            if (vk == VK_SHIFT || vk == VK_CONTROL || vk == VK_MENU || vk == VK_LWIN || vk == VK_RWIN) return 0;
            if (vk == VK_ESCAPE) {
                g_hk_capture = -1;
                refresh_hk_buttons();
                return 0;
            }
            g_hk_draft[g_hk_capture] = vk;
            g_hk_capture = -1;
            refresh_hk_buttons();
            return 0;
        }
        break;
    case WM_TIMER:
        if (wParam == ID_TIMER_STATUS) refresh_settings_status(hwnd);
        return 0;
    case WM_EXITSIZEMOVE: store_tool_placement("settings", hwnd); return 0;
    case WM_GETMINMAXINFO: {
        MINMAXINFO *mm = (MINMAXINFO *)lParam;
        mm->ptMinTrackSize.x = g_settings_need_w > 0 ? g_settings_need_w : 640;
        mm->ptMinTrackSize.y = g_settings_need_h > 0 ? g_settings_need_h : 420;
        return 0;
    }
    case WM_CLOSE: DestroyWindow(hwnd); return 0;
    case WM_DESTROY:
        KillTimer(hwnd, ID_TIMER_STATUS);
        store_tool_placement("settings", hwnd);
        g_hk_capture = -1;
        g_settings_hover = NULL;
        if (g_settings_tip) {
            DestroyWindow(g_settings_tip);
            g_settings_tip = NULL;
        }
        if (g_settings_hwnd == hwnd) g_settings_hwnd = NULL;
        return 0;
    default: break;
    }
    return DefWindowProcA(hwnd, msg, wParam, lParam);
}

int settings_key(const MSG *msg) {
    HWND focus;
    char cls[16];
    if (!g_settings_hwnd || !IsWindow(g_settings_hwnd)) return 0;
    if (msg->message != WM_KEYDOWN && msg->message != WM_SYSKEYDOWN) return 0;
    focus = GetFocus();
    if (focus != g_settings_hwnd && !(focus && IsChild(g_settings_hwnd, focus))) return 0;
    if (g_hk_capture >= 0) return 0;
    if (msg->wParam == VK_TAB) {
        BOOL back = (GetKeyState(VK_SHIFT) & 0x8000) ? TRUE : FALSE;
        HWND next = GetNextDlgTabItem(g_settings_hwnd, focus == g_settings_hwnd ? NULL : focus, back);
        if (next) SetFocus(next);
        return 1;
    }
    if (msg->wParam == VK_ESCAPE) {
        DestroyWindow(g_settings_hwnd);
        return 1;
    }
    if (msg->wParam == VK_RETURN) {
        cls[0] = 0;
        if (focus) GetClassNameA(focus, cls, 16);
        if (_stricmp(cls, "Button") == 0) return 0;
        SendMessageA(g_settings_hwnd, WM_COMMAND, MAKEWPARAM(IDC_SAVE, BN_CLICKED),
                     (LPARAM)GetDlgItem(g_settings_hwnd, IDC_SAVE));
        return 1;
    }
    return 0;
}

static void layout_discord_settings(HWND hwnd) {
    RECT rc;
    int pad, gap, row, label_h, y, by, content_w;
    int checks[4] = {IDC_DISCORD_PUZZLE, IDC_DISCORD_SOLVE, IDC_DISCORD_VIDEO, IDC_DISCORD_CODES};
    const char *check_labels[4] = {"Puzzle", "Solve", "Autosolve Video", "Codes"};
    int cx, check_w;
    GetClientRect(hwnd, &rc);
    ensure_fonts(hwnd);
    pad = S(16);
    gap = S(10);
    row = S(26);
    label_h = S(18);
    content_w = text_px(hwnd, g_font, "https://discord.com/api/webhooks/000000000000000000/xxxxxxxx") + S(24);
    if (content_w < S(420)) content_w = S(420);
    y = pad;
    move_ctl(hwnd, IDC_LBL_DISCORD, pad, y, content_w, label_h);
    y += label_h + S(2);
    move_ctl(hwnd, IDC_DISCORD_URL, pad, y, content_w, row);
    y += row + S(8);
    cx = pad;
    for (int i = 0; i < 4; i++) {
        check_w = S(16) + S(8) + text_px(hwnd, g_font, check_labels[i]) + S(12);
        if (check_w < S(80)) check_w = S(80);
        if (cx + check_w > pad + content_w && i > 0) {
            cx = pad;
            y += row + S(4);
        }
        move_ctl(hwnd, checks[i], cx, y, check_w, row);
        cx += check_w + S(8);
    }
    y += row + gap;
    by = y;
    {
        int limit = rc.bottom - pad - row;
        if (by > limit) by = limit;
    }
    move_ctl(hwnd, IDC_DISCORD_SAVE, pad + content_w - S(150), by, S(150), row);
    {
        RECT wr;
        int extra_w, extra_h, need_w, need_h;
        need_w = content_w + pad * 2;
        need_h = by + row + pad;
        GetWindowRect(hwnd, &wr);
        extra_w = (wr.right - wr.left) - rc.right;
        extra_h = (wr.bottom - wr.top) - rc.bottom;
        if (extra_w < 0) extra_w = 0;
        if (extra_h < 0) extra_h = 0;
        g_discord_need_w = need_w + extra_w;
        g_discord_need_h = need_h + extra_h;
        if (g_discord_fit) {
            g_discord_fit = 0;
            if (rc.right != need_w || rc.bottom != need_h)
                SetWindowPos(hwnd, NULL, 0, 0, g_discord_need_w, g_discord_need_h,
                             SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
        }
    }
}

static void create_discord_controls(HWND hwnd) {
    HWND edit;
    make_ctl(hwnd, "STATIC", "Webhook URL", SS_LEFT | SS_NOPREFIX, 0, IDC_LBL_DISCORD);
    edit = make_ctl(hwnd, "EDIT", "", WS_TABSTOP | ES_AUTOHSCROLL | WS_BORDER, 0, IDC_DISCORD_URL);
    SendMessageA(edit, EM_SETLIMITTEXT, DISCORD_URL_CAP - 1, 0);
    make_ctl(hwnd, "BUTTON", "Puzzle", BS_AUTOCHECKBOX | WS_TABSTOP, 0, IDC_DISCORD_PUZZLE);
    make_ctl(hwnd, "BUTTON", "Solve", BS_AUTOCHECKBOX | WS_TABSTOP, 0, IDC_DISCORD_SOLVE);
    make_ctl(hwnd, "BUTTON", "Autosolve Video", BS_AUTOCHECKBOX | WS_TABSTOP, 0, IDC_DISCORD_VIDEO);
    make_ctl(hwnd, "BUTTON", "Codes", BS_AUTOCHECKBOX | WS_TABSTOP, 0, IDC_DISCORD_CODES);
    make_ctl(hwnd, "BUTTON", "Save and Close", BS_DEFPUSHBUTTON | WS_TABSTOP, 0, IDC_DISCORD_SAVE);
    {
        HWND child = GetWindow(hwnd, GW_CHILD);
        while (child) {
            HWND next = GetWindow(child, GW_HWNDNEXT);
            subclass_settings_child(child);
            child = next;
        }
    }
}

LRESULT CALLBACK discord_proc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
    case WM_CREATE:
        g_discord_hwnd = hwnd;
        dark_title(hwnd);
        set_icon(hwnd);
        create_discord_controls(hwnd);
        apply_discord_fonts();
        if (g_topmost) push_zorder();
        return 0;
    case WM_SIZE: layout_discord_settings(hwnd); return 0;
    case WM_ERASEBKGND: {
        RECT rc;
        GetClientRect(hwnd, &rc);
        FillRect((HDC)wParam, &rc, g_br_bg);
        return 1;
    }
    case WM_CTLCOLORSTATIC:
    case WM_CTLCOLORBTN:
    case WM_CTLCOLOREDIT: {
        HDC dc = (HDC)wParam;
        SetBkMode(dc, OPAQUE);
        SetBkColor(dc, msg == WM_CTLCOLOREDIT ? COL_PANEL2 : COL_BG);
        SetTextColor(dc, COL_TEXT);
        return (LRESULT)(msg == WM_CTLCOLOREDIT ? g_br_edit : g_br_bg);
    }
    case WM_COMMAND: {
        int id = LOWORD(wParam);
        int code = HIWORD(wParam);
        if (code == BN_CLICKED && id == IDC_DISCORD_SAVE) {
            char discord_url[DISCORD_URL_CAP];
            char err_msg[DISCORD_ERR_CAP];
            GetWindowTextA(GetDlgItem(hwnd, IDC_DISCORD_URL), discord_url, DISCORD_URL_CAP);
            trim_inplace(discord_url);
            if (discord_url[0] != 0 && !discord_validate_webhook_url(discord_url, err_msg, sizeof(err_msg))) {
                MessageBoxA(hwnd, err_msg, "Invalid Discord Webhook", MB_OK | MB_ICONWARNING);
                SetFocus(GetDlgItem(hwnd, IDC_DISCORD_URL));
                return 0;
            }
            commit_discord_settings(hwnd);
            DestroyWindow(hwnd);
            return 0;
        }
        break;
    }
    case WM_EXITSIZEMOVE: store_tool_placement("discord", hwnd); return 0;
    case WM_GETMINMAXINFO: {
        MINMAXINFO *mm = (MINMAXINFO *)lParam;
        mm->ptMinTrackSize.x = g_discord_need_w > 0 ? g_discord_need_w : 420;
        mm->ptMinTrackSize.y = g_discord_need_h > 0 ? g_discord_need_h : 200;
        return 0;
    }
    case WM_CLOSE: DestroyWindow(hwnd); return 0;
    case WM_DESTROY:
        store_tool_placement("discord", hwnd);
        if (g_discord_hwnd == hwnd) g_discord_hwnd = NULL;
        return 0;
    default: break;
    }
    return DefWindowProcA(hwnd, msg, wParam, lParam);
}

int discord_settings_key(const MSG *msg) {
    HWND focus;
    char cls[16];
    if (!g_discord_hwnd || !IsWindow(g_discord_hwnd)) return 0;
    if (msg->message != WM_KEYDOWN && msg->message != WM_SYSKEYDOWN) return 0;
    focus = GetFocus();
    if (focus != g_discord_hwnd && !(focus && IsChild(g_discord_hwnd, focus))) return 0;
    if (msg->wParam == VK_TAB) {
        BOOL back = (GetKeyState(VK_SHIFT) & 0x8000) ? TRUE : FALSE;
        HWND next = GetNextDlgTabItem(g_discord_hwnd, focus == g_discord_hwnd ? NULL : focus, back);
        if (next) SetFocus(next);
        return 1;
    }
    if (msg->wParam == VK_ESCAPE) {
        DestroyWindow(g_discord_hwnd);
        return 1;
    }
    if (msg->wParam == VK_RETURN) {
        cls[0] = 0;
        if (focus) GetClassNameA(focus, cls, 16);
        if (_stricmp(cls, "Button") == 0) return 0;
        SendMessageA(g_discord_hwnd, WM_COMMAND, MAKEWPARAM(IDC_DISCORD_SAVE, BN_CLICKED),
                     (LPARAM)GetDlgItem(g_discord_hwnd, IDC_DISCORD_SAVE));
        return 1;
    }
    return 0;
}

void open_discord(void) {
    if (g_discord_hwnd && IsWindow(g_discord_hwnd)) {
        ShowWindow(g_discord_hwnd, SW_SHOW);
        SetForegroundWindow(g_discord_hwnd);
        return;
    }
    g_discord_fit = 1;
    open_tool("WRcDiscord", "Discord webhook", "discord", 560, 260, &g_discord_hwnd);
    if (g_discord_hwnd) fill_discord_form(g_discord_hwnd);
}

void open_settings(void) {
    if (g_settings_hwnd && IsWindow(g_settings_hwnd)) {
        ShowWindow(g_settings_hwnd, SW_SHOW);
        SetForegroundWindow(g_settings_hwnd);
        return;
    }
    g_settings_fit = 1;
    open_tool("WRcSettings", "Settings", "settings", 760, 520, &g_settings_hwnd);
    if (g_settings_hwnd) fill_settings_form(g_settings_hwnd);
}
