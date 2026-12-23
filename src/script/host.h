/* src/script/host.h -- what the script module's units share (src/script/script.c, the
   bindings and the event loop; view.c, what scripts read of the rendering; fetch.c, the
   network): the host objects' kinds and their prototypes' numbers, each unit's range of
   native numbers, the host's tasks, and the helpers script.c defines for the others.
   Include it after src/js/js.h.

   A helper that takes a vector is declared in each unit that calls it, not here: a
   prototype after a vector<T> in a header is not registered (a toolchain finding). So
   are the units' roots, which script.c's sh_roots gathers for the collector (vm->host_roots):
   script_fetch_roots, script_input_roots, script_observe_roots, script_custom_roots and
   script_window_roots, each appending the engine's values its unit's state holds. */
#ifndef AMB_SCRIPT_HOST_H
#define AMB_SCRIPT_HOST_H

/* a host object's kind, in the low byte of its c slot (idl_kind; its interface's number is above it: idl.h). HK_LIST: a
   live collection (a: its record in the host's lists) or a list that stays as it was made (a 0: its items in the array x
   holds); HK_WINDOW_NAMES: the window's named properties' object */
#define idl_kind(c) ((c) & 255u)
#define idl_iface_of(c) ((c) >> 8)
enum { HK_NODE = 1, HK_CLASSLIST, HK_STYLE, HK_DATASET, HK_EVENT, HK_LIST, HK_COMPUTED, HK_RESPONSE, HK_REQUEST, HK_HEADERS,
       HK_FORMDATA, HK_OBSERVER, HK_STORAGE, HK_MQL, HK_VALIDITY, HK_INTERNALS, HK_WINDOW_NAMES, HK_URL, HK_PARAMS,
       HK_PAIRITER, HK_ATTR, HK_ATTRS };
/* its prototypes, in the host's protos */
enum { HP_NODE, HP_ELEMENT, HP_CHARDATA, HP_DOCUMENT, HP_CLASSLIST, HP_STYLE, HP_DATASET, HP_EVENT, HP_NODELIST,
       HP_HTMLCOLLECTION, HP_DOMRECT, HP_RECTLIST, HP_RESPONSE, HP_REQUEST, HP_HEADERS, HP_UIEVENT,
       HP_MOUSEEVENT, HP_POINTEREVENT, HP_KEYBOARDEVENT, HP_FOCUSEVENT, HP_INPUTEVENT, HP_SUBMITEVENT, HP_FORMDATAEVENT,
       HP_POPSTATEEVENT, HP_HASHCHANGEEVENT, HP_BEFOREUNLOADEVENT, HP_FORMDATA, HP_MUTATIONOBSERVER, HP_MUTATIONRECORD, HP_SHADOWROOT,
       HP_STORAGE, HP_STORAGEEVENT, HP_MEDIAQUERYLIST, HP_VALIDITYSTATE, HP_INTERNALS, HP_CUSTOMSTATESET,
       /* the iterators' of the interfaces that are lists of pairs (pairs.c) */
       HP_ITERATORS, HP_ITERATORS_LAST = HP_ITERATORS + 2, HP_N };

/* the numbers of the natives of the units whose members are not in the table yet: script.c's from JS_HOST_NATIVES
   (1000), fetch.c's from SH_FETCH_FIRST. A literal: in an included header an object-like macro in a declaration is not
   expanded, and the declarations after an enum that used one are not registered (a toolchain finding) */
enum { SH_FETCH_FIRST = 1400, SH_FETCH_END = 1500 };

/* an event's flags, in its a slot */
#define EV_STOP 1u
#define EV_STOP_NOW 2u
#define EV_PREVENTED 4u
#define EV_CANCELABLE 8u
#define EV_BUBBLES 16u
#define EV_TRUSTED 32u
#define EV_PASSIVE 64u
#define EV_NOPATH 128u    /* reaches its target alone: mouseenter, pointerleave ... */
#define EV_COMPOSED 256u  /* passes out of a shadow tree: a user's pointer, keys, focus, input */
#define EV_LAZYPOINT 512u /* a user's mouse event whose coordinates are found when first read */
#define EV_DISPATCH 1024u /* it is being dispatched */
#define EV_BLANK 2048u    /* createEvent's, before its initEvent */

