// A semantic peer for each item. Only the render thread enters this adapter.
// AT-SPI actions are queued, never dispatched into a tree under traversal.
#include "platform.h"
#include <atk-bridge.h>
#include <math.h>

typedef struct {
  AtkObject parent;
  GPtrArray *children;
  Platform *owner;
  char *key, *value;
  int x, y, w, h, generation, serial;
  int caret, anchor;
  gboolean focused, disabled, selected;
} Peer;

typedef AtkObjectClass PeerClass;
static void actions(AtkActionIface *);
static void component(AtkComponentIface *);
G_DEFINE_TYPE_WITH_CODE(Peer, peer, ATK_TYPE_OBJECT,
                        G_IMPLEMENT_INTERFACE(ATK_TYPE_ACTION, actions)
                            G_IMPLEMENT_INTERFACE(ATK_TYPE_COMPONENT,
                                                  component))
static Peer *app;
static gboolean connected;

static void peer_init(Peer *n) {
  n->children = g_ptr_array_new_with_free_func(g_object_unref);
  n->value = g_strdup("");
}
static void dispose(GObject *obj) {
  Peer *n = (Peer *)obj;
  g_ptr_array_unref(n->children);
  g_free(n->value);
  g_free(n->key);
  G_OBJECT_CLASS(peer_parent_class)->finalize(obj);
}
static int count(AtkObject *o) { return (int)((Peer *)o)->children->len; }
static AtkObject *child(AtkObject *o, int i) {
  if (i < 0 || i >= count(o))
    return NULL;
  return g_object_ref(g_ptr_array_index(((Peer *)o)->children, i));
}
static int position(AtkObject *o) {
  Peer *parent = (Peer *)atk_object_get_parent(o);
  guint index;
  if (parent && g_ptr_array_find(parent->children, o, &index))
    return (int)index;
  return -1;
}
static gboolean interactive(Peer *n) {
  AtkRole r = ATK_OBJECT(n)->role;
  return r == ATK_ROLE_PUSH_BUTTON || r == ATK_ROLE_SLIDER ||
         r == ATK_ROLE_ENTRY;
}
static AtkStateSet *states(AtkObject *o) {
  Peer *n = (Peer *)o;
  AtkStateSet *s = atk_state_set_new();
  if (n != app && !n->owner) {
    atk_state_set_add_state(s, ATK_STATE_DEFUNCT);
    return s;
  }
  atk_state_set_add_state(s, ATK_STATE_SHOWING);
  atk_state_set_add_state(s, ATK_STATE_VISIBLE);
  if (!n->disabled) {
    atk_state_set_add_state(s, ATK_STATE_ENABLED);
    atk_state_set_add_state(s, ATK_STATE_SENSITIVE);
    if (interactive(n))
      atk_state_set_add_state(s, ATK_STATE_FOCUSABLE);
  }
  if (o->role == ATK_ROLE_ENTRY) {
    atk_state_set_add_state(s, ATK_STATE_SINGLE_LINE);
    if (!n->disabled)
      atk_state_set_add_state(s, ATK_STATE_EDITABLE);
  }
  if (n->selected)
    atk_state_set_add_state(s, ATK_STATE_SELECTED);
  if (n->focused)
    atk_state_set_add_state(s, ATK_STATE_FOCUSED);
  if (o->role == ATK_ROLE_FRAME && n->owner->focus)
    atk_state_set_add_state(s, ATK_STATE_ACTIVE);
  return s;
}
static void peer_class_init(PeerClass *c) {
  G_OBJECT_CLASS(c)->finalize = dispose;
  c->get_n_children = count;
  c->ref_child = child;
  c->get_index_in_parent = position;
  c->ref_state_set = states;
}
static void extents(AtkComponent *c, int *x, int *y, int *w, int *h,
                    AtkCoordType type) {
  Peer *n = (Peer *)c;
  *x = n->x;
  *y = n->y;
  *w = n->w;
  *h = n->h;
  if (!n->owner)
    return;
  if (type == ATK_XY_SCREEN && glfwGetPlatform() == GLFW_PLATFORM_X11) {
    int left, top;
    glfwGetWindowPos(n->owner->window, &left, &top);
    *x += left;
    *y += top;
  } else if (type == ATK_XY_PARENT) {
    Peer *parent = (Peer *)atk_object_get_parent(ATK_OBJECT(n));
    if (parent) {
      *x -= parent->x;
      *y -= parent->y;
    }
  }
}
static gboolean request_data(Peer *n, char opcode, const char *data) {
  if (!n->owner || !interactive(n) || n->disabled || !n->key)
    return FALSE;
  gchar *command = g_strdup_printf("%c%d:%s", opcode, n->generation, n->key);
  gsize len = strlen(command) + 1;
  command = g_realloc(command, len + strlen(data) + 1);
  memcpy(command + len, data, strlen(data) + 1);
  g_queue_push_tail(&n->owner->events, command);
  glfwPostEmptyEvent();
  return TRUE;
}
static gboolean request(Peer *n, char opcode) {
  return request_data(n, opcode, "");
}
const char *ferrebar_access_data(Platform *p) {
  const char *command = g_queue_peek_head(&p->events);
  if (!command || command[0] == 'B')
    return "";
  return command + strlen(command) + 1;
}
static gboolean grab(AtkComponent *obj) { return request((Peer *)obj, 'F'); }
static void component(AtkComponentIface *c) {
  c->get_extents = extents;
  c->grab_focus = grab;
}
static int action_count(AtkAction *o) { return interactive((Peer *)o) ? 1 : 0; }
static gboolean perform(AtkAction *o, int i) {
  return i == 0 && request((Peer *)o, 'A');
}
static const char *action_name(AtkAction *o, int i) {
  return i == 0 && action_count(o) ? "activate" : NULL;
}
static void actions(AtkActionIface *c) {
  c->get_n_actions = action_count;
  c->do_action = perform;
  c->get_name = action_name;
  c->get_localized_name = action_name;
}

