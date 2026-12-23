/* src/script/script.h -- the script module's own API (contracts/script.pl has its
   records and facts): a page's scripts run, a click dispatched, the page come to rest.
   Include it after amb_interface(dom), amb_interface(net), amb_interface(script),
   <vector.pl> and src/js/js.h.

   The engine reaches the page through vm->host. A command declares the page's stores,
   then a js_host beside them, and points the host at each store: the safe part
   stores a borrow only where it can follow it, so the host is filled where the stores
   are declared (SCRIPT_HOST), never inside a function given them. The host also holds
   what the page's scripts keep beside the engine's heap (its live collections' caches,
   the versions they are read at): vectors, dropped with it at its scope's end.

   THE COLLECTOR'S ROOTS. The engine's collector runs for a page between its tasks
   (src/js/gc.c), and asks the host for every engine value it holds (vm->host_roots):
   each unit names its own (script.c's sh_roots, then fetch.c's, input.c's, observe.c's,
   custom.c's and window.c's script_*_roots; view.c holds none). Each field below says
   what it is: a ROOT (an engine object or value, which the roots give while the host
   may use it), a NODE (a DOM node's number, with its generation where one is kept), a
   span of TEXT (an offset and a length in one of the host's texts), a RECORD (the
   runtime's, the loader's, a place in one of the host's lists), or a number. An atom
   (a string's id) is no root of the host's: the engine keeps every atom.

   A header's struct with a vector<T> member is lowered only where the header includes
   <vector.pl> itself and declares T (toolchain finding): so both are here. */
#ifndef AMB_SCRIPT_H
#define AMB_SCRIPT_H
#include <vector.pl>
#include "../css/cssom.h"
#include "../layout/text.h"

/* a live collection (DOM 4.2.10): what it holds under its root, and a cache of its
   length and of the last item read, valid at the versions of the DOM it was read at */
typedef struct sh_list {
    uint32_t root, gen, kind, obj;   /* its root, a NODE, and that node's generation; its kind (src/script/script.c); its
                                        object, a ROOT */
    uint32_t koff, klen, lower, given;   /* a by-tag, by-class or by-name key: its TEXT in the host's keys; by tag, the
                                            DOM's names of it lower-cased (HTML elements') and as given (foreign ones') */
    uint64_t tree, attrs;            /* the versions of the DOM it was read at */
    uint32_t n, ci, cn, spare;       /* its length (~0: unknown), the last item read and its NODE */
} sh_list;

/* the view a script reads (getComputedStyle, getBoundingClientRect ...): what a cascade
   and a layout run when a script asked made, kept until the DOM changes
   (src/script/view.c); none of it a root. A box: its element, a NODE, its kind, its
   content box in page px, its margins, borders and paddings (top, right, bottom, left) */
typedef struct sh_vbox { uint32_t node, kind; double x, y, w, h, m[4], b[4], p[4]; } sh_vbox;
/* a fragment of a line: its NODE (a text, an atomic or an inline element), its line */
typedef struct sh_vfrag { uint32_t node, line; double x, y, w, h; } sh_vfrag;
/* a part an element asked for, come or not (src/script/parts.c): the element and its generation, ok 1 when it came,
   the loader's record of a sheet or an image, done 1 once its load or error is fired */
typedef struct sh_part_event { uint32_t x, gen, ok, r, done; } sh_part_event;
/* an attribute that a script has as a node (src/script/attrs.c): the element it is of (0: nobody's) and its generation,
   its namespace, its qualified name and another namespace's URL, atoms of the document's names */
typedef struct sh_attr_node { uint32_t elem, gen, ns, name, url; } sh_attr_node;
/* a computed value of a style: its property (the CSS module's), unit and number, how it
   came (declared, inherited, initial), its TEXT in the view's own; a style's values are a
   run ended by one of prop ~0 */
typedef struct sh_vval { uint32_t prop, unit, how, spare; double num; uint32_t off, len; } sh_vval;

