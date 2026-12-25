#include "app_internal.h"

#pragma comment(lib, "user32.lib")
#pragma comment(lib, "gdi32.lib")
#pragma comment(lib, "comdlg32.lib")
#pragma comment(lib, "comctl32.lib")
#pragma comment(lib, "dwmapi.lib")
#pragma comment(lib, "uxtheme.lib")
#pragma comment(lib, "ole32.lib")
#pragma comment(lib, "windowscodecs.lib")
#pragma comment(lib, "winhttp.lib")
#pragma comment(lib, "shell32.lib")

HINSTANCE g_inst;
HWND g_hwnd;
HWND g_demo_hwnd;
HWND g_codes_hwnd;
HWND g_settings_hwnd;
HWND g_discord_hwnd;
Paths g_paths;
CRITICAL_SECTION g_lock;
int g_lock_ready;

int g_win_x = CW_USEDEFAULT;
int g_win_y = CW_USEDEFAULT;
int g_win_w = 1000;
int g_win_h = 860;
int g_topmost = 1;
ToolRect g_demo_rect = {CW_USEDEFAULT, CW_USEDEFAULT, 1000, 760, 0, 0};
ToolRect g_codes_rect = {CW_USEDEFAULT, CW_USEDEFAULT, 720, 180, 0, 0};
ToolRect g_settings_rect = {CW_USEDEFAULT, CW_USEDEFAULT, 760, 520, 0, 0};
ToolRect g_discord_rect = {CW_USEDEFAULT, CW_USEDEFAULT, 560, 260, 0, 0};
int g_codes_scroll;
int g_codes_content_h;
int g_auto_solve = 0;
int g_auto_demo = 0;
int g_auto_codes = 0;

char g_discord_url[DISCORD_URL_CAP];
int g_discord_puzzle = 1;
int g_discord_solve = 1;
int g_discord_video = 1;
int g_discord_codes = 1;
volatile LONG g_discord_busy = 0;

UINT g_hotkeys[HK_COUNT];

char g_eq_log_path[MAX_PATH];
int g_eq_log_enabled;
char g_eq_status[128];
LmParseConfig g_parse_cfg;
RackOrigin g_origin[4];
char g_view_status[128];
int g_view_enabled;

uint8_t g_board[4][4];
int g_sel_r;
int g_sel_s;
int g_board_gen;
int g_solving;
char g_error[256];
int g_has_result;
WrSolveResult g_result;
uint8_t g_snap[4][4];
WrMove g_demo_moves[WR_MAX_MOVES];
int g_demo_count;
uint8_t g_demo_board[4][4];
int g_demo_index;
int g_demo_playing;
int g_demo_hl;
int g_demo_from_r, g_demo_from_s, g_demo_to_r, g_demo_to_s;
unsigned int g_log_rack_mask = 0;
int g_force_text_slots = 0;

HFONT g_font;
HFONT g_font_bold;
HFONT g_font_title;
HFONT g_font_small;
int g_font_dpi;
int g_ui_dpi = 96;
HBRUSH g_br_bg;
HBRUSH g_br_panel;
HBRUSH g_br_edit;
HICON g_icon_big;
HICON g_icon_small;

Hit g_hits[HIT_CAP];
int g_nhits;
int g_hover;
HWND g_hover_hwnd;
HWND g_hit_hwnd;
int g_draw;
int g_scroll;
int g_content_h;
int g_result_y;
int g_scroll_result;

