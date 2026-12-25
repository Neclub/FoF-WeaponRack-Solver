#ifndef WRC_APP_INTERNAL_H
#define WRC_APP_INTERNAL_H

#ifndef _CRT_SECURE_NO_WARNINGS
#define _CRT_SECURE_NO_WARNINGS
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0A00
#endif
#ifndef COBJMACROS
#define COBJMACROS
#endif

#include <windows.h>
#include <windowsx.h>
#include <commctrl.h>
#include <commdlg.h>
#include <dwmapi.h>
#include <uxtheme.h>
#include <objbase.h>
#include <wincodec.h>
#include <shellapi.h>

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <direct.h>
#include <time.h>

#include "solver.h"
#include "logmon.h"
#include "wrc_res.h"
#include "imgenc.h"
#include "discord.h"
#include "update.h"

#define APP_TITLE "FoF Weapon Rack Solver"
#define APP_VERSION "1.2.0"
#define SETTINGS_NAME "FoF_WeaponRack_Solver_settings.ini"

#define ID_TIMER_TOPMOST 1
#define ID_TIMER_LOGMON 3
#define ID_TIMER_DEMO 4
#define ID_TIMER_STATUS 5

#define TOPMOST_MS 750
#define LOGMON_MS 250
#define DEMO_STEP_MS 700

#define LOGMON_READ_CAP (64 * 1024)
#define LOGMON_LINE_CAP 4096
#define LOGMON_SCAN_RECENT (64 * 1024)
#define LOGMON_SCAN_RETRY (256 * 1024)

#define ICON_COUNT 3
#define ICON_CACHE_SLOTS 4

#define WM_APP_SOLVED (WM_APP + 1)
#define WM_APP_UPDATE (WM_APP + 2)

#define HIT_CAP 96

#define COL_BG RGB(18, 20, 26)
#define COL_PANEL RGB(28, 32, 48)
#define COL_PANEL2 RGB(37, 43, 61)
#define COL_BORDER RGB(58, 66, 88)
#define COL_TEXT RGB(232, 236, 245)
#define COL_MUTED RGB(154, 163, 184)
#define COL_SW RGB(79, 140, 255)
#define COL_SP RGB(62, 207, 142)
#define COL_AX RGB(255, 122, 69)
#define COL_FOCUS RGB(245, 215, 110)
#define COL_BAD RGB(255, 92, 108)
#define COL_OK RGB(62, 207, 142)

#define IDC_ERR 100
#define IDC_PATH 110
#define IDC_BROWSE 111
#define IDC_LOGEN 112
#define IDC_STATUS 114
#define IDC_RACK0 120
#define IDC_AXE 130
#define IDC_SWORD 131
#define IDC_SPEAR 132
#define IDC_BLANK 133
#define IDC_EXAMPLE 134
#define IDC_HK0 140
#define IDC_RESET_PARSE 160
#define IDC_RESET_HK 161
#define IDC_SAVE 162
#define IDC_OPEN_DISCORD 163
#define IDC_LBL_LOG 170
#define IDC_LBL_PARSE 171
#define IDC_LBL_HK 172
#define IDC_TIP_PARSE 174
#define IDC_TIP_HK 175
#define IDC_LBL_RACK0 180
#define IDC_LBL_CHAR0 184
#define IDC_LBL_HK0 190
#define IDC_LBL_DISCORD 210
#define IDC_DISCORD_URL 211
#define IDC_DISCORD_PUZZLE 212
#define IDC_DISCORD_SOLVE 213
#define IDC_DISCORD_VIDEO 214
#define IDC_DISCORD_CODES 215
#define IDC_DISCORD_SAVE 216

enum {
    HIT_NONE = 0,
    HIT_TOP = 1,
    HIT_AUTO = 2,
    HIT_AUTODEMO = 3,
    HIT_AUTOCODES = 16,
    HIT_SCAN = 4,
    HIT_SETTINGS = 5,
    HIT_AXE = 6,
    HIT_SWORD = 7,
    HIT_SPEAR = 8,
    HIT_GAP = 9,
    HIT_UNDO = 10,
    HIT_CLEAR = 11,
    HIT_SOLVE = 12,
    HIT_COPY = 13,
    HIT_DEMO = 14,
    HIT_CODES = 15,
    HIT_SLOT0 = 100,
    HIT_DEMO_PLAY = 200,
    HIT_DEMO_STEP = 201,
    HIT_DEMO_RESTART = 202,
    HIT_DEMO_CLOSE = 203
};

