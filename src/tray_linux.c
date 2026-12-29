/*
 * traylinux.c - Linux 托盘实现 (被 main.c 在 SOWON_TRAY 定义且非 Windows 时 #include)
 *
 * 通过 libayatana-appindicator 实现 StatusNotifierItem + dbusmenu (SNI)，
 * 该库在找不到 SNI 宿主时会自动回退到 GtkStatusIcon (X11 XEmbed 托盘)。
 *
 * 兼容性:
 *   - KDE / XFCE 4.16+ / Cinnamon / MATE / LXQt / Budgie / waybar: SNI 原生支持
 *   - 旧版 XFCE / LXDE / tint2 等 X11 桌面: XEmbed 回退
 *   - 原版 GNOME (无 AppIndicator 扩展) 或没有 SNI 宿主的纯 Wayland:
 *     检测不到托盘宿主, 不启用托盘, 关闭窗口仍然直接退出
 */

#include <gtk/gtk.h>
#include <gdk/gdk.h>
#include <libayatana-appindicator/app-indicator.h>

static AppIndicator *g_tray_indicator = NULL;
static GtkWidget     *g_tray_menu = NULL;
static GtkWidget     *g_tray_mi_show = NULL;
static GtkWidget     *g_tray_mi_clock = NULL;
static GtkWidget     *g_tray_mi_stopwatch = NULL;
static GtkWidget     *g_tray_mi_pause = NULL;
static int            g_tray_enabled = 0;
static int            g_tray_syncing = 0;
static char          *g_tray_icon_theme_path = NULL;

static int tray_enabled(void)
{
    return g_tray_enabled;
}

/* ---------- 运行时探测托盘宿主 ---------- */

/* 是否有已注册宿主的 StatusNotifierWatcher (KDE / XFCE / waybar / GNOME 扩展等) */
static int sni_host_available(void)
{
    GError *error = NULL;
    GDBusConnection *bus = g_bus_get_sync(G_BUS_TYPE_SESSION, NULL, &error);
    if (bus == NULL) {
        if (error != NULL) g_error_free(error);
        return 0;
    }

    int available = 0;
    GVariant *result = g_dbus_connection_call_sync(
        bus,
        "org.freedesktop.DBus",
        "/org/freedesktop/DBus",
        "org.freedesktop.DBus",
        "NameHasOwner",
        g_variant_new("(s)", "org.kde.StatusNotifierWatcher"),
        G_VARIANT_TYPE("(b)"),
        G_DBUS_CALL_FLAGS_NONE,
        500,
        NULL,
        &error);

    if (result != NULL) {
        gboolean has_owner = FALSE;
        g_variant_get(result, "(b)", &has_owner);
        g_variant_unref(result);

        if (has_owner) {
            error = NULL;
            GVariant *prop = g_dbus_connection_call_sync(
                bus,
                "org.kde.StatusNotifierWatcher",
                "/StatusNotifierWatcher",
                "org.freedesktop.DBus.Properties",
                "Get",
                g_variant_new("(ss)", "org.kde.StatusNotifierWatcher", "IsStatusNotifierHostRegistered"),
                G_VARIANT_TYPE("(v)"),
                G_DBUS_CALL_FLAGS_NONE,
                500,
                NULL,
                &error);
            if (prop != NULL) {
                GVariant *inner = g_variant_get_child_value(prop, 0);
                gboolean host_registered = g_variant_get_boolean(g_variant_get_variant(inner));
                g_variant_unref(inner);
                g_variant_unref(prop);
                available = host_registered ? 1 : 0;
            }
        }
    }

    if (error != NULL) g_error_free(error);
    g_object_unref(bus);
    return available;
}

/* X11 下是否有旧式 XEmbed 系统托盘 (XFCE/LXDE/tint2 等) */
static int x11_tray_available(void)
{
    Display *display = XOpenDisplay(NULL);
    if (display == NULL) return 0;

    char selection_name[64];
    snprintf(selection_name, sizeof(selection_name), "_NET_SYSTEM_TRAY_S%d", DefaultScreen(display));
    Atom selection = XInternAtom(display, selection_name, False);
    int available = (selection != None) && (XGetSelectionOwner(display, selection) != None);

    XCloseDisplay(display);
    return available;
}

/* ---------- 图标: 写一份 PNG 到 runtime 目录作为自定义图标主题 ---------- */
static void tray_prepare_icon(void)
{
    const char *runtime_dir = g_get_user_runtime_dir();
    if (runtime_dir == NULL || runtime_dir[0] == '\0') {
        runtime_dir = g_get_tmp_dir();
    }

    char *theme_base = g_build_filename(runtime_dir, "sowon", "icons", NULL);
    char *apps_dir = g_build_filename(theme_base, "hicolor", "48x48", "apps", NULL);

    if (g_mkdir_with_parents(apps_dir, 0700) == 0) {
        char *icon_path = g_build_filename(apps_dir, "sowon.png", NULL);
        GdkPixbuf *pixbuf = gdk_pixbuf_new_from_data(
            (const guchar *)sowon_icon_data,
            GDK_COLORSPACE_RGB,
            TRUE,
            8,
            (int)sowon_icon_width,
            (int)sowon_icon_height,
            (int)sowon_icon_width * 4,
            NULL,
            NULL);
        if (pixbuf != NULL) {
            gdk_pixbuf_save(pixbuf, icon_path, "png", NULL, NULL);
            g_object_unref(pixbuf);
        }
        g_free(icon_path);
    }

    g_free(apps_dir);
    g_tray_icon_theme_path = theme_base;
}

