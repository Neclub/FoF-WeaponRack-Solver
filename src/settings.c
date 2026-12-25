#include "app_internal.h"

const char *const HK_LABELS[HK_COUNT] = {
    "Sword", "Spear", "Axe", "Gap", "Undo", "Solve", "Rack 1", "Rack 2", "Rack 3", "Rack 4"
};

void copy_str(char *dst, size_t cap, const char *src) {
    if (!dst || cap == 0) return;
    snprintf(dst, cap, "%s", src ? src : "");
}

void append_text(char *dst, size_t cap, const char *src) {
    size_t n;
    if (!dst || cap == 0 || !src) return;
    n = strlen(dst);
    if (n >= cap) return;
    snprintf(dst + n, cap - n, "%s", src);
}

void trim_inplace(char *s) {
    char *start;
    size_t n;
    if (!s) return;
    start = s;
    while (*start && isspace((unsigned char)*start)) start++;
    if (start != s) memmove(s, start, strlen(start) + 1);
    n = strlen(s);
    while (n > 0 && isspace((unsigned char)s[n - 1])) s[--n] = 0;
}

void log_open(void) {
    InitializeCriticalSection(&g_paths.log_lock);
}

void log_write(const char *event, const char *detail) {
    SYSTEMTIME st;
    FILE *f;
    GetLocalTime(&st);
    EnterCriticalSection(&g_paths.log_lock);
    f = fopen(g_paths.log_file, "a");
    if (f) {
        fprintf(f, "[%04d-%02d-%02d %02d:%02d:%02d] %s", st.wYear, st.wMonth, st.wDay, st.wHour,
                st.wMinute, st.wSecond, event);
        if (detail && detail[0]) fprintf(f, ": %s", detail);
        fprintf(f, "\n");
        fclose(f);
    }
    LeaveCriticalSection(&g_paths.log_lock);
}

void log_close(void) {
    DeleteCriticalSection(&g_paths.log_lock);
}

static const char *layout_cell(uint8_t cell) {
    if (cell == 1) return "Sw";
    if (cell == 2) return "Sp";
    if (cell == 3) return "Ax";
    if (cell == 4) return "gap";
    return "-";
}

void append_rack_layout(char *dst, size_t cap, int rack, const uint8_t slots[4], int first) {
    char piece[48];
    snprintf(piece, sizeof(piece), "%sR%d %s %s %s %s", first ? "" : " | ", rack + 1, layout_cell(slots[0]),
             layout_cell(slots[1]), layout_cell(slots[2]), layout_cell(slots[3]));
    append_text(dst, cap, piece);
}

static int origin_matches(const RackOrigin *origin, const uint8_t solved[4]) {
    if (!origin || !origin->has) return 0;
    for (int i = 0; i < 4; i++) {
        uint8_t stored = origin->slots[i] == 4 ? 0 : origin->slots[i];
        uint8_t got = solved[i] == 4 ? 0 : solved[i];
        if (stored != got) return 0;
    }
    return 1;
}

void log_board_solution(const uint8_t slots[4][4], const WrSolveResult *result, int ok) {
    RackOrigin snap[4];
    uint8_t shown[4][4];
    const char *srcs[4];
    char layout[192];
    char *detail;
    size_t cap;
    int nsrc = 0;
    const char *paste = (result && result->paste[0]) ? result->paste : "(none)";
    const char *err = (result && result->error[0]) ? result->error : "Solve failed";

    EnterCriticalSection(&g_lock);
    memcpy(snap, g_origin, sizeof(snap));
    LeaveCriticalSection(&g_lock);

    for (int r = 0; r < 4; r++) {
        if (origin_matches(&snap[r], slots[r])) {
            memcpy(shown[r], snap[r].slots, 4);
            if (snap[r].line[0]) {
                int seen = 0;
                for (int i = 0; i < nsrc; i++) {
                    if (strcmp(srcs[i], snap[r].line) == 0) seen = 1;
                }
                if (!seen) srcs[nsrc++] = snap[r].line;
            }
        } else {
            memcpy(shown[r], slots[r], 4);
        }
    }

    layout[0] = 0;
    for (int r = 0; r < 4; r++) append_rack_layout(layout, sizeof(layout), r, shown[r], r == 0);

    cap = 640 + WR_PASTE_CAP;
    for (int i = 0; i < nsrc; i++) cap += strlen(srcs[i]) + 4;
    detail = (char *)malloc(cap);
    if (!detail) {
        log_write(ok ? "solve" : "solve_failed", layout);
        return;
    }
    detail[0] = 0;
    if (ok) {
        char head[256];
        snprintf(head, sizeof(head), "moves=%d; solve_ms=%.1f; layout=%s", result ? result->move_count : 0,
                 result ? result->solve_ms : 0.0, layout);
        append_text(detail, cap, head);
    } else {
        char head[512];
        snprintf(head, sizeof(head), "layout=%s; error=%s", layout, err);
        append_text(detail, cap, head);
    }
    if (nsrc > 0) {
        append_text(detail, cap, "; log=");
        for (int i = 0; i < nsrc; i++) {
            if (i) append_text(detail, cap, " || ");
            append_text(detail, cap, srcs[i]);
        }
    }
    if (ok) {
        append_text(detail, cap, "; paste=");
        append_text(detail, cap, paste);
    }
    log_write(ok ? "solve" : "solve_failed", detail);
    free(detail);
}

