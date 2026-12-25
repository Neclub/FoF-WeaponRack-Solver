#include "app_internal.h"

typedef struct {
    HBITMAP bmp;
    int w, h;
    unsigned int stamp;
} IconScaled;

/* Decoded icons are kept as premultiplied BGRA so GdiAlphaBlend can use them directly. */
static IWICImagingFactory *g_wic;
static int g_icons_tried;
static uint8_t *g_icon_px[ICON_COUNT];
static int g_icon_w[ICON_COUNT];
static int g_icon_h[ICON_COUNT];
static IconScaled g_icon_cache[ICON_COUNT][ICON_CACHE_SLOTS];
static unsigned int g_icon_tick;

int S(int px) {
    return MulDiv(px, g_ui_dpi > 0 ? g_ui_dpi : 96, 96);
}

void free_fonts(void) {
    if (g_font) DeleteObject(g_font);
    if (g_font_bold) DeleteObject(g_font_bold);
    if (g_font_title) DeleteObject(g_font_title);
    if (g_font_small) DeleteObject(g_font_small);
    g_font = NULL;
    g_font_bold = NULL;
    g_font_title = NULL;
    g_font_small = NULL;
    g_font_dpi = 0;
}

void rebuild_fonts(HWND hwnd) {
    int dpi = 96;
    if (hwnd) dpi = (int)GetDpiForWindow(hwnd);
    if (dpi < 96) dpi = 96;
    g_ui_dpi = dpi;
    if (g_font && dpi == g_font_dpi) return;
    free_fonts();
    g_font_dpi = dpi;
    g_font = CreateFontA(-MulDiv(11, dpi, 72), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                         OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_SWISS,
                         "Segoe UI");
    g_font_bold = CreateFontA(-MulDiv(11, dpi, 72), 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                              OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_SWISS,
                              "Segoe UI");
    g_font_title = CreateFontA(-MulDiv(18, dpi, 72), 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                               OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_SWISS,
                               "Segoe UI");
    g_font_small = CreateFontA(-MulDiv(10, dpi, 72), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                               OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_SWISS,
                               "Segoe UI");
    apply_settings_fonts();
}

void ensure_fonts(HWND hwnd) {
    rebuild_fonts(hwnd);
}

COLORREF blend_color(COLORREF a, COLORREF b, int t) {
    int u;
    if (t < 0) t = 0;
    if (t > 255) t = 255;
    u = 255 - t;
    return RGB((GetRValue(a) * u + GetRValue(b) * t) / 255, (GetGValue(a) * u + GetGValue(b) * t) / 255,
               (GetBValue(a) * u + GetBValue(b) * t) / 255);
}

RECT rect_xywh(int x, int y, int w, int h) {
    RECT r;
    r.left = x;
    r.top = y;
    r.right = x + w;
    r.bottom = y + h;
    return r;
}

void add_hit(RECT r, int id) {
    if (g_nhits >= HIT_CAP) return;
    g_hits[g_nhits].rc = r;
    g_hits[g_nhits].id = id;
    g_nhits++;
}

int hit_test(int x, int y) {
    POINT pt;
    pt.x = x;
    pt.y = y;
    for (int i = g_nhits - 1; i >= 0; i--) {
        if (PtInRect(&g_hits[i].rc, pt)) return g_hits[i].id;
    }
    return HIT_NONE;
}

int is_hot(HWND hwnd, int id) {
    return g_hover_hwnd == hwnd && g_hover == id;
}

void fill_round(HDC hdc, RECT r, int rad, COLORREF fill, COLORREF border) {
    HBRUSH brush;
    HPEN pen;
    HGDIOBJ old_b;
    HGDIOBJ old_p;
    if (!g_draw) return;
    if (r.right <= r.left || r.bottom <= r.top) return;
    brush = CreateSolidBrush(fill);
    pen = CreatePen(PS_SOLID, 1, border);
    old_b = SelectObject(hdc, brush);
    old_p = SelectObject(hdc, pen);
    RoundRect(hdc, r.left, r.top, r.right, r.bottom, rad, rad);
    SelectObject(hdc, old_b);
    SelectObject(hdc, old_p);
    DeleteObject(brush);
    DeleteObject(pen);
}

void draw_text(HDC hdc, RECT r, const char *text, COLORREF color, HFONT font, UINT fmt) {
    HFONT old;
    if (!g_draw) return;
    SetBkMode(hdc, TRANSPARENT);
    SetTextColor(hdc, color);
    old = (HFONT)SelectObject(hdc, font ? font : GetStockObject(DEFAULT_GUI_FONT));
    DrawTextA(hdc, text ? text : "", -1, &r, fmt | DT_NOPREFIX);
    SelectObject(hdc, old);
}