/* an event's target that is no node and not the window: an object of the engine's (an
   XMLHttpRequest), its index with this bit */
#define SH_OBJECT_TARGET 0x80000000u
/* a timer's record mark for a host task (a network response, an inserted script run),
   which is no page's timer */
#define SH_TASK_REC 0xFFFFFFFDu
/* the host's tasks */
enum { SH_TASK_FETCH = 1, SH_TASK_XHR, SH_TASK_BODY, SH_TASK_SCRIPT, SH_TASK_HASH, SH_TASK_NAV, SH_TASK_TRAVERSE,
       SH_TASK_MESSAGE, SH_TASK_ABORT, SH_TASK_TIMEOUT, SH_TASK_PART, SH_TASK_SIGHT, SH_TASK_CARET };

/* ---- script.c's, for the other units ---- */
/* the DOM read: an element; an HTML element of a name; a script element; an attribute of
   x by name (0: none); the next and previous nodes in tree order within a scope; an
   element child, the first or the last; whether x is in the document; an ASCII
   case-insensitive comparison; HTML's white space */
int sh_is_elem(const dom_document *d, uint32_t x);
int sh_named(const dom_document *d, uint32_t x, const char *name);
int sh_script_elem(const dom_document *d, uint32_t x);
uint32_t sh_attr(const dom_document *d, uint32_t x, const char *name, size_t n);
uint32_t sh_attr_z(const dom_document *d, uint32_t x, const char *name);
uint32_t sh_next_in(const dom_document *d, uint32_t c, uint32_t scope);
uint32_t sh_prev_in(const dom_document *d, uint32_t c, uint32_t scope);
uint32_t sh_elem_child(const dom_document *d, uint32_t x, int last);
int sh_connected(const dom_document *d, uint32_t x);
/* ... in a document at all, the page's or a further one (src/script/documents.c), through shadow roots too */
int sh_in_document(const dom_document *d, uint32_t x);
/* x is in a template's contents (src/script/fragments.c) */
int script_in_template(const dom_document *d, uint32_t x);
int sh_ci_eq(const char *a, const char *b, size_t n);
int sh_ws(char c);
/* the DOM written: a node out of its parent; a refusal as the DOM standard's exception */
dom_status sh_detach(dom_document *d, uint32_t child);
jv sh_status(js_vm *vm, dom_status st);
/* an event of a type fired at a target (trusted); a click at an element, a user's
   (trusted) or a script's, its checkbox and label behaviour and its default action: 1
   unless cancelled; the view made up to date for a script's read */
int sh_fire(js_vm *vm, uint32_t target, const char *type, uint32_t flags);
int sh_click_at(js_vm *vm, uint32_t x, uint32_t trusted);
void sh_view(js_vm *vm);
/* the VM made for a page that made none (a user's action needs it); an action's timers run */
void script_ready(js_vm *vm);
void script_timers_after(js_vm *vm, double horizon);
jv sh_str(js_vm *vm, const char *p, size_t n);
/* a span of the document's text, a name of its names, as a string: the document a parameter of its own (a pointer
   into it reached through the vm and handed to sh_str beside the vm is refused, as the vm's stores may grow there) */
jv sh_span(js_vm *vm, const dom_document *d, amb_span sp);
jv sh_name(js_vm *vm, const dom_document *d, uint32_t name);
jv sh_cstr(js_vm *vm, const char *p);
jv sh_wrap(js_vm *vm, uint32_t x);
/* the interface of a node's wrapper (an element's by its name); the node a value wraps, live: 0 when it wraps none (need:
   a TypeError thrown), or one the page destroyed (thrown); a new object of an interface and a kind that is an element's
   (its class list, its dataset ...) */