int init_paths(void) {
    char exe[MAX_PATH];
    char *slash;
    char *slash2;
    SYSTEMTIME st;
    if (!GetModuleFileNameA(NULL, exe, MAX_PATH)) return 0;
    slash = strrchr(exe, '\\');
    if (!slash) return 0;
    *slash = 0;
    slash2 = strrchr(exe, '\\');
    if (slash2 && _stricmp(slash2 + 1, "build") == 0) *slash2 = 0;
    copy_str(g_paths.root, sizeof(g_paths.root), exe);
    snprintf(g_paths.logs, sizeof(g_paths.logs), "%s\\logs", g_paths.root);
    _mkdir(g_paths.logs);
    snprintf(g_paths.settings, sizeof(g_paths.settings), "%s\\%s", g_paths.root, SETTINGS_NAME);
    GetLocalTime(&st);
    snprintf(g_paths.log_name, sizeof(g_paths.log_name), "FoF_WeaponRack_Solver_%04d-%02d-%02d_%02d-%02d-%02d.log",
             st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond);
    snprintf(g_paths.log_file, sizeof(g_paths.log_file), "%s\\%s", g_paths.logs, g_paths.log_name);
    log_open();
    return 1;
}

static const char *hk_ini_key(HotkeyId id) {
    static const char *const keys[HK_COUNT] = {"sword", "spear", "axe", "gap", "undo", "solve",
                                               "rack1", "rack2", "rack3", "rack4"};
    return keys[id];
}

void hotkeys_set_defaults(UINT *hk) {
    hk[HK_SWORD] = 'S';
    hk[HK_SPEAR] = 'D';
    hk[HK_AXE] = 'A';
    hk[HK_GAP] = VK_SPACE;
    hk[HK_UNDO] = VK_BACK;
    hk[HK_SOLVE] = VK_RETURN;
    hk[HK_RACK1] = '1';
    hk[HK_RACK2] = '2';
    hk[HK_RACK3] = '3';
    hk[HK_RACK4] = '4';
}

void vk_to_name(UINT vk, char *out, size_t cap) {
    if (!out || cap == 0) return;
    out[0] = 0;
    if (vk >= 'A' && vk <= 'Z') {
        snprintf(out, cap, "%c", (char)vk);
        return;
    }
    if (vk >= '0' && vk <= '9') {
        snprintf(out, cap, "%c", (char)vk);
        return;
    }
    switch (vk) {
    case VK_SPACE: snprintf(out, cap, "Space"); break;
    case VK_BACK: snprintf(out, cap, "Bksp"); break;
    case VK_RETURN: snprintf(out, cap, "Enter"); break;
    case VK_TAB: snprintf(out, cap, "Tab"); break;
    case VK_ESCAPE: snprintf(out, cap, "Esc"); break;
    case VK_DELETE: snprintf(out, cap, "Del"); break;
    case VK_INSERT: snprintf(out, cap, "Ins"); break;
    case VK_HOME: snprintf(out, cap, "Home"); break;
    case VK_END: snprintf(out, cap, "End"); break;
    case VK_PRIOR: snprintf(out, cap, "PgUp"); break;
    case VK_NEXT: snprintf(out, cap, "PgDn"); break;
    case VK_OEM_3: snprintf(out, cap, "`"); break;
    case VK_OEM_MINUS: snprintf(out, cap, "-"); break;
    case VK_OEM_PLUS: snprintf(out, cap, "="); break;
    default:
        if (vk >= VK_F1 && vk <= VK_F12)
            snprintf(out, cap, "F%d", (int)(vk - VK_F1 + 1));
        else if (vk)
            snprintf(out, cap, "VK%d", (int)vk);
        else
            snprintf(out, cap, "?");
        break;
    }
}