int text_height(HDC hdc, HFONT font, const char *text, int width, UINT fmt) {
    RECT r;
    HFONT old;
    int h;
    r.left = 0;
    r.top = 0;
    r.right = width > 0 ? width : 1;
    r.bottom = 0;
    old = (HFONT)SelectObject(hdc, font ? font : GetStockObject(DEFAULT_GUI_FONT));
    DrawTextA(hdc, text ? text : "", -1, &r, fmt | DT_CALCRECT | DT_NOPREFIX);
    SelectObject(hdc, old);
    h = r.bottom - r.top;
    return h > 0 ? h : S(16);
}

int text_span(HDC hdc, HFONT font, const char *text) {
    SIZE sz;
    HFONT old;
    sz.cx = 0;
    sz.cy = 0;
    if (!text || !text[0]) return 0;
    old = (HFONT)SelectObject(hdc, font ? font : g_font_small);
    GetTextExtentPoint32A(hdc, text, (int)strlen(text), &sz);
    SelectObject(hdc, old);
    return sz.cx;
}

int text_px(HWND hwnd, HFONT font, const char *text) {
    HDC hdc;
    SIZE sz;
    HFONT old;
    hdc = GetDC(hwnd);
    sz.cx = 0;
    sz.cy = 0;
    old = (HFONT)SelectObject(hdc, font ? font : g_font);
    GetTextExtentPoint32A(hdc, text ? text : "", (int)strlen(text ? text : ""), &sz);
    SelectObject(hdc, old);
    ReleaseDC(hwnd, hdc);
    return sz.cx;
}

void draw_check_mark(HDC hdc, RECT b) {
    int box = b.right - b.left;
    int x1, y1, x2, y2, x3, y3;
    HPEN pen;
    HPEN old;
    if (!g_draw || box < 4) return;
    x1 = b.left + box / 5;
    y1 = b.top + box / 2;
    x2 = b.left + (box * 2) / 5;
    y2 = b.bottom - box / 4;
    x3 = b.right - box / 5;
    y3 = b.top + box / 4;
    pen = CreatePen(PS_SOLID, S(2) > 0 ? S(2) : 1, RGB(255, 255, 255));
    old = (HPEN)SelectObject(hdc, pen);
    MoveToEx(hdc, x1, y1, NULL);
    LineTo(hdc, x2, y2);
    LineTo(hdc, x3, y3);
    SelectObject(hdc, old);
    DeleteObject(pen);
}