/* ---------- 菜单状态同步 ---------- */
static void tray_menu_sync(void)
{
    if (!g_tray_enabled || g_pstate == NULL) return;

    g_tray_syncing = 1;
    gtk_check_menu_item_set_active(GTK_CHECK_MENU_ITEM(g_tray_mi_show), !g_window_hidden);
    gtk_check_menu_item_set_active(GTK_CHECK_MENU_ITEM(g_tray_mi_clock), g_pstate->mode == MODE_CLOCK);
    gtk_check_menu_item_set_active(GTK_CHECK_MENU_ITEM(g_tray_mi_stopwatch), g_pstate->mode == MODE_ASCENDING);
    gtk_check_menu_item_set_active(GTK_CHECK_MENU_ITEM(g_tray_mi_pause), g_pstate->paused);
    g_tray_syncing = 0;
}

static void tray_sync_state(void)
{
    if (!g_tray_enabled) return;
    tray_menu_sync();
}

/* ---------- 显示 / 隐藏 ---------- */
static void tray_set_visible(int visible)
{
    if (g_rwin == NULL) return;

    if (visible) {
        if (g_window_hidden) {
            g_window_hidden = 0;
            RGFW_window_show(g_rwin);
        }
    } else if (!g_window_hidden) {
        g_window_hidden = 1;
        RGFW_window_hide(g_rwin);
    }

    tray_menu_sync();
}

static void tray_toggle_visible(void)
{
    tray_set_visible(g_window_hidden ? 1 : 0);
}

/* ---------- 菜单回调 ---------- */
static void on_tray_show_toggled(GtkCheckMenuItem *item, gpointer user_data)
{
    (void)user_data;
    if (g_tray_syncing) return;
    tray_set_visible(gtk_check_menu_item_get_active(item) ? 1 : 0);
}

static void on_tray_clock_toggled(GtkCheckMenuItem *item, gpointer user_data)
{
    (void)user_data;
    if (g_tray_syncing) return;
    if (gtk_check_menu_item_get_active(item)) {
        set_mode(MODE_CLOCK, 0);
    }
    tray_menu_sync();
}

static void on_tray_stopwatch_toggled(GtkCheckMenuItem *item, gpointer user_data)
{
    (void)user_data;
    if (g_tray_syncing) return;
    if (gtk_check_menu_item_get_active(item)) {
        set_mode(MODE_ASCENDING, 0);
    }
    tray_menu_sync();
}

static void on_tray_countdown_activate(GtkMenuItem *item, gpointer user_data)
{
    (void)item;
    float seconds = (float)GPOINTER_TO_INT(user_data);
    set_mode(MODE_COUNTDOWN, seconds);
    tray_menu_sync();
}

static void on_tray_pause_toggled(GtkCheckMenuItem *item, gpointer user_data)
{
    (void)user_data;
    if (g_tray_syncing || g_pstate == NULL) return;
    g_pstate->paused = gtk_check_menu_item_get_active(item) ? 1 : 0;
    tray_menu_sync();
}

static void on_tray_quit_activate(GtkMenuItem *item, gpointer user_data)
{
    (void)item;
    (void)user_data;
    if (g_rwin != NULL) {
        RGFW_window_setShouldClose(g_rwin, RGFW_TRUE);
    }
}

/* 左键单击托盘图标: 显示/隐藏切换 (右键由宿主弹出菜单) */
static void on_tray_activate(AppIndicator *indicator, gint x, gint y, gpointer user_data)
{
    (void)indicator;
    (void)x;
    (void)y;
    (void)user_data;
    tray_toggle_visible();
}

/* ---------- 菜单构建 ---------- */
static GtkWidget *tray_add_check_item(GtkWidget *menu, const char *label, int active, GCallback callback, gpointer data)
{
    GtkWidget *item = gtk_check_menu_item_new_with_label(label);
    gtk_check_menu_item_set_active(GTK_CHECK_MENU_ITEM(item), active ? TRUE : FALSE);
    if (callback != NULL) {
        g_signal_connect(item, "toggled", callback, data);
    }
    gtk_menu_shell_append(GTK_MENU_SHELL(menu), item);
    return item;
}

static GtkWidget *tray_add_item(GtkWidget *menu, const char *label, GCallback callback, gpointer data)
{
    GtkWidget *item = gtk_menu_item_new_with_label(label);
    if (callback != NULL) {
        g_signal_connect(item, "activate", callback, data);
    }
    gtk_menu_shell_append(GTK_MENU_SHELL(menu), item);
    return item;
}