/* the network a script reaches (src/script/fetch.c). A request: fetch()'s, an
   XMLHttpRequest's, a Request object's (not sent), a body's read; its object, a ROOT while
   the host may use it (fetch's promise and a read's until the task that settles it, then
   0; the XMLHttpRequest, which its events are fired at; 0 for a Request, whose object
   holds the request's place), the loader's RECORD of it, XHR's readyState; the response's
   status, the request's mode and whether it waits (a synchronous XHR), its flags (a
   read's: its method's native number); its method, URL, header lines and body, TEXT in
   the host's network text; XHR's responseType, its Response (a RECORD of resps), its
   RECORD in the runtime, how it ended; its credentials, redirect and cache modes; the
   AbortSignal that ends it (a ROOT while it waits), an XMLHttpRequest's timeout (ms); when
   it was sent, by the page's clock, and the ms until its answer began and until all of it
   had come */
typedef struct sh_req {
    uint32_t kind, obj, resource, state;
    uint32_t status, mode, sync, flags;
    uint32_t moff, mlen, uoff, ulen;
    uint32_t hoff, hlen, boff, blen;
    uint32_t rtype, resp, rec, outcome;
    uint32_t cred, redirect, cache, signal;
    uint32_t timeout, head, took, spare;
    double sent;
} sh_req;
/* a Response: its status, its type (basic, cors, opaque, default, error, opaqueredirect),
   whether it was redirected and its body read; its URL, body, content type and status text,
   TEXT in the network text; the loader's RECORD its header lines are of (0: a script's own);
   whether its body is null, the ms its request took, when that was sent. Its Headers object is
   its own object's x */
typedef struct sh_resp {
    uint32_t status, type, redirected, used;
    uint32_t uoff, ulen, boff, blen;
    uint32_t toff, tlen, soff, slen;
    uint32_t resource, nobody, took, spare;
    double sent;
} sh_resp;
/* a header of a Headers object's list: the next of it (its place in hdrs plus one, 0 for
   none), its name as it was given and its value, TEXT in the network text, a byte a
   character; whether it is live */
typedef struct sh_hdr { uint32_t next, noff, nlen, voff, vlen, live; } sh_hdr;
/* a script waiting to run (HTML 4.12.1.1): an external one a script inserted, or one the
   parse found async; its element, a NODE, and that node's generation, the loader's RECORD
   of its src, how it came (script_insertion), whether it has run */
typedef struct sh_pend { uint32_t node, gen, resource, how, done, spare; } sh_pend;
/* a FormData's entry (src/script/input.c): its owner, the FormData object, a ROOT while the
   entry is live (kept by its index, as a header is); its name and value, TEXT in the
   network text; its control, a NODE (0 for one a script appended); whether it is live */
typedef struct sh_fd { uint32_t owner, noff, nlen, voff, vlen, control, live, spare; } sh_fd;
/* MutationObserver (src/script/observe.c). An observer: its object and its callback,
   ROOTs; the run that made it and its record in the runtime, RECORDs */
typedef struct sh_mo { uint32_t obj, fn, run, rec; } sh_mo;
/* an observer's registration at a node: its observer (a RECORD: its place in mos plus
   one), the NODE and that node's generation, its options' bits, its attributeFilter's
   names, TEXT in the host's filter text; transient: one a removal gave the node, from the
   registration source (a RECORD: its place plus one); whether it is live. No root */
typedef struct sh_mreg { uint32_t mo, node, gen, opts, foff, flen, transient, source, live, spare; } sh_mreg;
/* an element an IntersectionObserver or a ResizeObserver observes (src/script/sight.c): the observer (an OBJECT, a root
   while it is live) and its number among them, the NODE and its generation, the run that asked for it; whether it is of
   its size, and of which box; whether it is live, whether a frame found it changed; how many of its thresholds it had
   passed at the last look (-1: none taken) and whether it was visible, its entries not told yet (an array, a root; 0
   none); its box's size as last told */
