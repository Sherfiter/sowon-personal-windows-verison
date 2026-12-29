#define _CRT_SECURE_NO_WARNINGS
#ifndef _WIN32
#define _POSIX_C_SOURCE 200809L
#endif
#include <assert.h>
#include <stdio.h>
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>

#ifdef __APPLE__
#define GL_SILENCE_DEPRECATION
#endif


#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define OEMRESOURCE
#include <windows.h>
#endif

#ifndef __APPLE__
#include <GL/gl.h>
#else
#include <OpenGL/gl.h>
#endif

#define RGFW_IMPLEMENTATION
#define RGFW_OPENGL
#include "RGFW.h"
typedef struct { i32 x, y, w, h; } RGFW_rect;

#ifdef _WIN32
void RGFW_sleep(u64 ms) {
	Sleep((u32)ms);
}

u64 RGFW_getTimerFreq(void) {
	static u64 frequency = 0;
	if (frequency == 0) QueryPerformanceFrequency((LARGE_INTEGER*)&frequency);

	return frequency;
}

u64 RGFW_getTimerValue(void) {
	u64 value;
	QueryPerformanceCounter((LARGE_INTEGER*)&value);
	return value;
}
#else
// TODO: make RGFW_getTimerFreq, RGFW_getTimerValue, RGFW_sleep compile on the rest of the platforms (Windows, MacOS)
void RGFW_sleep(u64 ms) {
	struct timespec time;
	time.tv_sec = 0;
	time.tv_nsec = (long int)((double)ms * 1e+6);

	#ifndef RGFW_NO_UNIX_CLOCK
	nanosleep(&time, NULL);
	#endif
}

u64 RGFW_getTimerFreq(void) { return 1000000000LLU; }
u64 RGFW_getTimerValue(void) {
	struct timespec ts;
	clock_gettime(CLOCK_MONOTONIC, &ts);
    return (u64)ts.tv_sec * RGFW_getTimerFreq() + (u64)ts.tv_nsec;
}

#endif // _WIN32

#define RGL_LOAD_IMPLEMENTATION
#include "rglLoad.h"

#include "common.c"

const char *vert_shader_source =
    "#version 330\n"
    "precision mediump float;\n"
    "uniform vec2 scr_size;\n"
    "uniform vec4 dst_rect;\n"
    "out vec2 uv;\n"
    "void main(void)\n"
    "{\n"
    "    uv.x = (gl_VertexID & 1);\n"
    "    uv.y = ((gl_VertexID >> 1) & 1);\n"
    "    vec2 p = (dst_rect.xy + dst_rect.zw*uv)/scr_size;\n"
    "    p.y = 1.0 - p.y;\n"
    "    gl_Position = vec4(p * 2.0 - 1.0, 0.0, 1.0);\n"
    "}\n";

const char *frag_shader_source =
    "#version 330\n"
    "precision mediump float;\n"
    "uniform sampler2D tex;\n"
    "uniform vec2 tex_size;\n"
    "uniform vec4 src_rect;\n"
    "uniform vec4 color_mod;\n"
    "in vec2 uv;\n"
    "out vec4 out_color;\n"
    "void main(void) {\n"
    "    vec2 coord = (src_rect.xy + src_rect.zw*uv)/tex_size;\n"
    "    out_color = texture(tex, coord)*color_mod;\n"
    "}\n";

const char *shader_type_as_cstr(GLuint shader)
{
    switch (shader) {
    case GL_VERTEX_SHADER:
        return "GL_VERTEX_SHADER";
    case GL_FRAGMENT_SHADER:
        return "GL_FRAGMENT_SHADER";
    default:
        return "(Unknown)";
    }
}

bool compile_shader_source(const GLchar *source, GLenum shader_type, GLuint *shader)
{
    *shader = glCreateShader(shader_type);
    glShaderSource(*shader, 1, &source, NULL);
    glCompileShader(*shader);

    GLint compiled = 0;
    glGetShaderiv(*shader, GL_COMPILE_STATUS, &compiled);

    if (!compiled) {
        GLchar message[1024];
        GLsizei message_size = 0;
        glGetShaderInfoLog(*shader, sizeof(message), &message_size, message);
        fprintf(stderr, "ERROR: could not compile %s\n", shader_type_as_cstr(shader_type));
        fprintf(stderr, "%.*s\n", message_size, message);
        return false;
    }

    return true;
}

bool link_program(GLuint vert_shader, GLuint frag_shader, GLuint *program)
{
    *program = glCreateProgram();

    glAttachShader(*program, vert_shader);
    glAttachShader(*program, frag_shader);
    glLinkProgram(*program);

    GLint linked = 0;
    glGetProgramiv(*program, GL_LINK_STATUS, &linked);
    if (!linked) {
        GLsizei message_size = 0;
        GLchar message[1024];

        glGetProgramInfoLog(*program, sizeof(message), &message_size, message);
        fprintf(stderr, "Program Linking: %.*s\n", message_size, message);
        return false;
    }

    glDeleteShader(vert_shader);
    glDeleteShader(frag_shader);

    return true;
}