uint32_t script_iface(js_vm *vm, uint32_t x);
uint32_t sh_node(js_vm *vm, jv v, int need);
jv sh_host_obj(js_vm *vm, uint32_t iface, uint32_t kind, uint32_t x);
/* the element of an object that is one's (a class list's, a style's, a dataset's): 0, a TypeError thrown, for one gone */
uint32_t sh_owner(js_vm *vm, uint32_t o);
/* the live collections (src/script/script.c): one of a kind under a node, new; a list of the items of an array (its
   interface NodeList's, DOMRectList's), which stays as it is */
enum { LC_CHILD_NODES = 1, LC_CHILDREN, LC_BY_TAG, LC_BY_CLASS, LC_BY_NAME, LC_FORMS, LC_IMAGES, LC_LINKS, LC_ANCHORS,
       LC_SCRIPTS, LC_FORM_ELEMENTS, LC_OPTIONS, LC_ROWS, LC_CELLS, LC_TBODIES };
jv sh_collection(js_vm *vm, uint32_t root, uint32_t kind);
jv sh_fixed_list(js_vm *vm, uint32_t iface, uint32_t arr);
uint32_t sh_list_item(js_vm *vm, uint32_t list, uint32_t i);
uint32_t sh_list_length(js_vm *vm, uint32_t list);
/* an attribute of x read as a string ("" for none), set to a value's string, set or removed as a flag; the element's
   text as innerText and textContent give and take it; its offsets (0 left, 1 top, 2 width, 3 height), its offset parent;
   a child of the document element by its name; an HTML element's name, as a custom element may have it */
jv sh_attr_value(js_vm *vm, const dom_document *d, uint32_t x, const char *name);
int sh_set_attr_v(js_vm *vm, uint32_t x, const char *name, jv v);
void sh_set_flag(js_vm *vm, uint32_t x, const char *name, jv v);
jv sh_text_get(js_vm *vm, uint32_t x);
void sh_text_put(js_vm *vm, uint32_t x, jv v, int same);
double sh_offset(js_vm *vm, uint32_t x, uint32_t which);
uint32_t sh_offset_parent(js_vm *vm, uint32_t x);
int script_custom_name(const char *s, size_t n);
/* a script element whose src or text a script changed: run when it may be */
void sh_script_changed(js_vm *vm, uint32_t x);
/* the exception in flight, recorded as uncaught (the run whose code it was, its phase) and cleared: 1; the step budget
   spent: 2 */
int sh_uncaught(js_vm *vm, uint32_t run, uint32_t phase);
/* ---- event targets (src/script/events.c) ---- */
/* what an event's target is of an object: a node's number, JS_WINDOW, or SH_OBJECT_TARGET and the object's; an event
   object's target now, null for none; the function of an event handler (type its event's atom), and given one (null or no
   object: none); the parser's handler of a content attribute, fn its function, run its run */
uint32_t sh_target_of(js_vm *vm, uint32_t o);
jv script_event_target(js_vm *vm, uint32_t ev);
jv script_handler_get(js_vm *vm, uint32_t o, uint32_t type);
void script_handler_set(js_vm *vm, uint32_t o, uint32_t type, jv v);
void script_handler_attr(js_vm *vm, uint32_t target, uint32_t type, uint32_t fn, uint32_t run);
/* whether a node or the window has a listener or a handler for events of a type; a target one for any */
int script_heard(js_vm *vm, const char *type);
int script_listened(js_vm *vm, uint32_t target);
/* document.open(): the document's and the window's listeners gone (all); else those of the nodes destroyed. What an
   object that died listened with (the collector's hook) */