typedef enum {
    HK_SWORD = 0,
    HK_SPEAR,
    HK_AXE,
    HK_GAP,
    HK_UNDO,
    HK_SOLVE,
    HK_RACK1,
    HK_RACK2,
    HK_RACK3,
    HK_RACK4,
    HK_COUNT
} HotkeyId;

typedef struct {
    char root[MAX_PATH];
    char logs[MAX_PATH];
    char log_file[MAX_PATH];
    char log_name[64];
    char settings[MAX_PATH];
    CRITICAL_SECTION log_lock;
} Paths;

typedef struct {
    int x, y, w, h;
    int placed;
    int maximized;
} ToolRect;

typedef struct {
    int has;
    uint8_t slots[4];
    char line[LOGMON_LINE_CAP];
} RackOrigin;

typedef struct {
    RECT rc;
    int id;
} Hit;

typedef struct SolveJob {
    HWND hwnd;
    int gen;
    int ok;
    uint8_t packed[4][4];
    uint8_t shown[4][4];
    uint8_t snap[4][4];
    WrSolveResult result;
} SolveJob;

typedef struct UpdateJob {
    HWND hwnd;
    UpdateInfo info;
} UpdateJob;

typedef struct {
    HDC hdc;
    HBITMAP bmp;
    HBITMAP old;
    uint8_t *bits;
    int w;
    int h;
    int stride;
} Offscreen;

typedef struct {
    char url[DISCORD_URL_CAP];
    char content[DISCORD_CONTENT_CAP];
    DiscordFile files[DISCORD_MAX_FILES];
    uint8_t *owned[DISCORD_MAX_FILES];
    int file_count;
} DiscordJob;

/* Shared application state (defined in app.c) */
extern HINSTANCE g_inst;
extern HWND g_hwnd;
extern HWND g_demo_hwnd;
extern HWND g_codes_hwnd;
extern HWND g_settings_hwnd;
extern HWND g_discord_hwnd;
extern Paths g_paths;
extern CRITICAL_SECTION g_lock;
extern int g_lock_ready;

extern int g_win_x;
extern int g_win_y;
extern int g_win_w;
extern int g_win_h;
extern int g_topmost;
extern ToolRect g_demo_rect;
extern ToolRect g_codes_rect;
extern ToolRect g_settings_rect;
extern ToolRect g_discord_rect;
extern int g_codes_scroll;
extern int g_codes_content_h;
extern int g_auto_solve;
extern int g_auto_demo;
extern int g_auto_codes;

extern char g_discord_url[DISCORD_URL_CAP];
extern int g_discord_puzzle;
extern int g_discord_solve;
extern int g_discord_video;
extern int g_discord_codes;
extern volatile LONG g_discord_busy;

extern UINT g_hotkeys[HK_COUNT];
extern const char *const HK_LABELS[HK_COUNT];

extern char g_eq_log_path[MAX_PATH];
extern int g_eq_log_enabled;
extern char g_eq_status[128];
extern LmParseConfig g_parse_cfg;
extern RackOrigin g_origin[4];
extern char g_view_status[128];
extern int g_view_enabled;

extern uint8_t g_board[4][4];
extern int g_sel_r;
extern int g_sel_s;
extern int g_board_gen;
extern int g_solving;
extern char g_error[256];
extern int g_has_result;
extern WrSolveResult g_result;
extern uint8_t g_snap[4][4];
extern WrMove g_demo_moves[WR_MAX_MOVES];
extern int g_demo_count;
extern uint8_t g_demo_board[4][4];
extern int g_demo_index;
extern int g_demo_playing;
extern int g_demo_hl;
extern int g_demo_from_r, g_demo_from_s, g_demo_to_r, g_demo_to_s;
extern unsigned int g_log_rack_mask;
extern int g_force_text_slots;

extern HFONT g_font;
extern HFONT g_font_bold;
extern HFONT g_font_title;
extern HFONT g_font_small;
extern int g_font_dpi;
extern int g_ui_dpi;
extern HBRUSH g_br_bg;
extern HBRUSH g_br_panel;
extern HBRUSH g_br_edit;
extern HICON g_icon_big;
extern HICON g_icon_small;

extern Hit g_hits[HIT_CAP];
extern int g_nhits;
extern int g_hover;
extern HWND g_hover_hwnd;
extern HWND g_hit_hwnd;
extern int g_draw;
extern int g_scroll;
extern int g_content_h;
extern int g_result_y;
extern int g_scroll_result;

