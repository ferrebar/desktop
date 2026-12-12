// GTK is used only as a client of the Linux input method. No GTK windows
// or widgets are created. GLFW retains its event queue and user pointer.
#include "platform.h"
#include <gdk/gdkx.h>
#define GLFW_EXPOSE_NATIVE_X11
#include <GLFW/glfw3native.h>
#include <X11/XKBlib.h>
#include <stdint.h>

static GSList *platforms;
static Platform *find(GLFWwindow *window) {
  for (GSList *l = platforms; l; l = l->next) {
    Platform *p = l->data;
    if (p->window == window)
      return p;
  }
  return NULL;
}
static void refreshed(GLFWwindow *w) {
  Platform *p = find(w);
  if (!p)
    return;
  p->dirty = TRUE;
  if (p->refresh)
    p->refresh(w);
}
static void focused(GLFWwindow *w, int focus) {
  Platform *p = find(w);
  if (!p)
    return;
  p->dirty = TRUE;
  p->focus = focus;
  if (p->frame)
    atk_object_notify_state_change(p->frame, ATK_STATE_ACTIVE, focus);
  if (!focus)
    g_queue_push_tail(&p->events, g_strdup("B"));
  if (p->focus_callback)
    p->focus_callback(w, focus);
}
static void scaled(GLFWwindow *w, float x, float y) {
  Platform *p = find(w);
  if (!p)
    return;
  p->dirty = TRUE;
  if (p->scale_callback)
    p->scale_callback(w, x, y);
}
static void preedit_changed(GtkIMContext *im, Platform *p) {
  g_free(p->preedit);
  gtk_im_context_get_preedit_string(im, &p->preedit, NULL, &p->preedit_cursor);
  p->dirty = TRUE;
}
static void committed(GtkIMContext *im, const gchar *text, Platform *p) {
  (void)im;
  char *result = g_strconcat(p->commit, text, NULL);
  g_free(p->commit);
  p->commit = result;
  p->dirty = TRUE;
}

void ferrebar_window_hints(void) {
  // libdecor-gtk initializes AT-SPI with its own empty GTK application
  // before our frame is registered. Let GLFW handle fallback decorations.
  glfwInitHint(GLFW_WAYLAND_LIBDECOR, GLFW_WAYLAND_DISABLE_LIBDECOR);
}