static void tray_build_menu(void)
{
    static const struct {
        const char *label;
        int seconds;
    } countdown_presets[] = {
        { "1 分钟",  60 },
        { "5 分钟",  300 },
        { "10 分钟", 600 },
        { "25 分钟", 1500 },
        { "1 小时",  3600 },
    };

    g_tray_menu = gtk_menu_new();

    g_tray_mi_show = tray_add_check_item(g_tray_menu, "显示时钟", 1, G_CALLBACK(on_tray_show_toggled), NULL);
    gtk_menu_shell_append(GTK_MENU_SHELL(g_tray_menu), gtk_separator_menu_item_new());

    /* 模式 子菜单 */
    GtkWidget *mode_item = gtk_menu_item_new_with_label("模式");
    GtkWidget *mode_menu = gtk_menu_new();
    gtk_menu_item_set_submenu(GTK_MENU_ITEM(mode_item), mode_menu);
    gtk_menu_shell_append(GTK_MENU_SHELL(g_tray_menu), mode_item);

    g_tray_mi_clock = tray_add_check_item(mode_menu, "时钟", 0, G_CALLBACK(on_tray_clock_toggled), NULL);
    g_tray_mi_stopwatch = tray_add_check_item(mode_menu, "秒表", 0, G_CALLBACK(on_tray_stopwatch_toggled), NULL);

    GtkWidget *cd_item = gtk_menu_item_new_with_label("倒计时");
    GtkWidget *cd_menu = gtk_menu_new();
    gtk_menu_item_set_submenu(GTK_MENU_ITEM(cd_item), cd_menu);
    gtk_menu_shell_append(GTK_MENU_SHELL(mode_menu), cd_item);

    for (size_t i = 0; i < sizeof(countdown_presets) / sizeof(countdown_presets[0]); ++i) {
        tray_add_item(cd_menu, countdown_presets[i].label,
                      G_CALLBACK(on_tray_countdown_activate),
                      GINT_TO_POINTER(countdown_presets[i].seconds));
    }

    g_tray_mi_pause = tray_add_check_item(g_tray_menu, "暂停", 0, G_CALLBACK(on_tray_pause_toggled), NULL);
    gtk_menu_shell_append(GTK_MENU_SHELL(g_tray_menu), gtk_separator_menu_item_new());
    tray_add_item(g_tray_menu, "退出", G_CALLBACK(on_tray_quit_activate), NULL);

    gtk_widget_show_all(g_tray_menu);
}

/* ---------- 初始化 / 轮询 / 清理 ---------- */
static void tray_init(void)
{
    if (!sni_host_available() && !x11_tray_available()) {
        /* 没有可用的托盘宿主 (例如原版 GNOME): 不隐藏到托盘, 关闭窗口直接退出 */
        g_tray_enabled = 0;
        return;
    }

    if (!gtk_init_check(NULL, NULL)) {
        g_tray_enabled = 0;
        return;
    }

    tray_prepare_icon();
    tray_build_menu();

    g_tray_indicator = app_indicator_new_with_path(
        "sowon",
        "sowon",
        APP_INDICATOR_CATEGORY_APPLICATION_STATUS,
        g_tray_icon_theme_path);
    if (g_tray_indicator == NULL) {
        g_tray_enabled = 0;
        return;
    }

    app_indicator_set_title(g_tray_indicator, "sowon");
    app_indicator_set_status(g_tray_indicator, APP_INDICATOR_STATUS_ACTIVE);
    app_indicator_set_menu(g_tray_indicator, GTK_MENU(g_tray_menu));
    g_signal_connect(g_tray_indicator, APP_INDICATOR_SIGNAL_ACTIVATE_EVENT,
                     G_CALLBACK(on_tray_activate), NULL);

    g_tray_enabled = 1;
    tray_menu_sync();
}

static void tray_poll(void)
{
    if (!g_tray_enabled) return;

    /* 驱动 GLib/GTK 主上下文: 处理 D-Bus 菜单调用、左键激活、XEmbed 回退等 */
    while (g_main_context_pending(NULL)) {
        g_main_context_iteration(NULL, FALSE);
    }
}

static void tray_shutdown(void)
{
    if (!g_tray_enabled) return;

    g_tray_enabled = 0;
    if (g_tray_indicator != NULL) {
        app_indicator_set_status(g_tray_indicator, APP_INDICATOR_STATUS_PASSIVE);
        /* AppIndicator 持有菜单的引用, 释放时会把菜单一起销毁 */
        g_clear_object(&g_tray_indicator);
    }
    g_tray_menu = NULL;
    g_tray_mi_show = NULL;
    g_tray_mi_clock = NULL;
    g_tray_mi_stopwatch = NULL;
    g_tray_mi_pause = NULL;
    g_free(g_tray_icon_theme_path);
    g_tray_icon_theme_path = NULL;
}
