/* Fereastra nativa pe Linux, in C: GTK 3 + WebKitGTK. Adauga ce pagina nu poate face singura:
 * caile fisierelor trase din managerul de fisiere si salvarea descarcarilor in Descarcari. */
#include "app.h"
#include "bs_fs.h"

#include <gtk/gtk.h>
#include <webkit2/webkit2.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int g_win_exit_code = 0;

static void on_drag(GtkWidget *w, GdkDragContext *ctx, gint x, gint y, GtkSelectionData *data, guint info, guint time, gpointer u) {
    (void)w; (void)ctx; (void)x; (void)y; (void)info; (void)time; (void)u;
    gchar **uris = gtk_selection_data_get_uris(data);
    for (int i = 0; uris && uris[i]; i++) {
        gchar *p = g_filename_from_uri(uris[i], NULL, NULL);
        if (p) { api_dropped_add(p); g_free(p); }
    }
    g_strfreev(uris);                                     /* pagina primeste in continuare evenimentul „drop” */
}
static gboolean decide_destination(WebKitDownload *d, gchar *suggested, gpointer u) {
    (void)u;
    char dir[2048], safe[300], target[2400], out[2400];
    const char *dl = g_get_user_special_dir(G_USER_DIRECTORY_DOWNLOAD);
    snprintf(dir, sizeof(dir), "%s", dl ? dl : bs_home());
    bs_safe_name(suggested, safe, sizeof(safe));
    bs_path_join(target, sizeof(target), dir, safe);
    bs_free_path(target, out, sizeof(out));
    gchar *uri = g_filename_to_uri(out, NULL, NULL);
    webkit_download_set_destination(d, uri);
    g_free(uri);
    return TRUE;
}
static void download_finished(WebKitDownload *d, gpointer u) {
    (void)u;
    const gchar *uri = webkit_download_get_destination(d);
    gchar *p = uri ? g_filename_from_uri(uri, NULL, NULL) : NULL;
    if (p) { app_reveal(p); g_free(p); }
}
static void download_started(WebKitWebContext *c, WebKitDownload *d, gpointer u) {
    (void)c; (void)u;
    g_signal_connect(d, "decide-destination", G_CALLBACK(decide_destination), NULL);
    g_signal_connect(d, "finished", G_CALLBACK(download_finished), NULL);
}
static gboolean decide_policy(WebKitWebView *v, WebKitPolicyDecision *dec, WebKitPolicyDecisionType t, gpointer u) {
    (void)v; (void)u;
    if (t != WEBKIT_POLICY_DECISION_TYPE_NAVIGATION_ACTION && t != WEBKIT_POLICY_DECISION_TYPE_NEW_WINDOW_ACTION) return FALSE;
    WebKitNavigationAction *a = webkit_navigation_policy_decision_get_navigation_action(WEBKIT_NAVIGATION_POLICY_DECISION(dec));
    const char *uri = webkit_uri_request_get_uri(webkit_navigation_action_get_request(a));
    if (uri && !strncmp(uri, "http", 4) && !strstr(uri, "://127.0.0.1:")) {      /* legaturi externe: browserul */
        gtk_show_uri_on_window(NULL, uri, GDK_CURRENT_TIME, NULL);
        webkit_policy_decision_ignore(dec);
        return TRUE;
    }
    return FALSE;
}
static gboolean close_now(gpointer u) { (void)u; exit(g_win_exit_code); return FALSE; }
void win_close_all(void) { g_idle_add(close_now, NULL); }

int win_run(const win_app *spec, const char *const *paths, int n) {
    if (!gtk_init_check(NULL, NULL)) return 1;           /* fara afisaj: browserul */
    char url[512];
    int small = n > 0 && spec->start_quick && spec->start_quick(paths, n, url, sizeof(url)) == 0;
    GtkWidget *win = gtk_window_new(GTK_WINDOW_TOPLEVEL);
    gtk_window_set_title(GTK_WINDOW(win), "BitShrink");
    gtk_window_set_icon_name(GTK_WINDOW(win), "bitshrink");
    if (small) {
        gtk_window_set_default_size(GTK_WINDOW(win), 480, 300);
        gtk_window_set_resizable(GTK_WINDOW(win), FALSE);
        gtk_window_set_keep_above(GTK_WINDOW(win), TRUE);
    } else {
        gtk_window_set_default_size(GTK_WINDOW(win), 1240, 820);
        GdkGeometry g = {.min_width = 900, .min_height = 600};
        gtk_window_set_geometry_hints(GTK_WINDOW(win), NULL, &g, GDK_HINT_MIN_SIZE);
    }
    gtk_window_set_position(GTK_WINDOW(win), GTK_WIN_POS_CENTER);
    WebKitWebView *wv = WEBKIT_WEB_VIEW(webkit_web_view_new());
    g_signal_connect(webkit_web_view_get_context(wv), "download-started", G_CALLBACK(download_started), NULL);
    g_signal_connect(wv, "decide-policy", G_CALLBACK(decide_policy), NULL);
    g_signal_connect(wv, "drag-data-received", G_CALLBACK(on_drag), NULL);
    gtk_container_add(GTK_CONTAINER(win), GTK_WIDGET(wv));
    g_signal_connect(win, "destroy", G_CALLBACK(gtk_main_quit), NULL);
    webkit_web_view_load_uri(wv, small ? url : spec->main_url);
    gtk_widget_show_all(win);
    gtk_main();
    return 0;
}