void script_events_clear(js_vm *vm, int all);
/* a listener's record, a fact of the page: dropped (on 0) while its node is outside the page, made again when it is back */
void script_listener_fact(js_vm *vm, uint32_t i, int on);
/* the nodes outside the page destroyed, but those a session's scripts may use again (src/script/keep.c) */
void script_keep(js_vm *vm);
void script_events_dead(js_vm *vm, const uint8_t *live);
/* the listener at a place of the store of that number (serial) removed; that one gone, the one its target has since of that
   type, callback and options */
void script_listener_off(js_vm *vm, uint32_t place, uint32_t serial, uint32_t target, uint32_t type, uint32_t fn, uint32_t flags);
/* whether a target has a listener for events of a type (an atom) */
int script_listens(js_vm *vm, uint32_t target, uint32_t type);
/* ---- exception.c's ---- an object of DOMException (of QuotaExceededError, by its name), as the browser makes one; one of
   another realm as one of this */
uint32_t script_dom_exception(js_vm *vm, const char *name, const char *msg, size_t n);
jv script_exception_copy(js_vm *vm, js_vm *from, uint32_t e);
/* ---- abort.c's ---- v's AbortSignal, 0 when it is none; its reason (JV_UNDEF: it is not aborted); a signal that is
   aborted with it, for the same reason */
uint32_t script_signal(js_vm *vm, jv v);
jv script_signal_reason(js_vm *vm, uint32_t s);
uint32_t script_signal_new(js_vm *vm);
uint32_t script_signal_follow(js_vm *vm, uint32_t s);
/* what its abort does: a listener (its place in the store) removed, a request (fetch.c's record) ended */
void script_signal_listener(js_vm *vm, uint32_t s, uint32_t place);
void script_signal_request(js_vm *vm, uint32_t s, uint32_t id);
void script_abort_task(js_vm *vm, uint32_t s);
void script_abort_dead(js_vm *vm, const uint8_t *live);
/* a value as a string in the words of the member that runs: 0 when it threw */
uint32_t sh_to_string(js_vm *vm, jv v);
/* whether x is the root of a closed shadow tree (src/script/custom.c) */
int script_closed_root(const dom_document *d, uint32_t x);
/* the end of a call that may have changed the page: its changes made records, the custom elements' reactions to them
   run, the slots whose nodes changed signalled (src/script/idl.c calls it); a native of the numbers above, called */
void script_after_call(js_vm *vm);
jv script_host_call(js_vm *vm, uint32_t id, jv callee, jv thisv, uint32_t args, uint32_t argc, jv newt, int *handled);
/* an object of a unit whose members are not in the table yet: a property the unit answers before the object's own, 1 and
   *v; one written (handled: the unit's) */
int script_unlisted_own(js_vm *vm, uint32_t o, uint32_t atom, jv *v);
int script_unlisted_put(js_vm *vm, uint32_t o, uint32_t atom, jv v, int *handled);
jv sh_dom_error(js_vm *vm, const char *name, const char *msg);
void sh_method(js_vm *vm, uint32_t o, const char *name, uint32_t id, uint32_t nargs);
uint32_t sh_interface(js_vm *vm, const char *name, uint32_t id, uint32_t p);
/* an event made, dispatched (target a node, JS_WINDOW, or SH_OBJECT_TARGET | an object):
   1 unless cancelled; a listener added or removed on a target, from a native's arguments */
jv sh_event_new(js_vm *vm, uint32_t type, uint32_t flags);
jv sh_event_of(js_vm *vm, uint32_t iface, uint32_t type, uint32_t flags);   /* of an event interface's */
int sh_dispatch(js_vm *vm, uint32_t target, jv ev);
jv sh_add_listener(js_vm *vm, uint32_t target, uint32_t args, uint32_t argc);
jv sh_remove_listener(js_vm *vm, uint32_t target, uint32_t args, uint32_t argc);
/* a host task after delay ms of virtual time, its argument a number (a record's place),
   or an object of the engine's, which the task's arguments then hold for it; the
   microtasks at a checkpoint; the page's URL */