UINT name_to_vk(const char *name) {
    char c;
    if (!name || !name[0]) return 0;
    if (_stricmp(name, "Space") == 0) return VK_SPACE;
    if (_stricmp(name, "Bksp") == 0 || _stricmp(name, "Backspace") == 0) return VK_BACK;
    if (_stricmp(name, "Enter") == 0 || _stricmp(name, "Return") == 0) return VK_RETURN;
    if (_stricmp(name, "Tab") == 0) return VK_TAB;
    if (_stricmp(name, "Esc") == 0 || _stricmp(name, "Escape") == 0) return VK_ESCAPE;
    if (_stricmp(name, "Del") == 0 || _stricmp(name, "Delete") == 0) return VK_DELETE;
    if (_stricmp(name, "Ins") == 0 || _stricmp(name, "Insert") == 0) return VK_INSERT;
    if (_stricmp(name, "Home") == 0) return VK_HOME;
    if (_stricmp(name, "End") == 0) return VK_END;
    if (_stricmp(name, "PgUp") == 0) return VK_PRIOR;
    if (_stricmp(name, "PgDn") == 0) return VK_NEXT;
    if (name[0] == '`' && name[1] == 0) return VK_OEM_3;
    if (name[0] == '-' && name[1] == 0) return VK_OEM_MINUS;
    if (name[0] == '=' && name[1] == 0) return VK_OEM_PLUS;
    if (name[0] == 'F' || name[0] == 'f') {
        int n = atoi(name + 1);
        if (n >= 1 && n <= 12) return (UINT)(VK_F1 + n - 1);
    }
    if (_strnicmp(name, "VK", 2) == 0) return (UINT)atoi(name + 2);
    if (name[1] == 0) {
        c = name[0];
        if (c >= 'a' && c <= 'z') c = (char)(c - 'a' + 'A');
        if ((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9')) return (UINT)c;
    }
    return 0;
}

ToolRect *tool_rect(const char *section) {
    if (section && strcmp(section, "settings") == 0) return &g_settings_rect;
    if (section && strcmp(section, "codes") == 0) return &g_codes_rect;
    if (section && strcmp(section, "discord") == 0) return &g_discord_rect;
    return &g_demo_rect;
}

static void placement_floor(const char *section, int *w, int *h) {
    int minw = 480;
    int minh = 360;
    if (section && strcmp(section, "codes") == 0) {
        minw = 160;
        minh = 100;
    } else if (section && strcmp(section, "discord") == 0) {
        minw = 420;
        minh = 200;
    }
    if (*w < minw) *w = minw;
    if (*h < minh) *h = minh;
}

static void load_tool_rect(const char *section) {
    ToolRect *place = tool_rect(section);
    char xs[32], ys[32], ws[32], hs[32], maxed[32];
    GetPrivateProfileStringA(section, "x", "", xs, sizeof(xs), g_paths.settings);
    GetPrivateProfileStringA(section, "y", "", ys, sizeof(ys), g_paths.settings);
    GetPrivateProfileStringA(section, "w", "", ws, sizeof(ws), g_paths.settings);
    GetPrivateProfileStringA(section, "h", "", hs, sizeof(hs), g_paths.settings);
    if (!xs[0] || !ys[0] || !ws[0] || !hs[0]) return;
    place->x = atoi(xs);
    place->y = atoi(ys);
    place->w = atoi(ws);
    place->h = atoi(hs);
    placement_floor(section, &place->w, &place->h);
    GetPrivateProfileStringA(section, "max", "0", maxed, sizeof(maxed), g_paths.settings);
    place->maximized = atoi(maxed) ? 1 : 0;
    place->placed = 1;
}

void store_tool_placement(const char *section, HWND hwnd) {
    WINDOWPLACEMENT wp;
    char buf[64];
    ToolRect *place;
    RECT r;
    int x, y, w, h, maxed;
    wp.length = sizeof(wp);
    if (!section || !section[0] || !hwnd || !GetWindowPlacement(hwnd, &wp)) return;
    place = tool_rect(section);
    r = wp.rcNormalPosition;
    x = (int)r.left;
    y = (int)r.top;
    w = (int)(r.right - r.left);
    h = (int)(r.bottom - r.top);
    placement_floor(section, &w, &h);
    maxed = (wp.showCmd == SW_SHOWMAXIMIZED || (wp.flags & WPF_RESTORETOMAXIMIZED)) ? 1 : 0;
    place->x = x;
    place->y = y;
    place->w = w;
    place->h = h;
    place->maximized = maxed;
    place->placed = 1;
    snprintf(buf, sizeof(buf), "%d", x);
    WritePrivateProfileStringA(section, "x", buf, g_paths.settings);
    snprintf(buf, sizeof(buf), "%d", y);
    WritePrivateProfileStringA(section, "y", buf, g_paths.settings);
    snprintf(buf, sizeof(buf), "%d", w);
    WritePrivateProfileStringA(section, "w", buf, g_paths.settings);
    snprintf(buf, sizeof(buf), "%d", h);
    WritePrivateProfileStringA(section, "h", buf, g_paths.settings);
    WritePrivateProfileStringA(section, "max", maxed ? "1" : "0", g_paths.settings);
}

void load_settings(void) {
    char buf[MAX_PATH];
    GetPrivateProfileStringA("window", "x", "", buf, sizeof(buf), g_paths.settings);
    if (buf[0]) g_win_x = atoi(buf);
    GetPrivateProfileStringA("window", "y", "", buf, sizeof(buf), g_paths.settings);
    if (buf[0]) g_win_y = atoi(buf);
    GetPrivateProfileStringA("window", "w", "", buf, sizeof(buf), g_paths.settings);
    if (buf[0]) g_win_w = atoi(buf);
    GetPrivateProfileStringA("window", "h", "", buf, sizeof(buf), g_paths.settings);
    if (buf[0]) g_win_h = atoi(buf);
    GetPrivateProfileStringA("window", "topmost", "1", buf, sizeof(buf), g_paths.settings);
    g_topmost = atoi(buf) ? 1 : 0;
    GetPrivateProfileStringA("window", "auto_solve", "0", buf, sizeof(buf), g_paths.settings);
    g_auto_solve = atoi(buf) ? 1 : 0;
    GetPrivateProfileStringA("window", "auto_demo", "0", buf, sizeof(buf), g_paths.settings);
    g_auto_demo = atoi(buf) ? 1 : 0;
    GetPrivateProfileStringA("window", "auto_codes", "0", buf, sizeof(buf), g_paths.settings);
    g_auto_codes = atoi(buf) ? 1 : 0;
    if (g_win_w < 640) g_win_w = 640;
    if (g_win_h < 520) g_win_h = 520;

    GetPrivateProfileStringA("log", "path", "", g_eq_log_path, sizeof(g_eq_log_path), g_paths.settings);
    GetPrivateProfileStringA("log", "enabled", "0", buf, sizeof(buf), g_paths.settings);
    g_eq_log_enabled = atoi(buf) ? 1 : 0;

    lm_config_defaults(&g_parse_cfg);
    GetPrivateProfileStringA("parse", "rack1", "R1", g_parse_cfg.rack_tag[0], LM_TAG_CAP, g_paths.settings);
    GetPrivateProfileStringA("parse", "rack2", "R2", g_parse_cfg.rack_tag[1], LM_TAG_CAP, g_paths.settings);
    GetPrivateProfileStringA("parse", "rack3", "R3", g_parse_cfg.rack_tag[2], LM_TAG_CAP, g_paths.settings);
    GetPrivateProfileStringA("parse", "rack4", "R4", g_parse_cfg.rack_tag[3], LM_TAG_CAP, g_paths.settings);
    GetPrivateProfileStringA("parse", "axe", "1", buf, sizeof(buf), g_paths.settings);
    if (buf[0]) g_parse_cfg.axe = buf[0];
    GetPrivateProfileStringA("parse", "sword", "2", buf, sizeof(buf), g_paths.settings);
    if (buf[0]) g_parse_cfg.sword = buf[0];
    GetPrivateProfileStringA("parse", "spear", "3", buf, sizeof(buf), g_paths.settings);
    if (buf[0]) g_parse_cfg.spear = buf[0];
    GetPrivateProfileStringA("parse", "blank", "`", buf, sizeof(buf), g_paths.settings);
    if (buf[0]) g_parse_cfg.blank = buf[0];
    if (!lm_config_validate(&g_parse_cfg, NULL, 0)) lm_config_defaults(&g_parse_cfg);

    hotkeys_set_defaults(g_hotkeys);
    for (int i = 0; i < HK_COUNT; i++) {
        GetPrivateProfileStringA("hotkeys", hk_ini_key((HotkeyId)i), "", buf, sizeof(buf), g_paths.settings);
        if (buf[0]) {
            UINT vk = name_to_vk(buf);
            if (vk) g_hotkeys[i] = vk;
        }
    }
    copy_str(g_eq_status, sizeof(g_eq_status), "Idle");
    GetPrivateProfileStringA("discord", "url", "", g_discord_url, sizeof(g_discord_url), g_paths.settings);
    GetPrivateProfileStringA("discord", "puzzle", "1", buf, sizeof(buf), g_paths.settings);
    g_discord_puzzle = atoi(buf) ? 1 : 0;
    GetPrivateProfileStringA("discord", "solve", "1", buf, sizeof(buf), g_paths.settings);
    g_discord_solve = atoi(buf) ? 1 : 0;
    GetPrivateProfileStringA("discord", "video", "1", buf, sizeof(buf), g_paths.settings);
    g_discord_video = atoi(buf) ? 1 : 0;
    GetPrivateProfileStringA("discord", "codes", "1", buf, sizeof(buf), g_paths.settings);
    g_discord_codes = atoi(buf) ? 1 : 0;
    load_tool_rect("demo");
    load_tool_rect("codes");
    load_tool_rect("settings");
    load_tool_rect("discord");
}

static void save_char_ini(const char *key, char c) {
    char one[4];
    one[0] = c ? c : ' ';
    one[1] = 0;
    WritePrivateProfileStringA("parse", key, one, g_paths.settings);
}

void save_settings(HWND hwnd) {
    char buf[64];
    WINDOWPLACEMENT wp;
    wp.length = sizeof(wp);
    EnterCriticalSection(&g_lock);
    if (hwnd && GetWindowPlacement(hwnd, &wp)) {
        RECT r = wp.rcNormalPosition;
        snprintf(buf, sizeof(buf), "%d", (int)r.left);
        WritePrivateProfileStringA("window", "x", buf, g_paths.settings);
        snprintf(buf, sizeof(buf), "%d", (int)r.top);
        WritePrivateProfileStringA("window", "y", buf, g_paths.settings);
        snprintf(buf, sizeof(buf), "%d", (int)(r.right - r.left));
        WritePrivateProfileStringA("window", "w", buf, g_paths.settings);
        snprintf(buf, sizeof(buf), "%d", (int)(r.bottom - r.top));
        WritePrivateProfileStringA("window", "h", buf, g_paths.settings);
        g_win_x = (int)r.left;
        g_win_y = (int)r.top;
        g_win_w = (int)(r.right - r.left);
        g_win_h = (int)(r.bottom - r.top);
    }
    WritePrivateProfileStringA("window", "topmost", g_topmost ? "1" : "0", g_paths.settings);
    WritePrivateProfileStringA("window", "auto_solve", g_auto_solve ? "1" : "0", g_paths.settings);
    WritePrivateProfileStringA("window", "auto_demo", g_auto_demo ? "1" : "0", g_paths.settings);
    WritePrivateProfileStringA("window", "auto_codes", g_auto_codes ? "1" : "0", g_paths.settings);
    WritePrivateProfileStringA("log", "path", g_eq_log_path, g_paths.settings);
    WritePrivateProfileStringA("log", "enabled", g_eq_log_enabled ? "1" : "0", g_paths.settings);
    WritePrivateProfileStringA("parse", "rack1", g_parse_cfg.rack_tag[0], g_paths.settings);
    WritePrivateProfileStringA("parse", "rack2", g_parse_cfg.rack_tag[1], g_paths.settings);
    WritePrivateProfileStringA("parse", "rack3", g_parse_cfg.rack_tag[2], g_paths.settings);
    WritePrivateProfileStringA("parse", "rack4", g_parse_cfg.rack_tag[3], g_paths.settings);
    save_char_ini("axe", g_parse_cfg.axe);
    save_char_ini("sword", g_parse_cfg.sword);
    save_char_ini("spear", g_parse_cfg.spear);
    save_char_ini("blank", g_parse_cfg.blank);
    for (int i = 0; i < HK_COUNT; i++) {
        char name[32];
        vk_to_name(g_hotkeys[i], name, sizeof(name));
        WritePrivateProfileStringA("hotkeys", hk_ini_key((HotkeyId)i), name, g_paths.settings);
    }
    WritePrivateProfileStringA("discord", "url", g_discord_url, g_paths.settings);
    WritePrivateProfileStringA("discord", "puzzle", g_discord_puzzle ? "1" : "0", g_paths.settings);
    WritePrivateProfileStringA("discord", "solve", g_discord_solve ? "1" : "0", g_paths.settings);
    WritePrivateProfileStringA("discord", "video", g_discord_video ? "1" : "0", g_paths.settings);
    WritePrivateProfileStringA("discord", "codes", g_discord_codes ? "1" : "0", g_paths.settings);
    LeaveCriticalSection(&g_lock);
}

void ensure_on_screen(HWND hwnd) {
    RECT wr;
    RECT inter;
    MONITORINFO mi;
    HMONITOR mon;
    int ww, wh, iw, ih, maxw, maxh;
    if (!hwnd || !GetWindowRect(hwnd, &wr)) return;
    if (IsZoomed(hwnd)) return;
    ww = wr.right - wr.left;
    wh = wr.bottom - wr.top;
    mon = MonitorFromRect(&wr, MONITOR_DEFAULTTONEAREST);
    mi.cbSize = sizeof(mi);
    if (!mon || !GetMonitorInfoA(mon, &mi)) return;
    if (IntersectRect(&inter, &wr, &mi.rcWork)) {
        iw = inter.right - inter.left;
        ih = inter.bottom - inter.top;
        if (iw >= 160 && ih >= 120) return;
    }
    maxw = mi.rcWork.right - mi.rcWork.left;
    maxh = mi.rcWork.bottom - mi.rcWork.top;
    if (ww > maxw) ww = maxw;
    if (wh > maxh) wh = maxh;
    SetWindowPos(hwnd, NULL, mi.rcWork.left + 24, mi.rcWork.top + 24, ww, wh, SWP_NOZORDER | SWP_NOACTIVATE);
}

void show_tool(HWND hwnd, const ToolRect *place) {
    if (place && place->placed && place->maximized)
        ShowWindow(hwnd, SW_SHOWMAXIMIZED);
    else
        ShowWindow(hwnd, SW_SHOW);
    ensure_on_screen(hwnd);
}

void open_tool(const char *cls, const char *title, const char *section, int def_w, int def_h, HWND *slot) {
    ToolRect *place = tool_rect(section);
    DWORD ex = g_topmost ? WS_EX_TOPMOST : 0;
    DWORD style = WS_OVERLAPPEDWINDOW;
    int x = place->placed ? place->x : CW_USEDEFAULT;
    int y = place->placed ? place->y : CW_USEDEFAULT;
    int w = place->w > 0 ? place->w : def_w;
    int h = place->h > 0 ? place->h : def_h;
    HWND hwnd;
    if (cls && strcmp(cls, "WRcCodes") == 0) style |= WS_VSCROLL;
    if (*slot && IsWindow(*slot)) {
        ShowWindow(*slot, SW_SHOW);
        SetForegroundWindow(*slot);
        return;
    }
    hwnd = CreateWindowExA(ex, cls, title, style, x, y, w, h, g_hwnd, NULL, g_inst, NULL);
    if (!hwnd) return;
    *slot = hwnd;
    show_tool(hwnd, place);
}