void ferrebar_wake(void) { glfwPostEmptyEvent(); }
Platform *ferrebar_platform_open(uintptr_t ptr, const char *title) {
  GLFWwindow *w = (GLFWwindow *)ptr;
  if (!w || find(w))
    return NULL;
  Platform *p = g_new0(Platform, 1);
  p->window = w;
  p->focus = glfwGetWindowAttrib(w, GLFW_FOCUSED);
  p->dirty = TRUE;
  platforms = g_slist_prepend(platforms, p);
  p->refresh = glfwSetWindowRefreshCallback(w, refreshed);
  p->focus_callback = glfwSetWindowFocusCallback(w, focused);
  p->scale_callback = glfwSetWindowContentScaleCallback(w, scaled);
  p->ibeam = glfwCreateStandardCursor(GLFW_IBEAM_CURSOR);
  p->hand = glfwCreateStandardCursor(GLFW_POINTING_HAND_CURSOR);
  p->commit = g_strdup("");
  if (!g_get_prgname())
    g_set_prgname("ferrebar");
  if (gdk_init_check(NULL, NULL)) {
    GdkDisplay *display = gdk_display_get_default();
    if (glfwGetPlatform() == GLFW_PLATFORM_X11 && GDK_IS_X11_DISPLAY(display)) {
      p->client =
          gdk_x11_window_foreign_new_for_display(display, glfwGetX11Window(w));
    }
    p->im = p->client ? gtk_im_multicontext_new() : gtk_im_context_simple_new();
    if (p->client)
      gtk_im_context_set_client_window(p->im, p->client);
    gtk_im_context_set_use_preedit(p->im, TRUE);
    g_signal_connect(p->im, "preedit-changed", G_CALLBACK(preedit_changed), p);
    g_signal_connect(p->im, "commit", G_CALLBACK(committed), p);
  }
  a11y_open(p, title);
  return p;
}
void ferrebar_platform_close(Platform *p) {
  if (!p)
    return;
  monitor_close(p);
  glfwSetWindowRefreshCallback(p->window, p->refresh);
  glfwSetWindowFocusCallback(p->window, p->focus_callback);
  glfwSetWindowContentScaleCallback(p->window, p->scale_callback);
  glfwSetCursor(p->window, NULL);
  glfwDestroyCursor(p->ibeam);
  glfwDestroyCursor(p->hand);
  platforms = g_slist_remove(platforms, p);
  if (p->im) {
    g_signal_handlers_disconnect_by_data(p->im, p);
    gtk_im_context_reset(p->im);
    if (p->ime_focus)
      gtk_im_context_focus_out(p->im);
    gtk_im_context_set_client_window(p->im, NULL);
    g_object_unref(p->im);
  }
  if (p->client)
    g_object_unref(p->client);
  a11y_close(p);
  g_queue_clear_full(&p->events, g_free);
  g_free(p->commit);
  g_free(p->preedit);
  g_free(p);
}
int ferrebar_platform_dirty(Platform *p) {
  for (int i = 0; i < 64 && g_main_context_iteration(NULL, FALSE); i++) {
  }
  int result = p->dirty;
  p->dirty = FALSE;
  return result;
}
void ferrebar_cursor(Platform *p, int kind) {
  glfwSetCursor(p->window, kind == 1 ? p->ibeam : kind == 2 ? p->hand : NULL);
}
const char *ferrebar_clipboard(Platform *p) {
  return glfwGetClipboardString(p->window);
}
void ferrebar_copy(Platform *p, const char *text) {
  glfwSetClipboardString(p->window, text);
}
float ferrebar_scale(Platform *p) {
  float x = 1, y = 1;
  glfwGetWindowContentScale(p->window, &x, &y);
  return x;
}
void ferrebar_ime_reset(Platform *p) {
  if (p->im)
    gtk_im_context_reset(p->im);
  g_clear_pointer(&p->preedit, g_free);
}
void ferrebar_ime_rect(Platform *p, int enabled, int x, int y, int w, int h) {
  if (!p->im)
    return;
  if (enabled && !p->ime_focus)
    gtk_im_context_focus_in(p->im);
  if (!enabled && p->ime_focus) {
    ferrebar_ime_reset(p);
    gtk_im_context_focus_out(p->im);
  }
  p->ime_focus = enabled;
  GdkRectangle rect = {x, y, w, h};
  if (enabled)
    gtk_im_context_set_cursor_location(p->im, &rect);
}
int ferrebar_ime_key(Platform *p, int scancode, int press, int mods) {
  if (!p->im || !p->ime_focus || scancode <= 0)
    return 0;
  GdkDisplay *d = gdk_display_get_default();
  GdkKeymap *km = gdk_keymap_get_for_display(d);
  GdkEvent *e = gdk_event_new(press ? GDK_KEY_PRESS : GDK_KEY_RELEASE);
  GdkEventKey *k = &e->key;
  k->window =
      g_object_ref(p->client ? p->client : gdk_get_default_root_window());
  k->time = (guint32)(g_get_monotonic_time() / 1000);
  k->state = ((mods & GLFW_MOD_CONTROL) ? GDK_CONTROL_MASK : 0) |
             ((mods & GLFW_MOD_SHIFT) ? GDK_SHIFT_MASK : 0) |
             ((mods & GLFW_MOD_ALT) ? GDK_MOD1_MASK : 0) |
             ((mods & GLFW_MOD_SUPER) ? GDK_SUPER_MASK : 0);
  k->hardware_keycode =
      scancode + (glfwGetPlatform() == GLFW_PLATFORM_WAYLAND ? 8 : 0);
  int group = 0;
  if (GDK_IS_X11_DISPLAY(d)) {
    XkbStateRec state;
    if (XkbGetState(gdk_x11_display_get_xdisplay(d), XkbUseCoreKbd, &state) ==
        Success)
      group = state.group;
  }
  k->group = group;
  gdk_event_set_device(e,
                       gdk_seat_get_keyboard(gdk_display_get_default_seat(d)));
  gboolean consumed = FALSE;
  if (gdk_keymap_translate_keyboard_state(km, k->hardware_keycode, k->state,
                                          group, &k->keyval, NULL, NULL,
                                          NULL)) {
    // Let the real GLFW text event supply ordinary characters, including
    // complex keyboard layouts, unless an external input method needs keys.
    if (p->client || (p->preedit && *p->preedit) || (mods & GLFW_MOD_CONTROL) ||
        k->keyval == GDK_KEY_Multi_key ||
        (k->keyval >= GDK_KEY_dead_grave && k->keyval <= GDK_KEY_dead_greek))
      consumed = gtk_im_context_filter_keypress(p->im, k);
  }
  gdk_event_free(e);
  return consumed;
}
const char *ferrebar_preedit(Platform *p) {
  return p->preedit ? p->preedit : "";
}
const char *ferrebar_commit(Platform *p) { return p->commit; }
void ferrebar_commit_clear(Platform *p) { p->commit[0] = 0; }

int ferrebar_mark_cursor(Platform *p) {
  return p->preedit ? p->preedit_cursor : 0;
}