void sh_task(js_vm *vm, double delay, uint32_t kind, uint32_t arg);
void sh_task_obj(js_vm *vm, double delay, uint32_t kind, uint32_t o);
void sh_checkpoint(js_vm *vm);
void sh_page_url(js_vm *vm, char *out, size_t cap);
/* the document's URL changed (a fragment's navigation, history's): location's parts again */
void sh_location_set(js_vm *vm, const char *url);

/* ---- fetch.c's ---- */
void script_fetch_setup(js_vm *vm);
jv script_fetch_call(js_vm *vm, uint32_t id, jv callee, jv thisv, uint32_t args, uint32_t argc, jv newt, int *handled);
jv script_fetch_get(js_vm *vm, uint32_t o, uint32_t atom, int *handled);
void script_fetch_task(js_vm *vm, uint32_t kind, uint32_t arg);
/* a request ended by its signal's abort: what waits for it rejected with the reason; whether something does wait */
void script_fetch_abort(js_vm *vm, uint32_t id, jv reason);
int script_fetch_waits(js_vm *vm, uint32_t id);

/* ---- cors.c's: what the units share of a request's rules (src/net/cors.c's, as a page sees them) ----
   the browser's own message on the console, an error; the lines for a resource that was not got
   (0 for none: net::ERR_FAILED), what the word Chromium has for what asked (fetch,
   XMLHttpRequest, script, CSS stylesheet, image, font): why it was refused, the network's, or
   both; whether a redirect came before a resource; a header given to a list of a guard (1 taken,
   0 left out, -1 a TypeError thrown: what the method's name); one a script may never set; one of
   another origin's response its page may read; the next of a head's lines */
enum { NL_REFUSAL = 1, NL_NETWORK = 2, NL_BOTH = 3 };
enum { HG_NONE, HG_IMMUTABLE, HG_REQUEST, HG_NO_CORS, HG_RESPONSE };
void script_console_error(js_vm *vm, const char *msg, size_t n);
void script_net_lines(js_vm *vm, uint32_t res, const char *what, uint32_t lines);
/* the network's line for a frame's document that an HTTP error brought, l's resource res, noted
   on the frame's console before its scripts run */
void script_status_note(js_vm *vm, const net_loader *l, uint32_t res);
int script_redirected(const net_loader *l, uint32_t res);
int script_header_guard(js_vm *vm, uint32_t guard, const char *name, size_t nn, const char *value, size_t vn, const char *what);
int script_forbidden_header(const char *name, size_t nn, const char *value, size_t vn);
int script_header_exposed(const net_loader *l, uint32_t res, const char *name, size_t nn);
int script_line_next(const char *head, size_t n, size_t *at, size_t *name, size_t *name_n, size_t *value, size_t *value_n);

/* ---- links.c's: the URLs of the document ----
   the document's base URL into out; the loader's record of the page told it, for the cascade, the
   layout and the frames (before each of them reads it); a base element x of the parse, with before
   of its scripts standing before it; the parse come to its script i; its script x run, the parts
   after it asked for again when the base changed; a classic script's base URL, url (its n bytes) or
   (n 0) the document's, kept for its import()s; and found (vm->import_base) */
void sh_base_url(js_vm *vm, char *out, size_t cap);
void script_base_sync(js_vm *vm);
void script_base_begin(js_vm *vm, uint32_t x, uint32_t before);
void script_base_reach(js_vm *vm, uint32_t i);
void script_base_moved(js_vm *vm, uint32_t x);
void script_base_keep(js_vm *vm, uint32_t script, const char *url, size_t n);
uint32_t script_import_base(js_vm *vm, uint32_t script);
/* an attribute of x that is a URL, as an absolute one: the empty string without it, its text when it is none */
jv script_link_attr(js_vm *vm, uint32_t x, const char *name);