typedef Peer FieldPeer;
typedef PeerClass FieldPeerClass;
static void text_interface(AtkTextIface *);
static void editable(AtkEditableTextIface *);
G_DEFINE_TYPE_WITH_CODE(FieldPeer, field_peer, peer_get_type(),
                        G_IMPLEMENT_INTERFACE(ATK_TYPE_TEXT, text_interface)
                            G_IMPLEMENT_INTERFACE(ATK_TYPE_EDITABLE_TEXT,
                                                  editable))
static void field_peer_init(FieldPeer *n) { (void)n; }
static void field_peer_class_init(FieldPeerClass *c) { (void)c; }
static int text_count(AtkText *t) {
  return g_utf8_strlen(((Peer *)t)->value, -1);
}
static gchar *substring(AtkText *t, int start, int end) {
  int len = text_count(t);
  start = CLAMP(start, 0, len);
  end = end < 0 ? len : CLAMP(end, start, len);
  return g_utf8_substring(((Peer *)t)->value, start, end);
}
static gunichar codepoint(AtkText *t, int pos) {
  return pos >= 0 && pos < text_count(t)
             ? g_utf8_get_char(
                   g_utf8_offset_to_pointer(((Peer *)t)->value, pos))
             : 0;
}
typedef Peer LevelPeer;
typedef PeerClass LevelPeerClass;
static void levels(AtkValueIface *);
G_DEFINE_TYPE_WITH_CODE(LevelPeer, level_peer, peer_get_type(),
                        G_IMPLEMENT_INTERFACE(ATK_TYPE_VALUE, levels))
static void level_peer_init(LevelPeer *n) { (void)n; }
static void level_peer_class_init(LevelPeerClass *c) { (void)c; }
static void current(AtkValue *v, gdouble *value, gchar **text) {
  double level = g_ascii_strtod(((Peer *)v)->value, NULL);
  if (value)
    *value = level;
  if (text)
    *text = NULL; // Let the reader format the numeric value once.
}
static AtkRange *range(AtkValue *v) {
  (void)v;
  return atk_range_new(0, 1, NULL);
}
static gdouble increment(AtkValue *v) {
  (void)v;
  return 0.05;
}
static void set_level(AtkValue *v, gdouble value) {
  char buffer[G_ASCII_DTOSTR_BUF_SIZE];
  if (isfinite(value))
    request_data((Peer *)v, 'V',
                 g_ascii_dtostr(buffer, sizeof buffer, CLAMP(value, 0.0, 1.0)));
}
static void levels(AtkValueIface *c) {
  c->get_value_and_text = current;
  c->get_range = range;
  c->get_increment = increment;
  c->set_value = set_level;
}

