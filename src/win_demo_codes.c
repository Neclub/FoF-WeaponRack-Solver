#include "app_internal.h"

static void demo_stop(void) {
    g_demo_playing = 0;
    if (g_demo_hwnd) KillTimer(g_demo_hwnd, ID_TIMER_DEMO);
}

void demo_reset(void) {
    memcpy(g_demo_board, g_snap, sizeof(g_demo_board));
    g_demo_index = 0;
    g_demo_hl = 0;
}

int demo_step_forward(void) {
    WrMove m;
    int src, dst, from_s, to_s;
    if (g_demo_index >= g_demo_count) {
        demo_stop();
        return 0;
    }
    m = g_demo_moves[g_demo_index];
    src = m.src - 1;
    dst = m.dst - 1;
    if (src < 0 || src >= 4 || dst < 0 || dst >= 4) {
        demo_stop();
        return 0;
    }
    from_s = bottom_index(g_demo_board[src]);
    to_s = place_index(g_demo_board[dst]);
    if (from_s < 0 || to_s < 0 || g_demo_board[src][from_s] != (uint8_t)m.code) {
        demo_stop();
        return 0;
    }
    g_demo_board[src][from_s] = 0;
    g_demo_board[dst][to_s] = (uint8_t)m.code;
    g_demo_from_r = src;
    g_demo_from_s = from_s;
    g_demo_to_r = dst;
    g_demo_to_s = to_s;
    g_demo_hl = 1;
    g_demo_index++;
    if (g_demo_index >= g_demo_count) demo_stop();
    if (g_demo_hwnd) InvalidateRect(g_demo_hwnd, NULL, FALSE);
    return g_demo_playing && g_demo_index < g_demo_count;
}

static void on_demo_click(int id) {
    if (id == HIT_DEMO_CLOSE) {
        if (g_demo_hwnd) DestroyWindow(g_demo_hwnd);
        return;
    }
    if (id == HIT_DEMO_RESTART) {
        demo_stop();
        demo_reset();
        if (g_demo_hwnd) InvalidateRect(g_demo_hwnd, NULL, FALSE);
        return;
    }
    if (id == HIT_DEMO_STEP) {
        demo_stop();
        demo_step_forward();
        if (g_demo_hwnd) InvalidateRect(g_demo_hwnd, NULL, FALSE);
        return;
    }
    if (id == HIT_DEMO_PLAY) {
        if (g_demo_playing) {
            demo_stop();
            if (g_demo_hwnd) InvalidateRect(g_demo_hwnd, NULL, FALSE);
            return;
        }
        if (g_demo_index >= g_demo_count) demo_reset();
        g_demo_playing = 1;
        if (demo_step_forward() && g_demo_hwnd) SetTimer(g_demo_hwnd, ID_TIMER_DEMO, DEMO_STEP_MS, NULL);
        if (g_demo_hwnd) InvalidateRect(g_demo_hwnd, NULL, FALSE);
    }
}