GLint load_image_data_as_gl_texture(uint32_t *data, size_t width, size_t height)
{
    static GLint texture_units_count = 0;
    if (texture_units_count >= GL_MAX_COMBINED_TEXTURE_IMAGE_UNITS) return -1;

    GLint texture_unit = texture_units_count++;
    GLuint texture;
    glActiveTexture(GL_TEXTURE0 + texture_unit);
    glGenTextures(1, &texture);
    glBindTexture(GL_TEXTURE_2D, texture);

    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_BORDER);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_BORDER);

    glTexImage2D(GL_TEXTURE_2D,
                 0,
                 GL_RGBA,
                 width,
                 height,
                 0,
                 GL_RGBA,
                 GL_UNSIGNED_BYTE,
                 data);
    return texture_unit;
}

GLint tex_uni;
GLint dst_rect_uni;
GLint scr_size_uni;
GLint src_rect_uni;
GLint tex_size_uni;
GLint color_mod_uni;

void set_texture_color_mod(GLfloat r, GLfloat g, GLfloat b)
{
    glUniform4f(color_mod_uni, r, g, b, 1);
}

void texture_copy(GLint texture_unit, int tex_width, int tex_height, RGFW_rect src_rect, RGFW_rect dst_rect)
{
    glUniform1i(tex_uni, texture_unit);
    glUniform4f(dst_rect_uni, dst_rect.x, dst_rect.y, dst_rect.w, dst_rect.h);
    glUniform4f(src_rect_uni, src_rect.x, src_rect.y, src_rect.w, src_rect.h);
    glUniform2f(tex_size_uni, tex_width, tex_height);
    glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
}

void render_digit_at(GLint digits_tex_unit, size_t digit_index, size_t wiggle_index, int *pen_x, int *pen_y, float user_scale, float fit_scale)
{
    const int effective_digit_width = (int) floorf((float) CHAR_WIDTH * user_scale * fit_scale);
    const int effective_digit_height = (int) floorf((float) CHAR_HEIGHT * user_scale * fit_scale);

    const RGFW_rect src_rect = {
        (int) (digit_index * SPRITE_CHAR_WIDTH),
        (int) (wiggle_index * SPRITE_CHAR_HEIGHT),
        SPRITE_CHAR_WIDTH,
        SPRITE_CHAR_HEIGHT
    };
    const RGFW_rect dst_rect = {
        *pen_x,
        *pen_y,
        effective_digit_width,
        effective_digit_height
    };

    texture_copy(digits_tex_unit, digits_width, digits_height, src_rect, dst_rect);

    *pen_x += effective_digit_width;
}

#ifdef PENGER
void render_penger_at(GLint penger_tex_unit, int window_width, int window_height, float time, int flipped)
{
    int sps  = PENGER_STEPS_PER_SECOND;

    int step = (int)(time*sps)%(60*sps); //step index [0,60*sps-1]

    float progress  = step/(60.0*sps); // [0,1]

    int frame_index = step%2;

    float penger_drawn_width = ((float)penger_width / 2) / PENGER_SCALE;

    float penger_walk_width = window_width + penger_drawn_width;

    RGFW_rect src_rect = {
        (int) (penger_width / 2) * frame_index,
        0,
        (int) penger_width / 2,
        (int) penger_height
    };

    RGFW_rect dst_rect = {
        floorf((float)penger_walk_width * progress - penger_drawn_width),
        window_height - (penger_height / PENGER_SCALE),
        (int) (penger_width / 2) / PENGER_SCALE,
        (int) penger_height / PENGER_SCALE
    };

    if (flipped) {
        src_rect.x += src_rect.w;
        src_rect.w *= -1;
    }
    texture_copy(penger_tex_unit, penger_width, penger_height, src_rect, dst_rect);
}
#endif

#ifdef _WIN32
/* ================= 无边框窗口增强: 拖动/缩放/按钮/托盘 ================= */
#define WM_TRAYICON (WM_APP + 1)
#define IDM_RESTORE     1001
#define IDM_QUIT        1002
#define IDM_MODE_CLOCK  1010
#define IDM_MODE_SW     1011
#define IDM_CD_1M       1020
#define IDM_CD_5M       1021
#define IDM_CD_10M      1022
#define IDM_CD_25M      1023
#define IDM_CD_1H       1024
#define IDM_PAUSE       1030

/* 前向声明: 具体定义在下方 Win32 增强区块 */
static HWND g_hwnd = NULL;
static int  g_maximized = 0;
static void get_btn_rect(int btn, RECT *wr, RECT *out);
static int  pt_in_rect(POINT p, RECT *r);
#endif /* _WIN32 */

