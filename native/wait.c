// GLib and GLFW each have an event source. Only the window thread may
// dispatch callbacks. A single poll worker wakes GLFW when GLib has work.
#include "platform.h"
#include <errno.h>
#include <sys/eventfd.h>
#include <unistd.h>

typedef struct {
  GMutex mutex;
  GCond changed;
  GThread *worker;
  GPollFD *fds;
  int cancel, count;
  gboolean stop, armed;
} Monitor;

static gpointer monitor(gpointer data) {
  Monitor *m = data;
  g_mutex_lock(&m->mutex);
  while (!m->stop) {
    while (!m->armed && !m->stop)
      g_cond_wait(&m->changed, &m->mutex);
    if (m->stop)
      break;
    g_mutex_unlock(&m->mutex);
    int result;
    do {
      result = g_poll(m->fds, m->count + 1, -1);
    } while (result < 0 && errno == EINTR);
    g_mutex_lock(&m->mutex);
    if (!m->fds[m->count].revents)
      glfwPostEmptyEvent();
    m->armed = FALSE;
    g_cond_signal(&m->changed);
  }
  g_mutex_unlock(&m->mutex);
  return NULL;
}

static Monitor *create_monitor(void) {
  int fd = eventfd(0, EFD_CLOEXEC | EFD_NONBLOCK);
  if (fd < 0)
    return NULL;
  Monitor *m = g_new0(Monitor, 1);
  m->cancel = fd;
  g_mutex_init(&m->mutex);
  g_cond_init(&m->changed);
  m->worker = g_thread_new("ui-wait", monitor, m);
  return m;
}

void monitor_close(Platform *p) {
  Monitor *m = p->monitor;
  if (!m)
    return;
  g_mutex_lock(&m->mutex);
  m->stop = TRUE;
  g_cond_signal(&m->changed);
  g_mutex_unlock(&m->mutex);
  g_thread_join(m->worker);
  g_cond_clear(&m->changed);
  g_mutex_clear(&m->mutex);
  close(m->cancel);
  g_free(m->fds);
  g_free(m);
}

void ferrebar_wait(Platform *p, double seconds) {
  if (!p->monitor)
    p->monitor = create_monitor();
  Monitor *m = p->monitor;
  GMainContext *c = g_main_context_default();
  if (!m || !g_main_context_acquire(c)) {
    glfwWaitEventsTimeout(MIN(seconds, 0.04));
    return;
  }
  int priority, timeout;
  gboolean pending = g_main_context_prepare(c, &priority);
  int count;
  for (;;) {
    count = g_main_context_query(c, priority, &timeout, m->fds, m->count);
    if (count <= m->count)
      break;
    m->count = count;
    m->fds = g_renew(GPollFD, m->fds, count + 1);
  }
  m->count = count;
  if (!count || pending || timeout == 0) {
    g_main_context_release(c);
    if (pending || timeout == 0)
      glfwPollEvents();
    else
      glfwWaitEventsTimeout(MIN(seconds, 0.04));
    return;
  }
  if (timeout > 0)
    seconds = MIN(seconds, timeout / 1000.0);
  m->fds[count] = (GPollFD){m->cancel, G_IO_IN, 0};
  g_mutex_lock(&m->mutex);
  m->armed = TRUE;
  g_cond_signal(&m->changed);
  g_mutex_unlock(&m->mutex);
  glfwWaitEventsTimeout(seconds);
  g_mutex_lock(&m->mutex);
  if (m->armed) {
    while (eventfd_write(m->cancel, 1) < 0 && errno == EINTR) {
    }
    while (m->armed)
      g_cond_wait(&m->changed, &m->mutex);
    eventfd_t value;
    while (eventfd_read(m->cancel, &value) < 0 && errno == EINTR) {
    }
  }
  g_mutex_unlock(&m->mutex);
  // The next non-blocking iteration handles dispatch and any changes
  // made by callbacks while GLFW was awake.
  g_main_context_release(c);
}
