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
enum { HK_NODE = 1, HK_CLASSLIST, HK_STYLE, HK_DATASET, HK_EVENT, HK_LIST, HK_COMPUTED, HK_RESPONSE, HK_REQUEST, HK_HEADERS,
       HK_XHR, HK_FORMDATA, HK_OBSERVER, HK_STORAGE, HK_MQL, HK_VALIDITY, HK_INTERNALS, HK_WINDOW_NAMES };
/* its prototypes, in the host's protos */
enum { HP_NODE, HP_ELEMENT, HP_CHARDATA, HP_DOCUMENT, HP_CLASSLIST, HP_STYLE, HP_DATASET, HP_EVENT, HP_NODELIST,
       HP_HTMLCOLLECTION, HP_DOMRECT, HP_RECTLIST, HP_RESPONSE, HP_REQUEST, HP_HEADERS, HP_XHR, HP_PROGRESS, HP_UIEVENT,
       HP_MOUSEEVENT, HP_POINTEREVENT, HP_KEYBOARDEVENT, HP_FOCUSEVENT, HP_INPUTEVENT, HP_SUBMITEVENT, HP_FORMDATAEVENT,
       HP_POPSTATEEVENT, HP_HASHCHANGEEVENT, HP_BEFOREUNLOADEVENT, HP_FORMDATA, HP_MUTATIONOBSERVER, HP_MUTATIONRECORD, HP_SHADOWROOT,
       HP_STORAGE, HP_STORAGEEVENT, HP_MEDIAQUERYLIST, HP_VALIDITYSTATE, HP_INTERNALS, HP_CUSTOMSTATESET, HP_N };

/* the natives' numbers: script.c's from JS_HOST_NATIVES (1000), fetch.c's from SH_FETCH_FIRST,
   input.c's from SH_INPUT_FIRST, observe.c's from SH_OBSERVE_FIRST, custom.c's from
   SH_CUSTOM_FIRST, window.c's from SH_WINDOW_FIRST. A
   literal: in an included header an object-like macro in a declaration is not expanded,
   and the declarations after an enum that used one are not registered (a toolchain
   finding) */
enum { SH_FETCH_FIRST = 1400, SH_FETCH_END = 1500, SH_INPUT_FIRST = 1500, SH_INPUT_END = 1600, SH_OBSERVE_FIRST = 1600, SH_OBSERVE_END = 1700,
       SH_CUSTOM_FIRST = 1700, SH_CUSTOM_END = 1800, SH_WINDOW_FIRST = 1800, SH_WINDOW_END = 1900, SH_FRAMES_FIRST = 1900, SH_FRAMES_END = 2000 };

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
#define EV_LAZYOFFSET 1024u /* ... whose offsets (offsetX, offsetY) are found when first read */

/* an event's target that is no node and not the window: an object of the engine's (an
   XMLHttpRequest), its index with this bit */
#define SH_OBJECT_TARGET 0x80000000u
/* a timer's record mark for a host task (a network response, an inserted script run),
   which is no page's timer */
#define SH_TASK_REC 0xFFFFFFFDu
/* the host's tasks */
enum { SH_TASK_FETCH = 1, SH_TASK_XHR, SH_TASK_BODY, SH_TASK_NOTE, SH_TASK_SCRIPT, SH_TASK_HASH, SH_TASK_NAV, SH_TASK_TRAVERSE,
       SH_TASK_MESSAGE };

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
/* what an event's target is of an object: a node's number, JS_WINDOW, or SH_OBJECT_TARGET and the object's; the
   function of an event handler attribute (type its event's atom, key the private key it is kept under), and given one */
uint32_t sh_target_of(js_vm *vm, uint32_t o);
jv script_handler_get(js_vm *vm, uint32_t o, uint32_t type, uint32_t key);
void script_handler_set(js_vm *vm, uint32_t o, uint32_t type, uint32_t key, jv v);
/* the end of a call that may have changed the page: its changes made records, the custom elements' reactions to them
   run, the slots whose nodes changed signalled (src/script/idl.c calls it); a native of the numbers above, called */
void script_after_call(js_vm *vm);
jv script_host_call(js_vm *vm, uint32_t id, jv callee, jv thisv, uint32_t args, uint32_t argc, jv newt, int *handled);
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
int script_fetch_set(js_vm *vm, uint32_t o, uint32_t atom, jv v, int *handled);
void script_fetch_task(js_vm *vm, uint32_t kind, uint32_t arg);
/* HTTP's reason phrase for a status, into out */
void script_reason(uint32_t status, char *out, size_t cap);

/* ---- input.c's: events of the user's, focus, forms, navigation ---- */
void script_input_setup(js_vm *vm);
jv script_input_call(js_vm *vm, uint32_t id, jv callee, jv thisv, uint32_t args, uint32_t argc, int *handled);
jv script_input_get(js_vm *vm, uint32_t o, uint32_t atom, int *handled);
/* focus moved to x (focus(): 1 when it moved), x blurred, the focused element (or body) */
int script_focus(js_vm *vm, uint32_t x);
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
/* a user's mouse event's coordinate (EV_LAZYPOINT) or offset (EV_LAZYOFFSET), its point or
   its offsets found now: handled when the name is one of them */