void draw_check(HDC hdc, HWND hwnd, RECT r, const char *text, int on, int id) {
    int box = S(16);
    int cy = r.top + ((r.bottom - r.top) - box) / 2;
    RECT b = rect_xywh(r.left, cy, box, box);
    RECT label = r;
    add_hit(r, id);
    fill_round(hdc, b, S(4), on ? COL_OK : COL_PANEL2, on ? COL_OK : (is_hot(hwnd, id) ? COL_FOCUS : COL_BORDER));
    if (on) draw_check_mark(hdc, b);
    label.left = b.right + S(8);
    draw_text(hdc, label, text, COL_TEXT, g_font, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
}

void draw_button(HDC hdc, HWND hwnd, RECT r, const char *text, int id, int primary, int enabled, COLORREF accent) {
    int hot = enabled && is_hot(hwnd, id);
    COLORREF fill = primary ? RGB(58, 99, 224) : COL_PANEL;
    COLORREF border = accent ? accent : (primary ? RGB(107, 143, 255) : COL_BORDER);
    COLORREF textc = enabled ? COL_TEXT : COL_MUTED;
    RECT label = r;
    if (!enabled) fill = primary ? RGB(36, 44, 64) : COL_PANEL;
    if (hot) fill = blend_color(fill, RGB(255, 255, 255), 22);
    if (enabled) add_hit(r, id);
    fill_round(hdc, r, S(8), fill, border);
    InflateRect(&label, -S(4), 0);
    draw_text(hdc, label, text, textc, g_font_bold, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
}

static void slot_colors(uint8_t cell, COLORREF *fill, COLORREF *border, COLORREF *text) {
    *fill = COL_PANEL2;
    *border = COL_BORDER;
    *text = COL_TEXT;
    if (cell == 1) {
        *fill = blend_color(COL_PANEL2, COL_SW, 72);
        *border = blend_color(COL_BORDER, COL_SW, 180);
        *text = RGB(219, 232, 255);
    } else if (cell == 2) {
        *fill = blend_color(COL_PANEL2, COL_SP, 72);
        *border = blend_color(COL_BORDER, COL_SP, 180);
        *text = RGB(217, 255, 233);
    } else if (cell == 3) {
        *fill = blend_color(COL_PANEL2, COL_AX, 72);
        *border = blend_color(COL_BORDER, COL_AX, 180);
        *text = RGB(255, 229, 216);
    } else if (cell == 4 || cell == 0) {
        *fill = COL_PANEL;
        *border = blend_color(COL_BORDER, COL_BG, 100);
        *text = COL_MUTED;
    }
}

static IWICImagingFactory *wic_factory(void) {
    if (!g_wic) {
        HRESULT hr = CoCreateInstance(&CLSID_WICImagingFactory, NULL, CLSCTX_INPROC_SERVER, &IID_IWICImagingFactory,
                                      (void **)&g_wic);
        if (FAILED(hr)) g_wic = NULL;
    }
    return g_wic;
}

static uint8_t *icon_decode(IWICImagingFactory *factory, int res_id, int *out_w, int *out_h) {
    HRSRC res;
    HGLOBAL mem;
    const void *data;
    DWORD size;
    IWICStream *stream = NULL;
    IWICBitmapDecoder *decoder = NULL;
    IWICBitmapFrameDecode *frame = NULL;
    IWICFormatConverter *conv = NULL;
    UINT w = 0, h = 0;
    uint8_t *px = NULL;
    HRESULT hr;
    res = FindResourceA(NULL, MAKEINTRESOURCEA(res_id), (LPCSTR)RT_RCDATA);
    if (!res) return NULL;
    mem = LoadResource(NULL, res);
    if (!mem) return NULL;
    data = LockResource(mem);
    size = SizeofResource(NULL, res);
    if (!data || size == 0) return NULL;
    hr = IWICImagingFactory_CreateStream(factory, &stream);
    if (SUCCEEDED(hr)) hr = IWICStream_InitializeFromMemory(stream, (BYTE *)data, size);
    if (SUCCEEDED(hr))
        hr = IWICImagingFactory_CreateDecoderFromStream(factory, (IStream *)stream, NULL,
                                                        WICDecodeMetadataCacheOnDemand, &decoder);
    if (SUCCEEDED(hr)) hr = IWICBitmapDecoder_GetFrame(decoder, 0, &frame);
    if (SUCCEEDED(hr)) hr = IWICImagingFactory_CreateFormatConverter(factory, &conv);
    if (SUCCEEDED(hr))
        hr = IWICFormatConverter_Initialize(conv, (IWICBitmapSource *)frame, &GUID_WICPixelFormat32bppPBGRA,
                                            WICBitmapDitherTypeNone, NULL, 0.0, WICBitmapPaletteTypeCustom);
    if (SUCCEEDED(hr)) hr = IWICFormatConverter_GetSize(conv, &w, &h);
    if (SUCCEEDED(hr) && w > 0 && h > 0 && w <= 4096 && h <= 4096) {
        UINT stride = w * 4;
        px = (uint8_t *)malloc((size_t)stride * h);
        if (px && FAILED(IWICFormatConverter_CopyPixels(conv, NULL, stride, stride * h, px))) {
            free(px);
            px = NULL;
        }
    }
    if (conv) IWICFormatConverter_Release(conv);
    if (frame) IWICBitmapFrameDecode_Release(frame);
    if (decoder) IWICBitmapDecoder_Release(decoder);
    if (stream) IWICStream_Release(stream);
    if (px) {
        *out_w = (int)w;
        *out_h = (int)h;
    }
    return px;
}

static void icons_load(void) {
    static const int ids[ICON_COUNT] = {IDR_PNG_SWORD, IDR_PNG_SPEAR, IDR_PNG_AXE};
    IWICImagingFactory *factory;
    if (g_icons_tried) return;
    g_icons_tried = 1;
    factory = wic_factory();
    if (!factory) return;
    for (int i = 0; i < ICON_COUNT; i++) g_icon_px[i] = icon_decode(factory, ids[i], &g_icon_w[i], &g_icon_h[i]);
}

void icons_free_scaled(void) {
    for (int i = 0; i < ICON_COUNT; i++) {
        for (int k = 0; k < ICON_CACHE_SLOTS; k++) {
            if (g_icon_cache[i][k].bmp) DeleteObject(g_icon_cache[i][k].bmp);
            memset(&g_icon_cache[i][k], 0, sizeof(g_icon_cache[i][k]));
        }
    }
}

void icons_shutdown(void) {
    icons_free_scaled();
    for (int i = 0; i < ICON_COUNT; i++) {
        free(g_icon_px[i]);
        g_icon_px[i] = NULL;
    }
    if (g_wic) {
        IWICImagingFactory_Release(g_wic);
        g_wic = NULL;
    }
    g_icons_tried = 0;
}

static HBITMAP icon_scale(int idx, int w, int h) {
    IWICImagingFactory *factory = wic_factory();
    IWICBitmap *src = NULL;
    IWICBitmapScaler *scaler = NULL;
    BITMAPINFO bi;
    HBITMAP bmp = NULL;
    uint8_t *bits = NULL;
    UINT stride = (UINT)w * 4;
    UINT src_stride = (UINT)g_icon_w[idx] * 4;
    HRESULT hr;
    if (!factory) return NULL;
    memset(&bi, 0, sizeof(bi));
    bi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bi.bmiHeader.biWidth = w;
    bi.bmiHeader.biHeight = -h;
    bi.bmiHeader.biPlanes = 1;
    bi.bmiHeader.biBitCount = 32;
    bi.bmiHeader.biCompression = BI_RGB;
    bmp = CreateDIBSection(NULL, &bi, DIB_RGB_COLORS, (void **)&bits, NULL, 0);
    if (!bmp || !bits) {
        if (bmp) DeleteObject(bmp);
        return NULL;
    }
    hr = IWICImagingFactory_CreateBitmapFromMemory(factory, (UINT)g_icon_w[idx], (UINT)g_icon_h[idx],
                                                   &GUID_WICPixelFormat32bppPBGRA, src_stride,
                                                   src_stride * (UINT)g_icon_h[idx], g_icon_px[idx], &src);
    if (SUCCEEDED(hr)) hr = IWICImagingFactory_CreateBitmapScaler(factory, &scaler);
    if (SUCCEEDED(hr)) {
        hr = IWICBitmapScaler_Initialize(scaler, (IWICBitmapSource *)src, (UINT)w, (UINT)h,
                                         WICBitmapInterpolationModeHighQualityCubic);
        if (FAILED(hr))
            hr = IWICBitmapScaler_Initialize(scaler, (IWICBitmapSource *)src, (UINT)w, (UINT)h,
                                             WICBitmapInterpolationModeFant);
    }
    if (SUCCEEDED(hr)) hr = IWICBitmapScaler_CopyPixels(scaler, NULL, stride, stride * (UINT)h, bits);
    if (scaler) IWICBitmapScaler_Release(scaler);
    if (src) IWICBitmap_Release(src);
    if (FAILED(hr)) {
        DeleteObject(bmp);
        return NULL;
    }
    GdiFlush();
    /* Cubic filtering can overshoot; premultiplied color must never exceed alpha. */
    for (int i = 0; i < w * h; i++) {
        uint8_t *p = bits + (size_t)i * 4;
        if (p[0] > p[3]) p[0] = p[3];
        if (p[1] > p[3]) p[1] = p[3];
        if (p[2] > p[3]) p[2] = p[3];
    }
    return bmp;
}

static HBITMAP icon_bitmap(int idx, int w, int h) {
    IconScaled *slots;
    IconScaled *victim;
    HBITMAP bmp;
    if (idx < 0 || idx >= ICON_COUNT || w <= 0 || h <= 0) return NULL;
    icons_load();
    if (!g_icon_px[idx]) return NULL;
    slots = g_icon_cache[idx];
    for (int k = 0; k < ICON_CACHE_SLOTS; k++) {
        if (slots[k].bmp && slots[k].w == w && slots[k].h == h) {
            slots[k].stamp = ++g_icon_tick;
            return slots[k].bmp;
        }
    }
    victim = &slots[0];
    for (int k = 0; k < ICON_CACHE_SLOTS; k++) {
        if (!slots[k].bmp) {
            victim = &slots[k];
            break;
        }
        if (slots[k].stamp < victim->stamp) victim = &slots[k];
    }
    bmp = icon_scale(idx, w, h);
    if (!bmp) return NULL;
    if (victim->bmp) DeleteObject(victim->bmp);
    victim->bmp = bmp;
    victim->w = w;
    victim->h = h;
    victim->stamp = ++g_icon_tick;
    return bmp;
}

static int draw_slot_icon(HDC hdc, RECT r, uint8_t cell) {
    int pad = S(4) >= 3 ? S(4) : 3;
    int avail_w = (r.right - r.left) - pad * 2;
    int avail_h = (r.bottom - r.top) - pad * 2;
    int draw_w, draw_h, x, y;
    HBITMAP bmp;
    HDC src;
    HGDIOBJ old;
    BLENDFUNCTION bf = {AC_SRC_OVER, 0, 255, AC_SRC_ALPHA};
    BOOL ok;
    if (avail_w < 4 || avail_h < 3) return 0;
    draw_w = avail_w;
    draw_h = (draw_w * 3 + 2) / 4;
    if (draw_h > avail_h) {
        draw_h = avail_h;
        draw_w = (draw_h * 4 + 1) / 3;
        if (draw_w > avail_w) draw_w = avail_w;
    }
    bmp = icon_bitmap(cell - 1, draw_w, draw_h);
    if (!bmp) return 0;
    src = CreateCompatibleDC(hdc);
    if (!src) return 0;
    old = SelectObject(src, bmp);
    x = r.left + ((r.right - r.left) - draw_w) / 2;
    y = r.top + ((r.bottom - r.top) - draw_h) / 2;
    ok = GdiAlphaBlend(hdc, x, y, draw_w, draw_h, src, 0, 0, draw_w, draw_h, bf);
    SelectObject(src, old);
    DeleteDC(src);
    return ok ? 1 : 0;
}

void draw_slot(HDC hdc, RECT r, uint8_t cell, COLORREF border_override, int use_override) {
    COLORREF fill, border, text;
    const char *label;
    slot_colors(cell, &fill, &border, &text);
    if (use_override) border = border_override;
    fill_round(hdc, r, S(6), fill, border);
    if (!g_draw) return;
    if (cell >= 1 && cell <= 3 && draw_slot_icon(hdc, r, cell)) return;
    label = cell == 1 ? "Sw" : cell == 2 ? "Sp" : cell == 3 ? "Ax" : cell == 4 ? "-" : "";
    draw_text(hdc, r, label, text, g_font_bold, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
}

void draw_racks(HDC hdc, HWND hwnd, int x, int y, int width, int slot_h, const uint8_t board[4][4],
                int interactive, int highlight) {
    int gap = S(6);
    int inner = S(5);
    int title_h = S(22);
    int rack_w = (width - gap * 3) / 4;
    int rack_h = title_h + inner + slot_h * 4 + S(6) * 3 + inner;
    for (int r = 0; r < 4; r++) {
        int rx = x + r * (rack_w + gap);
        RECT panel = rect_xywh(rx, y, rack_w, rack_h);
        RECT title = rect_xywh(rx, y + S(4), rack_w, title_h);
        char caption[32];
        fill_round(hdc, panel, S(8), COL_PANEL, COL_BORDER);
        if (highlight) {
            int lab = g_result.final_labels[r];
            const char *abbr = lab == 1 ? "Sw" : lab == 2 ? "Sp" : lab == 3 ? "Ax" : "";
            if (abbr[0]) {
                snprintf(caption, sizeof(caption), "Rack %d %s", r + 1, abbr);
                if (text_span(hdc, g_font_bold, caption) > rack_w - S(6))
                    snprintf(caption, sizeof(caption), "R%d %s", r + 1, abbr);
            } else
                snprintf(caption, sizeof(caption), "Rack %d", r + 1);
            draw_text(hdc, title, caption, lab == 1   ? COL_SW
                                            : lab == 2 ? COL_SP
                                            : lab == 3 ? COL_AX
                                                       : COL_MUTED,
                      g_font_bold, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
        } else {
            snprintf(caption, sizeof(caption), "Rack %d", r + 1);
            draw_text(hdc, title, caption, COL_MUTED, g_font_bold, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        }
        for (int s = 0; s < 4; s++) {
            int sy = y + title_h + inner + s * (slot_h + S(6));
            RECT slot = rect_xywh(rx + inner, sy, rack_w - inner * 2, slot_h);
            int selected = interactive && g_sel_r == r && g_sel_s == s;
            /* Demo highlights belong on the demo window only. The solved view stays still. */
            int show_move = !interactive && !highlight && g_demo_hl;
            int from = show_move && g_demo_from_r == r && g_demo_from_s == s;
            int to = show_move && g_demo_to_r == r && g_demo_to_s == s;
            COLORREF border = COL_FOCUS;
            int override = 0;
            if (interactive) add_hit(slot, HIT_SLOT0 + r * 4 + s);
            if (selected || (interactive && is_hot(hwnd, HIT_SLOT0 + r * 4 + s))) {
                border = COL_FOCUS;
                override = 1;
            }
            if (!interactive && from) {
                border = COL_FOCUS;
                override = 1;
            }
            if (!interactive && to) {
                border = COL_OK;
                override = 1;
            }
            draw_slot(hdc, slot, board[r][s], border, override);
        }
    }
}

/* Draw the shortcut line. Hotkeys sit in key-shaped boxes. Returns the height used. */
int draw_hint(HDC hdc, int left, int top, int width) {
    char axe[16], sword[16], spear[16], gapk[16], undo[16], r1[16], r4[16], solve[16];
    const char *text[24];
    int kind[24]; /* 0=label, 1=key, 2=group gap */
    int n = 0;
    int x = left;
    int y = top;
    int right = left + width;
    int line_h = S(22);
    int gap_px = S(4);
    int group_gap = S(14);
    int i;
    vk_to_name(g_hotkeys[HK_AXE], axe, sizeof(axe));
    vk_to_name(g_hotkeys[HK_SWORD], sword, sizeof(sword));
    vk_to_name(g_hotkeys[HK_SPEAR], spear, sizeof(spear));
    vk_to_name(g_hotkeys[HK_GAP], gapk, sizeof(gapk));
    vk_to_name(g_hotkeys[HK_UNDO], undo, sizeof(undo));
    vk_to_name(g_hotkeys[HK_RACK1], r1, sizeof(r1));
    vk_to_name(g_hotkeys[HK_RACK4], r4, sizeof(r4));
    vk_to_name(g_hotkeys[HK_SOLVE], solve, sizeof(solve));
    /* Weapons */
    text[n] = axe;
    kind[n++] = 1;
    text[n] = sword;
    kind[n++] = 1;
    text[n] = spear;
    kind[n++] = 1;
    text[n] = "";
    kind[n++] = 2;
    /* Editing */
    text[n] = gapk;
    kind[n++] = 1;
    text[n] = "gap";
    kind[n++] = 0;
    text[n] = undo;
    kind[n++] = 1;
    text[n] = "undo";
    kind[n++] = 0;
    text[n] = "";
    kind[n++] = 2;
    /* Racks */
    text[n] = r1;
    kind[n++] = 1;
    text[n] = "-";
    kind[n++] = 0;
    text[n] = r4;
    kind[n++] = 1;
    text[n] = "rack";
    kind[n++] = 0;
    text[n] = "arrows";
    kind[n++] = 0;
    text[n] = "";
    kind[n++] = 2;
    /* Solve */
    text[n] = solve;
    kind[n++] = 1;
    text[n] = "solve";
    kind[n++] = 0;
    for (i = 0; i < n; i++) {
        int tw, box_w, box_h, item_w, step;
        RECT r;
        if (kind[i] == 2) {
            x += group_gap - gap_px;
            continue;
        }
        tw = text_span(hdc, g_font_small, text[i]);
        box_w = kind[i] == 1 ? tw + S(10) : tw;
        box_h = kind[i] == 1 ? S(20) : line_h;
        item_w = box_w;
        if (kind[i] == 1 && box_w < S(20)) {
            box_w = S(20);
            item_w = box_w;
        }
        step = item_w + gap_px;
        if (x > left && x + item_w > right) {
            x = left;
            y += line_h + S(4);
        }
        r = rect_xywh(x, y + (line_h - box_h) / 2, box_w, box_h);
        if (kind[i] == 1) {
            fill_round(hdc, r, S(5), COL_PANEL2, COL_BORDER);
            draw_text(hdc, r, text[i], COL_TEXT, g_font_small, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        } else {
            draw_text(hdc, r, text[i], COL_MUTED, g_font_small, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
        }
        x += step;
    }
    return (y - top) + line_h;
}

int bottom_index(const uint8_t rack[4]) {
    for (int i = 3; i >= 0; i--) {
        if (rack[i] >= 1 && rack[i] <= 3) return i;
    }
    return -1;
}

int place_index(const uint8_t rack[4]) {
    int b = bottom_index(rack);
    if (b < 0) return 0;
    if (b >= 3) return -1;
    return b + 1;
}

static int offscreen_begin(Offscreen *o, int w, int h) {
    BITMAPINFO bi;
    HDC screen;
    if (!o || w <= 0 || h <= 0) return 0;
    memset(o, 0, sizeof(*o));
    memset(&bi, 0, sizeof(bi));
    bi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bi.bmiHeader.biWidth = w;
    bi.bmiHeader.biHeight = -h;
    bi.bmiHeader.biPlanes = 1;
    bi.bmiHeader.biBitCount = 32;
    bi.bmiHeader.biCompression = BI_RGB;
    screen = GetDC(NULL);
    o->hdc = CreateCompatibleDC(screen);
    ReleaseDC(NULL, screen);
    if (!o->hdc) return 0;
    o->bmp = CreateDIBSection(o->hdc, &bi, DIB_RGB_COLORS, (void **)&o->bits, NULL, 0);
    if (!o->bmp || !o->bits) {
        if (o->bmp) DeleteObject(o->bmp);
        DeleteDC(o->hdc);
        memset(o, 0, sizeof(*o));
        return 0;
    }
    o->old = (HBITMAP)SelectObject(o->hdc, o->bmp);
    o->w = w;
    o->h = h;
    o->stride = w * 4;
    {
        RECT rc = {0, 0, w, h};
        FillRect(o->hdc, &rc, g_br_bg);
    }
    return 1;
}

static void offscreen_end(Offscreen *o) {
    if (!o) return;
    if (o->hdc && o->old) SelectObject(o->hdc, o->old);
    if (o->bmp) DeleteObject(o->bmp);
    if (o->hdc) DeleteDC(o->hdc);
    memset(o, 0, sizeof(*o));
}

static void force_opaque_alpha(uint8_t *bits, int w, int h, int stride) {
    int y, x;
    if (!bits || w <= 0 || h <= 0) return;
    for (y = 0; y < h; y++) {
        uint8_t *row = bits + (size_t)y * (size_t)stride;
        for (x = 0; x < w; x++) row[x * 4 + 3] = 0xff;
    }
}

static int encode_offscreen_png(Offscreen *o, uint8_t **out, size_t *out_len) {
    if (!o || !o->bits) return 0;
    /* GDI BI_RGB DIBs leave alpha at 0; Discord rejects fully-transparent PNGs. */
    force_opaque_alpha(o->bits, o->w, o->h, o->stride);
    return imgenc_png_bgra(o->bits, o->w, o->h, o->stride, 1, out, out_len);
}

int render_board_png(const uint8_t board[4][4], const char *title, int highlight, uint8_t **out, size_t *out_len) {
    Offscreen o;
    int pad, width, slot_h, racks_h, title_h;
    int saved_draw;
    RECT title_r;
    if (!board || !out || !out_len) return 0;
    ensure_fonts(g_hwnd);
    pad = S(16);
    width = S(640);
    slot_h = S(50);
    title_h = S(28);
    racks_h = S(22) + S(5) + slot_h * 4 + S(6) * 3 + S(5);
    if (!offscreen_begin(&o, width + pad * 2, title_h + racks_h + pad * 2)) return 0;
    saved_draw = g_draw;
    g_draw = 1;
    title_r = rect_xywh(pad, pad, width, title_h);
    draw_text(o.hdc, title_r, title ? title : "", COL_TEXT, g_font_title, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    draw_racks(o.hdc, NULL, pad, pad + title_h, width, slot_h, board, 0, highlight);
    g_draw = saved_draw;
    if (!encode_offscreen_png(&o, out, out_len)) {
        offscreen_end(&o);
        return 0;
    }
    offscreen_end(&o);
    return 1;
}

int render_codes_png(const WrSolveResult *result, uint8_t **out, size_t *out_len) {
    Offscreen o;
    int pad, gap, width, row_h, header, x, row_top, chip_h, count, total_h;
    int saved_draw;
    if (!result || !out || !out_len) return 0;
    ensure_fonts(g_hwnd);
    pad = S(14);
    gap = S(8);
    row_h = S(32);
    chip_h = S(34);
    width = S(520);
    count = result->move_count;
    if (count < 0) count = 0;
    if (count > WR_MAX_MOVES) count = WR_MAX_MOVES;
    header = pad + row_h + S(10);
    /* Estimate rows */
    {
        int rows = 1;
        int cx = pad;
        HDC measure = GetDC(NULL);
        ensure_fonts(g_hwnd);
        for (int i = 0; i < count; i++) {
            char code[24];
            int tw, cw;
            snprintf(code, sizeof(code), "R%d%s>R%d", result->moves[i].src, wr_code_abbrev(result->moves[i].code),
                     result->moves[i].dst);
            tw = text_span(measure, g_font_bold, code);
            cw = tw + S(18);
            if (cw < S(92)) cw = S(92);
            if (cw > width) cw = width;
            if (cx > pad && cx + cw > pad + width) {
                cx = pad;
                rows++;
            }
            cx += cw + gap;
        }
        ReleaseDC(NULL, measure);
        if (count == 0) rows = 1;
        total_h = header + rows * (chip_h + gap) + pad;
    }
    if (!offscreen_begin(&o, width + pad * 2, total_h)) return 0;
    saved_draw = g_draw;
    g_draw = 1;
    {
        RECT title = rect_xywh(pad, pad, width, row_h);
        draw_text(o.hdc, title, "Solution codes", COL_TEXT, g_font_title,
                  DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
    }
    row_top = header;
    x = pad;
    if (count == 0) {
        RECT empty = rect_xywh(pad, row_top, width, chip_h);
        draw_text(o.hdc, empty, "No moves", COL_MUTED, g_font, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    } else {
        for (int i = 0; i < count; i++) {
            WrMove move = result->moves[i];
            char code[24];
            int tw, cw;
            RECT chip;
            COLORREF accent = COL_BORDER;
            snprintf(code, sizeof(code), "R%d%s>R%d", move.src, wr_code_abbrev(move.code), move.dst);
            tw = text_span(o.hdc, g_font_bold, code);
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
            fill_round(o.hdc, chip, S(8), blend_color(COL_PANEL2, accent, 70), blend_color(COL_BORDER, accent, 170));
            draw_text(o.hdc, chip, code, COL_TEXT, g_font_bold, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
            x += cw + gap;
        }
    }
    g_draw = saved_draw;
    if (!encode_offscreen_png(&o, out, out_len)) {
        offscreen_end(&o);
        return 0;
    }
    offscreen_end(&o);
    return 1;
}

static int apply_move_local(uint8_t board[4][4], WrMove m, int *from_r, int *from_s, int *to_r, int *to_s) {
    int src = m.src - 1;
    int dst = m.dst - 1;
    int from_i, to_i;
    if (src < 0 || src >= 4 || dst < 0 || dst >= 4) return 0;
    from_i = bottom_index(board[src]);
    to_i = place_index(board[dst]);
    if (from_i < 0 || to_i < 0 || board[src][from_i] != (uint8_t)m.code) return 0;
    board[src][from_i] = 0;
    board[dst][to_i] = (uint8_t)m.code;
    *from_r = src;
    *from_s = from_i;
    *to_r = dst;
    *to_s = to_i;
    return 1;
}

int render_demo_gif(const uint8_t start[4][4], const WrMove *moves, int move_count, uint8_t **out, size_t *out_len) {
    Offscreen o;
    uint8_t board[4][4];
    uint8_t **frames = NULL;
    int frame_count;
    int pad, width, slot_h, racks_h, title_h, frame_bytes;
    int saved_draw, saved_hl, saved_fr, saved_fs, saved_tr, saved_ts;
    int i, ok = 0;
    int delay_cs;

    if (!start || !out || !out_len) return 0;
    if (move_count < 0) move_count = 0;
    if (move_count > WR_MAX_MOVES) move_count = WR_MAX_MOVES;
    frame_count = move_count + 1;
    ensure_fonts(g_hwnd);
    pad = S(16);
    width = S(640);
    slot_h = S(50);
    title_h = S(52);
    racks_h = S(22) + S(5) + slot_h * 4 + S(6) * 3 + S(5);
    if (!offscreen_begin(&o, width + pad * 2, title_h + racks_h + pad * 2)) return 0;
    frame_bytes = o.stride * o.h;
    frames = (uint8_t **)calloc((size_t)frame_count, sizeof(uint8_t *));
    if (!frames) {
        offscreen_end(&o);
        return 0;
    }
    for (i = 0; i < frame_count; i++) {
        frames[i] = (uint8_t *)malloc((size_t)frame_bytes);
        if (!frames[i]) goto done;
    }

    saved_draw = g_draw;
    saved_hl = g_demo_hl;
    saved_fr = g_demo_from_r;
    saved_fs = g_demo_from_s;
    saved_tr = g_demo_to_r;
    saved_ts = g_demo_to_s;
    g_draw = 1;
    memcpy(board, start, sizeof(board));
    g_demo_hl = 0;
    {
        int made = 0;
        for (i = 0; i < frame_count; i++) {
            RECT title_r;
            RECT status_r;
            RECT rc = {0, 0, o.w, o.h};
            char status[128];
            FillRect(o.hdc, &rc, g_br_bg);
            title_r = rect_xywh(pad, pad, width, S(26));
            draw_text(o.hdc, title_r, "Solution demo", COL_TEXT, g_font_title, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
            if (move_count <= 0) {
                snprintf(status, sizeof(status), "No moves");
            } else if (i == 0) {
                snprintf(status, sizeof(status), "Start - %d move%s", move_count, move_count == 1 ? "" : "s");
            } else {
                WrMove pm = moves[i - 1];
                if (i == move_count)
                    snprintf(status, sizeof(status), "Done - Move %d/%d - R%d%s>R%d", i, move_count, pm.src,
                             wr_code_abbrev(pm.code), pm.dst);
                else
                    snprintf(status, sizeof(status), "Move %d/%d - R%d%s>R%d", i, move_count, pm.src,
                             wr_code_abbrev(pm.code), pm.dst);
            }
            status_r = rect_xywh(pad, pad + S(26), width, S(22));
            draw_text(o.hdc, status_r, status, COL_FOCUS, g_font_bold,
                      DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
            draw_racks(o.hdc, NULL, pad, pad + title_h, width, slot_h, board, 0, 0);
            force_opaque_alpha(o.bits, o.w, o.h, o.stride);
            memcpy(frames[i], o.bits, (size_t)frame_bytes);
            made = i + 1;
            if (i < move_count) {
                int fr, fs, tr, ts;
                if (!apply_move_local(board, moves[i], &fr, &fs, &tr, &ts)) break;
                g_demo_from_r = fr;
                g_demo_from_s = fs;
                g_demo_to_r = tr;
                g_demo_to_s = ts;
                g_demo_hl = 1;
            }
        }
        frame_count = made;
    }
    g_draw = saved_draw;
    g_demo_hl = saved_hl;
    g_demo_from_r = saved_fr;
    g_demo_from_s = saved_fs;
    g_demo_to_r = saved_tr;
    g_demo_to_s = saved_ts;

    delay_cs = DEMO_STEP_MS / 10;
    if (delay_cs < 1) delay_cs = 1;
    if (frame_count <= 0) goto done;
    ok = imgenc_gif_bgra((const uint8_t *const *)frames, frame_count, o.w, o.h, o.stride, delay_cs, out, out_len);

done:
    if (frames) {
        for (i = 0; i < frame_count; i++) free(frames[i]);
        free(frames);
    }
    offscreen_end(&o);
    return ok;
}