typedef struct sh_sight { uint32_t obs, serial, node, gen, run, resize, box, live, due, visible, told; int at; double w, h; } sh_sight;
/* a record waiting in its observer's queue: its observer (a RECORD, as a registration's),
   its type, its target and siblings, NODEs each with its generation, its attribute's name
   (the DOM's name, no atom) and namespace, its old value (had: one is given; a span of
   the DOM's text), its nodes (a span of the host's mnodes: NODE and generation pairs, a
   removed one's bit 31 set); whether it is live. No root */
typedef struct sh_mrec {
    uint32_t mo, type, target, tgen, prev, pgen, next, ngen;
    uint32_t name, ns, had, noff, nlen, live;
    amb_span old;
} sh_mrec;
/* a custom element definition (src/script/custom.c): its constructor and prototype, ROOTs;
   the run that defined it and its record in the runtime, RECORDs; its lifecycle callbacks,
   ROOTs (0: none); its name and its observed attributes (each ended by a zero byte), TEXT
   in the host's custom text; the local name a customized built-in one extends (TEXT, empty
   for an autonomous one); whether it is form-associated, and its form callbacks, ROOTs */
typedef struct sh_cdef {
    uint32_t ctor, proto, run, rec, connected, disconnected, adopted, attr_changed;
    uint32_t noff, nlen, ooff, olen;
    uint32_t loff, llen, face, f_assoc, f_reset, f_disabled, f_restore, spare;
} sh_cdef;
/* an element's custom element state: the NODE and its generation, its definition (a
   RECORD: its place plus one), its state, whether it was told it is connected; its
   ElementInternals, a ROOT (0: none attached); its is value as createElement or its
   constructor gave it (TEXT in the host's custom text; none: its is attribute's); the form
   owner a form-associated one was last told of (a NODE, plus one: 0 never told) and the
   disabled state (plus one) */
typedef struct sh_cel { uint32_t node, gen, def, state, conn, internals, isoff, islen, ftold, dtold; } sh_cel;
/* where the text of the parser's script x, or its handlers', begins in its document (a NODE and its generation; a line and
   a column from 1). No root */
typedef struct sh_place { uint32_t node, gen, line, col; } sh_place;
/* a session history entry (src/script/window.c): its URL, TEXT in the host's history text,
   whether it is the page's document's (the blank entry is not), its state, a ROOT */
typedef struct sh_hent { uint32_t uoff, ulen, doc, spare; jv state; } sh_hent;
/* a stored item: its area (1 local, 2 session), origin, key and value, TEXT in the storage
   text, whether it is live. No root */
typedef struct sh_item { uint32_t area, ooff, olen, koff, klen, voff, vlen, live; } sh_item;
/* an import map's entry (HTML 8.1.5.3): its scope's URL (none for the top level), a
   specifier key (a URL or a bare name) and the address it maps to (has 0: null), each
   TEXT in the host's imtext. No root */
typedef struct sh_imap { uint32_t soff, slen, koff, klen, voff, vlen, has, spare; } sh_imap;
/* the changes of one call grouped as a record is, while the log is read (an observers'
   flush's own: NODEs, the DOM's names and text, no root) */
typedef struct sh_mgroup {
    uint32_t type, target, prev, pgen, next, ngen, name, ns;
    uint32_t had, order, nadd, nrem;
    amb_span old;
} sh_mgroup;

/* an event listener (src/script/events.c): its target (a NODE, JS_WINDOW, or SH_OBJECT_TARGET and an object's number), its
   event type, an ATOM, its callback, an object's number: a ROOT on a node or the window, its target's to hold otherwise; its
   options (SL_*); its group, its neighbours there, the next of its hash's chain or of the free places; its number, no
   other's; the run that added it and its record in the runtime, RECORDs */
typedef struct sh_lsn { uint32_t target, type, fn, flags, group, next, prev, hnext, serial, run, rec, spare; } sh_lsn;
/* the listeners of a target and a type: the first, the last, the handler among them (0: none); the next of its hash's chain
   or of the free places */
typedef struct sh_lgroup { uint32_t target, type, first, last, handler, hnext; } sh_lgroup;
/* a dispatch under way: its event, a ROOT; its path (a span of the host's steps), the step it is at, its phase; the field
   that keeps the event's related target, set anew at each step (0: none, or no shadow tree) */
