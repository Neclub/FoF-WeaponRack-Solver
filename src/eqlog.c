#include "app_internal.h"

static HANDLE g_eq_log_handle = INVALID_HANDLE_VALUE;
static LONGLONG g_eq_log_offset;
static char g_eq_line_buf[LOGMON_LINE_CAP];
static int g_eq_line_len;
static char g_eq_last_match[32];

static int g_seq;
static int g_seen_seq;
static int g_rack_seq[4];
static int g_rack_has[4];
static uint8_t g_rack_slots[4][4];

void queue_match(const LmMatch *m, const char *line) {
    if (!m || m->rack < 0 || m->rack >= 4) return;
    EnterCriticalSection(&g_lock);
    g_seq++;
    g_rack_seq[m->rack] = g_seq;
    g_rack_has[m->rack] = 1;
    memcpy(g_rack_slots[m->rack], m->slots, 4);
    copy_str(g_eq_last_match, sizeof(g_eq_last_match), m->token);
    snprintf(g_eq_status, sizeof(g_eq_status), "Matched %s", m->token);
    g_origin[m->rack].has = 1;
    memcpy(g_origin[m->rack].slots, m->slots, 4);
    copy_str(g_origin[m->rack].line, sizeof(g_origin[m->rack].line), line ? line : "");
    LeaveCriticalSection(&g_lock);
}

static void log_parsed_line(const char *line, const LmMatch *matches, int n) {
    char layout[192];
    char *detail;
    size_t cap;
    int present[4] = {0, 0, 0, 0};
    int first = 1;
    if (!line || !matches || n <= 0) return;
    layout[0] = 0;
    for (int k = 0; k < n; k++) {
        int rack = matches[k].rack;
        if (rack < 0 || rack >= 4) continue;
        present[rack] = 1;
    }
    for (int rack = 0; rack < 4; rack++) {
        if (!present[rack]) continue;
        for (int k = n - 1; k >= 0; k--) {
            if (matches[k].rack != rack) continue;
            append_rack_layout(layout, sizeof(layout), rack, matches[k].slots, first);
            first = 0;
            break;
        }
    }
    cap = strlen(layout) + strlen(line) + 24;
    detail = (char *)malloc(cap);
    if (!detail) {
        log_write("log_parse", line);
        return;
    }
    snprintf(detail, cap, "layout=%s; line=%s", layout, line);
    log_write("log_parse", detail);
    free(detail);
}

static void set_eq_status(const char *text) {
    EnterCriticalSection(&g_lock);
    copy_str(g_eq_status, sizeof(g_eq_status), text ? text : "");
    LeaveCriticalSection(&g_lock);
}

void visible_eq_status(char *out, size_t cap) {
    out[0] = 0;
    if (g_view_enabled) {
        copy_str(out, cap, g_view_status);
        return;
    }
    if (strncmp(g_view_status, "Scan", 4) == 0) copy_str(out, cap, g_view_status);
}

static void eq_log_close(void) {
    if (g_eq_log_handle != INVALID_HANDLE_VALUE) {
        CloseHandle(g_eq_log_handle);
        g_eq_log_handle = INVALID_HANDLE_VALUE;
    }
    g_eq_log_offset = 0;
    g_eq_line_len = 0;
    g_eq_line_buf[0] = 0;
}

int eq_log_open_at_end(void) {
    LARGE_INTEGER size;
    LARGE_INTEGER pos;
    eq_log_close();
    if (!g_eq_log_path[0]) {
        set_eq_status("Idle - no log path");
        return 0;
    }
    g_eq_log_handle = CreateFileA(g_eq_log_path, GENERIC_READ,
                                  FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, NULL, OPEN_EXISTING,
                                  FILE_ATTRIBUTE_NORMAL, NULL);
    if (g_eq_log_handle == INVALID_HANDLE_VALUE) {
        set_eq_status("Idle - cannot open log");
        return 0;
    }
    if (!GetFileSizeEx(g_eq_log_handle, &size)) {
        eq_log_close();
        set_eq_status("Idle - size error");
        return 0;
    }
    g_eq_log_offset = size.QuadPart;
    pos.QuadPart = g_eq_log_offset;
    SetFilePointerEx(g_eq_log_handle, pos, NULL, FILE_BEGIN);
    set_eq_status("Watching");
    return 1;
}