static void layout_demo(HWND hwnd, HDC hdc) {
    RECT client;
    int pad, gap, width, y, row_h, slot_h, avail;
    char status[128];
    GetClientRect(hwnd, &client);
    g_nhits = 0;
    g_hit_hwnd = hwnd;
    pad = S(16);
    gap = S(10);
    width = client.right - pad * 2;
    if (width < S(200)) width = S(200);
    y = pad;
    row_h = S(32);
    {
        RECT title = rect_xywh(pad, y, width - S(110), row_h);
        RECT close_r = rect_xywh(pad + width - S(100), y, S(100), row_h);
        draw_text(hdc, title, "Solution demo", COL_TEXT, g_font_title, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
        draw_button(hdc, hwnd, close_r, "Close", HIT_DEMO_CLOSE, 0, 1, 0);
        y += row_h + S(6);
    }
    if (g_demo_count <= 0)
        snprintf(status, sizeof(status), "No moves");
    else if (g_demo_index >= g_demo_count)
        snprintf(status, sizeof(status), "Done - %d move%s", g_demo_count, g_demo_count == 1 ? "" : "s");
    else {
        WrMove m = g_demo_moves[g_demo_index];
        snprintf(status, sizeof(status), "Move %d/%d - R%d%s>R%d", g_demo_index + 1, g_demo_count, m.src,
                 wr_code_abbrev(m.code), m.dst);
    }
    {
        RECT sr = rect_xywh(pad, y, width, S(22));
        draw_text(hdc, sr, status, COL_FOCUS, g_font_bold, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
        y += S(28);
    }
    avail = client.bottom - y - row_h - pad - gap;
    slot_h = (avail - S(22) - S(5) - S(6) * 3 - S(5)) / 4;
    if (slot_h < S(36)) slot_h = S(36);
    if (slot_h > S(84)) slot_h = S(84);
    draw_racks(hdc, hwnd, pad, y, width, slot_h, g_demo_board, 0, 0);
    {
        int bw = S(110);
        int by = client.bottom - pad - row_h;
        draw_button(hdc, hwnd, rect_xywh(pad, by, bw, row_h), g_demo_playing ? "Pause" : "Play", HIT_DEMO_PLAY, 1,
                    g_demo_count > 0, 0);
        draw_button(hdc, hwnd, rect_xywh(pad + bw + gap, by, bw, row_h), "Step", HIT_DEMO_STEP, 0, g_demo_count > 0, 0);
        draw_button(hdc, hwnd, rect_xywh(pad + (bw + gap) * 2, by, bw, row_h), "Restart", HIT_DEMO_RESTART, 0,
                    g_demo_count > 0, 0);
    }
}

static void prepare_demo_hits(HWND hwnd) {
    HDC hdc = GetDC(hwnd);
    ensure_fonts(hwnd);
    g_draw = 0;
    layout_demo(hwnd, hdc);
    ReleaseDC(hwnd, hdc);
}

static void paint_demo(HWND hwnd) {
    PAINTSTRUCT ps;
    HDC hdc;
    RECT rc;
    HDC mem;
    HBITMAP bmp;
    HBITMAP old;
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
    FillRect(mem, &rc, g_br_bg);
    g_draw = 1;
    layout_demo(hwnd, mem);
    BitBlt(hdc, 0, 0, rc.right, rc.bottom, mem, 0, 0, SRCCOPY);
    SelectObject(mem, old);
    DeleteObject(bmp);
    DeleteDC(mem);
    EndPaint(hwnd, &ps);
}

void open_demo(void) {
    char detail[64];
    if (g_demo_count <= 0) return;
    demo_stop();
    demo_reset();
    open_tool("WRcDemo", "Solution demo", "demo", 1000, 760, &g_demo_hwnd);
    if (g_demo_hwnd) InvalidateRect(g_demo_hwnd, NULL, FALSE);
    snprintf(detail, sizeof(detail), "opened; moves=%d", g_demo_count);
    log_write("demo", detail);
}

LRESULT CALLBACK demo_proc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
    case WM_CREATE:
        g_demo_hwnd = hwnd;
        dark_title(hwnd);
        set_icon(hwnd);
        if (g_topmost) push_zorder();
        return 0;
    case WM_PAINT:
        paint_demo(hwnd);
        return 0;
    case WM_ERASEBKGND: return 1;
    case WM_LBUTTONDOWN:
        SetFocus(hwnd);
        prepare_demo_hits(hwnd);
        on_demo_click(hit_test(GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)));
        return 0;
    case WM_MOUSEMOVE: {
        int id;
        prepare_demo_hits(hwnd);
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
    case WM_KEYDOWN:
        if (wParam == VK_ESCAPE) {
            DestroyWindow(hwnd);
            return 0;
        }
        break;
    case WM_TIMER:
        if (wParam == ID_TIMER_DEMO) {
            if (!g_demo_playing || !demo_step_forward()) demo_stop();
            InvalidateRect(hwnd, NULL, FALSE);
        }
        return 0;
    case WM_SIZE: InvalidateRect(hwnd, NULL, FALSE); return 0;
    case WM_EXITSIZEMOVE: store_tool_placement("demo", hwnd); return 0;
    case WM_GETMINMAXINFO: {
        MINMAXINFO *mm = (MINMAXINFO *)lParam;
        mm->ptMinTrackSize.x = 640;
        mm->ptMinTrackSize.y = 480;
        return 0;
    }
    case WM_CLOSE: DestroyWindow(hwnd); return 0;
    case WM_DESTROY:
        demo_stop();
        store_tool_placement("demo", hwnd);
        if (g_demo_hwnd == hwnd) g_demo_hwnd = NULL;
        return 0;
    default: break;
    }
    return DefWindowProcA(hwnd, msg, wParam, lParam);
}