typedef struct sh_disp { uint32_t ev, base, n, at, phase, related; } sh_disp;
/* a step of an event's path: whose listeners, the target and the related target as they are seen there (each as a
   listener's target, an object a ROOT); its flags (SP_*) */
typedef struct sh_step { uint32_t at, target, related, flags; } sh_step;
/* what an AbortSignal's abort does (src/script/abort.c): the signal's object and the kind of the record (AB_*); its
   neighbours in the signal's list, or the next free place; the listener's place and number, the request's RECORD, the
   other signal's object; the listener's target, type, callback and options */
typedef struct sh_algo { uint32_t sig, kind, prev, next, a, b, target, type, fn, flags; } sh_algo;

/* the page's scripts, each <script> in document order (its text, or its src as the
   loader fetched it), then DOMContentLoaded and load, then its timers as far as horizon
   ms of virtual time: the number of scripts run. A page without scripts makes no VM. */
uint32_t script_run_page(js_vm *vm, double horizon);
/* a click at the element of index x, as a user's: the listeners on its path, the
   checkbox's or radio's change, a label's control; then the timers it set, as far as
   horizon ms past now. 0 when x is no element */
int script_click(js_vm *vm, uint32_t x, double horizon);
/* the first element, in document order, that matches the selector list: its index, or 0 */
uint32_t script_select(const dom_document *d, const char *sel, size_t n);
/* the page come to rest, before its snapshot: each timer's state recorded, and the
   nodes no tree holds any more destroyed (a wrapper of one is stale from then on) */
void script_settle(js_vm *vm);
/* a user's action at the page after its scripts (src/script/input.c): a click at the
   element x, a double click, focus given it, text typed into it (clicked first), a key
   pressed (text: its name, Enter, Tab, Shift+A ...), or none, time passing alone; then the
   timers they set, as far as horizon ms past now. 0 when there is no such element, or the
   page navigated away */
enum { SCRIPT_ACT_CLICK = 1, SCRIPT_ACT_DBLCLICK, SCRIPT_ACT_FOCUS, SCRIPT_ACT_TYPE, SCRIPT_ACT_KEY, SCRIPT_ACT_WAIT };
int script_action(js_vm *vm, uint32_t kind, uint32_t x, const char *text, size_t n, double horizon);
/* the encoding the document was decoded with, by its name (the parser's record): its
   forms submit in it, document.characterSet names it. Unset, UTF-8 */
void script_charset(js_vm *vm, const char *name, size_t n);
/* the document just parsed: where its scripts and its handlers stand in its text (src/html/place.c), kept for the
   places in their errors' stacks */
void script_places(js_vm *vm);

/* ---- a page with frames (Phase 12u: src/script/frames.c; src/shell/frame.c makes them) ----
   Each document of a page has its own VM, its realm and window: the top level's is frame
   0, its frames' 1 .. in the order they were made. A frame's VM reaches another's through
   the table every document's host shares (struct sh_frames, below), and one realm's
   object is seen in another through a proxy of the engine's whose traps run in the VM that
   owns it (a membrane: the window, its document and their objects, each kept the same
   object for each look at it); a document of another origin offers only what HTML's
   cross-origin objects offer, else a SecurityError as Chromium's. */
struct sh_frames;
/* the page's scripts in two parts: the parse's (its scripts, the deferred ones,
   DOMContentLoaded at the document, the async ones), then the document complete, load at
   the window and its timers as far as horizon (none for a horizon below 0, as a frame's
   load is, whose timers run with the page's). script_run_page runs both. The parse's: the
   scripts run */
uint32_t script_run_parse(js_vm *vm);
void script_run_load(js_vm *vm, double horizon);
/* load fired at the iframe element x of the VM's document (its frame loaded) */
void script_frame_loaded(js_vm *vm, uint32_t x);
/* the timers and tasks of every frame's VM, one event loop in virtual time, as far as
   horizon ms past the latest now; then each VM's timers recorded */