static void feed_line(const char *line) {
    LmMatch matches[4];
    int n = lm_parse_line(line, &g_parse_cfg, matches, 4);
    for (int k = 0; k < n; k++) queue_match(&matches[k], line);
    if (n > 0) log_parsed_line(line, matches, n);
}

static void eq_log_feed_bytes(const char *data, DWORD len) {
    for (DWORD i = 0; i < len; i++) {
        char c = data[i];
        if (c == '\r') continue;
        if (c == '\n') {
            g_eq_line_buf[g_eq_line_len] = 0;
            if (g_eq_line_len > 0) feed_line(g_eq_line_buf);
            g_eq_line_len = 0;
            continue;
        }
        if (g_eq_line_len + 1 < LOGMON_LINE_CAP) g_eq_line_buf[g_eq_line_len++] = c;
    }
}

void eq_log_poll(void) {
    LARGE_INTEGER size;
    LONGLONG remain;
    if (!g_eq_log_enabled || !g_eq_log_path[0]) return;
    if (g_eq_log_handle == INVALID_HANDLE_VALUE) {
        if (!eq_log_open_at_end()) return;
    }
    if (!GetFileSizeEx(g_eq_log_handle, &size)) return;
    if (size.QuadPart < g_eq_log_offset) {
        LARGE_INTEGER pos;
        g_eq_log_offset = size.QuadPart;
        g_eq_line_len = 0;
        pos.QuadPart = g_eq_log_offset;
        SetFilePointerEx(g_eq_log_handle, pos, NULL, FILE_BEGIN);
        set_eq_status("Watching (rotated)");
        return;
    }
    if (size.QuadPart == g_eq_log_offset) return;
    remain = size.QuadPart - g_eq_log_offset;
    while (remain > 0) {
        DWORD chunk = (DWORD)((remain > LOGMON_READ_CAP) ? LOGMON_READ_CAP : remain);
        char buf[LOGMON_READ_CAP];
        DWORD got = 0;
        if (!ReadFile(g_eq_log_handle, buf, chunk, &got, NULL) || got == 0) break;
        eq_log_feed_bytes(buf, got);
        g_eq_log_offset += got;
        remain -= got;
    }
}

static int scan_apply_line(const char *line) {
    LmMatch matches[4];
    int n = lm_parse_line(line, &g_parse_cfg, matches, 4);
    for (int k = 0; k < n; k++) queue_match(&matches[k], line);
    if (n > 0) log_parsed_line(line, matches, n);
    return n > 0 ? n : 0;
}

/* Parse lines from the last `window` bytes through EOF. Returns 0 if the seek fails. */
static int scan_tail(HANDLE h, LONGLONG size, LONGLONG window, int *found) {
    static char buf[LOGMON_READ_CAP];
    char line[LOGMON_LINE_CAP];
    LARGE_INTEGER pos;
    LONGLONG start = size > window ? size - window : 0;
    DWORD got = 0;
    int llen = 0;
    int skip = 0;
    if (start > 0) {
        /* Start one byte early so a window that begins exactly on a line keeps that line. */
        start--;
        skip = 1;
    }
    pos.QuadPart = start;
    if (!SetFilePointerEx(h, pos, NULL, FILE_BEGIN)) return 0;
    while (ReadFile(h, buf, sizeof(buf), &got, NULL) && got > 0) {
        for (DWORD i = 0; i < got; i++) {
            char c = buf[i];
            if (skip) {
                if (c == '\n') skip = 0;
                continue;
            }
            if (c == '\r') continue;
            if (c == '\n') {
                line[llen] = 0;
                if (llen > 0) *found += scan_apply_line(line);
                llen = 0;
                continue;
            }
            if (llen + 1 < LOGMON_LINE_CAP) line[llen++] = c;
        }
    }
    if (llen > 0) {
        line[llen] = 0;
        *found += scan_apply_line(line);
    }
    return 1;
}

