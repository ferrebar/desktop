// Exercise the Linux adapters independently of GPU and font code.
#include "../native/platform.h"
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

extern Platform *ferrebar_platform_open(uintptr_t, const char *);
extern void ferrebar_platform_close(Platform *);
extern int ferrebar_platform_dirty(Platform *);
extern void ferrebar_access_begin(Platform *);
extern void ferrebar_access_item(Platform *, const char *, const char *, int,
                                 int, const char *, const char *, int, int, int,
                                 int, int);
extern void ferrebar_access_end(Platform *);
extern const char *ferrebar_access_front(Platform *);
extern void ferrebar_ime_rect(Platform *, int, int, int, int, int);
extern int ferrebar_ime_key(Platform *, int, int, int);
extern void ferrebar_ime_reset(Platform *);
extern const char *ferrebar_preedit(Platform *);
extern const char *ferrebar_commit(Platform *);
extern void ferrebar_copy(Platform *, const char *);
extern const char *ferrebar_clipboard(Platform *);

static void enter(Platform *p, int code, int mods) {
  int scan = glfwGetKeyScancode(code);
  assert(ferrebar_ime_key(p, scan, 1, mods));
  ferrebar_ime_key(p, scan, 0, mods);
}

int main(int argc, char **argv) {
  int private_bus = argc == 2 && !strcmp(argv[1], "--atspi");
  assert(glfwInit());
  glfwWindowHint(GLFW_CLIENT_API, GLFW_NO_API);
  GLFWwindow *window =
      glfwCreateWindow(380, 220, "Ferrebar adapter test", NULL, NULL);
  assert(window);
  Platform *p = ferrebar_platform_open((uintptr_t)window, "Ferrebar tests");
  assert(p && p->im);
  ferrebar_access_begin(p);
  ferrebar_access_item(p, "/panel", "", 1, 0, "Volume", "", 0, 0, 340, 200, 0);
  ferrebar_access_item(p, "/panel/name", "/panel", 2, 6, "Name", "Nap", 10, 20,
                       150, 28, 1);
  ferrebar_access_item(p, "/panel/mute", "/panel", 3, 4, "Mute", "", 20, 90,
                       110, 32, 0);
  ferrebar_access_end(p);
  if (private_bus) {
    ferrebar_copy(p, "Sound 🎵");
    assert(strcmp(ferrebar_clipboard(p), "Sound 🎵") == 0);
  }
  ferrebar_ime_rect(p, 1, 10, 10, 2, 22);
  enter(p, GLFW_KEY_U, GLFW_MOD_CONTROL | GLFW_MOD_SHIFT);
  assert(*ferrebar_preedit(p));
  ferrebar_ime_reset(p);
  assert(!*ferrebar_preedit(p) && !*ferrebar_commit(p));
  enter(p, GLFW_KEY_U, GLFW_MOD_CONTROL | GLFW_MOD_SHIFT);
  enter(p, GLFW_KEY_4, GLFW_MOD_CONTROL | GLFW_MOD_SHIFT);
  enter(p, GLFW_KEY_1, GLFW_MOD_CONTROL | GLFW_MOD_SHIFT);
  enter(p, GLFW_KEY_ENTER, GLFW_MOD_CONTROL | GLFW_MOD_SHIFT);
  assert(strcmp(ferrebar_commit(p), "A") == 0);
  if (private_bus) {
    double start = glfwGetTime();
    while (glfwGetTime() - start < 10) {
      glfwWaitEventsTimeout(.01);
      ferrebar_platform_dirty(p);
      const char *event = ferrebar_access_front(p);
      if (event && !strcmp(event, "A3:/panel/mute"))
        break;
    }
    assert(ferrebar_access_front(p) &&
           !strcmp(ferrebar_access_front(p), "A3:/panel/mute"));
  }
  ferrebar_access_begin(p);
  ferrebar_access_end(p);
  assert(atk_object_get_n_accessible_children(p->frame) == 0);
  ferrebar_platform_close(p);
  glfwDestroyWindow(window);
  glfwTerminate();
  if (private_bus) puts("PASS clipboard");
  puts("PASS IME cancel + commit, semantic lifecycle");
}