static void field_set(AtkEditableText *e, const char *s) {
  if (s && g_utf8_validate(s, -1, NULL))
    request_data((Peer *)e, 'T', s);
}
static void replace_range(AtkEditableText *e, int start, int end,
                          const char *text) {
  AtkText *t = ATK_TEXT(e);
  int n = text_count(t);
  start = CLAMP(start, 0, n);
  end = end < 0 ? n : CLAMP(end, start, n);
  char *prefix = substring(t, 0, start), *suffix = substring(t, end, n);
  char *result = g_strconcat(prefix, text, suffix, NULL);
  field_set(e, result);
  g_free(result);
  g_free(prefix);
  g_free(suffix);
}
static void field_insert(AtkEditableText *e, const char *s, int bytes,
                         int *position) {
  if (!s || !position)
    return;
  char *text = bytes < 0 ? g_strdup(s) : g_strndup(s, bytes);
  if (g_utf8_validate(text, -1, NULL)) {
    replace_range(e, *position, *position, text);
    *position += g_utf8_strlen(text, -1);
  }
  g_free(text);
}
static void field_delete(AtkEditableText *e, int start, int end) {
  replace_range(e, start, end, "");
}
static void field_copy(AtkEditableText *e, int start, int end) {
  Peer *n = (Peer *)e;
  if (n->owner) {
    char *s = substring(ATK_TEXT(e), start, end);
    glfwSetClipboardString(n->owner->window, s);
    g_free(s);
  }
}
static void field_cut(AtkEditableText *e, int start, int end) {
  if (!((Peer *)e)->disabled) {
    field_copy(e, start, end);
    field_delete(e, start, end);
  }
}
static void field_paste(AtkEditableText *e, int pos) {
  Peer *n = (Peer *)e;
  if (n->owner) {
    const char *s = glfwGetClipboardString(n->owner->window);
    if (s)
      replace_range(e, pos, pos, s);
  }
}
static void editable(AtkEditableTextIface *c) {
  c->set_text_contents = field_set;
  c->insert_text = field_insert;
  c->delete_text = field_delete;
  c->copy_text = field_copy;
  c->cut_text = field_cut;
  c->paste_text = field_paste;
}
static int caret_offset(AtkText *t) { return ((Peer *)t)->caret; }
static int selections(AtkText *t) {
  Peer *n = (Peer *)t;
  return n->caret != n->anchor;
}
static char *selection(AtkText *t, int i, int *start, int *end) {
  Peer *n = (Peer *)t;
  if (i || !selections(t))
    return NULL;
  *start = MIN(n->caret, n->anchor);
  *end = MAX(n->caret, n->anchor);
  return substring(t, *start, *end);
}
void ferrebar_access_selection(Platform *p, const char *key, int anchor,
                               int caret) {
  Peer *n = g_hash_table_lookup(p->nodes, key);
  if (!n || !ATK_IS_TEXT(n))
    return;
  gboolean moved = n->caret != caret;
  gboolean changed = (anchor != caret || n->anchor != n->caret) &&
                     (n->anchor != anchor || moved);
  n->caret = caret;
  n->anchor = anchor;
  if (moved)
    g_signal_emit_by_name(n, "text-caret-moved", caret);
  if (changed)
    g_signal_emit_by_name(n, "text-selection-changed");
}
static void text_interface(AtkTextIface *c) {
  c->get_caret_offset = caret_offset;
  c->get_n_selections = selections;
  c->get_selection = selection;
  c->get_text = substring;
  c->get_character_count = text_count;
  c->get_character_at_offset = codepoint;
}
static Peer *create(Platform *p, const char *key, AtkRole role,
                    int generation) {
  Peer *n = g_object_new(role == ATK_ROLE_ENTRY    ? field_peer_get_type()
                         : role == ATK_ROLE_SLIDER ? level_peer_get_type()
                                                   : peer_get_type(),
                         NULL);
  n->owner = p;
  n->generation = generation;
  n->key = g_strdup(key);
  atk_object_initialize(ATK_OBJECT(n), NULL);
  atk_object_set_role(ATK_OBJECT(n), role);
  return n;
}
static void attach(Peer *parent, Peer *n) {
  atk_object_set_parent(ATK_OBJECT(n), ATK_OBJECT(parent));
  g_ptr_array_add(parent->children, g_object_ref(n));
  g_signal_emit_by_name(parent, "children-changed::add",
                        parent->children->len - 1, n);
}
static void detach(Peer *n) {
  Peer *parent = (Peer *)atk_object_get_parent(ATK_OBJECT(n));
  int i = position(ATK_OBJECT(n));
  if (i < 0)
    return;
  atk_object_set_parent(ATK_OBJECT(n), NULL);
  g_ptr_array_remove_index(parent->children, i);
  g_signal_emit_by_name(parent, "children-changed::remove", i, n);
}
static void expire(gpointer v) {
  Peer *n = v;
  n->owner = NULL;
  detach(n);
  while (n->children->len)
    detach(g_ptr_array_index(n->children, 0));
  atk_object_notify_state_change(ATK_OBJECT(n), ATK_STATE_DEFUNCT, TRUE);
  g_object_unref(n);
}
static AtkObject *root(void) { return (AtkObject *)app; }
static const gchar *toolkit(void) { return "Ferrebar"; }
static const gchar *version(void) { return "0.1"; }