/* ============ 渲染上下文: 让拖拽模态循环中也能持续渲染 ============ */
static RGFW_window *g_rwin = NULL;
static State       *g_pstate = NULL;
static GLint        g_digits_tex = -1;
#ifdef _WIN32
static GLint        g_white_tex = -1;
#endif
#ifdef PENGER
static GLint        g_penger_tex = -1;
#endif
static uint64_t     g_last_render = 0;
#ifndef _WIN32
static int          g_window_hidden = 0;   /* Linux/macOS: 由托盘隐藏窗口时跳过渲染 */
#endif

/* ---------- 模式切换 (托盘菜单 / 快捷键共用) ---------- */
static float g_last_cd_sec = 300.0f;   /* 上次倒计时长, 默认 5 分钟 */

static void set_mode(int mode, float cd_seconds) {
    State *s = g_pstate;
    if (!s) return;
    if (mode == MODE_COUNTDOWN) {
        s->displayed_time = cd_seconds;
        g_last_cd_sec = cd_seconds;
    } else if (mode == MODE_ASCENDING) {
        s->displayed_time = 0;
    }
    s->mode = mode;      /* MODE_CLOCK 的 displayed_time 由 state_update 从系统时间刷新 */
    s->paused = 0;
    s->last_wall_second = 0;   /* 进入时钟模式时强制下一帧对齐系统时间 */
    s->prev_title[0] = 0;   /* 强制刷新标题 */
}

static void render_frame(void) {
    /* 每帧同步视口(拖拽中 RGFW_windowResized 事件不会被主循环处理) */
    glViewport(0, 0, g_rwin->w, g_rwin->h);
    glUniform2f(scr_size_uni, g_rwin->w, g_rwin->h);

    glClearColor(BACKGROUND_COLOR_R/255.0f, BACKGROUND_COLOR_G/255.0f, BACKGROUND_COLOR_B/255.0f, 1);
    glClear(GL_COLOR_BUFFER_BIT);

    {
        const size_t t = (size_t) floorf(fmaxf(g_pstate->displayed_time, 0.0f));
        #ifdef PENGER
        render_penger_at(g_penger_tex, g_rwin->w, g_rwin->h, g_pstate->displayed_time, g_pstate->mode==MODE_COUNTDOWN);
        #endif

        int pen_x, pen_y;
        float fit_scale = 1.0;
        initial_pen(g_rwin->w, g_rwin->h, &pen_x, &pen_y, g_pstate->user_scale, &fit_scale);

        const size_t hours = t / 60 / 60;
        render_digit_at(g_digits_tex, hours / 10,   g_pstate->wiggle_index      % WIGGLE_COUNT, &pen_x, &pen_y, g_pstate->user_scale, fit_scale);
        render_digit_at(g_digits_tex, hours % 10,  (g_pstate->wiggle_index + 1) % WIGGLE_COUNT, &pen_x, &pen_y, g_pstate->user_scale, fit_scale);
        render_digit_at(g_digits_tex, COLON_INDEX,  g_pstate->wiggle_index      % WIGGLE_COUNT, &pen_x, &pen_y, g_pstate->user_scale, fit_scale);

        const size_t minutes = t / 60 % 60;
        render_digit_at(g_digits_tex, minutes / 10, (g_pstate->wiggle_index + 2) % WIGGLE_COUNT, &pen_x, &pen_y, g_pstate->user_scale, fit_scale);
        render_digit_at(g_digits_tex, minutes % 10, (g_pstate->wiggle_index + 3) % WIGGLE_COUNT, &pen_x, &pen_y, g_pstate->user_scale, fit_scale);
        render_digit_at(g_digits_tex, COLON_INDEX,  (g_pstate->wiggle_index + 1) % WIGGLE_COUNT, &pen_x, &pen_y, g_pstate->user_scale, fit_scale);

        const size_t seconds = t % 60;
        render_digit_at(g_digits_tex, seconds / 10, (g_pstate->wiggle_index + 4) % WIGGLE_COUNT, &pen_x, &pen_y, g_pstate->user_scale, fit_scale);
        render_digit_at(g_digits_tex, seconds % 10, (g_pstate->wiggle_index + 5) % WIGGLE_COUNT, &pen_x, &pen_y, g_pstate->user_scale, fit_scale);

        char title[TITLE_CAP];
        snprintf(title, sizeof(title), "%02zu:%02zu:%02zu - sowon (RGFW)", hours, minutes, seconds);
        if (strcmp(g_pstate->prev_title, title) != 0) {
            RGFW_window_setName(g_rwin, title);
            memcpy(g_pstate->prev_title, title, TITLE_CAP);  /* 修正: 上游方向写反, 每帧重设标题 */
        }

        #ifdef _WIN32
        /* 右上角三个窗口按钮: — □ ✕ */
        {
            const int SZ = 28;
            int bx = g_rwin->w - SZ - 2;
            int by = 2;
            RECT wr; POINT cp;
            GetCursorPos(&cp);
            GetWindowRect(g_hwnd, &wr);
            for (int i = 0; i < 3; i++, bx -= SZ + 2) {
                RECT hb;
                int hover, cx, cy;
                get_btn_rect(i, &wr, &hb);
                hover = pt_in_rect(cp, &hb);
                cx = bx + SZ/2; cy = by + SZ/2;

                if (hover && i == 2) set_texture_color_mod(0.9f, 0.25f, 0.25f);
                else set_texture_color_mod(hover ? 0.95f : 0.45f,
                                           hover ? 0.95f : 0.45f,
                                           hover ? 0.95f : 0.45f);

                if (i == 0) {
                    texture_copy(g_white_tex, 1, 1, (RGFW_rect){0,0,1,1}, (RGFW_rect){cx-7, cy+4, 14, 2});
                } else if (i == 1) {
                    if (g_maximized) {
                        texture_copy(g_white_tex, 1, 1, (RGFW_rect){0,0,1,1}, (RGFW_rect){cx-6, cy-3, 9, 8});
                        texture_copy(g_white_tex, 1, 1, (RGFW_rect){0,0,1,1}, (RGFW_rect){cx-3, cy-6, 9, 8});
                    } else {
                        texture_copy(g_white_tex, 1, 1, (RGFW_rect){0,0,1,1}, (RGFW_rect){cx-6, cy-6, 12, 12});
                        set_texture_color_mod(BACKGROUND_COLOR_R/255.0f, BACKGROUND_COLOR_G/255.0f, BACKGROUND_COLOR_B/255.0f);
                        texture_copy(g_white_tex, 1, 1, (RGFW_rect){0,0,1,1}, (RGFW_rect){cx-4, cy-4, 8, 8});
                    }
                } else {
                    for (int d = -6; d <= 6; d += 4) {
                        texture_copy(g_white_tex, 1, 1, (RGFW_rect){0,0,1,1}, (RGFW_rect){cx+d-1,   cy+d-1, 3, 3});
                        texture_copy(g_white_tex, 1, 1, (RGFW_rect){0,0,1,1}, (RGFW_rect){cx-d-1-2, cy+d-1, 3, 3});
                    }
                }
            }
        }
        #endif /* _WIN32 */

        /* 暂停时数字变红: 所有平台共用 */
        if (g_pstate->paused) {
            set_texture_color_mod(PAUSE_COLOR_R/255.0f, PAUSE_COLOR_G/255.0f, PAUSE_COLOR_B/255.0f);
        } else {
            set_texture_color_mod(MAIN_COLOR_R/255.0f, MAIN_COLOR_G/255.0f, MAIN_COLOR_B/255.0f);
        }
    }
}