/* ---- url.c's: a URLSearchParams's pairs, an array, from its member *first on: a name, its value, the next name */
uint32_t script_params_pairs(js_vm *vm, uint32_t o, uint32_t *first);
/* ---- pairs.c's: the interfaces that are lists of pairs: entries, keys, values and forEach, live (idl/pairs.pl) ----
   what a Headers and a FormData are asked for, their pairs in turn in an array: each counts its changes in the host's
   pairs_rev; and the members given to a Headers' prototype p, which is not the table's yet */
uint32_t script_headers_pairs(js_vm *vm, uint32_t o);
uint32_t script_formdata_pairs(js_vm *vm, uint32_t o);
void script_pairs_headers(js_vm *vm, uint32_t p);

/* ---- input.c's: events of the user's, focus, forms, navigation ---- */
/* focus moved to x (focus(): 1 when it moved), x blurred, the focused element (or body) */
int script_focus(js_vm *vm, uint32_t x);
/* elements.c's: a control's value as its interface has it, whatever a page put on the element itself (a library that watches
   a field defines a value of its own there); a script's text, a string, as the field x takes it: its line ends one kind in a
   textarea, none in an input */
jv script_field_value(js_vm *vm, uint32_t x);
uint32_t script_field_lines(js_vm *vm, uint32_t x, uint32_t s);
/* caret.c's: the field x has a caret; its caret after a script gave it another text; what a user's keys do to it: text typed
   (how many units of its text stay then, the selected ones gone), Backspace and Delete (way -1, 1), an arrow, Home or End (0
   for another key), all of it selected, the caret at its end */
int script_caret_has(const dom_document *d, uint32_t x);
void script_caret_given(js_vm *vm, uint32_t x);
void script_caret_type(js_vm *vm, uint32_t x, const char *t, size_t n);
uint32_t script_caret_rest(js_vm *vm, uint32_t x);
int script_caret_delete(js_vm *vm, uint32_t x, int way);
int script_caret_move(js_vm *vm, uint32_t x, const char *key, int shift);
void script_caret_all(js_vm *vm, uint32_t x);
void script_caret_end(js_vm *vm, uint32_t x);
void script_caret_task(js_vm *vm, uint32_t w);
void script_blur(js_vm *vm, uint32_t x);
uint32_t script_active(js_vm *vm);
/* the default action of a click at x that was not cancelled: a submit or reset button's
   form, a link's navigation */
void script_click_default(js_vm *vm, uint32_t x);
/* a navigation of the page (location's, a link's): the loader's GET of the URL, its record */
void script_navigate(js_vm *vm, uint32_t cause, const char *url, size_t n);
/* a click event a script's click() dispatches (trusted: a label's for a user's click); a
   copy of a click, its coordinates, detail and pointer, for a label's control */
jv script_click_event(js_vm *vm, uint32_t trusted);
jv script_click_copy(js_vm *vm, jv ev);
/* an element's form owner (its form attribute's form, or its nearest form), 0 when none */
uint32_t script_form_owner(const dom_document *d, uint32_t x);
/* hashchange at the window, for the URLs before and after; popstate, a history entry's state */
void script_hash_event(js_vm *vm, jv old, jv now);
void script_state_event(js_vm *vm, jv state);
/* the document copied, as a user's click began, before the first change since (a script's
   call or set, the host's own): called while the host's pt_armed is set */
void script_click_keep(js_vm *vm);
/* constraint validation (HTML 4.10.20): x is a listed element (button, fieldset, input,
   object, output, select, textarea); its ValidityState object (one an element, its flags
   read live); its validationMessage */
int script_listed(const dom_document *d, uint32_t x);
/* a beforeunload handler's return value: one but null or undefined cancels its event and,
   while its returnValue is empty, is it */
void script_unload_returned(js_vm *vm, jv ev, jv r);
/* a control's checkValidity() (report 0) or reportValidity() (1): its invalid event when it is
   a candidate that suffers, a report's focus; whether it is valid */
