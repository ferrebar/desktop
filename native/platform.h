#pragma once
#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>
#include <gtk/gtk.h>

typedef struct {
  GLFWwindow *window;
  void *monitor;
  GdkWindow *client;
  GtkIMContext *im;
  AtkObject *frame;
  GHashTable *nodes;
  GQueue events;
  gchar *preedit;
  gchar *commit;
  gboolean ime_focus;
  gboolean dirty;
  int focus, preedit_cursor;
  int serial;
  GLFWwindowrefreshfun refresh;
  GLFWwindowfocusfun focus_callback;
  GLFWwindowcontentscalefun scale_callback;
  int custom, cursor;
  GLFWcursor *cursors[9];
} Platform;

void a11y_open(Platform *p, const char *name);
void a11y_close(Platform *p);
void monitor_close(Platform *p);