/* 更新 + 渲染一帧 (主循环与拖拽模态循环共用) */
static void render_tick(void) {
    uint64_t now = RGFW_getTimerValue();
    float dt = (g_last_render == 0) ? 0.0f
             : (float)(now - g_last_render)/RGFW_getTimerFreq();
    g_last_render = now;

    state_update(g_pstate, dt);
#ifndef _WIN32
    if (g_window_hidden) return;  /* 隐藏到托盘时只更新计时状态, 不渲染 */
#endif
    render_frame();
    RGFW_window_swapBuffers_OpenGL(g_rwin);
    #ifdef _WIN32
    ValidateRect(g_hwnd, NULL);   /* 阻止拖拽中 WM_PAINT 刷白 */
    #endif
}

#ifdef _WIN32
/* ================= 无边框窗口增强: 拖动/缩放/按钮/托盘 (Win32 实现) ================= */
static WNDPROC g_orig_wndproc = NULL;
static NOTIFYICONDATAW g_nid = {0};
static int     g_in_tray = 0;       /* 1 = 已最小化到托盘 */
static RECT    g_restore_rect;      /* 最大化前的窗口位置 */

/* 三个窗口按钮的屏幕区域: btn 0=最小化 1=最大化 2=关闭 */
static void get_btn_rect(int btn, RECT *wr, RECT *out) {
    const int SZ = 28;
    out->top    = wr->top + 2;
    out->bottom = out->top + SZ;
    out->right  = wr->right - 2 - btn * (SZ + 2);
    out->left   = out->right - SZ;
}
static int pt_in_rect(POINT p, RECT *r) {
    return p.x >= r->left && p.x < r->right && p.y >= r->top && p.y < r->bottom;
}