jv script_control_validity(js_vm *vm, uint32_t x, int report);
jv script_validity_object(js_vm *vm, uint32_t x);
jv script_validation_message(js_vm *vm, uint32_t x);
/* ---- observe.c's: MutationObserver ---- */
void script_observe_setup(js_vm *vm);
/* the DOM's log since it was last read made records for the observers it concerns */
void script_observe_flush(js_vm *vm);
/* the next change of a node's children begins a record of its own (observe.c) */
void script_observe_cut(js_vm *vm);
/* ---- custom.c's: custom elements and shadow trees ---- */
void script_custom_setup(js_vm *vm);
/* the reactions (lifecycle callbacks) to the DOM's changes since they were last read */
void script_custom_flush(js_vm *vm);
/* the definition of a name (its place plus one, 0 for none); the element its constructor makes */
uint32_t script_custom_def(js_vm *vm, const char *s, size_t n);
jv script_custom_create(js_vm *vm, uint32_t def);
/* a form-associated custom element (one its definition made), whether it is a candidate for constraint validation, its
   form owner's reset told to those it owns (formResetCallback); createElement(name, { is }) */
int script_custom_face(const struct js_host *h, uint32_t x);
int script_custom_will_validate(js_vm *vm, uint32_t x);
void script_custom_reset(js_vm *vm, uint32_t form);
jv script_custom_create_is(js_vm *vm, const char *name, size_t n, const char *is, size_t isn);
/* a shadow root's host (0: x is none); an event's next node on its path (a slotted node's
   slot, a shadow root's host when composed); a node retargeted against another */
uint32_t script_shadow_host(const dom_document *d, uint32_t x);
uint32_t script_event_parent(const dom_document *d, uint32_t x, uint32_t target, int composed);
uint32_t script_retarget(const dom_document *d, uint32_t a, uint32_t b);
/* the slots whose assigned nodes changed since they were last looked at, signalled (their slotchange
   queued for the observers' microtask); and the slotchange events fired there, after the observers' */
void script_slots_check(js_vm *vm);
void script_slots_fire(js_vm *vm);
/* ---- window.c's: history, storage, screen, matchMedia ---- */
void script_window_setup(js_vm *vm);
void script_walkers_setup(js_vm *vm);
void script_window_task(js_vm *vm, uint32_t kind, uint32_t arg);
/* localStorage written back to the profile's storage file, when it changed */
void script_storage_save(js_vm *vm);
/* a form's named property: the element it owns of that id or name (handled), else none */
jv script_form_named(js_vm *vm, uint32_t form, uint32_t atom, int *handled);
/* the input unit's host tasks: hashchange, a form's planned navigation */
void script_input_task(js_vm *vm, uint32_t kind, uint32_t arg);
/* ---- frames.c's: a page's frames, their windows and the membrane between their realms ----
   a message's dispatch (SH_TASK_MESSAGE) */
void script_frames_task(js_vm *vm, uint32_t kind, uint32_t arg);
/* ---- cssom.c's: the CSS Object Model (Phase 12al; src/css/cssom.h is its model) ----
   the host objects' kinds of a sheet, a rule, a list of rules (a sheet's or a rule's), a rule's
   style, a media list and a tree's list of sheets (an element's style, HK_STYLE, and a computed
   one, HK_COMPUTED, are the unit's too); an element's style; the scripts' changes to the sheets
   told the cascade (src/css/cssom.h's registry), before a cascade of the page: the view's, the
   parse's end, the page at rest */
enum { HK_SHEET = 64, HK_RULE, HK_RULES, HK_DECL, HK_MEDIA, HK_SHEETS };
jv script_cssom_inline_style(js_vm *vm, uint32_t x);
void script_cssom_sync(struct js_host *h);
/* x's part let go of, or asked for anew: the sheet it had is no longer its own */
void script_cssom_part(struct js_host *h, uint32_t x);
/* ---- nodes put in and copied by the units of the tree (script.c): one put in, 0 with the refusal thrown; a copy, the
   document doc's (0: x's own); a copy of another store's node; every child out; x and all in it scripts that never run */