void script_frames_run(struct sh_frames *fr, double horizon);
/* each frame's console in the page's order: frame k's console record c's place (0: none) */
uint32_t script_console_order(const js_vm *vm, uint32_t c);
/* the VM's timers recorded as the page comes to rest */
void script_timers_record(js_vm *vm);
/* a console message of the page's own (Chromium's, not a script's: a sandbox's refusal to
   run scripts) at the level given, in the page's order */
void script_console_note(js_vm *vm, uint32_t level, const char *text);
/* where localStorage is kept: the profile's storage file (unset: for the run only) */
void script_storage_file(js_vm *vm, const char *path);

/* the host: a command's, beside its stores. Declared after the prototypes above: a
   prototype after a vector<T> in a header is not registered (PLAN.md's toolchain
   findings), so the struct with its vectors comes last */
/* the host's prototypes are numbered by the script module (src/script/script.c). An
   enum, not a #define: an included header's array member sized by an object-like
   macro is laid out with no size (toolchain finding) */
enum { SCRIPT_PROTOS = 64 };

/* the frames of a page: every document's VM by its frame number (0 the top level's: each
   set where the page's stores are declared, src/shell/frame.h); and of each its parent's
   number, its iframe element there (a NODE of the parent's document, and its generation),
   its state (SH_FRAME_*), its origin's key (one key one origin, an opaque origin a key of
   its own; 0 none: an error page's) and its serialization ("null" for an opaque one), its
   sandbox's flags (SH_SANDBOX_*) and its window's name (its iframe's name attribute); the
   frames made, the page's console order so far, and the reader's settings a cascade a
   script forces in a frame reads (its viewport its host's). Enums, not #defines, size the
   arrays (a toolchain finding) */
enum { SCRIPT_FRAMES = 32, SCRIPT_DOCS = 33 };
enum { SH_FRAME_NONE, SH_FRAME_BLANK, SH_FRAME_LOADED, SH_FRAME_FAILED };
enum { SH_SANDBOX = 1, SH_SANDBOX_SCRIPTS = 2, SH_SANDBOX_SAME_ORIGIN = 4 };
typedef struct sh_frame {
    uint32_t parent, iframe, iframe_gen, state, origin, sandbox;
    char origin_text[192];
    char name[64];
} sh_frame;
typedef struct sh_frames {
    js_vm *vm[SCRIPT_DOCS];
    sh_frame f[SCRIPT_DOCS];
    uint32_t n, seq, depth, spare;
    double epoch;                 /* the wall clock where the page's time is 0 (js.h), once one of its VMs is ready */
    double font_size;
    int dark, reduced;
} sh_frames;