/* 托盘: 创建/删除 */
static void tray_add(HWND hwnd) {
    memset(&g_nid, 0, sizeof g_nid);
    g_nid.cbSize = sizeof g_nid;
    g_nid.hWnd = hwnd;
    g_nid.uID = 1;
    g_nid.uFlags = NIF_ICON | NIF_MESSAGE | NIF_TIP;
    g_nid.uCallbackMessage = WM_TRAYICON;
    /* 使用 exe 资源中的 RGFW_ICON (与窗口类同名), 失败回退系统默认 */
    g_nid.hIcon = LoadIconW(GetModuleHandleW(NULL), L"RGFW_ICON");
    if (g_nid.hIcon == NULL) {
        g_nid.hIcon = (HICON)LoadImageA(NULL, (LPCSTR)IDI_APPLICATION,
                                        IMAGE_ICON, 0, 0, LR_DEFAULTSIZE | LR_SHARED);
    }
    wcscpy(g_nid.szTip, L"sowon - click to toggle");
    Shell_NotifyIconW(NIM_ADD, &g_nid);
    g_in_tray = 1;
}
static void tray_remove(void) {
    if (g_in_tray) { Shell_NotifyIconW(NIM_DELETE, &g_nid); g_in_tray = 0; }
}

static void toggle_maximize(HWND hwnd) {
    if (g_maximized) {
        /* 还原到之前的位置尺寸 */
        SetWindowLongPtrW(hwnd, GWL_EXSTYLE,
                          GetWindowLongPtrW(hwnd, GWL_EXSTYLE) & ~WS_EX_TOPMOST);
        SetWindowPos(hwnd, HWND_NOTOPMOST, g_restore_rect.left, g_restore_rect.top,
                     g_restore_rect.right - g_restore_rect.left,
                     g_restore_rect.bottom - g_restore_rect.top,
                     SWP_FRAMECHANGED);
        g_maximized = 0;
    } else {
        MONITORINFO mi;
        mi.cbSize = sizeof mi;
        GetWindowRect(hwnd, &g_restore_rect);
        /* 整个显示器, 盖住任务栏 */
        if (GetMonitorInfoW(MonitorFromWindow(hwnd, MONITOR_DEFAULTTONEAREST), &mi)) {
            SetWindowLongPtrW(hwnd, GWL_EXSTYLE,
                              GetWindowLongPtrW(hwnd, GWL_EXSTYLE) | WS_EX_TOPMOST);
            SetWindowPos(hwnd, HWND_TOPMOST,
                         mi.rcMonitor.left, mi.rcMonitor.top,
                         mi.rcMonitor.right - mi.rcMonitor.left,
                         mi.rcMonitor.bottom - mi.rcMonitor.top,
                         SWP_FRAMECHANGED | SWP_SHOWWINDOW);
            g_maximized = 1;
        }
    }
}