void a11y_open(Platform *p, const char *name) {
  if (!app) {
    app = create(NULL, "", ATK_ROLE_APPLICATION, 0);
    atk_object_set_name(ATK_OBJECT(app), name);
    AtkUtilClass *c = g_type_class_ref(ATK_TYPE_UTIL);
    c->get_root = root;
    c->get_toolkit_name = toolkit;
    c->get_toolkit_version = version;
  }
  p->nodes = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, expire);
  Peer *frame = create(p, "", ATK_ROLE_FRAME, 0);
  p->frame = ATK_OBJECT(frame);
  atk_object_set_name(p->frame, name);
  attach(app, frame);
  if (!connected && g_getenv("DBUS_SESSION_BUS_ADDRESS") &&
      !g_getenv("NO_AT_BRIDGE"))
    connected = atk_bridge_adaptor_init(NULL, NULL) == 0;
}
int ferrebar_access_active(void) { return connected; }
void a11y_close(Platform *p) {
  g_hash_table_destroy(p->nodes);
  expire(p->frame);
}
void ferrebar_access_begin(Platform *p) {
  ++p->serial;
  Peer *frame = (Peer *)p->frame;
  glfwGetWindowSize(p->window, &frame->w, &frame->h);
}
void ferrebar_access_item(Platform *p, const char *key, const char *parent_key,
                          int generation, int role, const char *name,
                          const char *value, int x, int y, int w, int h,
                          int flags) {
  static const AtkRole roles[] = {
      ATK_ROLE_PANEL, ATK_ROLE_DIALOG,      ATK_ROLE_SCROLL_PANE,
      ATK_ROLE_LABEL, ATK_ROLE_PUSH_BUTTON, ATK_ROLE_SLIDER,
      ATK_ROLE_ENTRY, ATK_ROLE_LEVEL_BAR,   ATK_ROLE_CANVAS};
  AtkRole r = roles[role >= 0 && role < (int)G_N_ELEMENTS(roles) ? role : 0];
  Peer *n = g_hash_table_lookup(p->nodes, key);
  if (!n || n->generation != generation || ATK_OBJECT(n)->role != r) {
    n = create(p, key, r, generation);
    g_hash_table_replace(p->nodes, g_strdup(key), n);
  }
  n->serial = p->serial;
  n->x = x;
  n->y = y;
  n->w = w;
  n->h = h;
  AtkObject *obj = ATK_OBJECT(n);
  if (g_strcmp0(atk_object_get_name(obj), name))
    atk_object_set_name(obj, name);
  if (g_strcmp0(n->value, value)) {
    int old = g_utf8_strlen(n->value, -1);
    if (old && r == ATK_ROLE_ENTRY)
      g_signal_emit_by_name(n, "text-changed::delete", 0, old);
    g_free(n->value);
    n->value = g_strdup(value);
    if (*value && r == ATK_ROLE_ENTRY)
      g_signal_emit_by_name(n, "text-changed::insert", 0,
                            (int)g_utf8_strlen(value, -1));
    if (r == ATK_ROLE_SLIDER)
      g_signal_emit_by_name(n, "value-changed", g_ascii_strtod(value, NULL),
                            value);
    else if (r != ATK_ROLE_ENTRY)
      atk_object_set_description(obj, value);
  }
  Peer *parent = g_hash_table_lookup(p->nodes, parent_key);
  if (!parent || parent == n || parent->serial != p->serial)
    parent = (Peer *)p->frame;
  if (atk_object_get_parent(obj) != ATK_OBJECT(parent)) {
    detach(n);
    attach(parent, n);
  }
  gboolean focused = (flags & 1) != 0;
  gboolean disabled = (flags & 2) != 0;
  gboolean selected = (flags & 4) != 0;
  if (n->disabled != disabled) {
    n->disabled = disabled;
    atk_object_notify_state_change(obj, ATK_STATE_ENABLED, !disabled);
  }
  if (n->selected != selected) {
    n->selected = selected;
    atk_object_notify_state_change(obj, ATK_STATE_SELECTED, selected);
  }
  if (n->focused != focused) {
    n->focused = focused;
    atk_object_notify_state_change(obj, ATK_STATE_FOCUSED, focused);
  }
}
static gboolean stale(gpointer key, gpointer node, gpointer user) {
  (void)key;
  return ((Peer *)node)->serial != ((Platform *)user)->serial;
}
void ferrebar_access_end(Platform *p) {
  g_hash_table_foreach_remove(p->nodes, stale, p);
}
const char *ferrebar_access_front(Platform *p) {
  return g_queue_peek_head(&p->events);
}
void ferrebar_access_pop(Platform *p) { g_free(g_queue_pop_head(&p->events)); }