/* a classic script's base URL: its number, its place in the host's sbtext */
typedef struct sh_sbase { uint32_t script, off, len; } sh_sbase;
struct js_host {
    dom_document *d;
    net_loader *nt;
    script_runtime *rt;
    uint32_t page;            /* the page's resource, a RECORD in the loader (its URL resolves a script's src) */
    uint32_t ready;           /* the VM made and the page's globals defined */
    uint32_t phase;           /* what runs now: a script, a listener, a timer (script_phase) */
    uint32_t nscripts;        /* the scripts run so far: each one's number */
    uint32_t protos[SCRIPT_PROTOS];   /* the host objects' prototypes, by kind: ROOTs */
    /* the interfaces (src/script/idl.c), by their numbers: each one's prototype and its interface object (0: not made
       yet), and the pairs of functions the instances' own accessors share, ROOTs; the atoms of the table's names
       (0: not yet), the interface of each element's name (two a name of the DOM's:
       HTML's, SVG's); the first private key of the values the units keep on their objects, the member that
       runs now (its native's number, for its errors' words; and a named property's key, its object's interface, while
       one is written); the
       names of an object whose keys are asked for that come after its shape's (atoms) */
    vector<uint32_t> idl_protos, idl_ctors, idl_pairs, idl_names, idl_tags, idl_left;
    uint32_t idl_keys, idl_now, idl_put_key, idl_put_iface;
    /* the DOM's versions, as its mutation log says them: the tree's moves with each node
       inserted or removed, the attributes' with each attribute set or removed; the log
       is read from log_pos on */
    uint64_t tree_ver, attr_ver;
    size_t log_pos;
    vector<sh_list> lists;            /* the live collections */
    vector<char> keys;                /* their keys' text */
    /* event targets (src/script/events.c): their listeners and the listeners' groups (each store's first nobody's), the
       hashes' chains, how many there are of each, the free places, the last listener's number; the listeners a step is
       about to call (pairs: its place, its number), the dispatches under way, the innermost last, and their paths; the
       window's event (an object's number, its dispatch's ROOT; 0: none); the type the last record was of (an ATOM) and
       its TEXT in the runtime; the atoms the unit asks for */
    vector<sh_lsn> lsn;
    vector<sh_lgroup> lgrp;
    vector<uint32_t> lhash, ghash, calls;
    vector<sh_disp> disp;
    vector<sh_step> steps;
    uint32_t lsn_n, lgrp_n, lsn_free, lgrp_free, lsn_serial, ev_now, ev_type, ev_spare;
    amb_span ev_text;
    uint32_t ev_atoms[16];
    /* AbortSignals (src/script/abort.c): what their aborts do (the first record nobody's), the free places; the signals
       being aborted now, ROOTs */
    vector<sh_algo> algos;
    vector<uint32_t> aborting;
    uint32_t algo_free, abort_spare;
    /* the view (src/script/view.c): the viewport, the DOM's revision it was made at (0:
       never), how many times a script's read made it anew; a NODE's style (its first value
       in vvals, plus 1) and box (in vboxes, plus 1), 0 for none. No root */
    double view_w, view_h;
    uint64_t view_rev;
    uint32_t view_runs, view_ok;
    vector<uint32_t> vstyle;
    vector<sh_vval> vvals;
    vector<char> vtext;
    vector<uint32_t> vbox;
    vector<sh_vbox> vboxes;
    vector<sh_vfrag> vfrags;
    /* the page's text as it is rendered (src/layout/text.c), made with each view once a script has asked for one
       (view_text): innerText's */
    uint32_t view_text;
    page_text ptext;
    /* the network (src/script/fetch.c): requests, responses, headers, their text; the
       native function that runs the host's tasks from the timers' queue, a ROOT */
    vector<sh_req> reqs;
    vector<sh_resp> resps;
    vector<sh_hdr> hdrs;
    vector<char> ntext;
    uint32_t task_fn;
    /* the scripts (src/script/script.c): each script element's "already started" (its
       generation plus one, by NODE); the scripts waiting to run, and those written to run
       after their writer (NODE and loader RECORD pairs); document.write's text so far, its
       script and the NODEs it made there; the script running (document.currentScript, a
       NODE); whether the parse's scripts run (an insertion point), how deep external
       scripts run, whether the document is open. No root */
    vector<uint32_t> started;
    vector<sh_place> places;          /* the parser's scripts' and handlers', by NODE */
    vector<sh_pend> pending;
    vector<uint32_t> wpend;
    vector<char> wtext;
    vector<uint32_t> wnodes;
    uint32_t wscript, cur_script, parsing, ext_run, opened;
    /* the user (src/script/input.c): the focused element, a NODE, and its generation, and
       its value when it took focus (for its change event, TEXT); the pointer: whether it is
       on the page, where, the element under it (a NODE); the click event a user's click
       dispatches, a ROOT; FormData's entries; whether the page navigated away (its event
       loop stopped); the form whose entry list is being constructed (a NODE); the
       navigation planned (a form's, its task to come: the runtime's RECORD) and its
       request's URL, body and type (TEXT); whether beforeunload is being fired; the
       document's encoding (its number plus one: 0 is UTF-8); the element a click is at
       while its events' point is left to be found when read (a NODE); the name form's
       name in the document's names, once one has had it, and how many names the document
       had when it was last looked for; whether a user's gesture (a click, a key) has
       activated the page (HTML's sticky activation, which beforeunload's question needs) */
    uint32_t focus, focus_gen, mouse_in, hover, navigated, building, nav_planned, unloading, pt_lazy, form_nm, names_seen, activated;
    int charset, sight_at;
    vector<char> nav_url, nav_body, nav_ctype;
    /* the MutationObservers, their registrations (how many live), their records' queues
       and NODEs, the filters' names (TEXT); how far the DOM's log was read, whether the
       observers' microtask is queued, its function, a ROOT */
    vector<sh_mo> mos;
    vector<sh_mreg> mregs;
    vector<sh_mrec> mrecs;
    vector<uint32_t> mnodes;
    vector<char> mfilter;
    uint32_t mreg_live, mo_pos, mo_queued, mo_fn;
    /* the page is a session's, whose scripts run again: what they keep outside its tree stays (src/script/keep.c) */
    uint32_t stays;
    /* where in the DOM's log a record of children begins though the change before could be told with it */
    vector<uint32_t> mcuts;
    /* what is observed of the layout (src/script/sight.c), in the order it was asked for, and how many live; the observers
       (ROOTs) with entries to be called with, the observers made so far; whether a frame is asked for, something is
       observed anew, a frame is at work, the timer that runs is a frame's callback; the DOM's revision at the last look (when
       it was, the page's ms, is sight_at above; how many there were, sight_looks below) */
    vector<sh_sight> sights;
    vector<uint32_t> sight_wait;
    uint32_t nsights, sight_serial, sight_asked, sight_new, sight_busy, in_frame;
    uint32_t view_held;     /* the view stays as it is, whatever changed: what a resize is told of is what was last laid out */
    uint64_t sight_rev;
    /* custom elements: the definitions, the elements' states and each NODE's place among
       them (plus one), the construction stack (the NODEs being upgraded, ~0 once
       constructed), whenDefined's waiting promises (three a promise: the promise, a ROOT
       until it is settled; its name's atom; settled), the names and observed attributes
       (TEXT); how far the DOM's log was read for the reactions, whether reactions are
       running, the registry object, a ROOT */
    vector<sh_cdef> cdefs;
    vector<sh_cel> cels;
    vector<uint32_t> cmap, cstack, cwait;
    vector<char> ctext;
    uint32_t ce_pos, in_reactions, registry, sight_looks;
    /* the input element name's atom once the document has one (and how many names it had
       when it was last looked for): an insertion's radio groups are looked at only then;
       whether a script has named an HTML element interface, which makes them (its wrappers
       then each have its interface's prototype: before, HTMLElement's, a property's look one
       step shorter), and HTMLElement's constructor (src/script/custom.c) */
    uint32_t input_nm, input_seen, ifaces_on, hef;
    /* the HTML element interfaces' prototypes, then their constructors (ROOTs; none until a
       script names one), and each element name's prototype (by the DOM's atom: its object
       plus one, 0 not looked for) */
    vector<uint32_t> iface;
    vector<uint32_t> iproto;
    /* the window (src/script/window.c): the session history, its URLs (TEXT), the current
       entry (its place) and the array that keeps the states, a ROOT; the stored items,
       their text, the profile's storage file, whether it was read and whether localStorage
       changed since */
    vector<sh_hent> hents;
    vector<char> htext;
    uint32_t hcur, hstates, sloaded, sdirty;
    vector<sh_item> items;
    vector<char> stext, spath;
    double mouse_x, mouse_y;
    jv click_ev;
    /* a user's click whose point is found when first read (src/script/input.c): its number
       (each such click the next), the document's revision as it began, whether its point is
       found, and the point; whether the document is to be copied before its first change
       (armed: the click begun, its point not found, no copy made), and whether it was: the
       copy, the document as the click began, whose layout the point is found in once the
       document has changed */
    uint32_t pt_click, pt_found, pt_armed, pt_copied;
    uint64_t pt_rev;
    double pt_cx, pt_cy;
    dom_document pt_doc;
    vector<char> fvalue;
    vector<sh_fd> fds;
    /* the document's URL (TEXT: its loader's, then as its fragment and history change
       it), and the location object, a ROOT */
    vector<char> docurl;
    uint32_t location;
    /* the changes made to the Headers and the FormData objects' lists (src/script/pairs.c), a number */
    uint32_t pairs_rev;
    /* module scripts (src/script/script.c): the import maps' entries and their text; the
       URLs whose fetch for a module failed, each reported once ('\n' after each). No root:
       a module's own values are the engine's, which keeps every module */
    vector<sh_imap> imap;
    vector<char> imtext;
    vector<char> modfail;
    /* whether the module graph being fetched is asked for with every cookie (its script element's
       crossorigin=use-credentials) */
    uint32_t mod_cred, spare9;
    /* the page's frames (src/script/frames.c): the table every document's host shares (0 for
       a page without frames) and this document's number in it; this VM's objects another
       frame's proxies stand for (ROOTs, kept for the page's life); this VM's proxies of
       another frame's objects, three numbers a proxy: the frame, the object there, the proxy
       here (a ROOT); the proxies' handler, a ROOT; each console record's place in the page's
       order (by the record's number); and a frame's own window's postMessage forwarders and
       Window objects of the frames it named, by frame (ROOTs: 0 none yet) */
    struct sh_frames *fr;
    uint32_t frame, mhandler;
    vector<uint32_t> exports;
    vector<uint32_t> remotes;
    vector<uint32_t> cseq;
    vector<uint32_t> xwins;
    /* slots (src/script/custom.c): each slot's assigned nodes when they were last looked at (a slot, its
       generation, their count, the nodes), the slots signalled whose slotchange is to be fired (NODEs, a
       slot and its generation each); whether the document has a shadow root, the DOM's revision and its
       log's length at the last look */
    vector<uint32_t> sl_was;
    vector<uint32_t> sl_sig;
    uint32_t sl_on, sl_rev, sl_pos, sl_spare;
    /* the document's base URL (src/script/links.c): its fallback base URL when that is not the document's own (TEXT: an
       about:srcdoc or about:blank frame's, its parent's base as it was made); the base as it was last found (TEXT) and
       the DOM's revision it was found at, plus one (0: to be found); the parse's base elements it has not come to yet,
       each with how many of its scripts stand before it; the refused URL the console was told of (its place in the
       DOM's text, plus one); the kinds of part the profile denies the site, for the parts asked for again; and the
       base URLs of the classic scripts, sorted by their numbers (their text in sbtext) */
    vector<char> fallback, base, sbtext;
    uint64_t base_rev;
    vector<uint32_t> base_late, base_before;
    /* how many nodes the parser made (the store's length when its scripts begin) */
    uint32_t parse_nodes;
    vector<sh_sbase> sbase;
    uint32_t base_told, denied;
    /* the parts elements ask for while the page lives (src/script/parts.c): on once the parse's scripts begin, the DOM's
       log read as far as pt_pos, the events due or fired, each link that asked for something and whether the document
       had it at the last look */
    uint32_t pt_on, pt_pos;
    /* the attributes that are nodes (src/script/attrs.c), on once there is one, the DOM's log read as far as at_pos for
       those that went */
    uint32_t at_on, at_pos;
    vector<sh_attr_node> at_nodes;
    vector<sh_part_event> pt_events;
    vector<uint32_t> pt_links, pt_there;
    /* the CSS Object Model (src/script/cssom.c): the page's sheets, rules and declarations as its
       scripts reach them (src/css/cssom.h says each field), their wrappers ROOTs while the page
       lives */
    css_om om;
};

/* the host beside the stores d, nt and sr, and the VM vm pointed at it. The host is
   zeroed first: its vectors are empty */
#define SCRIPT_HOST(h, vm, d, nt, sr) do { \
    memset(&(vm), 0, sizeof(vm)); \
    memset(&(h), 0, sizeof(h)); \
    (h).d = &(d); (h).nt = &(nt); (h).rt = &(sr); (h).tree_ver = 1; (h).attr_ver = 1; \
    (h).view_w = 800; (h).view_h = 600; \
    (vm).host = &(h); css_om_reg_clear(&(d)); \
} while (0)

#endif