static LRESULT CALLBACK borderless_wndproc(HWND hWnd, UINT message, WPARAM wParam, LPARAM lParam) {
    switch (message) {
    case WM_ENTERSIZEMOVE:
        /* 进入拖拽/缩放模态循环: 启动定时器驱动渲染, 主循环此刻被挂起 */
        SetTimer(hWnd, 2, 15, NULL);
        break;
    case WM_EXITSIZEMOVE:
        KillTimer(hWnd, 2);
        break;
    case WM_TIMER:
        if (wParam == 2) { render_tick(); return 0; }
        break;
    case WM_NCHITTEST: {
        const int EDGE = 6;
        RECT r, b;
        POINT p;
        GetCursorPos(&p);
        GetWindowRect(hWnd, &r);

        /* 按钮区域优先: 最小化/最大化/关闭 */
        for (int i = 0; i < 3; i++) {
            get_btn_rect(i, &r, &b);
            if (pt_in_rect(p, &b)) return HTCLIENT;
        }

        if (g_maximized) return HTCAPTION;  /* 最大化时不允许边缘缩放 */

        /* 边缘缩放热区 */
        {
            BOOL left   = p.x <  r.left  + EDGE;
            BOOL right  = p.x >= r.right - EDGE;
            BOOL top    = p.y <  r.top   + EDGE;
            BOOL bottom = p.y >= r.bottom- EDGE;
            if (top && left)     return HTTOPLEFT;
            if (top && right)    return HTTOPRIGHT;
            if (bottom && left)  return HTBOTTOMLEFT;
            if (bottom && right) return HTBOTTOMRIGHT;
            if (left)            return HTLEFT;
            if (right)           return HTRIGHT;
            if (top)             return HTTOP;
            if (bottom)          return HTBOTTOM;
            return HTCAPTION;   /* 其余区域: 按住左键拖动 */
        }
    }
    case WM_NCLBUTTONDBLCLK: {
        /* 双击标题区切换最大化(拦截系统默认行为, 保持 g_maximized 同步) */
        toggle_maximize(hWnd);
        return 0;
    }
    case WM_LBUTTONDOWN: {
        /* 点击三个按钮 */
        RECT r, b;
        POINT p;
        GetCursorPos(&p);
        GetWindowRect(hWnd, &r);
        for (int i = 0; i < 3; i++) {
            get_btn_rect(i, &r, &b);
            if (pt_in_rect(p, &b)) {
                if (i == 0) ShowWindow(hWnd, SW_MINIMIZE);          /* — 最小化 */
                if (i == 1) toggle_maximize(hWnd);                  /* □ 最大化 */
                if (i == 2) ShowWindow(hWnd, SW_HIDE);              /* ✕ 隐藏, 托盘常驻 */
                return 0;
            }
        }
        break;
    }
    case WM_TRAYICON: {
        /* 左键单击: 显示/隐藏切换 */
        if (lParam == WM_LBUTTONUP || lParam == WM_LBUTTONDBLCLK) {
            if (IsWindowVisible(hWnd)) {
                ShowWindow(hWnd, SW_HIDE);
            } else {
                ShowWindow(hWnd, SW_SHOW);
                SetForegroundWindow(hWnd);
            }
        }
        if (lParam == WM_RBUTTONUP) {
            /* 右键菜单: 显示/模式/倒计时预设/暂停/退出 */
            POINT pt;
            State *s = g_pstate;
            HMENU hMenu = CreatePopupMenu();
            HMENU hMode = CreatePopupMenu();
            HMENU hCd   = CreatePopupMenu();
            GetCursorPos(&pt);

            AppendMenuW(hCd, MF_STRING, IDM_CD_1M,  L"1 分钟");
            AppendMenuW(hCd, MF_STRING, IDM_CD_5M,  L"5 分钟");
            AppendMenuW(hCd, MF_STRING, IDM_CD_10M, L"10 分钟");
            AppendMenuW(hCd, MF_STRING, IDM_CD_25M, L"25 分钟");
            AppendMenuW(hCd, MF_STRING, IDM_CD_1H,  L"1 小时");

            AppendMenuW(hMode, MF_STRING | (s && s->mode==MODE_CLOCK     ? MF_CHECKED : 0), IDM_MODE_CLOCK, L"时钟");
            AppendMenuW(hMode, MF_STRING | (s && s->mode==MODE_ASCENDING ? MF_CHECKED : 0), IDM_MODE_SW,    L"秒表");
            AppendMenuW(hMode, MF_POPUP | (s && s->mode==MODE_COUNTDOWN ? MF_CHECKED : 0), (UINT_PTR)hCd,  L"倒计时");

            AppendMenuW(hMenu, MF_STRING | (IsWindowVisible(hWnd) ? MF_CHECKED : 0), IDM_RESTORE, L"显示时钟");
            AppendMenuW(hMenu, MF_SEPARATOR, 0, NULL);
            AppendMenuW(hMenu, MF_POPUP, (UINT_PTR)hMode, L"模式");
            AppendMenuW(hMenu, MF_STRING | (s && s->paused ? MF_CHECKED : 0), IDM_PAUSE, L"暂停");
            AppendMenuW(hMenu, MF_SEPARATOR, 0, NULL);
            AppendMenuW(hMenu, MF_STRING, IDM_QUIT, L"退出");

            SetForegroundWindow(hWnd);
            TrackPopupMenu(hMenu, TPM_RIGHTBUTTON, pt.x, pt.y, 0, hWnd, NULL);
            DestroyMenu(hMenu);
        }
        return 0;
    }
    case WM_CLOSE: {
        /* Alt+F4 / 系统关闭: 隐藏窗口, 计时继续(托盘常驻) */
        ShowWindow(hWnd, SW_HIDE);
        return 0;
    }
    case WM_COMMAND: {
        State *s = g_pstate;
        switch (LOWORD(wParam)) {
        case IDM_RESTORE:
            if (IsWindowVisible(hWnd)) ShowWindow(hWnd, SW_HIDE);
            else { ShowWindow(hWnd, SW_SHOW); SetForegroundWindow(hWnd); }
            break;
        case IDM_MODE_CLOCK: set_mode(MODE_CLOCK, 0); break;
        case IDM_MODE_SW:    set_mode(MODE_ASCENDING, 0); break;
        case IDM_CD_1M:      set_mode(MODE_COUNTDOWN, 60);    break;
        case IDM_CD_5M:      set_mode(MODE_COUNTDOWN, 300);   break;
        case IDM_CD_10M:     set_mode(MODE_COUNTDOWN, 600);   break;
        case IDM_CD_25M:     set_mode(MODE_COUNTDOWN, 1500);  break;
        case IDM_CD_1H:      set_mode(MODE_COUNTDOWN, 3600);  break;
        case IDM_PAUSE:      if (s) s->paused = !s->paused; break;
        case IDM_QUIT: {
            RGFW_window *rgfw_win = (RGFW_window*)GetPropW(hWnd, L"RGFW");
            tray_remove();
            if (rgfw_win) RGFW_window_setShouldClose(rgfw_win, RGFW_TRUE);
        } break;
        }
        return 0;
    }
    }
    return CallWindowProcW(g_orig_wndproc, hWnd, message, wParam, lParam);
}
#else /* !_WIN32 */