jv script_event_point(js_vm *vm, uint32_t ev, uint32_t atom, int *handled);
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
jv script_observe_call(js_vm *vm, uint32_t id, jv callee, jv thisv, uint32_t args, uint32_t argc, int *handled);
/* the DOM's log since it was last read made records for the observers it concerns */
void script_observe_flush(js_vm *vm);
/* ---- custom.c's: custom elements and shadow trees ---- */
void script_custom_setup(js_vm *vm);
jv script_custom_call(js_vm *vm, uint32_t id, jv callee, jv thisv, uint32_t args, uint32_t argc, int *handled);
/* the reactions (lifecycle callbacks) to the DOM's changes since they were last read */
void script_custom_flush(js_vm *vm);
/* the definition of a name (its place plus one, 0 for none); the element its constructor makes */
uint32_t script_custom_def(js_vm *vm, const char *s, size_t n);
jv script_custom_create(js_vm *vm, uint32_t def);
/* an HTML element's wrapper's prototype, its interface's (HTMLButtonElement ...: 0 for
   Element's own, before the interfaces are made); a form-associated custom element (one
   its definition made), whether it is a candidate for constraint validation, its form
   owner's reset told to those it owns (formResetCallback); createElement(name, { is }) */
uint32_t script_iface_proto(js_vm *vm, uint32_t x);
/* the global's prototype's property (kind 0): an HTML element interface's name, the
   interfaces made then (src/script/custom.c) */
jv script_custom_iface_get(js_vm *vm, uint32_t atom, int *handled);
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
jv script_window_call(js_vm *vm, uint32_t id, jv callee, jv thisv, uint32_t args, uint32_t argc, int *handled);
void script_window_task(js_vm *vm, uint32_t kind, uint32_t arg);
/* a Storage object's keys as its properties */
jv script_storage_named(js_vm *vm, uint32_t o, uint32_t atom, int *handled);
int script_storage_set(js_vm *vm, uint32_t o, uint32_t atom, jv v, int *handled);
/* localStorage written back to the profile's storage file, when it changed */
void script_storage_save(js_vm *vm);
/* a form's named property: the element it owns of that id or name (handled), else none */
jv script_form_named(js_vm *vm, uint32_t form, uint32_t atom, int *handled);
/* the input unit's host tasks: hashchange, a form's planned navigation */
void script_input_task(js_vm *vm, uint32_t kind, uint32_t arg);
/* ---- frames.c's: a page's frames, their windows and the membrane between their realms ----
   the window's frame properties (parent, top, frames, length, frameElement, name, postMessage,
   its frames by index and by name), made once the page has frames; its natives (the
   proxies' traps, postMessage); an iframe element's contentWindow and contentDocument, and
   the window's own frame properties read (handled when the name is one); a message's
   dispatch (SH_TASK_MESSAGE) */
void script_frames_setup(js_vm *vm);
jv script_frames_call(js_vm *vm, uint32_t id, jv callee, jv thisv, uint32_t args, uint32_t argc, jv newt, int *handled);
jv script_frames_get(js_vm *vm, uint32_t x, uint32_t atom, int *handled);
void script_frames_task(js_vm *vm, uint32_t kind, uint32_t arg);
/* ---- cssom.c's: the CSS Object Model (Phase 12al; src/css/cssom.h is its model) ----
   the host objects' kinds of a sheet, a rule, a list of rules (a sheet's or a rule's), a rule's
   style, a media list and a tree's list of sheets (an element's style, HK_STYLE, is the unit's
   too); its natives' numbers. Its setup (after custom.c's: ShadowRoot's prototype is made); a
   native of it; a property read and set on one of its objects or an element's style (handled
   when the unit answers); an element's style's setProperty, getPropertyValue and
   removeProperty (which 0, 1, 2), for script.c's natives of CSSStyleDeclaration; the
   scripts' changes to the sheets told the cascade (src/css/cssom.h's registry), before a
   cascade of the page: the view's, the parse's end, the page at rest */
enum { HK_SHEET = 64, HK_RULE, HK_RULES, HK_DECL, HK_MEDIA, HK_SHEETS };
enum { SH_CSSOM_FIRST = 2000, SH_CSSOM_END = 2300 };
void script_cssom_setup(js_vm *vm);
jv script_cssom_call(js_vm *vm, uint32_t id, jv callee, jv thisv, uint32_t args, uint32_t argc, int *handled);
jv script_cssom_get(js_vm *vm, uint32_t o, uint32_t atom, int *handled);
int script_cssom_set(js_vm *vm, uint32_t o, uint32_t atom, jv v, int *handled);
jv script_cssom_style(js_vm *vm, int which, jv thisv, uint32_t args, uint32_t argc);
jv script_cssom_inline_style(js_vm *vm, uint32_t x);
void script_cssom_sync(struct js_host *h);

#endif