int script_insert(js_vm *vm, uint32_t parent, uint32_t child, uint32_t before);
uint32_t script_copy(js_vm *vm, uint32_t x, int deep, uint32_t doc);
uint32_t script_import(dom_document *to, const dom_document *from, uint32_t x, int deep);
void script_empty(dom_document *d, uint32_t x);
void script_never(struct js_host *h, uint32_t x);
/* ---- documents.c's: the documents a script makes beside the page's ----
   a node just made given to the document doc (as doc's own), and it; the document whose tree x is in, through the shadow
   roots on the way (0: none); a document's head or body (0: none); its title read and set, its body set; whether it takes
   the node nw before before (0: at the end) or in old's place: 0 with the refusal thrown; a document's copy; and what the
   table's members answer for another document than the page's: 1 when they do, by the member's name, *v the answer */
uint32_t script_own(dom_document *d, uint32_t doc, uint32_t x);
uint32_t script_root_document(const dom_document *d, uint32_t x);
uint32_t script_document_part(const dom_document *d, uint32_t doc, int body);
jv script_document_title(js_vm *vm, uint32_t doc);
void script_document_set_title(js_vm *vm, uint32_t doc, jv v);
void script_document_set_body(js_vm *vm, uint32_t doc, jv v);
uint32_t script_document_copy(js_vm *vm, uint32_t x, int deep);
int script_document_get(js_vm *vm, uint32_t row, uint32_t o, jv *v);
int script_document_set(js_vm *vm, uint32_t row, uint32_t o, jv v);
int script_document_call(js_vm *vm, uint32_t row, uint32_t o, uint32_t args, uint32_t argc, jv *v);
/* an index argument, as Web IDL's unsigned long: 0 when it threw */
int sh_index_arg(js_vm *vm, jv v, uint32_t *i);
/* ---- names.c's: an attribute set by its namespace and qualified name, taken by its local name, with what follows from
   it; its namespace's URL ---- */
int script_attr_put(js_vm *vm, uint32_t x, uint32_t ns, const char *url, size_t un, const char *q, size_t qn, const char *v, size_t vn);
void script_attr_take(js_vm *vm, uint32_t x, uint32_t ns, const char *url, size_t un, const char *local, size_t ln);
jv script_attr_ns_url(js_vm *vm, uint32_t ns, uint32_t url);
/* ---- attrs.c's: an Attr's members as a node; whether two are equal ---- */
jv script_attr_node_get(js_vm *vm, uint32_t m, uint32_t o);
void script_attr_node_set(js_vm *vm, uint32_t m, uint32_t o, jv v);
jv script_attr_node_call(js_vm *vm, uint32_t m, uint32_t o, uint32_t args, uint32_t argc);
int script_attr_equal(js_vm *vm, uint32_t o, jv v);
/* the element an Attr is of (0: nobody's), and its place among that one's attributes */
uint32_t script_attr_of(js_vm *vm, uint32_t o, uint32_t *place);
/* ---- parts.c's: the parts a page's elements ask for while it lives, and their load and error events ----
   the parse's scripts about to run; after a checkpoint, what the DOM's changes since the last look ask for,
   fetched; one of their events (SH_TASK_PART); those the window's load waits for */
void script_parts_begin(js_vm *vm);
void script_parts_look(js_vm *vm);
void script_part_task(js_vm *vm, uint32_t i);
void script_parts_load(js_vm *vm);
/* ---- sight.c's: ResizeObserver and IntersectionObserver ----
   at a checkpoint, while anything is observed: a frame asked for when the layout may have changed; its look (arg 0) and the
   intersection observers' calls after it (1). The bounding rect of an element (script.c) ---- */
void script_sight_look(js_vm *vm);
void script_sight_task(js_vm *vm, uint32_t arg);
void script_bounding(js_vm *vm, uint32_t x, double *out);

#endif