#ifdef SOWON_TRAY
#include "tray_linux.c"
#else
/* 没有 libayatana-appindicator 时的空实现: 行为与普通窗口一致 */
static int  tray_enabled(void) { return 0; }
static void tray_init(void) {}
static void tray_poll(void) {}
static void tray_sync_state(void) {}
static void tray_shutdown(void) {}
static void tray_set_visible(int visible) { (void)visible; }
#endif /* SOWON_TRAY */

#endif /* _WIN32 */

int main(int argc, char **argv)
{
    State state = {0};

    parse_state_from_args(&state, argc, argv);

    RGFW_glHints *hints = RGFW_getGlobalHints_OpenGL();
    hints->profile = RGFW_glCore;
    hints->major = 3;
    hints->minor = 3;
    RGFW_setGlobalHints_OpenGL(hints);

    RGFW_rect win_rect = {0, 0, TEXT_WIDTH, TEXT_HEIGHT*2};
#ifdef _WIN32
    RGFW_window* win = RGFW_createWindow("sowon (RGFW)", win_rect.x, win_rect.y, win_rect.w, win_rect.h, RGFW_windowOpenGL | RGFW_windowNoBorder);
#else
    /* Linux/macOS: 使用系统窗口装饰(可拖动/缩放), 并设置 X11 WM_CLASS 以匹配 .desktop 的 StartupWMClass */
    RGFW_setClassName("sowon");
    RGFW_setXInstName("sowon");
    RGFW_window* win = RGFW_createWindow("sowon (RGFW)", win_rect.x, win_rect.y, win_rect.w, win_rect.h, RGFW_windowOpenGL);
#endif
    
    #ifdef _WIN32
    /* 挂载无边框拖动/缩放/托盘处理器 */
    g_hwnd = win->src.window;
    g_orig_wndproc = (WNDPROC)SetWindowLongPtrW(win->src.window, GWLP_WNDPROC, (LONG_PTR)borderless_wndproc);
    tray_add(g_hwnd);   /* 托盘图标常驻: 启动即显示 */

    /* 任务栏/Alt-Tab 图标: 窗口类图标 + WM_SETICON 双保险 */
    {
        HICON big = (HICON)LoadImageW(GetModuleHandleW(NULL), L"RGFW_ICON",
                                      IMAGE_ICON, GetSystemMetrics(SM_CXICON),
                                      GetSystemMetrics(SM_CYICON), LR_DEFAULTCOLOR);
        HICON small = (HICON)LoadImageW(GetModuleHandleW(NULL), L"RGFW_ICON",
                                        IMAGE_ICON, GetSystemMetrics(SM_CXSMICON),
                                        GetSystemMetrics(SM_CYSMICON), LR_DEFAULTCOLOR);
        if (big)   SendMessageW(g_hwnd, WM_SETICON, ICON_BIG,   (LPARAM)big);
        if (small) SendMessageW(g_hwnd, WM_SETICON, ICON_SMALL, (LPARAM)small);
    }
    #endif

    RGFW_window_makeCurrentContext_OpenGL(win);

#ifndef _WIN32
    /* 非 Windows 平台没有 exe 资源图标, 用打包的 PNG 设置窗口/任务栏图标 */
    RGFW_window_setIcon(win, (u8*)sowon_icon_data, (i32)sowon_icon_width, (i32)sowon_icon_height, RGFW_formatRGBA8);
#endif

    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

    GLuint vert_shader;
    if (!compile_shader_source(vert_shader_source, GL_VERTEX_SHADER, &vert_shader)) return 1;
    GLuint frag_shader;
    if (!compile_shader_source(frag_shader_source, GL_FRAGMENT_SHADER, &frag_shader)) return 1;
    GLuint program;
    if (!link_program(vert_shader, frag_shader, &program)) return 1;
    glUseProgram(program);

    tex_uni       = glGetUniformLocation(program, "tex");
    dst_rect_uni  = glGetUniformLocation(program, "dst_rect");
    scr_size_uni  = glGetUniformLocation(program, "scr_size");
    src_rect_uni  = glGetUniformLocation(program, "src_rect");
    tex_size_uni  = glGetUniformLocation(program, "tex_size");
    color_mod_uni = glGetUniformLocation(program, "color_mod");

    glUniform4f(dst_rect_uni, 0, 0, 500, 500);
    glUniform2f(scr_size_uni, win_rect.w, win_rect.h);
    glUniform4f(src_rect_uni, 0, 0, CHAR_WIDTH, CHAR_HEIGHT);
    glUniform2f(tex_size_uni, digits_width, digits_height);

    /* 加载纹理并绑定渲染上下文(供拖拽模态循环中的 WM_TIMER 使用) */
    g_rwin = win;
    g_pstate = &state;
#ifndef _WIN32
    tray_init();   /* 有托盘宿主时启用托盘; 没有则保持普通窗口行为 */
#endif
    g_digits_tex = load_image_data_as_gl_texture(digits_data, digits_width, digits_height);
    #ifdef PENGER
    g_penger_tex = load_image_data_as_gl_texture(penger_data, penger_width, penger_height);
    #endif
    #ifdef _WIN32
    /* 1x1 白色纹理: 用于绘制窗口按钮图形 */
    g_white_tex = load_image_data_as_gl_texture((uint32_t[1]){0xFFFFFFFFu}, 1, 1);
    #endif

    if (state.paused) {
        set_texture_color_mod(PAUSE_COLOR_R/255.0f, PAUSE_COLOR_G/255.0f, PAUSE_COLOR_B/255.0f);
    } else {
        set_texture_color_mod(MAIN_COLOR_R/255.0f, MAIN_COLOR_G/255.0f, MAIN_COLOR_B/255.0f);
    }

    GLuint vao;
    glGenVertexArrays(1, &vao);
    glBindVertexArray(vao);

    g_last_render = RGFW_getTimerValue();
    while (RGFW_window_shouldClose(win) == RGFW_FALSE) {
        // INPUT BEGIN //////////////////////////////
        RGFW_event event = {0};
        while (RGFW_window_checkEvent(win, &event)) {
            switch (event.type) {
#ifndef _WIN32
            case RGFW_quit: {
                if (tray_enabled()) {
                    /* 有托盘: 关闭/Alt+F4 只隐藏窗口, 计时继续; 从托盘菜单退出 */
                    RGFW_window_setShouldClose(win, RGFW_FALSE);
                    tray_set_visible(0);
                }
            } break;
#endif
            case RGFW_keyPressed: {
                switch (event.key.value) {
                case RGFW_space: {
                    state.paused = !state.paused;
                } break;

                /* 模式快捷键: T=时钟 C=倒计时(上次时长) S=秒表 */
                case RGFW_t: {
                    set_mode(MODE_CLOCK, 0);
                } break;
                case RGFW_c: {
                    set_mode(MODE_COUNTDOWN, g_last_cd_sec);
                } break;
                case RGFW_s: {
                    set_mode(MODE_ASCENDING, 0);
                } break;

                // TODO: add support for RGFW_kpPlus when RGFW 1.8.0 is released
                // case RGFW_kpPlus:
                case RGFW_equals: {
                    state.user_scale += SCALE_FACTOR * state.user_scale;
                } break;

                // TODO: add support for RGFW_kpMinus when RGFW 1.8.0 is released
                // case RGFW_kpMinus:
                case RGFW_minus: {
                    state.user_scale -= SCALE_FACTOR * state.user_scale;
                } break;

                // TODO: add support for RGFW_kp0 when RGFW 1.8.0 is released
                // case RGFW_kp0:
                case RGFW_0: {
                    state.user_scale = 1.0f;
                } break;

                case RGFW_F5: {
                    parse_state_from_args(&state, argc, argv);
                } break;

                case RGFW_F11: {
                    /* Windows: 用自绘无边框最大化, 不走 RGFW 全屏(会带回标题栏)
                       其他平台: 使用 RGFW 自带全屏切换 */
                    #ifdef _WIN32
                    toggle_maximize(g_hwnd);
                    #else
                    {
                        RGFW_windowFlags window_flags = RGFW_window_getFlags(win);
                        if (window_flags & RGFW_windowFullscreen) {
                            RGFW_window_setFlags(win, window_flags & (~RGFW_windowFullscreen));
                        } else {
                            RGFW_window_setFlags(win, window_flags | RGFW_windowFullscreen);
                        }
                    }
                    #endif
                } break;
                }
            } break;
            case RGFW_mouseScroll: {
                if (RGFW_isKeyDown(RGFW_controlL) || RGFW_isKeyDown(RGFW_controlR)) {
                    if (event.scroll.y > 0) {
                        state.user_scale += SCALE_FACTOR * state.user_scale;
                    } else if (event.scroll.y < 0) {
                        state.user_scale -= SCALE_FACTOR * state.user_scale;
                    }
                }
            } break;
            }
        }
        // INPUT END //////////////////////////////

#ifndef _WIN32
        tray_poll();        /* 处理托盘/菜单的 D-Bus、GTK 事件 */
        tray_sync_state();  /* 键盘快捷键改状态后同步菜单勾选 */
#endif

        // RENDER + UPDATE (统一入口; 拖拽模态循环中由 WM_TIMER 驱动)
        render_tick();

        /* 帧率限制: 复用 render_tick 记录的时间戳 */
        {
            uint64_t now = RGFW_getTimerValue();
            uint64_t frame_time = ((now - g_last_render)*1000.0f)/RGFW_getTimerFreq();
            uint64_t frame_cap = 1000/FPS;
            if (frame_time < frame_cap) RGFW_sleep(frame_cap - frame_time);
        }
    }

    #ifdef _WIN32
    tray_remove();
    #else
    tray_shutdown();
    #endif
    RGFW_window_close(win);

    return 0;
}