void push_zorder(void) {
    HWND list[5];
    HWND z = g_topmost ? HWND_TOPMOST : HWND_NOTOPMOST;
    list[0] = g_hwnd;
    list[1] = g_demo_hwnd;
    list[2] = g_codes_hwnd;
    list[3] = g_settings_hwnd;
    list[4] = g_discord_hwnd;
    for (int i = 0; i < 5; i++) {
        if (list[i] && IsWindow(list[i]))
            SetWindowPos(list[i], z, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    }
}

void apply_topmost(void) {
    push_zorder();
    if (!g_hwnd) return;
    if (g_topmost)
        SetTimer(g_hwnd, ID_TIMER_TOPMOST, TOPMOST_MS, NULL);
    else
        KillTimer(g_hwnd, ID_TIMER_TOPMOST);
}

void enable_dark_scrollbars(void) {
    HMODULE theme;
    typedef int(WINAPI * SetPreferredAppModeFn)(int);
    typedef void(WINAPI * FlushMenuThemesFn)(void);
    SetPreferredAppModeFn set_mode;
    FlushMenuThemesFn flush;
    theme = LoadLibraryW(L"uxtheme.dll");
    if (!theme) return;
    set_mode = (SetPreferredAppModeFn)GetProcAddress(theme, MAKEINTRESOURCEA(135));
    flush = (FlushMenuThemesFn)GetProcAddress(theme, MAKEINTRESOURCEA(136));
    /* 2 is ForceDark, so the scrollbar stays dark even if Windows is in light mode. */
    if (set_mode) set_mode(2);
    if (flush) flush();
}

void dark_title(HWND hwnd) {
    BOOL on = TRUE;
    /* 20 is DWMWA_USE_IMMERSIVE_DARK_MODE. The title bar is ours, not the browser's. */
    DwmSetWindowAttribute(hwnd, 20, &on, sizeof(on));
}

void dark_scrollbar(HWND hwnd) {
    HMODULE theme = GetModuleHandleW(L"uxtheme.dll");
    typedef BOOL(WINAPI * AllowDarkModeForWindowFn)(HWND, BOOL);
    AllowDarkModeForWindowFn allow;
    if (theme) {
        allow = (AllowDarkModeForWindowFn)GetProcAddress(theme, MAKEINTRESOURCEA(133));
        if (allow) allow(hwnd, TRUE);
    }
    SetWindowTheme(hwnd, L"DarkMode_Explorer", NULL);
}

void set_icon(HWND hwnd) {
    if (g_icon_big) SendMessageA(hwnd, WM_SETICON, ICON_BIG, (LPARAM)g_icon_big);
    if (g_icon_small) SendMessageA(hwnd, WM_SETICON, ICON_SMALL, (LPARAM)g_icon_small);
}

static void discord_job_free(DiscordJob *job) {
    if (!job) return;
    for (int i = 0; i < job->file_count; i++) {
        imgenc_free(job->owned[i]);
        job->owned[i] = NULL;
        job->files[i].data = NULL;
        job->files[i].len = 0;
    }
    free(job);
}

static DWORD WINAPI discord_thread(LPVOID arg) {
    DiscordJob *job = (DiscordJob *)arg;
    char err[DISCORD_ERR_CAP];
    int ok;
    HRESULT hr = CoInitializeEx(NULL, COINIT_APARTMENTTHREADED);
    ok = discord_webhook_send(job->url, job->content, job->files, job->file_count, err, sizeof(err));
    if (SUCCEEDED(hr)) CoUninitialize();
    if (ok)
        log_write("discord", "sent");
    else {
        char detail[320];
        snprintf(detail, sizeof(detail), "failed: %s", err[0] ? err : "unknown");
        log_write("discord", detail);
    }
    discord_job_free(job);
    InterlockedExchange(&g_discord_busy, 0);
    return 0;
}

static int discord_job_add(DiscordJob *job, const char *filename, uint8_t *data, size_t len) {
    DiscordFile *f;
    if (!job || !filename || !data || !len) {
        imgenc_free(data);
        return 0;
    }
    if (job->file_count >= DISCORD_MAX_FILES) {
        imgenc_free(data);
        return 0;
    }
    f = &job->files[job->file_count];
    snprintf(f->filename, sizeof(f->filename), "%s", filename);
    f->data = data;
    f->len = len;
    job->owned[job->file_count] = data;
    job->file_count++;
    return 1;
}

void queue_discord_after_solve(void) {
    DiscordJob *job;
    HANDLE thread;
    SYSTEMTIME st;
    uint8_t *png = NULL;
    size_t png_len = 0;
    char url[DISCORD_URL_CAP];
    int want_puzzle, want_solve, want_video, want_codes;
    uint8_t snap[4][4];
    WrSolveResult result;
    WrMove moves[WR_MAX_MOVES];
    int move_count;

    EnterCriticalSection(&g_lock);
    copy_str(url, sizeof(url), g_discord_url);
    want_puzzle = g_discord_puzzle;
    want_solve = g_discord_solve;
    want_video = g_discord_video;
    want_codes = g_discord_codes;
    LeaveCriticalSection(&g_lock);

    if (!url[0]) return;
    if (!want_puzzle && !want_solve && !want_video && !want_codes) return;
    if (!g_has_result) return;
    if (InterlockedCompareExchange(&g_discord_busy, 1, 0) != 0) {
        log_write("discord", "skipped: send already in progress");
        return;
    }

    memcpy(snap, g_snap, sizeof(snap));
    result = g_result;
    move_count = g_demo_count;
    if (move_count < 0) move_count = 0;
    if (move_count > WR_MAX_MOVES) move_count = WR_MAX_MOVES;
    if (move_count > 0) memcpy(moves, g_demo_moves, sizeof(WrMove) * (size_t)move_count);

    job = (DiscordJob *)calloc(1, sizeof(DiscordJob));
    if (!job) {
        InterlockedExchange(&g_discord_busy, 0);
        log_write("discord", "failed: out of memory");
        return;
    }
    copy_str(job->url, sizeof(job->url), url);
    GetLocalTime(&st);
    snprintf(job->content, sizeof(job->content), "FoF Weapon Rack Solver\n%04d-%02d-%02d %02d:%02d:%02d", st.wYear,
             st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond);

    if (want_puzzle) {
        png = NULL;
        png_len = 0;
        if (render_board_png(snap, "Puzzle", 0, &png, &png_len))
            discord_job_add(job, "puzzle.png", png, png_len);
        else
            log_write("discord", "puzzle render failed");
    }
    if (want_solve) {
        png = NULL;
        png_len = 0;
        if (render_board_png(result.final_board, "Solved", 1, &png, &png_len))
            discord_job_add(job, "solve.png", png, png_len);
        else
            log_write("discord", "solve render failed");
    }
    if (want_video && move_count > 0) {
        png = NULL;
        png_len = 0;
        if (render_demo_gif(snap, moves, move_count, &png, &png_len))
            discord_job_add(job, "autosolve.gif", png, png_len);
        else
            log_write("discord", "autosolve gif failed");
    }
    if (want_codes) {
        png = NULL;
        png_len = 0;
        if (render_codes_png(&result, &png, &png_len))
            discord_job_add(job, "codes.png", png, png_len);
        else
            log_write("discord", "codes render failed");
    }

    if (job->file_count <= 0) {
        discord_job_free(job);
        InterlockedExchange(&g_discord_busy, 0);
        log_write("discord", "skipped: nothing to send");
        return;
    }

    thread = CreateThread(NULL, 0, discord_thread, job, 0, NULL);
    if (!thread) {
        discord_job_free(job);
        InterlockedExchange(&g_discord_busy, 0);
        log_write("discord", "failed: could not start send thread");
        return;
    }
    CloseHandle(thread);
}

void apply_solve_result(SolveJob *job) {
    g_solving = 0;
    if (!job) return;
    if (job->gen != g_board_gen) {
        free(job);
        if (g_hwnd) InvalidateRect(g_hwnd, NULL, FALSE);
        if (g_auto_solve) start_solve(1);
        return;
    }
    log_board_solution(job->shown, &job->result, job->ok);
    if (!job->ok) {
        hide_result();
        set_error(job->result.error[0] ? job->result.error : "Solve failed");
    } else {
        g_result = job->result;
        g_has_result = 1;
        g_log_rack_mask = 0;
        memcpy(g_snap, job->snap, sizeof(g_snap));
        g_demo_count = g_result.move_count;
        if (g_demo_count < 0) g_demo_count = 0;
        if (g_demo_count > WR_MAX_MOVES) g_demo_count = WR_MAX_MOVES;
        if (g_demo_count > 0) memcpy(g_demo_moves, g_result.moves, sizeof(WrMove) * (size_t)g_demo_count);
        set_error("");
        g_scroll_result = 1;
        if (g_result.paste[0]) copy_solution(1);
        if (g_auto_demo && g_demo_count > 0) open_demo();
        if (g_auto_codes && g_demo_count > 0) open_codes();
        if (g_codes_hwnd && IsWindow(g_codes_hwnd)) {
            g_codes_scroll = 0;
            InvalidateRect(g_codes_hwnd, NULL, FALSE);
        }
        queue_discord_after_solve();
    }
    free(job);
    if (g_hwnd) InvalidateRect(g_hwnd, NULL, FALSE);
}

static DWORD WINAPI solve_thread(LPVOID arg) {
    SolveJob *job = (SolveJob *)arg;
    job->ok = wr_solve(job->packed, &job->result);
    if (!PostMessageA(job->hwnd, WM_APP_SOLVED, 0, (LPARAM)job)) free(job);
    return 0;
}

void start_solve(int automatic) {
    char summary[256];
    int ready;
    SolveJob *job;
    HANDLE thread;
    if (g_solving) return;
    ready = counts_ready(summary, sizeof(summary));
    if (!ready) {
        if (!automatic) set_error(summary);
        return;
    }
    job = (SolveJob *)calloc(1, sizeof(SolveJob));
    if (!job) {
        set_error("Out of memory");
        return;
    }
    job->hwnd = g_hwnd;
    job->gen = g_board_gen;
    for (int r = 0; r < 4; r++) {
        for (int s = 0; s < 4; s++) {
            uint8_t cell = g_board[r][s];
            job->shown[r][s] = cell;
            job->packed[r][s] = cell == 4 ? 0 : cell;
            job->snap[r][s] = cell == 4 ? 0 : cell;
        }
    }
    g_solving = 1;
    if (g_hwnd) InvalidateRect(g_hwnd, NULL, FALSE);
    thread = CreateThread(NULL, 0, solve_thread, job, 0, NULL);
    if (!thread) {
        job->ok = wr_solve(job->packed, &job->result);
        apply_solve_result(job);
        return;
    }
    CloseHandle(thread);
}

void apply_update_result(UpdateJob *job) {
    char msg[320];
    int choice;
    if (!job) return;
    if (!job->hwnd || !IsWindow(job->hwnd)) {
        free(job);
        return;
    }
    snprintf(msg, sizeof(msg),
             "A newer version is available.\n\n"
             "Current version: %s\n"
             "New version: %s\n\n"
             "Open the GitHub download page?",
             APP_VERSION, job->info.version);
    choice = MessageBoxA(job->hwnd, msg, APP_TITLE, MB_YESNO | MB_ICONINFORMATION | MB_SETFOREGROUND);
    if (choice == IDYES && job->info.page_url[0]) {
        ShellExecuteA(job->hwnd, "open", job->info.page_url, NULL, NULL, SW_SHOWNORMAL);
        log_write("update", "opened download page");
    } else {
        log_write("update", "dismissed");
    }
    free(job);
}

static DWORD WINAPI update_thread(LPVOID arg) {
    UpdateJob *job = (UpdateJob *)arg;
    char err[UPDATE_ERR_CAP];
    UpdateInfo info;
    if (!job) return 0;
    if (!update_check_latest(&info, err, sizeof(err))) {
        free(job);
        return 0;
    }
    if (!update_is_newer(APP_VERSION, info.version)) {
        free(job);
        return 0;
    }
    job->info = info;
    if (!PostMessageA(job->hwnd, WM_APP_UPDATE, 0, (LPARAM)job)) free(job);
    return 0;
}

void start_update_check(HWND hwnd) {
    UpdateJob *job;
    HANDLE thread;
    if (!hwnd) return;
    job = (UpdateJob *)calloc(1, sizeof(UpdateJob));
    if (!job) return;
    job->hwnd = hwnd;
    thread = CreateThread(NULL, 0, update_thread, job, 0, NULL);
    if (!thread) {
        free(job);
        return;
    }
    CloseHandle(thread);
}

static int register_classes(void) {
    WNDCLASSEXA wc;
    memset(&wc, 0, sizeof(wc));
    wc.cbSize = sizeof(wc);
    wc.hInstance = g_inst;
    wc.hCursor = LoadCursor(NULL, IDC_ARROW);
    wc.hIcon = g_icon_big;
    wc.hIconSm = g_icon_small;

    wc.lpfnWndProc = main_proc;
    wc.hbrBackground = g_br_bg;
    wc.lpszClassName = "WRcMain";
    if (!RegisterClassExA(&wc)) return 0;

    wc.lpfnWndProc = demo_proc;
    wc.lpszClassName = "WRcDemo";
    if (!RegisterClassExA(&wc)) return 0;

    wc.lpfnWndProc = codes_proc;
    wc.lpszClassName = "WRcCodes";
    if (!RegisterClassExA(&wc)) return 0;

    wc.lpfnWndProc = settings_proc;
    wc.hbrBackground = g_br_bg;
    wc.lpszClassName = "WRcSettings";
    if (!RegisterClassExA(&wc)) return 0;

    wc.lpfnWndProc = discord_proc;
    wc.lpszClassName = "WRcDiscord";
    if (!RegisterClassExA(&wc)) return 0;
    return 1;
}

static void enable_dpi(void) {
    HMODULE user = GetModuleHandleA("user32.dll");
    typedef BOOL(WINAPI * SetCtxFn)(HANDLE);
    SetCtxFn set_ctx = user ? (SetCtxFn)GetProcAddress(user, "SetProcessDpiAwarenessContext") : NULL;
    if (set_ctx) {
        if (set_ctx((HANDLE)-4)) return;
    }
    SetProcessDPIAware();
}

int WINAPI WinMain(HINSTANCE inst, HINSTANCE prev, LPSTR cmd, int show) {
    INITCOMMONCONTROLSEX icc;
    HWND hwnd;
    MSG message;
    char detail[192];
    DWORD ex;
    HRESULT com_hr;
    (void)prev;
    (void)cmd;
    (void)show;
    enable_dpi();
    enable_dark_scrollbars();
    if (!init_paths()) {
        MessageBoxA(NULL, "Failed to initialize paths.", APP_TITLE, MB_ICONERROR);
        return 1;
    }
    com_hr = CoInitializeEx(NULL, COINIT_APARTMENTTHREADED);
    InitializeCriticalSection(&g_lock);
    g_lock_ready = 1;
    load_settings();
    g_inst = inst ? inst : GetModuleHandleA(NULL);
    icc.dwSize = sizeof(icc);
    icc.dwICC = ICC_STANDARD_CLASSES | ICC_TAB_CLASSES;
    InitCommonControlsEx(&icc);
    g_br_bg = CreateSolidBrush(COL_BG);
    g_br_panel = CreateSolidBrush(COL_PANEL);
    g_br_edit = CreateSolidBrush(COL_PANEL2);
    g_icon_big = (HICON)LoadImageA(g_inst, MAKEINTRESOURCEA(IDI_APP), IMAGE_ICON, 32, 32, 0);
    g_icon_small = (HICON)LoadImageA(g_inst, MAKEINTRESOURCEA(IDI_APP), IMAGE_ICON, 16, 16, 0);
    if (!register_classes()) {
        MessageBoxA(NULL, "Could not register the window.", APP_TITLE, MB_ICONERROR);
        DeleteCriticalSection(&g_lock);
        log_close();
        if (SUCCEEDED(com_hr)) CoUninitialize();
        return 1;
    }
    ex = WS_EX_APPWINDOW;
    if (g_topmost) ex |= WS_EX_TOPMOST;
    {
        char titled[96];
        app_title_text(titled, sizeof(titled));
        hwnd = CreateWindowExA(ex, "WRcMain", titled, WS_OVERLAPPEDWINDOW | WS_VSCROLL, g_win_x, g_win_y, g_win_w,
                               g_win_h, NULL, NULL, g_inst, NULL);
    }
    if (!hwnd) {
        MessageBoxA(NULL, "Could not create the window.", APP_TITLE, MB_ICONERROR);
        DeleteCriticalSection(&g_lock);
        log_close();
        if (SUCCEEDED(com_hr)) CoUninitialize();
        return 1;
    }
    snprintf(detail, sizeof(detail), "native log=%s topmost=%d", g_paths.log_name, g_topmost);
    log_write("session_start", detail);
    ShowWindow(hwnd, SW_SHOW);
    ensure_on_screen(hwnd);
    UpdateWindow(hwnd);
    while (GetMessageA(&message, NULL, 0, 0) > 0) {
        if (settings_key(&message) || discord_settings_key(&message)) continue;
        TranslateMessage(&message);
        DispatchMessageA(&message);
    }
    icons_shutdown();
    if (g_br_bg) DeleteObject(g_br_bg);
    if (g_br_panel) DeleteObject(g_br_panel);
    if (g_br_edit) DeleteObject(g_br_edit);
    if (g_icon_big) DestroyIcon(g_icon_big);
    if (g_icon_small) DestroyIcon(g_icon_small);
    DeleteCriticalSection(&g_lock);
    log_close();
    if (SUCCEEDED(com_hr)) CoUninitialize();
    return (int)message.wParam;
}