/* settings.c */
void copy_str(char *dst, size_t cap, const char *src);
void append_text(char *dst, size_t cap, const char *src);
void trim_inplace(char *s);
int init_paths(void);
void log_open(void);
void log_write(const char *event, const char *detail);
void log_close(void);
void append_rack_layout(char *dst, size_t cap, int rack, const uint8_t slots[4], int first);
void log_board_solution(const uint8_t slots[4][4], const WrSolveResult *result, int ok);
void hotkeys_set_defaults(UINT *hk);
void vk_to_name(UINT vk, char *out, size_t cap);
UINT name_to_vk(const char *name);
void load_settings(void);
void save_settings(HWND hwnd);
ToolRect *tool_rect(const char *section);
void store_tool_placement(const char *section, HWND hwnd);
void ensure_on_screen(HWND hwnd);
void show_tool(HWND hwnd, const ToolRect *place);
void open_tool(const char *cls, const char *title, const char *section, int def_w, int def_h, HWND *slot);

/* eqlog.c */
void queue_match(const LmMatch *m, const char *line);
int eq_log_open_at_end(void);
void eq_log_poll(void);
void eq_log_start_monitor(void);
void eq_log_stop_monitor(void);
int scan_file(const char *path, char *status, size_t status_cap);
void pull_matches(void);
void do_scan(const char *path);
void visible_eq_status(char *out, size_t cap);

/* ui_draw.c */
int S(int px);
void rebuild_fonts(HWND hwnd);
void ensure_fonts(HWND hwnd);
void free_fonts(void);
COLORREF blend_color(COLORREF a, COLORREF b, int t);
RECT rect_xywh(int x, int y, int w, int h);
void add_hit(RECT r, int id);
int hit_test(int x, int y);
int is_hot(HWND hwnd, int id);
void fill_round(HDC hdc, RECT r, int rad, COLORREF fill, COLORREF border);
void draw_text(HDC hdc, RECT r, const char *text, COLORREF color, HFONT font, UINT fmt);
int text_height(HDC hdc, HFONT font, const char *text, int width, UINT fmt);
int text_span(HDC hdc, HFONT font, const char *text);
int text_px(HWND hwnd, HFONT font, const char *text);
void draw_check_mark(HDC hdc, RECT b);
void draw_check(HDC hdc, HWND hwnd, RECT r, const char *text, int on, int id);
void draw_button(HDC hdc, HWND hwnd, RECT r, const char *text, int id, int primary, int enabled, COLORREF accent);
void icons_free_scaled(void);
void icons_shutdown(void);
void draw_slot(HDC hdc, RECT r, uint8_t cell, COLORREF border_override, int use_override);
void draw_racks(HDC hdc, HWND hwnd, int x, int y, int width, int slot_h, const uint8_t board[4][4],
                int interactive, int highlight);
int draw_hint(HDC hdc, int left, int top, int width);
int bottom_index(const uint8_t rack[4]);
int place_index(const uint8_t rack[4]);
int render_board_png(const uint8_t board[4][4], const char *title, int highlight, uint8_t **out, size_t *out_len);
int render_codes_png(const WrSolveResult *result, uint8_t **out, size_t *out_len);
int render_demo_gif(const uint8_t start[4][4], const WrMove *moves, int move_count, uint8_t **out, size_t *out_len);

/* win_demo_codes.c */
void demo_reset(void);
int demo_step_forward(void);
void open_demo(void);
LRESULT CALLBACK demo_proc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);
void open_codes(void);
LRESULT CALLBACK codes_proc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);

/* win_settings.c */
void apply_settings_fonts(void);
void open_settings(void);
LRESULT CALLBACK settings_proc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);
int settings_key(const MSG *msg);
void open_discord(void);
LRESULT CALLBACK discord_proc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);
int discord_settings_key(const MSG *msg);

/* win_main.c */
int copy_solution(int automatic);
void board_totals(int out[3]);
int counts_ready(char *status, size_t cap);
void hide_result(void);
void set_error(const char *msg);
void place_weapon(uint8_t cell);
void undo_cell(void);
void clear_board(void);
void app_title_text(char *out, size_t cap);
void paint_main(HWND hwnd);
LRESULT CALLBACK main_proc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);

/* app.c */
void push_zorder(void);
void apply_topmost(void);
void enable_dark_scrollbars(void);
void dark_title(HWND hwnd);
void dark_scrollbar(HWND hwnd);
void set_icon(HWND hwnd);
void start_solve(int automatic);
void apply_solve_result(SolveJob *job);
void queue_discord_after_solve(void);
void start_update_check(HWND hwnd);
void apply_update_result(UpdateJob *job);

#endif