int scan_file(const char *path, char *status, size_t status_cap) {
    HANDLE h;
    LARGE_INTEGER size;
    int found = 0;
    int retried = 0;
    if (!path || !path[0]) {
        snprintf(status, status_cap, "No log path");
        return 0;
    }
    h = CreateFileA(path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, NULL,
                    OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    if (h == INVALID_HANDLE_VALUE) {
        snprintf(status, status_cap, "Cannot open for scan");
        return 0;
    }
    if (!GetFileSizeEx(h, &size)) {
        CloseHandle(h);
        snprintf(status, status_cap, "Cannot read log size");
        return 0;
    }
    if (!scan_tail(h, size.QuadPart, LOGMON_SCAN_RECENT, &found)) {
        CloseHandle(h);
        snprintf(status, status_cap, "Cannot seek log");
        return 0;
    }
    if (found == 0 && size.QuadPart > LOGMON_SCAN_RECENT) {
        retried = 1;
        if (!scan_tail(h, size.QuadPart, LOGMON_SCAN_RETRY, &found)) {
            CloseHandle(h);
            snprintf(status, status_cap, "Cannot seek log");
            return 0;
        }
    }
    CloseHandle(h);
    if (found)
        snprintf(status, status_cap, "Scan found %d match(es)%s", found, retried ? " (last 256KB)" : "");
    else if (size.QuadPart > LOGMON_SCAN_RETRY)
        snprintf(status, status_cap, "Scan - no matches in recent log (last 256KB)");
    else
        snprintf(status, status_cap, "Scan - no matches in recent log (whole log)");
    set_eq_status(status);
    return 1;
}

void eq_log_start_monitor(void) {
    if (g_hwnd) KillTimer(g_hwnd, ID_TIMER_LOGMON);
    eq_log_close();
    if (g_eq_log_enabled && g_eq_log_path[0]) {
        eq_log_open_at_end();
        if (g_hwnd) SetTimer(g_hwnd, ID_TIMER_LOGMON, LOGMON_MS, NULL);
    } else {
        set_eq_status("Idle");
    }
}

void eq_log_stop_monitor(void) {
    if (g_hwnd) KillTimer(g_hwnd, ID_TIMER_LOGMON);
    eq_log_close();
    set_eq_status("Idle");
}

void pull_matches(void) {
    uint8_t incoming[4][4];
    int apply[4] = {0, 0, 0, 0};
    int any = 0;
    char status[128];
    int enabled;
    int changed;
    EnterCriticalSection(&g_lock);
    enabled = g_eq_log_enabled;
    copy_str(status, sizeof(status), g_eq_status);
    for (int r = 0; r < 4; r++) {
        if (g_rack_has[r] && g_rack_seq[r] > g_seen_seq) {
            memcpy(incoming[r], g_rack_slots[r], 4);
            apply[r] = 1;
            any = 1;
        }
    }
    if (g_seq > g_seen_seq) g_seen_seq = g_seq;
    LeaveCriticalSection(&g_lock);
    changed = strcmp(status, g_view_status) != 0 || enabled != g_view_enabled;
    copy_str(g_view_status, sizeof(g_view_status), status);
    g_view_enabled = enabled;
    if (any) {
        for (int r = 0; r < 4; r++) {
            if (apply[r]) {
                memcpy(g_board[r], incoming[r], 4);
                g_log_rack_mask |= 1u << r;
            }
        }
        g_board_gen++;
        hide_result();
        set_error("");
        if ((g_log_rack_mask & 0xFu) == 0xFu) {
            uint8_t flat[4][4];
            char count_err[WR_ERR_CAP];
            for (int r = 0; r < 4; r++) {
                for (int s = 0; s < 4; s++) flat[r][s] = g_board[r][s] == 4 ? 0 : g_board[r][s];
            }
            if (!wr_validate_counts((const uint8_t(*)[WR_SLOTS])flat, count_err, sizeof(count_err))) {
                set_error(count_err);
                if (g_hwnd) InvalidateRect(g_hwnd, NULL, FALSE);
            }
        }
        if (g_auto_solve) start_solve(1);
    } else if (changed && g_hwnd) {
        InvalidateRect(g_hwnd, NULL, FALSE);
    }
}

void do_scan(const char *path) {
    char status[128];
    if (!scan_file(path, status, sizeof(status)))
        set_error(status);
    else
        set_error("");
    pull_matches();
}
