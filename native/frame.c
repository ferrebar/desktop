// Request WM operations rather than repositioning an undecorated window in
// a polling loop. GLFW owns the display, connection and input callbacks.
#include "platform.h"
#define GLFW_EXPOSE_NATIVE_X11
#include <GLFW/glfw3native.h>
#include <X11/Xatom.h>
#include <string.h>

static int supports_frame(Display *d) {
  Atom supported = XInternAtom(d, "_NET_SUPPORTED", True);
  if (supported == None)
    return 0;
  unsigned char *data = NULL;
  Atom type;
  int format;
  unsigned long count, left;
  int result =
      XGetWindowProperty(d, DefaultRootWindow(d), supported, 0, 4096, False,
                         XA_ATOM, &type, &format, &count, &left, &data);
  int can_move = 0, horizontal = 0, vertical = 0;
  if (result == Success && type == XA_ATOM && format == 32) {
    Atom moveresize = XInternAtom(d, "_NET_WM_MOVERESIZE", True);
    Atom h = XInternAtom(d, "_NET_WM_STATE_MAXIMIZED_HORZ", True);
    Atom v = XInternAtom(d, "_NET_WM_STATE_MAXIMIZED_VERT", True);
    for (unsigned long i = 0; i < count; i++) {
      Atom value = ((Atom *)data)[i];
      can_move |= value == moveresize;
      horizontal |= value == h;
      vertical |= value == v;
    }
  }
  if (data)
    XFree(data);
  return can_move && horizontal && vertical;
}

int ferrebar_custom_frame(Platform *p) {
  // GLFW exposes a wl_surface, but neither its xdg_toplevel nor the
  // compositor's button serial. Keep decorations on those backends.
  if (glfwGetPlatform() != GLFW_PLATFORM_X11 ||
      !supports_frame(glfwGetX11Display()))
    return 0;
  glfwSetWindowAttrib(p->window, GLFW_DECORATED, GLFW_FALSE);
  p->custom = !glfwGetWindowAttrib(p->window, GLFW_DECORATED);
  return p->custom;
}

int ferrebar_maximized(Platform *p) {
  return glfwGetWindowAttrib(p->window, GLFW_MAXIMIZED);
}

void ferrebar_change_window(Platform *p, int operation) {
  if (operation == 9) {
    glfwIconifyWindow(p->window);
    return;
  }
  if (operation == 10) {
    if (ferrebar_maximized(p))
      glfwRestoreWindow(p->window);
    else
      glfwMaximizeWindow(p->window);
    return;
  }
  if (!p->custom || operation < 0 || operation > 8)
    return;
  Display *d = glfwGetX11Display();
  Window root = DefaultRootWindow(d), returned_root, child;
  int rx, ry, x, y;
  unsigned mask;
  if (!XQueryPointer(d, root, &returned_root, &child, &rx, &ry, &x, &y,
                     &mask) ||
      !(mask & Button1Mask))
    return;
  XEvent event;
  memset(&event, 0, sizeof(event));
  event.xclient.type = ClientMessage;
  event.xclient.display = d;
  event.xclient.window = glfwGetX11Window(p->window);
  event.xclient.message_type = XInternAtom(d, "_NET_WM_MOVERESIZE", False);
  event.xclient.format = 32;
  event.xclient.data.l[0] = rx;
  event.xclient.data.l[1] = ry;
  event.xclient.data.l[2] = operation;
  event.xclient.data.l[3] = Button1;
  event.xclient.data.l[4] = 1; // normal application
  XUngrabPointer(d, CurrentTime);
  XSendEvent(d, root, False, SubstructureRedirectMask | SubstructureNotifyMask,
             &event);
  XFlush(d);
}

// Distinct open and closed hands on GLFW backends lacking standard grab
// shapes. The hotspot stays fixed during the transition.
static GLFWcursor *hand_cursor(int closed) {
  static const unsigned short open[] = {
      0x0000, 0x0180, 0x0db0, 0x0db6, 0x0db6, 0x0db6, 0x0ffe, 0x6ffe,
      0x7ffe, 0x3ffc, 0x1ffc, 0x0ffc, 0x07f8, 0x07f8, 0x0000, 0x0000};
  static const unsigned short fist[] = {
      0x0000, 0x0000, 0x0000, 0x0000, 0x0190, 0x0db4, 0x0ffc, 0x3ffc,
      0x3ffc, 0x1ffc, 0x1ffc, 0x0ffc, 0x07f8, 0x07f8, 0x0000, 0x0000};
  const unsigned short *rows = closed ? fist : open;
  unsigned char pixels[16 * 16 * 4] = {0};
  for (int y = 1; y < 15; ++y)
    for (int x = 1; x < 15; ++x) {
      int bit = 0x8000 >> x;
      if (!(rows[y] & bit))
        continue;
      for (int j = -1; j <= 1; ++j)
        for (int i = -1; i <= 1; ++i)
          pixels[4 * ((y + j) * 16 + x + i) + 3] = 255;
      memset(pixels + 4 * (y * 16 + x), 248, 3);
    }
  GLFWimage image = {16, 16, pixels};
  return glfwCreateCursor(&image, 7, 8);
}

void ferrebar_cursor(Platform *p, int kind) {
  static const int shapes[] = {0,
                               GLFW_IBEAM_CURSOR,
                               GLFW_POINTING_HAND_CURSOR,
                               GLFW_RESIZE_EW_CURSOR,
                               GLFW_RESIZE_NS_CURSOR,
                               0,
                               0,
                               GLFW_RESIZE_NWSE_CURSOR,
                               GLFW_RESIZE_NESW_CURSOR};
  if (kind < 0 || kind >= (int)G_N_ELEMENTS(shapes))
    kind = 0;
  if (p->cursor == kind)
    return;
  if (kind && !p->cursors[kind])
    p->cursors[kind] = shapes[kind] ? glfwCreateStandardCursor(shapes[kind])
                                    : hand_cursor(kind == 6);
  glfwSetCursor(p->window, p->cursors[kind]);
  p->cursor = kind;
}