static void update_codes_scroll(HWND hwnd) {
    RECT rc;
    SCROLLINFO si;
    int maxs;
    GetClientRect(hwnd, &rc);
    maxs = g_codes_content_h - rc.bottom;
    if (maxs < 0) maxs = 0;
    if (g_codes_scroll > maxs) g_codes_scroll = maxs;
    if (g_codes_scroll < 0) g_codes_scroll = 0;
    memset(&si, 0, sizeof(si));
    si.cbSize = sizeof(si);
    si.fMask = SIF_RANGE | SIF_PAGE | SIF_POS | SIF_DISABLENOSCROLL;
    si.nMin = 0;
    si.nMax = g_codes_content_h > 0 ? g_codes_content_h - 1 : 0;
    si.nPage = (UINT)(rc.bottom > 0 ? rc.bottom : 1);
    si.nPos = g_codes_scroll;
    SetScrollInfo(hwnd, SB_VERT, &si, TRUE);
}

static void layout_codes(HWND hwnd, HDC hdc) {
    RECT client;
    int pad, gap, width, row_h, header, x, row_top, chip_h, count;
    GetClientRect(hwnd, &client);
    g_nhits = 0;
    g_hit_hwnd = hwnd;
    pad = S(14);
    gap = S(8);
    row_h = S(32);
    width = client.right - pad * 2;
    if (width < S(80)) width = S(80);
    {
        RECT title = rect_xywh(pad, pad, width, row_h);
        draw_text(hdc, title, "Solution codes", COL_TEXT, g_font_title,
                  DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
    }
    header = pad + row_h + S(10);
    row_top = header - g_codes_scroll;
    x = pad;
    chip_h = S(34);
    count = g_has_result ? g_result.move_count : 0;
    if (count < 0) count = 0;
    if (count > WR_MAX_MOVES) count = WR_MAX_MOVES;
    if (count == 0) {
        RECT empty = rect_xywh(pad, row_top, width, chip_h);
        draw_text(hdc, empty, "No moves", COL_MUTED, g_font, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
        g_codes_content_h = header + chip_h + pad;
        return;
    }
    for (int i = 0; i < count; i++) {
        WrMove move = g_result.moves[i];
        char code[24];
        int tw, cw;
        RECT chip;
        COLORREF accent = COL_BORDER;
        snprintf(code, sizeof(code), "R%d%s>R%d", move.src, wr_code_abbrev(move.code), move.dst);
        tw = text_span(hdc, g_font_bold, code);
        cw = tw + S(18);
        if (cw < S(92)) cw = S(92);
        if (cw > width) cw = width;
        if (x > pad && x + cw > pad + width) {
            x = pad;
            row_top += chip_h + gap;
        }
        if (move.code == 1) accent = COL_SW;
        else if (move.code == 2) accent = COL_SP;
        else if (move.code == 3) accent = COL_AX;
        chip = rect_xywh(x, row_top, cw, chip_h);
        fill_round(hdc, chip, S(8), blend_color(COL_PANEL2, accent, 70), blend_color(COL_BORDER, accent, 170));
        draw_text(hdc, chip, code, COL_TEXT, g_font_bold, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        x += cw + gap;
    }
    g_codes_content_h = row_top + chip_h + g_codes_scroll + pad;
    if (g_codes_content_h < client.bottom) g_codes_content_h = client.bottom;
}

static void paint_codes(HWND hwnd) {
    PAINTSTRUCT ps;
    HDC hdc;
    RECT rc;
    HDC mem;
    HBITMAP bmp;
    HBITMAP old;
    int saved;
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
    saved = g_codes_scroll;
    g_draw = 0;
    layout_codes(hwnd, mem);
    update_codes_scroll(hwnd);
    if (g_codes_scroll != saved) {
        g_draw = 0;
        layout_codes(hwnd, mem);
    }
    FillRect(mem, &rc, g_br_bg);
    g_draw = 1;
    layout_codes(hwnd, mem);
    BitBlt(hdc, 0, 0, rc.right, rc.bottom, mem, 0, 0, SRCCOPY);
    SelectObject(mem, old);
    DeleteObject(bmp);
    DeleteDC(mem);
    EndPaint(hwnd, &ps);
}

void open_codes(void) {
    if (!g_has_result || g_result.move_count <= 0) return;
    g_codes_scroll = 0;
    open_tool("WRcCodes", "Solution codes", "codes", 720, 180, &g_codes_hwnd);
    if (g_codes_hwnd) InvalidateRect(g_codes_hwnd, NULL, FALSE);
}

LRESULT CALLBACK codes_proc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
    case WM_CREATE:
        g_codes_hwnd = hwnd;
        dark_title(hwnd);
        dark_scrollbar(hwnd);
        set_icon(hwnd);
        if (g_topmost) push_zorder();
        return 0;
    case WM_PAINT:
        paint_codes(hwnd);
        return 0;
    case WM_ERASEBKGND: return 1;
    case WM_KEYDOWN:
        if (wParam == VK_ESCAPE) {
            DestroyWindow(hwnd);
            return 0;
        }
        break;
    case WM_MOUSEWHEEL: {
        int delta = GET_WHEEL_DELTA_WPARAM(wParam);
        g_codes_scroll -= (delta / WHEEL_DELTA) * S(48);
        update_codes_scroll(hwnd);
        InvalidateRect(hwnd, NULL, FALSE);
        return 0;
    }
    case WM_VSCROLL: {
        RECT rc;
        int pos = g_codes_scroll;
        int line = S(40);
        int page;
        GetClientRect(hwnd, &rc);
        page = rc.bottom - line;
        if (page < line) page = line;
        switch (LOWORD(wParam)) {
        case SB_TOP: pos = 0; break;
        case SB_BOTTOM: pos = g_codes_content_h; break;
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
        g_codes_scroll = pos;
        update_codes_scroll(hwnd);
        InvalidateRect(hwnd, NULL, FALSE);
        return 0;
    }
    case WM_SIZE:
        InvalidateRect(hwnd, NULL, FALSE);
        return 0;
    case WM_EXITSIZEMOVE: store_tool_placement("codes", hwnd); return 0;
    case WM_GETMINMAXINFO: {
        MINMAXINFO *mm = (MINMAXINFO *)lParam;
        mm->ptMinTrackSize.x = 180;
        mm->ptMinTrackSize.y = 120;
        return 0;
    }
    case WM_CLOSE: DestroyWindow(hwnd); return 0;
    case WM_DESTROY:
        store_tool_placement("codes", hwnd);
        if (g_codes_hwnd == hwnd) g_codes_hwnd = NULL;
        return 0;
    default: break;
    }
    return DefWindowProcA(hwnd, msg, wParam, lParam);
}
