/* src/script/script.c -- the script module (contracts/script.pl): a page's scripts run
   by the engine (src/js/), the DOM's bindings, and the event loop; and the module's
   generated implementation.

   THE BINDINGS. The engine reaches the page through vm->host (script.h), set where the
   page's stores are declared. A node's wrapper is a host object (JK_HOST) whose slots
   hold the node's index and generation, never a pointer, one wrapper a node
   (vm->wrappers): a wrapper of a node the page has destroyed is stale, and using it
   throws. Its members are the interfaces' (src/script/idl.h): this file answers those of
   src/script/idl/nodes.pl. Every change a script makes is one of the DOM module's operations
   (dom_append_child, dom_set_attribute ...), so the contract's preconditions, its
   invariants and its mutation log hold for script as they do for the reasoner's
   requests. Selectors are the CSS module's own matcher.

   THE EVENT LOOP. The classic scripts run in document order once the page is parsed
   (no document.write, no parser blocking); then DOMContentLoaded at the document and
   load at the window; then the timers in virtual time, in order of their due times,
   as far as a horizon, every script, listener and timer under the engine's step
   budget. An event's listeners run in its path's order: the capturing ones from the
   window down, the target's, then the bubbling ones back up; an on* attribute's or
   property's handler first on its node.

   MODULE SCRIPTS (HTML 8.1.5). A script of type module is run after the parse, in order
   with the deferred scripts (an async one as soon as its graph is fetched); its graph
   is fetched as the parse ends, after import()'s tasks then due, the external ones' own
   files first where no network answers their refusal (a file:'s), as Chromium's preload
   scanner asks for them before the parser reaches an inline module's imports. One a
   script inserts, inline or external, runs in a task of its own once its graph is
   fetched (an external one's load event after it, even when its evaluation threw), and
   an inline import map a script inserts is merged into the page's (the first mapping of
   a specifier kept); an external import map is not read, its error event queued, as
   Chromium 153 has it (with no console line). A specifier resolves
   through the import maps the page gave (each scope its URL's, the longest first, then
   the top level) or as a URL-like one; each module is fetched through the loader as
   Chromium's would be: of the document's origin or a data: URL (another origin's and a
   file's refused by CORS, no header read), its MIME type a JavaScript one, each refusal
   written to the console once a URL. A specifier that resolves to nothing, and a
   module that throws, are the script's errors; a fetch that failed fires its error
   event; import() rejects with Chromium's TypeError. nomodule scripts are passed over.

   FORM CONTROLS. An input's checkedness is the DOM's state (src/html/forms.c): the
   checked IDL attribute sets it and its dirty flag, defaultChecked is the attribute, and
   a script's attribute change, insertion and clone keep a radio button group as Chromium
   keeps one; a field's value reads as HTML's value sanitization leaves it.

   THE RECORDS. What ran, what the console was given, what was thrown and caught by
   nothing, the listeners and the timers are this module's records (its facts): the
   engine's values never are. */
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <math.h>
#include <vector.pl>
#include <amb.pl>
amb_interface(dom);
amb_interface(html);
amb_interface(net);
amb_implementation(script);
#include "../js/js.h"
#include "../net/url.h"
#include "../net/ask.h"
#include "../dom/dom.h"
#include "../html/forms.h"
#include "host.h"
#include "script.h"
#include "idl.h"
#include "idl/nodes.h"
/* net.c's: a reference of any length resolved against a base */
int net_url_whole(const char *base, const char *ref, size_t n, int enc, vector<char> *out);

/* the CSS module's matcher for a script's selector, :scope the element given (src/css/css.c) */
int css_selector_matches(const dom_document *d, uint32_t x, uint32_t scope, const char *s, size_t n);
/* the view a script reads, a cascade and a layout run when it asks (src/script/view.c):
   made up to date; whether an element is rendered; its computed value of a property by
   CSS's name (0: the cascade computes no such property); its border box, its borders
   (top, right, bottom, left) and its client rects, in page px; the runs made so far */
void script_view_update(struct js_host *h);
int script_view_rendered(struct js_host *h, uint32_t x);
int script_view_style(struct js_host *h, uint32_t x, const char *name, size_t n, vector<char> *out);
int script_view_border_box(struct js_host *h, uint32_t x, double *r);
int script_view_borders(struct js_host *h, uint32_t x, double *r);
uint32_t script_view_rects(struct js_host *h, uint32_t x, double *r, uint32_t max);
uint32_t script_view_runs(const struct js_host *h);
uint32_t script_view_props(void);

<<<<<<< HEAD
/* ---- the host's kinds and names ---- */

/* the host objects' kinds and their prototypes' numbers, the event flags: host.h */

/* the names the host answers for, interned once (vm->hatoms: these first, then the
   reverse map from an atom to its name's number plus one) */
enum {
    HA_TEXTCONTENT, HA_INNERHTML, HA_OUTERHTML, HA_INNERTEXT, HA_ID, HA_CLASSNAME, HA_CLASSLIST, HA_TAGNAME,
    HA_NODENAME, HA_NODETYPE, HA_NODEVALUE, HA_DATA, HA_PARENTNODE, HA_PARENTELEMENT, HA_CHILDNODES, HA_CHILDREN,
    HA_FIRSTCHILD, HA_LASTCHILD, HA_NEXTSIBLING, HA_PREVIOUSSIBLING, HA_FIRSTELEMENTCHILD, HA_LASTELEMENTCHILD,
    HA_NEXTELEMENTSIBLING, HA_PREVIOUSELEMENTSIBLING, HA_CHILDELEMENTCOUNT, HA_OWNERDOCUMENT, HA_ISCONNECTED,
    HA_STYLE, HA_DATASET, HA_VALUE, HA_CHECKED, HA_DISABLED, HA_HIDDEN, HA_HREF, HA_SRC, HA_ALT, HA_TITLE, HA_NAME,
    HA_TYPE, HA_PLACEHOLDER, HA_LANG, HA_DIR, HA_TABINDEX, HA_BODY, HA_HEAD, HA_DOCUMENTELEMENT, HA_READYSTATE,
    HA_DEFAULTVIEW, HA_TARGET, HA_CURRENTTARGET, HA_BUBBLES, HA_CANCELABLE, HA_DEFAULTPREVENTED, HA_EVENTPHASE,
    HA_TIMESTAMP, HA_ISTRUSTED, HA_DETAIL, HA_CSSTEXT, HA_SELECTED, HA_HTMLFOR, HA_REL, HA_LENGTH, HA_CAPTURE,
    HA_ONCE, HA_LOCALNAME, HA_WINDOW, HA_DOCUMENT, HA_SELF, HA_READONLY, HA_REQUIRED, HA_ACTION, HA_METHOD,
    HA_NAMESPACEURI, HA_VALUE_STATE, HA_FORMS, HA_IMAGES, HA_LINKS, HA_ANCHORS, HA_SCRIPTS, HA_ELEMENTS,
    HA_OPTIONS, HA_ROWS, HA_CELLS, HA_TBODIES, HA_OFFSETWIDTH, HA_OFFSETHEIGHT, HA_OFFSETTOP, HA_OFFSETLEFT,
    HA_OFFSETPARENT, HA_CLIENTWIDTH, HA_CLIENTHEIGHT, HA_CLIENTTOP, HA_CLIENTLEFT, HA_SCROLLTOP, HA_SCROLLLEFT,
    HA_SCROLLWIDTH, HA_SCROLLHEIGHT, HA_CURRENTSCRIPT, HA_ASYNC, HA_DEFER, HA_ACTIVEELEMENT, HA_COMPOSED, HA_DEFAULTCHECKED,
    HA_VALIDITY, HA_WILLVALIDATE, HA_VALIDATIONMESSAGE, HA_MEDIA,
    /* links.c's, in its order (host.h: LN_BASEURI ...) */
    HA_BASEURI, HA_URL, HA_DOCUMENTURI, HA_CURRENTSRC, HA_FORMACTION, HA_CITE, HA_POSTER, HA_TOSTRING,
    /* a link's parts, in the order of src/net/url.h's (URL_PROTOCOL ...) */
    HA_PROTOCOL, HA_USERNAME, HA_PASSWORD, HA_HOST, HA_HOSTNAME, HA_PORT, HA_PATHNAME, HA_SEARCH, HA_HASH, HA_ORIGIN, HA_N
};
static const char *const sh_names[HA_N] = {
    "textContent", "innerHTML", "outerHTML", "innerText", "id", "className", "classList", "tagName",
    "nodeName", "nodeType", "nodeValue", "data", "parentNode", "parentElement", "childNodes", "children",
    "firstChild", "lastChild", "nextSibling", "previousSibling", "firstElementChild", "lastElementChild",
    "nextElementSibling", "previousElementSibling", "childElementCount", "ownerDocument", "isConnected",
    "style", "dataset", "value", "checked", "disabled", "hidden", "href", "src", "alt", "title", "name",
    "type", "placeholder", "lang", "dir", "tabIndex", "body", "head", "documentElement", "readyState",
    "defaultView", "target", "currentTarget", "bubbles", "cancelable", "defaultPrevented", "eventPhase",
    "timeStamp", "isTrusted", "detail", "cssText", "selected", "htmlFor", "rel", "length", "capture",
    "once", "localName", "window", "document", "self", "readOnly", "required", "action", "method",
    "namespaceURI", "\001value", "forms", "images", "links", "anchors", "scripts", "elements",
    "options", "rows", "cells", "tBodies", "offsetWidth", "offsetHeight", "offsetTop", "offsetLeft",
    "offsetParent", "clientWidth", "clientHeight", "clientTop", "clientLeft", "scrollTop", "scrollLeft",
    "scrollWidth", "scrollHeight", "currentScript", "async", "defer", "activeElement", "composed", "defaultChecked",
    "validity", "willValidate", "validationMessage", "media",
    "baseURI", "URL", "documentURI", "currentSrc", "formAction", "cite", "poster", "toString",
    "protocol", "username", "password", "host", "hostname", "port", "pathname", "search", "hash", "origin" };

/* the host's natives' numbers, from JS_HOST_NATIVES */
enum {
    H_APPEND_CHILD = JS_HOST_NATIVES, H_INSERT_BEFORE, H_REMOVE_CHILD, H_REPLACE_CHILD, H_CONTAINS, H_HAS_CHILD_NODES,
    H_CLONE_NODE, H_ADD_LISTENER, H_REMOVE_LISTENER, H_DISPATCH, H_REMOVE, H_BEFORE, H_AFTER, H_APPEND, H_PREPEND,
    H_REPLACE_WITH, H_GET_ATTR, H_SET_ATTR, H_REMOVE_ATTR, H_HAS_ATTR, H_TOGGLE_ATTR, H_ATTR_NAMES, H_QS, H_QSA,
    H_BY_TAG, H_BY_CLASS, H_MATCHES, H_CLOSEST, H_CLICK, H_FOCUS, H_BLUR, H_RECT, H_BY_ID, H_CREATE_ELEMENT,
    H_CREATE_TEXT, H_CREATE_COMMENT, H_CL_ADD, H_CL_REMOVE, H_CL_TOGGLE, H_CL_CONTAINS, H_CL_REPLACE, H_CL_ITEM,
    H_CL_TOSTRING, H_ST_SET, H_ST_GET, H_ST_REMOVE, H_EV_PREVENT, H_EV_STOP, H_EV_STOP_NOW, H_EVENT, H_CUSTOM_EVENT,
    H_RAF, H_CAF, H_COMPUTED, H_ALERT, H_ILLEGAL, H_WIN_ADD, H_WIN_REMOVE, H_WIN_DISPATCH, H_INSERT_ADJ_HTML,
    H_ADOPT_TEXT, H_LIST_ITEM, H_LIST_NAMED, H_BY_NAME, H_CLIENT_RECTS, H_RECT_JSON, H_TASK, H_WRITE, H_WRITELN,
    H_DOC_OPEN, H_DOC_CLOSE, H_REPLACE_CHILDREN, H_SET_ATTR_NS, H_GET_ATTR_NS
};


static uint32_t sh_atom(js_vm *vm, uint32_t ha) { return vm->hatoms[ha]; }
/* the host's name an atom is, plus one; 0 when none */
static uint32_t sh_name_of(js_vm *vm, uint32_t atom) {
    size_t i = (size_t)HA_N + atom;
    return i < len(vm->hatoms) ? vm->hatoms[i] : 0;
}
=======
/* the natives of the units whose members are not in the interfaces' table yet: a style's */
>>>>>>> main

/* ---- text: the engine's strings and the DOM's UTF-8 ---- */

jv sh_str(js_vm *vm, const char *p, size_t n) { return jv_str(js_str_utf8(vm, p, n)); }
jv sh_cstr(js_vm *vm, const char *p) { return jv_str(js_str_utf8(vm, p, strlen(p))); }
/* a value's string as UTF-8 into out (cleared first): 0 when its conversion threw */
int sh_utf8(js_vm *vm, jv v, vector<char> *out) {
    clear(*out);
    uint32_t s = jv_is_str(v) ? jv_idx(v) : js_to_string(vm, v);
    if (!s) return 0;
    js_str_to_utf8(vm, s, out);
    return 1;
}
jv sh_span(js_vm *vm, const dom_document *d, amb_span sp) { return sh_str(vm, text_ptr(d, sp), sp.len); }
jv sh_name(js_vm *vm, const dom_document *d, uint32_t name) { return sh_str(vm, names_ptr(d, name), names_len(d, name)); }

/* ---- the records ---- */

static uint32_t sh_run_new(js_vm *vm, uint32_t elem, script_source src, const char *url, size_t un) {
    struct js_host *h = vm->host;
    script_run_h r = run_new(h->rt);
    h->rt->run[r.index].elem = node_handle(h->d, elem);
    h->rt->run[r.index].source = src;
    amb_span u = text_add(h->rt, url, un);
    h->rt->run[r.index].url = u;
    h->rt->run[r.index].outcome = SCRIPT_OUTCOME_RAN;
    return r.index;
}
static void sh_error_rec(js_vm *vm, uint32_t run, uint32_t phase, const char *m, size_t n) {
    struct js_host *h = vm->host;
    amb_span t = text_add(h->rt, m, n);
    script_error_h e = error_new(h->rt);
    h->rt->error[e.index].run = run;
    h->rt->error[e.index].phase = (script_phase)phase;
    h->rt->error[e.index].message = t;
}
/* the exception in flight, recorded as uncaught and cleared: 1; the budget past: 2 */
static int sh_uncaught(js_vm *vm, uint32_t run, uint32_t phase) {
    if (vm->throwing == 2) return 2;
    jv e = vm->exception;
    vm->throwing = 0;
    vm->exception = JV_UNDEF;
    vector<char> m;
    js_error_text(vm, e, &m);
    if (vm->host) sh_error_rec(vm, run, phase, data(m), len(m));
    else {
        push(m, '\n');
        fwrite(data(m), 1, len(m), stderr);
    }
    return 1;
}

/* an error a microtask threw that no code caught, or a promise's rejection no handler
   took (src/js/builtins.c): the page's record of the script whose code it was, in the
   phase given; with no page, stderr's line, as V8's shell writes it */
void js_report_error(js_vm *vm, jv e, uint32_t phase) {
    int was = vm->throwing;
    jv saved = vm->exception;
    vm->throwing = 0;
    vector<char> m;
    js_error_text(vm, e, &m);
    if (vm->throwing == 1) { vm->throwing = 0; vm->exception = JV_UNDEF; }   /* its text's getter threw: the text so far */
    if (vm->throwing == 0 && was) { vm->throwing = was; vm->exception = saved; }
    if (vm->host && vm->host->rt) sh_error_rec(vm, vm->cur_run, phase, data(m), len(m));
    else {
        const char *pre = phase == JS_PHASE_PROMISE ? "Uncaught (in promise) " : "Uncaught ";
        fwrite(pre, 1, strlen(pre), stderr);
        push(m, '\n');
        fwrite(data(m), 1, len(m), stderr);
    }
}

/* the microtasks, once no script code is on the stack: after a script, a listener a
   user's event ran, a timer */
void sh_checkpoint(js_vm *vm) {
    if (vm->nframes != 0 || vm->throwing) return;
    if (vm->host && vm->host->mreg_live) script_observe_flush(vm);
    uint32_t ph = vm->host ? vm->host->phase : 0;
    if (vm->host) vm->host->phase = JS_PHASE_PROMISE;
    js_run_jobs(vm);
    if (vm->host) vm->host->phase = ph;
}

/* ---- the console: every message kept (vm->msgs), the page's recorded ---- */

void js_console(js_vm *vm, uint32_t level, uint32_t text) {
    js_msg m = { level, text };
    push(vm->msgs, m);
    vector<char> t;
    if (vm->echo || vm->host) js_str_to_utf8(vm, text, &t);
    if (vm->host && vm->host->rt) {
        amb_span sp = text_add(vm->host->rt, data(t), len(t));
        script_console_h c = console_new(vm->host->rt);
        vm->host->rt->console[c.index].run = vm->cur_run;
        vm->host->rt->console[c.index].level = level <= 4 ? (script_level)level : SCRIPT_LEVEL_LOG;
        vm->host->rt->console[c.index].text = sp;
        /* its place in the page's order, among every frame's (src/script/frames.c) */
        if (vm->host->fr) {
            if (c.index >= len(vm->host->cseq)) resize(vm->host->cseq, (size_t)c.index + 1, 0u);
            vm->host->cseq[c.index] = ++vm->host->fr->seq;
        }
    }
    if (vm->echo) {
        push(t, '\n');
        fwrite(data(t), 1, len(t), level >= 2 ? stderr : stdout);
    }
}

/* ---- wrappers ---- */

static int sh_is_kind(const dom_document *d, uint32_t x, dom_node_kind k) { return x && x < d->node_len && d->node[x].live && d->node[x].kind == k; }
int sh_is_elem(const dom_document *d, uint32_t x) { return sh_is_kind(d, x, DOM_NODE_KIND_ELEMENT); }
/* the HTML element of that name (an SVG or MathML element of the name is none) */
int sh_named(const dom_document *d, uint32_t x, const char *name) {
    return sh_is_elem(d, x) && d->node[x].ns == DOM_NAMESPACE_HTML && names_is(d, d->node[x].name, name, strlen(name));
}
/* a script element: HTML's, or SVG's, which runs too */
int sh_script_elem(const dom_document *d, uint32_t x) {
    return sh_named(d, x, "script") ||
           (sh_is_elem(d, x) && d->node[x].ns == DOM_NAMESPACE_SVG && names_is(d, d->node[x].name, "script", 6));
}

/* the interface of node x's wrapper: an element's by its name in its namespace, looked for once a name */
uint32_t script_iface(js_vm *vm, uint32_t x) {
    struct js_host *h = vm->host;
    const dom_document *d = h->d;
    dom_node_kind k = d->node[x].kind;
    if (k == DOM_NODE_KIND_TEXT) return IDL_Text;
    if (k == DOM_NODE_KIND_COMMENT) return IDL_Comment;
    if (k == DOM_NODE_KIND_DOCUMENT) return IDL_HTMLDocument;
    if (k == DOM_NODE_KIND_FRAGMENT) return script_shadow_host(d, x) ? IDL_ShadowRoot : IDL_DocumentFragment;
    if (k != DOM_NODE_KIND_ELEMENT) return IDL_DocumentType;
    if (d->node[x].ns == DOM_NAMESPACE_MATHML) return IDL_MathMLElement;
    int svg = d->node[x].ns == DOM_NAMESPACE_SVG;
    size_t at = (size_t)d->node[x].name * 2 + (size_t)svg;
    if (at >= len(h->idl_tags)) resize(h->idl_tags, at + 64, 0u);
    if (h->idl_tags[at]) return h->idl_tags[at];
    vector<char> nm;
    append_range(nm, names_ptr(d, d->node[x].name), names_len(d, d->node[x].name));
    uint32_t i = svg ? idl_tag_iface(IDL_SVG_TAGS, IDL_SVG_TAGS_N, data(nm), len(nm)) : idl_tag_iface(IDL_HTML_TAGS, IDL_HTML_TAGS_N, data(nm), len(nm));
    if (!i) i = svg ? IDL_SVGElement : script_custom_name(data(nm), len(nm)) ? IDL_HTMLElement : IDL_HTMLUnknownElement;
    h->idl_tags[at] = i;
    return i;
}
/* the wrapper of node x, made at its first use: null for none */
jv sh_wrap(js_vm *vm, uint32_t x) {
    dom_document *d = vm->host->d;
    if (!x || x >= d->node_len || !d->node[x].live) return JV_NULL;
    if (x >= len(vm->wrappers)) resize(vm->wrappers, (size_t)d->node_len + 64, 0u);
    uint32_t w = vm->wrappers[x];
    if (w && vm->objs[w].kind == JK_HOST && vm->objs[w].b == d->node[x].gen && vm->objs[w].a == x) return jv_obj(w);
    uint32_t o = idl_new(vm, script_iface(vm, x), HK_NODE);
    vm->objs[o].a = x;
    vm->objs[o].b = d->node[x].gen;
    vm->wrappers[x] = o;
    return jv_obj(o);
}

/* the node a value wraps, live: its index; 0 when it wraps none. A stale wrapper throws
   (stale set), as does a value that is no node when need is set */
uint32_t sh_node(js_vm *vm, jv v, int need) {
    if (jv_is_obj(v)) {
        uint32_t o = jv_idx(v);
        if (vm->objs[o].kind == JK_HOST && idl_kind(vm->objs[o].c) == HK_NODE) {
            dom_document *d = vm->host->d;
            uint32_t x = vm->objs[o].a;
            if (x < d->node_len && d->node[x].live && d->node[x].gen == vm->objs[o].b) return x;
            js_throw_msg(vm, vm->type_error_proto, "the node is gone: the page destroyed it (a stale handle)");
            return 0;
        }
    }
    if (need) js_throw_msg(vm, vm->type_error_proto, "the argument is not a Node");
    return 0;
}
/* a call's argument n that is to be a node */
static uint32_t sh_arg_node(js_vm *vm, jv v, int n) {
    uint32_t x = sh_node(vm, v, 0);
    if (x || vm->throwing) return x;
    char m[64];
    snprintf(m, sizeof m, "parameter %d is not of type 'Node'.", n);
    idl_throw(vm, m);
    return 0;
}
/* the element of a host object that is one's (a class list's, a style's, a dataset's) */
uint32_t sh_owner(js_vm *vm, uint32_t o) {
    dom_document *d = vm->host->d;
    uint32_t x = vm->objs[o].a;
    if (x < d->node_len && d->node[x].live && d->node[x].gen == vm->objs[o].b) return x;
    js_throw_msg(vm, vm->type_error_proto, "the node is gone: the page destroyed it (a stale handle)");
    return 0;
}
jv sh_host_obj(js_vm *vm, uint32_t iface, uint32_t kind, uint32_t x) {
    uint32_t o = idl_new(vm, iface, kind);
    vm->objs[o].a = x;
    vm->objs[o].b = vm->host->d->node[x].gen;
    return jv_obj(o);
}

/* a style element's sheet's disabled flag, read (set -1) or set (src/script/cssom.c) */
int script_cssom_sheet_disabled(js_vm *vm, uint32_t x, int set);
/* a DOMException of a name, with its message */
jv sh_dom_error(js_vm *vm, const char *name, const char *msg) {
    uint32_t e = js_error_new(vm, vm->error_proto, js_str_ascii(vm, msg));
    js_define(vm, e, A_NAME, sh_cstr(vm, name), JS_SHAPE_HIDDEN);
    return js_throw(vm, jv_obj(e));
}
/* a DOM operation's refusal as the exception the DOM standard names, in the words of the member that runs */
jv sh_status(js_vm *vm, dom_status st) {
    if (st == DOM_OK) return JV_UNDEF;
    if (st == DOM_WOULD_CYCLE) return idl_throw_dom(vm, "HierarchyRequestError", "The new child element contains the parent.");
    if (st == DOM_WRONG_KIND || st == DOM_HAS_PARENT) return idl_throw_dom(vm, "HierarchyRequestError", "This node type does not support this method.");
    if (st == DOM_NOT_A_CHILD) return idl_throw_dom(vm, "NotFoundError", "The node to be removed is not a child of this node.");
    if (st == DOM_INVALID_NAME) return idl_throw_dom(vm, "InvalidCharacterError", "The name provided is not a valid name.");
    if (st == DOM_STALE_HANDLE) return js_throw_msg(vm, vm->type_error_proto, "the node is gone: the page destroyed it (a stale handle)");
    return idl_throw_dom(vm, "OperationError", "the DOM refused the operation");
}
/* a name's refusal, the name between what comes before it and after */
static jv sh_bad_name(js_vm *vm, dom_status st, const char *pre, const vector<char> *name, const char *post) {
    if (st != DOM_INVALID_NAME) return sh_status(vm, st);
    vector<char> m;
    append_range(m, pre, strlen(pre));
    append_range(m, data(*name), len(*name));
    append_range(m, post, strlen(post));
    push(m, 0);
    return idl_throw_dom(vm, "InvalidCharacterError", data(m));
}

/* ---- the DOM, read ---- */

uint32_t sh_attr(const dom_document *d, uint32_t x, const char *name, size_t n) {
    uint32_t a = names_find(d, name, n);
    if (!a || !sh_is_elem(d, x)) return 0;
    for (uint32_t at = d->node[x].first_attr; at; at = d->attr[at].next) if (d->attr[at].name == a) return at;
    return 0;
}
uint32_t sh_attr_z(const dom_document *d, uint32_t x, const char *name) { return sh_attr(d, x, name, strlen(name)); }

/* the text of node x's subtree (a text's or a comment's own data), appended to out */
void sh_text_of(const dom_document *d, uint32_t x, vector<char> *out) {
    dom_node_kind k = d->node[x].kind;
    if (k == DOM_NODE_KIND_TEXT || k == DOM_NODE_KIND_COMMENT) {
        append_range(*out, text_ptr(d, d->node[x].data), d->node[x].data.len);
        return;
    }
    uint32_t c = d->node[x].first_child;
    while (c && c != x) {
        if (d->node[c].kind == DOM_NODE_KIND_TEXT) append_range(*out, text_ptr(d, d->node[c].data), d->node[c].data.len);
        if (d->node[c].first_child) { c = d->node[c].first_child; }
        else {
            while (c && c != x && !d->node[c].next_sibling) c = d->node[c].parent;
            if (c && c != x) c = d->node[c].next_sibling;
        }
    }
}
/* the next node after c in tree order, within the subtree of scope */
uint32_t sh_next_in(const dom_document *d, uint32_t c, uint32_t scope) {
    if (d->node[c].first_child) return d->node[c].first_child;
    while (c && c != scope) {
        if (d->node[c].next_sibling) return d->node[c].next_sibling;
        c = d->node[c].parent;
    }
    return 0;
}
static uint32_t sh_elem_sibling(const dom_document *d, uint32_t x, int next) {
    uint32_t y = next ? d->node[x].next_sibling : d->node[x].prev_sibling;
    while (y && d->node[y].kind != DOM_NODE_KIND_ELEMENT) y = next ? d->node[y].next_sibling : d->node[y].prev_sibling;
    return y;
}
uint32_t sh_elem_child(const dom_document *d, uint32_t x, int last) {
    uint32_t y = last ? d->node[x].last_child : d->node[x].first_child;
    while (y && d->node[y].kind != DOM_NODE_KIND_ELEMENT) y = last ? d->node[y].prev_sibling : d->node[y].next_sibling;
    return y;
}
int sh_connected(const dom_document *d, uint32_t x) {
    while (x && x != 1) x = d->node[x].parent;
    return x == 1;
}
/* the document's element of a name, under its root element (body, head) */
uint32_t sh_doc_child(const dom_document *d, const char *name) {
    uint32_t html = sh_elem_child(d, 1, 0);
    if (!html) return 0;
    for (uint32_t c = d->node[html].first_child; c; c = d->node[c].next_sibling) if (sh_named(d, c, name)) return c;
    return 0;
}

/* a name's text, upper-cased (an HTML element's tagName) */
static jv sh_upper_name(js_vm *vm, const dom_document *d, uint32_t atom) {
    vector<char> b;
    append_range(b, names_ptr(d, atom), names_len(d, atom));
    for (size_t i = 0; i < len(b); i++) if (b[i] >= 'a' && b[i] <= 'z') b[i] = (char)(b[i] - 32);
    return sh_str(vm, data(b), len(b));
}
/* an element's tagName: an HTML element's name upper-cased, a foreign element's as it is */
static jv sh_tag_name(js_vm *vm, const dom_document *d, uint32_t x) {
    if (d->node[x].ns == DOM_NAMESPACE_HTML) return sh_upper_name(vm, d, d->node[x].name);
    return sh_str(vm, names_ptr(d, d->node[x].name), names_len(d, d->node[x].name));
}

/* ---- the DOM, written: each change one of its operations ---- */

/* child out of its parent, if it has one */
dom_status sh_detach(dom_document *d, uint32_t child) {
    uint32_t p = d->node[child].parent;
    if (!p) return DOM_OK;
    return dom_remove_child(d, node_handle(d, p), node_handle(d, child));
}
/* child inserted into parent before before (0: at the end), moved there if it was elsewhere */
static dom_status sh_insert(dom_document *d, uint32_t parent, uint32_t child, uint32_t before) {
    if (child == before) return DOM_OK;
    if (d->node[child].kind == DOM_NODE_KIND_DOCUMENT) return DOM_WRONG_KIND;
    if (children_inclusive_ancestor(d, child, parent)) return DOM_WOULD_CYCLE;
    if (before && d->node[before].parent != parent) return DOM_NOT_A_CHILD;
    if (parent != 1 && !sh_is_elem(d, parent) && !script_shadow_host(d, parent)) return DOM_WRONG_KIND;
    dom_status st = sh_detach(d, child);
    if (st != DOM_OK) return st;
    if (before) return dom_insert_before(d, node_handle(d, parent), node_handle(d, child), node_handle(d, before));
    return dom_append_child(d, node_handle(d, parent), node_handle(d, child));
}
/* every child of x out (kept, parentless, for a script that holds them) */
static void sh_empty(dom_document *d, uint32_t x) {
    while (d->node[x].first_child) {
        uint32_t c = d->node[x].first_child;
        if (dom_remove_child(d, node_handle(d, x), node_handle(d, c)) != DOM_OK) break;
    }
}
/* x's content one text (none for the empty one): textContent's set */
static void sh_set_text(dom_document *d, uint32_t x, const char *t, size_t n) {
    dom_node_kind k = d->node[x].kind;
    if (k == DOM_NODE_KIND_TEXT || k == DOM_NODE_KIND_COMMENT) { dom_set_data(d, node_handle(d, x), t, n); return; }
    if (k != DOM_NODE_KIND_ELEMENT && k != DOM_NODE_KIND_FRAGMENT) return;
    sh_empty(d, x);
    if (!n) return;
    dom_node_h tn = dom_create_text(d, t, n);
    dom_append_child(d, node_handle(d, x), tn);
}

/* a copy of node x of the document from, made in to (with its subtree when deep): its index.
   An element keeps its namespace and its attributes theirs; a template's copy has a copy of
   its contents when deep */
static uint32_t sh_import(dom_document *to, const dom_document *from, uint32_t x, int deep) {
    dom_node_kind k = from->node[x].kind;
    dom_node_h h = { 0, 0, 0 };
    if (k == DOM_NODE_KIND_ELEMENT) {
        vector<char> nm;
        append_range(nm, names_ptr(from, from->node[x].name), names_len(from, from->node[x].name));
        h = dom_create_element_ns(to, from->node[x].ns, data(nm), len(nm));
        if (!h.index) return 0;
        for (uint32_t at = from->node[x].first_attr; at; at = from->attr[at].next) {
            vector<char> an, av;
            append_range(an, names_ptr(from, from->attr[at].name), names_len(from, from->attr[at].name));
            append_range(av, text_ptr(from, from->attr[at].value), from->attr[at].value.len);
            dom_set_attribute_ns(to, h, from->attr[at].ns, data(an), len(an), data(av), len(av));
        }
        /* a clonable shadow root cloned with its host, its children whole (DOM 4.5, clone a node), deep or not */
        uint32_t sr = from->node[x].shadow;
        for (uint32_t q = 1; sr && q < from->shadow_len; q++) {
            if (!from->shadow[q].live || from->shadow[q].host != x || !from->shadow[q].clonable) continue;
            dom_shadow o = from->shadow[q];
            dom_node_h r = dom_attach_shadow(to, h, o.mode, o.assignment, o.delegates_focus, o.clonable, o.serializable, o.declarative);
            for (uint32_t c = r.index ? from->node[sr].first_child : 0; c; c = from->node[c].next_sibling) {
                uint32_t y = sh_import(to, from, c, 1);
                if (y) dom_append_child(to, r, node_handle(to, y));
            }
            break;
        }
        uint32_t fc = from->node[x].content, tc = to->node[h.index].content;
        if (deep && fc && tc)
            for (uint32_t c = from->node[fc].first_child; c; c = from->node[c].next_sibling) {
                uint32_t y = sh_import(to, from, c, 1);
                if (y) dom_append_child(to, node_handle(to, tc), node_handle(to, y));
            }
    } else if (k == DOM_NODE_KIND_TEXT || k == DOM_NODE_KIND_COMMENT) {
        vector<char> t;
        append_range(t, text_ptr(from, from->node[x].data), from->node[x].data.len);
        h = k == DOM_NODE_KIND_TEXT ? dom_create_text(to, data(t), len(t)) : dom_create_comment(to, data(t), len(t));
    } else return 0;
    if (deep) {
        for (uint32_t c = from->node[x].first_child; c; c = from->node[c].next_sibling) {
            uint32_t y = sh_import(to, from, c, 1);
            if (y) dom_append_child(to, h, node_handle(to, y));
        }
    }
    return h.index;
}

static uint32_t sh_inputs(struct js_host *h);
static void sh_start_all(struct js_host *h, uint32_t x);
/* html parsed as a fragment and its nodes inserted into parent before before (0: at the
   end): the fragment is the body of a document of its own, in quirks mode when the page
   is (no DOCTYPE), its nodes copied over */
static void sh_insert_html(js_vm *vm, uint32_t parent, uint32_t before, const char *html, size_t n) {
    dom_document *d = vm->host->d;
    dom_document f;
    html_parser hp;
    dom_init(&f, 2);
    html_init(&hp, 2);
    vector<char> src;
    if (d->node[1].mode != DOM_DOCUMENT_MODE_QUIRKS) append_range(src, "<!DOCTYPE html>", 15);
    append_range(src, "<body>", 6);
    append_range(src, html, n);
    html_parse(&hp, &f, data(src), len(src));
    uint32_t body = 0;
    for (uint32_t x = 1; x < f.node_len && !body; x++) if (f.node[x].live && sh_named(&f, x, "body")) body = x;
    if (!body) return;
    for (uint32_t c = f.node[body].first_child; c; c = f.node[c].next_sibling) {
        uint32_t y = sh_import(d, &f, c, 1);
        if (!y) continue;
        /* a script the fragment parser made never runs (HTML 13.4) */
        sh_start_all(vm->host, y);
        if (before) dom_insert_before(d, node_handle(d, parent), node_handle(d, y), node_handle(d, before));
        else dom_append_child(d, node_handle(d, parent), node_handle(d, y));
        if (sh_inputs(vm->host)) form_inserted(d, y);
    }
}

/* the scripts' machinery (with the page's scripts, below): started flags, a script
   element prepared, an insertion that prepares what it connected, document.write */
static void sh_start_all(struct js_host *h, uint32_t x);
static void sh_start_like(struct js_host *h, uint32_t from, uint32_t to);
static void sh_prepare(js_vm *vm, uint32_t x, script_insertion how);
static dom_status sh_insert_vm(js_vm *vm, uint32_t parent, uint32_t child, uint32_t before);
static jv sh_write(js_vm *vm, uint32_t args, uint32_t argc, int line);
static void sh_open(js_vm *vm);

/* ---- the DOM, written as HTML (innerHTML, outerHTML) ---- */

static int sh_void(const dom_document *d, uint32_t x) {
    static const char *const v[] = { "area", "base", "br", "col", "embed", "hr", "img", "input", "link", "meta", "source", "track", "wbr" };
    for (size_t i = 0; i < sizeof v / sizeof v[0]; i++) if (sh_named(d, x, v[i])) return 1;
    return 0;
}
static void sh_escape(vector<char> *out, const char *s, size_t n, int attr) {
    for (size_t i = 0; i < n; i++) {
        char c = s[i];
        if (c == '&') append_range(*out, "&amp;", 5);
        else if (c == '<' && !attr) append_range(*out, "&lt;", 4);
        else if (c == '>' && !attr) append_range(*out, "&gt;", 4);
        else if (c == '"' && attr) append_range(*out, "&quot;", 6);
        else push(*out, c);
    }
}
int script_custom_is_given(const struct js_host *h, uint32_t x, vector<char> *out);
static void sh_html_of(const struct js_host *h, const dom_document *d, uint32_t x, vector<char> *out, int self) {
    dom_node_kind k = d->node[x].kind;
    if (self && k == DOM_NODE_KIND_TEXT) {
        uint32_t p = d->node[x].parent;
        int raw = p && (sh_named(d, p, "script") || sh_named(d, p, "style"));
        if (raw) append_range(*out, text_ptr(d, d->node[x].data), d->node[x].data.len);
        else sh_escape(out, text_ptr(d, d->node[x].data), d->node[x].data.len, 0);
        return;
    }
    if (self && k == DOM_NODE_KIND_COMMENT) {
        append_range(*out, "<!--", 4);
        append_range(*out, text_ptr(d, d->node[x].data), d->node[x].data.len);
        append_range(*out, "-->", 3);
        return;
    }
    if (self && k == DOM_NODE_KIND_ELEMENT) {
        push(*out, '<');
        append_range(*out, names_ptr(d, d->node[x].name), names_len(d, d->node[x].name));
        /* an is value createElement or a constructor gave, and no is attribute: written first */
        vector<char> is;
        if (h && script_custom_is_given(h, x, &is) && !sh_attr_z(d, x, "is")) {
            append_range(*out, " is=\"", 5);
            sh_escape(out, data(is), len(is), 1);
            push(*out, '"');
        }
        for (uint32_t at = d->node[x].first_attr; at; at = d->attr[at].next) {
            push(*out, ' ');
            append_range(*out, names_ptr(d, d->attr[at].name), names_len(d, d->attr[at].name));
            append_range(*out, "=\"", 2);
            sh_escape(out, text_ptr(d, d->attr[at].value), d->attr[at].value.len, 1);
            push(*out, '"');
        }
        push(*out, '>');
        if (sh_void(d, x)) return;
    }
    /* a template's markup is its contents' */
    uint32_t holder = k == DOM_NODE_KIND_ELEMENT && d->node[x].content ? d->node[x].content : x;
    for (uint32_t c = d->node[holder].first_child; c; c = d->node[c].next_sibling) sh_html_of(h, d, c, out, 1);
    if (self && k == DOM_NODE_KIND_ELEMENT) {
        append_range(*out, "</", 2);
        append_range(*out, names_ptr(d, d->node[x].name), names_len(d, d->node[x].name));
        push(*out, '>');
    }
}

/* ---- class lists, inline styles, data attributes ---- */

int sh_ws(char c) { return c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\f'; }
/* the tokens of an attribute's value, as (start, length) pairs */
static void sh_tokens(const char *s, size_t n, vector<uint32_t> *out) {
    clear(*out);
    size_t i = 0;
    while (i < n) {
        while (i < n && sh_ws(s[i])) i++;
        size_t b = i;
        while (i < n && !sh_ws(s[i])) i++;
        if (i > b) { push(*out, (uint32_t)b); push(*out, (uint32_t)(i - b)); }
    }
}
/* the class attribute of x, as text into cls */
static void sh_class_text(const dom_document *d, uint32_t x, vector<char> *cls) {
    clear(*cls);
    uint32_t at = sh_attr_z(d, x, "class");
    if (at) append_range(*cls, text_ptr(d, d->attr[at].value), d->attr[at].value.len);
}
static int sh_has_token(const vector<char> *cls, const char *t, size_t n) {
    vector<uint32_t> tk;
    sh_tokens(data(*cls), len(*cls), &tk);
    for (size_t i = 0; i < len(tk); i += 2) if (tk[i + 1] == n && memcmp(data(*cls) + tk[i], t, n) == 0) return 1;
    return 0;
}
/* cls with the token t added (add) or taken out (every one of it): written back to x */
static void sh_class_edit(dom_document *d, uint32_t x, const char *t, size_t n, int add) {
    vector<char> cls, out;
    sh_class_text(d, x, &cls);
    vector<uint32_t> tk;
    sh_tokens(data(cls), len(cls), &tk);
    int had = 0;
    for (size_t i = 0; i < len(tk); i += 2) {
        int same = tk[i + 1] == n && memcmp(data(cls) + tk[i], t, n) == 0;
        if (same) { had = 1; if (!add) continue; }
        int dup = 0;
        for (size_t j = 0; j < i; j += 2) if (tk[j + 1] == tk[i + 1] && memcmp(data(cls) + tk[j], data(cls) + tk[i], tk[i + 1]) == 0) dup = 1;
        if (dup) continue;
        if (len(out)) push(out, ' ');
        append_range(out, data(cls) + tk[i], tk[i + 1]);
    }
    if (add && !had) { if (len(out)) push(out, ' '); append_range(out, t, n); }
    dom_set_attribute(d, node_handle(d, x), "class", 5, data(out), len(out));
}
/* a token a class list takes: no white space, not empty */
static int sh_token_ok(js_vm *vm, const vector<char> *t) {
    if (!len(*t)) { idl_throw_dom(vm, "SyntaxError", "The token provided must not be empty."); return 0; }
    for (size_t i = 0; i < len(*t); i++)
        if (sh_ws((*t)[i])) {
            vector<char> m;
            append_range(m, "The token provided ('", 21);
            append_range(m, data(*t), len(*t));
            append_range(m, "') contains HTML space characters, which are not valid in tokens.", 65);
            push(m, 0);
            idl_throw_dom(vm, "InvalidCharacterError", data(m));
            return 0;
        }
    return 1;
}

int sh_ci_eq(const char *a, const char *b, size_t n) {
    for (size_t i = 0; i < n; i++) {
        char x = a[i] >= 'A' && a[i] <= 'Z' ? (char)(a[i] + 32) : a[i];
        char y = b[i] >= 'A' && b[i] <= 'Z' ? (char)(b[i] + 32) : b[i];
        if (x != y) return 0;
    }
    return 1;
}
/* a dataset key's attribute: fooBar to data-foo-bar */
static void sh_data_name(const vector<char> *key, vector<char> *attr) {
    clear(*attr);
    append_range(*attr, "data-", 5);
    for (size_t i = 0; i < len(*key); i++) {
        char c = (*key)[i];
        if (c >= 'A' && c <= 'Z') { push(*attr, '-'); push(*attr, (char)(c + 32)); }
        else push(*attr, c);
    }
}

/* ---- listeners and events ---- */

/* the listener record of a listener added, by the script running now */
static uint32_t sh_listener_rec(js_vm *vm, uint32_t target, uint32_t type, int capture) {
    struct js_host *h = vm->host;
    /* an object's listener (an XMLHttpRequest's) is no node's: not a fact of the page */
    if (target != JS_WINDOW && (target & SH_OBJECT_TARGET)) return 0;
    vector<char> t;
    js_str_to_utf8(vm, type, &t);
    amb_span sp = text_add(h->rt, data(t), len(t));
    script_listener_h l = listener_new(h->rt);
    h->rt->listener[l.index].on = target == JS_WINDOW ? SCRIPT_LISTEN_ON_WINDOW : SCRIPT_LISTEN_ON_NODE;
    h->rt->listener[l.index].target = node_handle(h->d, target == JS_WINDOW ? 1 : target);
    h->rt->listener[l.index].type = sp;
    h->rt->listener[l.index].run = vm->cur_run;
    h->rt->listener[l.index].capture = (uint8_t)(capture ? 1 : 0);
    return l.index;
}
/* addEventListener(type, fn, options) on target */
jv sh_add_listener(js_vm *vm, uint32_t target, uint32_t args, uint32_t argc) {
    jv tv = js_arg(vm, args, argc, 0), fn = js_arg(vm, args, argc, 1), opt = js_arg(vm, args, argc, 2);
    uint32_t ts = js_to_string(vm, tv);
    if (!ts) return JV_HOLE;
    if (jv_is_nullish(fn)) return JV_UNDEF;
    if (!jv_is_obj(fn)) return idl_throw(vm, "parameter 2 is not of type 'Object'.");
    uint32_t type = js_atom(vm, ts);
    int capture = 0, once = 0;
    if (jv_is_obj(opt)) {
        capture = js_truthy(vm, js_get(vm, opt, js_atom_ascii(vm, "capture")));
        once = js_truthy(vm, js_get(vm, opt, js_atom_ascii(vm, "once")));
        if (vm->throwing) return JV_HOLE;
    } else capture = js_truthy(vm, opt);
    for (size_t i = 0; i < len(vm->listeners); i++) {
        js_listener l = vm->listeners[i];
        if (l.live && !l.attr && l.target == target && l.type == type && l.fn == jv_idx(fn) && l.capture == (uint32_t)capture) return JV_UNDEF;
    }
    js_listener l;
    memset(&l, 0, sizeof l);
    l.target = target;
    l.type = type;
    l.fn = jv_idx(fn);
    l.capture = (uint32_t)capture;
    l.once = (uint32_t)once;
    l.live = 1;
    l.run = vm->cur_run;
    l.rec = sh_listener_rec(vm, target, type, capture);
    push(vm->listeners, l);
    return JV_UNDEF;
}
static void sh_listener_gone(js_vm *vm, size_t i) {
    vm->listeners[i].live = 0;
    uint32_t r = vm->listeners[i].rec;
    if (r && vm->host->rt->listener[r].live) listener_free(vm->host->rt, listener_handle(vm->host->rt, r));
}
jv sh_remove_listener(js_vm *vm, uint32_t target, uint32_t args, uint32_t argc) {
    jv tv = js_arg(vm, args, argc, 0), fn = js_arg(vm, args, argc, 1), opt = js_arg(vm, args, argc, 2);
    if (!jv_is_obj(fn)) return JV_UNDEF;
    uint32_t ts = js_to_string(vm, tv);
    if (!ts) return JV_HOLE;
    uint32_t type = js_atom(vm, ts);
    int capture = jv_is_obj(opt) ? js_truthy(vm, js_get(vm, opt, js_atom_ascii(vm, "capture"))) : js_truthy(vm, opt);
    for (size_t i = 0; i < len(vm->listeners); i++) {
        js_listener l = vm->listeners[i];
        if (l.live && !l.attr && l.target == target && l.type == type && l.fn == jv_idx(fn) && l.capture == (uint32_t)capture) sh_listener_gone(vm, i);
    }
    return JV_UNDEF;
}

/* a new event object: its type, its flags, its target set at dispatch */
jv sh_event_of(js_vm *vm, uint32_t iface, uint32_t type, uint32_t flags) {
    uint32_t e = idl_new(vm, iface, HK_EVENT);
    vm->objs[e].a = flags;
    vm->objs[e].b = type;
    vm->objs[e].x = JV_UNDEF;
    idl_set_field(vm, e, Event_type, jv_str(type));
    idl_set_field(vm, e, Event_timeStamp, jv_num(vm->now));
    return jv_obj(e);
}
jv sh_event_new(js_vm *vm, uint32_t type, uint32_t flags) { return sh_event_of(vm, IDL_Event, type, flags); }
/* what an event's target is of an object that is one: a node's number, JS_WINDOW, or the object's own mark */
uint32_t sh_target_of(js_vm *vm, uint32_t o) {
    if (o == vm->global) return JS_WINDOW;
    if (vm->objs[o].kind == JK_HOST && idl_kind(vm->objs[o].c) == HK_NODE) return vm->objs[o].a;
    return SH_OBJECT_TARGET | o;
}
/* what a listener on node (JS_WINDOW the window, or an object's target) is called with as this */
static jv sh_this_of(js_vm *vm, uint32_t node) {
    if (node == JS_WINDOW) return jv_obj(vm->global);
    if (node & SH_OBJECT_TARGET) return jv_obj(node & ~SH_OBJECT_TARGET);
    return sh_wrap(vm, node);
}

/* fn called as a listener of ev on node (an on* handler when handler is set): its error
   recorded, not passed on. 0 when the step budget is spent */
static int sh_call_listener(js_vm *vm, jv fn, uint32_t node, jv ev, uint32_t run, int handler) {
    /* the changes made before the listener runs, recorded as they were made */
    if (vm->host && vm->host->mreg_live) script_observe_flush(vm);
    uint32_t saved = vm->cur_run;
    vm->cur_run = run;
    jv args[1] = { ev }, self = sh_this_of(vm, node), f = fn;
    /* an object that handles events: its handleEvent, called on it */
    if (!js_is_callable(vm, fn)) {
        self = fn;
        f = js_get(vm, fn, js_atom_ascii(vm, "handleEvent"));
        if (!vm->throwing && !js_is_callable(vm, f)) js_throw_msg(vm, vm->type_error_proto, "The provided callback is not callable.");
    }
    jv r = vm->throwing ? JV_HOLE : js_call(vm, f, self, args, 1);
    vm->cur_run = saved;
    if (vm->throwing && sh_uncaught(vm, run, SCRIPT_PHASE_EVENT) == 2) return 0;
    /* an on* handler's return value (HTML 8.1.8.1): false cancels the event; a beforeunload
       handler's any but null or undefined, its returnValue then too (src/script/input.c). A
       listener's is nothing */
    if (handler && vm->objs[jv_idx(ev)].b == js_atom_ascii(vm, "beforeunload")) script_unload_returned(vm, ev, r);
    else if (handler && r == JV_FALSE && (vm->objs[jv_idx(ev)].a & EV_CANCELABLE)) vm->objs[jv_idx(ev)].a |= EV_PREVENTED;
    sh_checkpoint(vm);
    return vm->throwing != 2;
}
/* the object of an event's target: the global, an object's own, a node's wrapper when it has one (else 0) */
static uint32_t sh_target_object(js_vm *vm, uint32_t node) {
    if (node == JS_WINDOW) return vm->global;
    if (node & SH_OBJECT_TARGET) return node & ~SH_OBJECT_TARGET;
    return node < len(vm->wrappers) && vm->wrappers[node] && vm->objs[vm->wrappers[node]].a == node ? vm->wrappers[node] : 0;
}
/* an event handler attribute's function (idl.h: key its private key on the object): the one a script gave (JV_NULL when
   it took it away), else the content attribute's; JV_UNDEF for none. *run, when not 0: the run its call is counted to */
static jv sh_handler(js_vm *vm, uint32_t node, uint32_t type, uint32_t key, uint32_t *run) {
    uint32_t o = sh_target_object(vm, node);
    jv v = o && key ? idl_handler(vm, o, key) : JV_HOLE;
    if (v != JV_HOLE) return v;
    if ((node & SH_OBJECT_TARGET) && node != JS_WINDOW) {
        /* an object whose handlers are not in the table: its own property on<type> */
        uint32_t on = js_atom(vm, js_str_concat(vm, js_str_ascii(vm, "on"), type)), f;
        return js_get_own(vm, o, on, &v, &f) ? v : JV_UNDEF;
    }
    for (size_t i = 0; i < len(vm->listeners); i++) {
        js_listener l = vm->listeners[i];
        if (!l.live || l.attr != 1 || l.target != node || l.type != type) continue;
        if (run) *run = l.run;
        return jv_obj(l.fn);
    }
    return JV_UNDEF;
}
jv script_handler_get(js_vm *vm, uint32_t o, uint32_t type, uint32_t key) {
    jv v = sh_handler(vm, sh_target_of(vm, o), type, key, 0);
    return v == JV_UNDEF ? JV_NULL : v;
}
/* ... given a function (an object, or null for none): a listener of that event, recorded */
void script_handler_set(js_vm *vm, uint32_t o, uint32_t type, uint32_t key, jv v) {
    js_define(vm, o, key, v, JS_SHAPE_HIDDEN);
    uint32_t x = sh_target_of(vm, o);
    if (x == JS_WINDOW || (x & SH_OBJECT_TARGET) || !js_is_callable(vm, v)) return;
    for (size_t i = 0; i < len(vm->listeners); i++) {
        js_listener l = vm->listeners[i];
        if (l.live && l.attr == 2 && l.target == x && l.type == type) return;
    }
    js_listener l;
    memset(&l, 0, sizeof l);
    l.target = x;
    l.type = type;
    l.attr = 2;
    l.live = 0;
    l.run = vm->cur_run;
    l.rec = sh_listener_rec(vm, x, type, 0);
    push(vm->listeners, l);
}
/* the listeners of ev on one node of its path, of the phase (1 capturing, 2 at the
   target, 3 bubbling): 0 when the step budget is spent */
static int sh_listeners_at(js_vm *vm, uint32_t node, jv ev, uint32_t phase) {
    uint32_t e = jv_idx(ev), type = vm->objs[e].b;
    idl_set_field(vm, e, Event_currentTarget, sh_this_of(vm, node));
    idl_set_field(vm, e, Event_eventPhase, jv_num(phase));
    /* the handler of an on* attribute, a script's or the element's: first, not in capture */
    if (phase != 1) {
        uint32_t run = vm->cur_run;
        jv hf = sh_handler(vm, node, type, idl_handler_key(vm, type), &run);
        if (js_is_callable(vm, hf) && !sh_call_listener(vm, hf, node, ev, run, 1)) return 0;
        if (vm->objs[e].a & EV_STOP_NOW) return 1;
    }
    /* the listeners there now, in the order they were added */
    vector<uint32_t> now;
    for (size_t i = 0; i < len(vm->listeners); i++) {
        js_listener l = vm->listeners[i];
        if (!l.live || l.attr || l.target != node || l.type != type) continue;
        if (phase == 1 && !l.capture) continue;
        if (phase == 3 && l.capture) continue;
        push(now, (uint32_t)i);
    }
    for (size_t k = 0; k < len(now); k++) {
        js_listener l = vm->listeners[now[k]];
        if (!l.live) continue;
        if (l.once) sh_listener_gone(vm, now[k]);
        if (!sh_call_listener(vm, jv_obj(l.fn), node, ev, l.run, 0)) return 0;
        if (vm->objs[e].a & EV_STOP_NOW) return 1;
    }
    return 1;
}
/* ev dispatched at target (JS_WINDOW the window, or an object's target, which has no
   path but itself): its path's listeners, in order. 1 unless a listener cancelled it */
static int sh_dispatch_on(js_vm *vm, uint32_t target, jv ev);
int sh_dispatch(js_vm *vm, uint32_t target, jv ev) {
    /* the event stands on the VM's stack, a root of the collector's, till every listener has run: a microtask between
       two of them, which has it no longer among its arguments, may collect at a loop's turn */
    uint32_t sp0 = vm->sp;
    if (!js_room(vm, sp0 + 1, vm->nframes)) return 1;
    vm->stack[vm->sp++] = ev;
    int ok = sh_dispatch_on(vm, target, ev);
    vm->sp = sp0;
    return ok;
}
static int sh_dispatch_on(js_vm *vm, uint32_t target, jv ev) {
    dom_document *d = vm->host->d;
    uint32_t e = jv_idx(ev);
    vector<uint32_t> path;
    push(path, target);
    int shadows = d->shadow_len > 1;
    /* the flat tree's slots, which a slotted node's path goes through (src/dom/dom.h) */
    if (shadows) dom_flatten(d);
    if (target != JS_WINDOW && !(target & SH_OBJECT_TARGET) && !(vm->objs[e].a & EV_NOPATH)) {
        int composed = (vm->objs[e].a & EV_COMPOSED) != 0;
        if (shadows) for (uint32_t p = script_event_parent(d, target, target, composed); p; p = script_event_parent(d, p, target, composed)) push(path, p);
        else for (uint32_t p = d->node[target].parent; p; p = d->node[p].parent) push(path, p);
        /* the window is on the path of an event at a node of the document, load aside */
        uint32_t lt = js_atom_ascii(vm, "load");
        if (path[len(path) - 1] == 1 && vm->objs[e].b != lt) push(path, JS_WINDOW);
    }
    idl_set_field(vm, e, Event_target, sh_this_of(vm, target));
    if (shadows) {
        /* the path, for composedPath() */
        uint32_t pa = js_array_new(vm, 0);
        for (size_t i = 0; i < len(path); i++) js_array_push(vm, pa, sh_this_of(vm, path[i]));
        idl_set_field(vm, e, KEPT_path, jv_obj(pa));
    }
    /* a listener in a tree the target's shadow tree is not part of sees the host it is in */
#define SH_RETARGET(at) if (shadows) idl_set_field(vm, e, Event_target, sh_this_of(vm, script_retarget(d, target, (at))))
    for (size_t i = len(path); i > 1 && !(vm->objs[e].a & (EV_STOP | EV_STOP_NOW)); i--) {
        SH_RETARGET(path[i - 1]);
        if (!sh_listeners_at(vm, path[i - 1], ev, 1)) return 1;
    }
    SH_RETARGET(target);
    if (!(vm->objs[e].a & (EV_STOP | EV_STOP_NOW)) && !sh_listeners_at(vm, target, ev, 2)) return 1;
    if (vm->objs[e].a & EV_BUBBLES)
        for (size_t i = 1; i < len(path) && !(vm->objs[e].a & (EV_STOP | EV_STOP_NOW)); i++) {
            SH_RETARGET(path[i]);
            if (!sh_listeners_at(vm, path[i], ev, 3)) return 1;
        }
#undef SH_RETARGET
    idl_set_field(vm, e, Event_currentTarget, JV_NULL);
    idl_set_field(vm, e, Event_eventPhase, jv_num(0));
    if (shadows) {
        /* after the dispatch: the target the document sees, an empty path */
        idl_set_field(vm, e, Event_target, sh_this_of(vm, script_retarget(d, target, 1)));
        idl_set_field(vm, e, KEPT_path, jv_obj(js_array_new(vm, 0)));
    }
    return !(vm->objs[e].a & EV_PREVENTED);
}
int sh_fire(js_vm *vm, uint32_t target, const char *type, uint32_t flags) {
    jv ev = sh_event_new(vm, js_atom_ascii(vm, type), flags | EV_TRUSTED);
    return sh_dispatch(vm, target, ev);
}

/* the document has an input element's name (its atom then kept: a name stays), looked for
   again only when the document has new names */
static uint32_t sh_inputs(struct js_host *h) {
    const dom_document *d = h->d;
    if (!h->input_nm && d->names_n != h->input_seen) {
        h->input_seen = (uint32_t)d->names_n;
        h->input_nm = names_find(d, "input", 5);
    }
    return h->input_nm;
}
/* x and y have the same attribute of that name, the same value */
static int sh_same_attr(const dom_document *d, uint32_t x, uint32_t y, const char *name) {
    uint32_t a = sh_attr_z(d, x, name), b = sh_attr_z(d, y, name);
    if (!a || !b) return !a && !b;
    amb_span p = d->attr[a].value, q = d->attr[b].value;
    return p.len == q.len && (!p.len || memcmp(text_ptr(d, p), text_ptr(d, q), p.len) == 0);
}
/* a click at element x: the user's click event (the host's click_ev, a pointer event of
   the input unit's), or a script's; a checkbox's or radio's checkedness changes before it
   (HTML's legacy-pre-activation behavior: a radio checked takes its group, src/html/forms.c),
   and back after a cancel (a radio's group's old checked button checked again, while it is a
   radio of x's name and form owner, as Chromium has it); a label's control is clicked after
   it; then the click's default action: a submit or reset button's form, a link */
static int sh_attr_is(const dom_document *d, uint32_t x, const char *name, const char *v, size_t vn);
static int sh_input_type_is(const dom_document *d, uint32_t x, const char *t);
/* a labelable element (HTML 4.10.2): a button, an input but a hidden one, a meter, an
   output, a progress, a select, a textarea */
static int sh_labelable(const dom_document *d, uint32_t x) {
    if (sh_named(d, x, "input")) return !sh_input_type_is(d, x, "hidden");
    return sh_named(d, x, "button") || sh_named(d, x, "meter") || sh_named(d, x, "output") || sh_named(d, x, "progress") ||
           sh_named(d, x, "select") || sh_named(d, x, "textarea");
}
/* a label's labeled control: the first element in tree order of its for's id when that is
   labelable, else (no for) its first labelable descendant; 0 when none */
static uint32_t sh_labeled(const dom_document *d, uint32_t lab) {
    uint32_t f = sh_attr_z(d, lab, "for");
    if (!f) {
        for (uint32_t c = sh_next_in(d, lab, lab); c; c = sh_next_in(d, c, lab)) if (sh_is_elem(d, c) && sh_labelable(d, c)) return c;
        return 0;
    }
    vector<char> id;
    append_range(id, text_ptr(d, d->attr[f].value), d->attr[f].value.len);
    if (!len(id)) return 0;
    for (uint32_t c = sh_next_in(d, 1, 1); c; c = sh_next_in(d, c, 1))
        if (sh_is_elem(d, c) && sh_attr_is(d, c, "id", data(id), len(id))) return sh_labelable(d, c) ? c : 0;
    return 0;
}
int sh_click_at(js_vm *vm, uint32_t x, uint32_t trusted) {
    struct js_host *h = vm->host;
    dom_document *d = vm->host->d;
    jv ev = h->click_ev;
    h->click_ev = JV_UNDEF;
    int box = 0, was = 0;
    uint32_t old = 0;
    if (sh_named(d, x, "input")) {
        int ty = form_input_type(d, x);
        if (ty == FORM_CHECKBOX) box = 1;
        if (ty == FORM_RADIO) box = 2;
    }
    if (sh_attr_z(d, x, "disabled") && (sh_named(d, x, "button") || sh_named(d, x, "input"))) return 0;
    if (box) {
        was = form_checked(d, x);
        /* the group's checked button before the click, x itself when it was checked (Chromium's ClickHandlingState) */
        if (box == 2) old = was ? x : form_group_checked(d, x);
        if (h->pt_armed) script_click_keep(vm);
        form_set_checked(d, x, box == 1 ? !was : 1);
    }
    if (!jv_is_obj(ev)) ev = script_click_event(vm, trusted);
    int ok = sh_dispatch(vm, x, ev);
    if (box == 1 && !ok) form_set_checked(d, x, was);
    if (box == 2 && !ok) {
        /* the old checked button checked again while it is a radio of x's name and form owner; none, x unchecked */
        if (!old) form_set_checked(d, x, 0);
        else if (d->node[old].live && sh_named(d, old, "input") && form_input_type(d, old) == FORM_RADIO &&
                 form_owner(d, old) == form_owner(d, x) && sh_same_attr(d, old, x, "name"))
            form_set_checked(d, old, 1);
    }
    if (box && ok && (box == 1 || !was)) {
        sh_fire(vm, x, "input", EV_BUBBLES | trusted);
        sh_fire(vm, x, "change", EV_BUBBLES | trusted);
    }
    /* a label's activation (HTML 4.10.4): its control focused, then clicked with the
       click's own coordinates and detail, unless the click was in the control */
    uint32_t lab = 0;
    for (uint32_t y = x; ok && y && y != 1 && !lab; y = d->node[y].parent) if (sh_named(d, y, "label")) lab = y;
    uint32_t ctl = lab ? sh_labeled(d, lab) : 0;
    for (uint32_t y = x; ctl && y; y = d->node[y].parent) if (y == ctl) ctl = 0;
    if (ctl) {
        script_focus(vm, ctl);
        h->click_ev = script_click_copy(vm, ev);
        sh_click_at(vm, ctl, trusted);
        return ok;
    }
    if (ok) script_click_default(vm, x);
    return ok;
}

/* ---- the timers: in virtual time, each one's record kept ---- */

static void sh_timer_rec(js_vm *vm, size_t i) {
    if (!vm->host || vm->timers[i].rec) return;
    struct js_host *h = vm->host;
    js_timer t = vm->timers[i];
    script_timer_h r = timer_new(h->rt);
    h->rt->timer[r.index].run = t.run;
    double delay = t.interval >= 0 ? t.interval : t.due - vm->now;
    h->rt->timer[r.index].delay = delay > 0 ? (uint32_t)delay : 0;
    h->rt->timer[r.index].repeats = (uint8_t)(t.interval >= 0);
    h->rt->timer[r.index].state = SCRIPT_TIMER_STATE_PENDING;
    vm->timers[i].rec = r.index;
}
/* a host task (a network response, an inserted script's run) after delay ms of virtual
   time, on the timers' queue: a timer of no script's, which no clearTimeout reaches, its
   native the host's task runner (H_TASK), its arguments the task's kind and its argument:
   a number (a record's place), or an object, which the arguments keep for the task (the
   collector reaches a live timer's) */
static void sh_task_value(js_vm *vm, double delay, uint32_t kind, jv arg) {
    struct js_host *h = vm->host;
    js_timer t;
    memset(&t, 0, sizeof t);
    t.id = 0xFFFFFFFEu;
    t.due = vm->now + delay;
    t.interval = -1;
    t.fn = jv_obj(h->task_fn);
    uint32_t a = js_array_new(vm, 0);
    js_array_push(vm, a, jv_num(kind));
    js_array_push(vm, a, arg);
    t.args = a;
    t.nargs = 2;
    t.live = 1;
    t.seq = ++vm->timer_seq;
    t.run = vm->cur_run;
    t.rec = SH_TASK_REC;
    push(vm->timers, t);
}
void sh_task(js_vm *vm, double delay, uint32_t kind, uint32_t arg) { sh_task_value(vm, delay, kind, jv_num(arg)); }
void sh_task_obj(js_vm *vm, double delay, uint32_t kind, uint32_t o) { sh_task_value(vm, delay, kind, jv_obj(o)); }
/* the document's URL: the loader's for the page, then as its fragment and history change
   it (empty with no page) */
void sh_page_url_v(js_vm *vm, vector<char> *out);
void sh_page_url(js_vm *vm, char *out, size_t cap) {
    vector<char> u;
    sh_page_url_v(vm, &u);
    size_t n = len(u);
    if (n >= cap) {
        /* longer than a buffer: a script gave it a long fragment, which nothing is resolved against */
        n = 0;
        while (n < cap - 1 && u[n] != '#') n++;
    }
    memcpy(out, n ? data(u) : "", n);
    out[n] = 0;
}
void sh_page_url_v(js_vm *vm, vector<char> *out) {
    struct js_host *h = vm->host;
    clear(*out);
    if (len(h->docurl)) { append_range(*out, data(h->docurl), len(h->docurl)); return; }
    if (!h->page || h->page >= h->nt->resource_len) return;
    amb_span u = h->nt->resource[h->page].final_url;
    append_range(*out, text_ptr(h->nt, u), u.len);
}

/* a script element's src as an absolute URL, a NUL at its end; 0 when it is no URL */
static int sh_src_url(js_vm *vm, uint32_t x, vector<char> *out) {
    const dom_document *d = vm->host->d;
    uint32_t sa = sh_attr_z(d, x, "src");
    amb_span v = d->attr[sa].value;
    char base[8400];
    sh_base_url(vm, base, sizeof base);
    if (!net_url_whole(base, v.len ? text_ptr(d, v) : "", v.len, vm->host->charset - 1, out)) return 0;
    push(*out, 0);
    return 1;
}

/* every timer not yet recorded (a microtask is not one), recorded */
static void sh_timers_seen(js_vm *vm) {
    for (size_t i = 0; i < len(vm->timers); i++) if (!vm->timers[i].rec) sh_timer_rec(vm, i);
}

/* the timers run in virtual time, in order of their due times (then of their making),
   until none is left, the clock passes until, or max have run: how many ran. An
   uncaught exception in one is recorded (or written to stderr with no page). */
uint32_t js_run_timers(js_vm *vm, double until, uint32_t max) {
    uint32_t ran = 0;
    while (ran < max && !(vm->host && vm->host->navigated)) {
        js_gc_maybe(vm);
        if (vm->host) sh_timers_seen(vm);
        int64_t best = -1;
        for (size_t i = 0; i < len(vm->timers); i++) {
            js_timer t = vm->timers[i];
            if (!t.live) continue;
            if (best < 0 || t.due < vm->timers[(size_t)best].due || (t.due == vm->timers[(size_t)best].due && t.seq < vm->timers[(size_t)best].seq)) best = (int64_t)i;
        }
        if (best < 0) break;
        js_timer t = vm->timers[(size_t)best];
        if (t.due > until) break;
        if (t.due > vm->now) vm->now = t.due;
        if (t.interval >= 0) {
            vm->timers[(size_t)best].due = vm->now + t.interval;
            vm->timers[(size_t)best].seq = ++vm->timer_seq;
        } else vm->timers[(size_t)best].live = 0;
        vm->timers[(size_t)best].fired++;
        vector<jv> av;
        for (uint32_t k = 0; t.args && k < t.nargs; k++) push(av, js_array_get(vm, t.args, k));
        if (t.rec == 0xFFFFFFFEu) push(av, jv_num(vm->now));       /* requestAnimationFrame's time */
        uint32_t saved = vm->cur_run;
        vm->cur_run = t.run;
        if (vm->host) vm->host->phase = SCRIPT_PHASE_TIMER;
        js_call(vm, t.fn, JV_UNDEF, data(av), (uint32_t)len(av));
        vm->cur_run = saved;
        ran++;
        if (vm->throwing == 2) break;
        if (vm->throwing) sh_uncaught(vm, t.run, SCRIPT_PHASE_TIMER);
        sh_checkpoint(vm);
        if (vm->throwing == 2) break;
    }
    return ran;
}
/* the end of one of the page's tasks before its timers' (a script of the parse, a module
   script, DOMContentLoaded's listeners, a waiting script): no C code holds an engine value
   then outside the VM's tables and the host's roots, so the collector may run, as before
   each timer (js_gc_maybe: when the heap has doubled since its last collection) */
static void sh_between(js_vm *vm) { js_gc_maybe(vm); }

/* ---- the host's hooks ---- */

/* ---- the view: computed values and geometry (src/script/view.c) ---- */

/* the view made up to date for a script's read: a cascade and a layout it forced are
   counted to the script whose code reads */
void sh_view(js_vm *vm) {
    struct js_host *h = vm->host;
    uint32_t before = script_view_runs(h);
    script_base_sync(vm);
    script_view_update(h);
    uint32_t r = vm->cur_run;
    if (script_view_runs(h) != before && r && r < h->rt->run_len && h->rt->run[r].live) h->rt->run[r].layouts++;
}
/* a DOMRect of x, y, width and height */
static jv sh_rect(js_vm *vm, const double *v) {
    static const uint32_t fs[] = { DOMRectReadOnly_x, DOMRectReadOnly_y, DOMRectReadOnly_width, DOMRectReadOnly_height };
    uint32_t r = idl_new(vm, IDL_DOMRect, 0);
    for (size_t i = 0; i < 4; i++) idl_set_field(vm, r, fs[i], jv_num(v[i] == 0 ? 0 : v[i]));
    return jv_obj(r);
}
/* ... its top, right, bottom or left, derived; its eight numbers as a plain object (toJSON) */
static double sh_rect_side(js_vm *vm, uint32_t o, uint32_t m) {
    double x = js_to_number(vm, idl_field(vm, o, DOMRectReadOnly_x)), y = js_to_number(vm, idl_field(vm, o, DOMRectReadOnly_y));
    double w = js_to_number(vm, idl_field(vm, o, DOMRectReadOnly_width)), h = js_to_number(vm, idl_field(vm, o, DOMRectReadOnly_height));
    double v = m == DOMRectReadOnly_top ? (h < 0 ? y + h : y) : m == DOMRectReadOnly_right ? (w < 0 ? x : x + w) :
               m == DOMRectReadOnly_bottom ? (h < 0 ? y : y + h) : (w < 0 ? x + w : x);
    return v == 0 ? 0 : v;
}
static jv sh_rect_json(js_vm *vm, uint32_t r) {
    static const char *const fs[] = { "x", "y", "width", "height", "top", "right", "bottom", "left" };
    uint32_t o = js_obj_new(vm, JK_PLAIN, vm->object_proto);
    for (size_t i = 0; i < 8; i++) {
        uint32_t at = js_atom_ascii(vm, fs[i]);
        jv v = js_get(vm, jv_obj(r), at);
        if (vm->throwing) return JV_HOLE;
        js_define(vm, o, at, v, 0);
    }
    return jv_obj(o);
}
/* the bounding rect of an element's client rects (CSSOM View 6.1): zeros for none; the
   first when every one is empty; else the smallest that holds every one not empty */
static void sh_bounding(const double *r, uint32_t n, double *out) {
    out[0] = out[1] = out[2] = out[3] = 0;
    if (!n) return;
    int any = 0;
    double x0 = 0, y0 = 0, x1 = 0, y1 = 0;
    for (uint32_t i = 0; i < n; i++) {
        const double *q = r + 4 * i;
        if (q[2] == 0 || q[3] == 0) continue;
        if (!any || q[0] < x0) x0 = q[0];
        if (!any || q[1] < y0) y0 = q[1];
        if (!any || q[0] + q[2] > x1) x1 = q[0] + q[2];
        if (!any || q[1] + q[3] > y1) y1 = q[1] + q[3];
        any = 1;
    }
    if (!any) { for (int k = 0; k < 4; k++) out[k] = r[k]; return; }
    out[0] = x0; out[1] = y0; out[2] = x1 - x0; out[3] = y1 - y0;
}
#define SH_RECTS_MAX 256
static double sh_round(double v) { return floor(v + 0.5); }
/* a length's pixels as an integer property gives them: its end's and its start's rounded */
static double sh_snap(double at, double size) { return sh_round(at + size) - sh_round(at); }

/* the element's offset parent (CSSOM View 7): none for the root, the body, an element not
   rendered; else its nearest ancestor that is a td, a th, a table or the body */
uint32_t sh_offset_parent(js_vm *vm, uint32_t x) {
    struct js_host *h = vm->host;
    const dom_document *d = h->d;
    sh_view(vm);
    if (!script_view_rendered(h, x) || sh_named(d, x, "body") || x == sh_elem_child(d, 1, 0)) return 0;
    for (uint32_t p = d->node[x].parent; p && p != 1; p = d->node[p].parent)
        if (sh_named(d, p, "td") || sh_named(d, p, "th") || sh_named(d, p, "table") || sh_named(d, p, "body")) return p;
    return 0;
}
/* offsetLeft, offsetTop, offsetWidth, offsetHeight (which 0 to 3): the first box's border
   edge, from the offset parent's padding edge (or the page's, for the body or none), and
   the size of every box's bounds */
double sh_offset(js_vm *vm, uint32_t x, uint32_t which) {
    struct js_host *h = vm->host;
    const dom_document *d = h->d;
    sh_view(vm);
    double r[4 * SH_RECTS_MAX], b[4];
    uint32_t n = script_view_rects(h, x, r, SH_RECTS_MAX);
    if (!n) return 0;
    if (n > SH_RECTS_MAX) n = SH_RECTS_MAX;
    sh_bounding(r, n, b);
    if (which == 2) return sh_snap(b[0], b[2]);
    if (which == 3) return sh_snap(b[1], b[3]);
    if (sh_named(d, x, "body")) return 0;
    uint32_t op = sh_offset_parent(vm, x);
    double base = 0, pb[4], pbr[4];
    if (op && !sh_named(d, op, "body") && script_view_border_box(h, op, pb) && script_view_borders(h, op, pbr))
        base = which == 0 ? pb[0] + pbr[3] : pb[1] + pbr[0];
    return sh_round((which == 0 ? r[0] : r[1]) - base);
}
/* clientLeft, clientTop, clientWidth, clientHeight (which 0 to 3): the borders' widths and
   the padding box's size; the viewport's for the root element, and in quirks mode for the
   body element instead (CSSOM View 6, as Chromium has it); 0 for an inline element */
static double sh_client(js_vm *vm, uint32_t x, uint32_t which) {
    struct js_host *h = vm->host;
    const dom_document *d = h->d;
    sh_view(vm);
    double bb[4], br[4];
    if (!script_view_border_box(h, x, bb) || !script_view_borders(h, x, br)) return 0;
    uint32_t vx = d->node[1].mode == DOM_DOCUMENT_MODE_QUIRKS ? sh_doc_child(d, "body") : sh_elem_child(d, 1, 0);
    if (x == vx && which >= 2) return which == 2 ? h->view_w : h->view_h;
    if (which == 0) return sh_round(br[3]);
    if (which == 1) return sh_round(br[0]);
    if (which == 2) return sh_snap(bb[0] + br[3], bb[2] - br[1] - br[3]);
    return sh_snap(bb[1] + br[0], bb[3] - br[0] - br[2]);
}

/* an element's reflected attribute: its value, or "" */
jv sh_attr_value(js_vm *vm, const dom_document *d, uint32_t x, const char *name) {
    uint32_t at = sh_attr_z(d, x, name);
    if (!at) return jv_str(A_EMPTY);
    return sh_span(vm, d, d->attr[at].value);
}
/* a list that stays as it is made (querySelectorAll's NodeList, getClientRects' DOMRectList), of an array's items; one of
   nodes */
jv sh_fixed_list(js_vm *vm, uint32_t iface, uint32_t arr) {
    uint32_t o = idl_new(vm, iface, HK_LIST);
    vm->objs[o].x = jv_obj(arr);
    return jv_obj(o);
}
static jv sh_node_array(js_vm *vm, const vector<uint32_t> *xs) {
    uint32_t a = js_array_new(vm, 0);
    for (size_t i = 0; i < len(*xs); i++) { jv w = sh_wrap(vm, (*xs)[i]); js_array_push(vm, a, w); }
    return sh_fixed_list(vm, IDL_NodeList, a);
}

/* ---- live collections (DOM 4.2.10, HTML 2.6.2) ----
   childNodes, children, getElementsByTagName, getElementsByClassName, getElementsByName,
   and the collections of a document (forms, images, links, anchors, scripts), a form
   (elements), a select (options), a table (rows, tBodies) and a row (cells). A
   collection is a host object (HK_LIST) over a record of the host's (h->lists): its
   root, what it holds, and a cache of its length and of the last item read with its
   index, so a walk through it in order steps from one item to the next. The cache is
   valid at the versions of the DOM it was read at: the tree's, which moves with every
   node inserted or removed, and for a collection an attribute decides (by class, by
   name, links ...) the attributes', which moves with every attribute set or removed.
   The versions follow the DOM's own mutation log, read on from where they left it, so
   a script that sets attributes in a loop over a by-tag collection keeps its cache. A
   root and a key name one collection, the same object each time it is asked for. */

/* (the kinds: host.h's LC_*) */
/* the collections of a root's own children (the others are of its subtree) */
static int sh_lc_shallow(uint32_t k) { return k == LC_CHILD_NODES || k == LC_CHILDREN || k == LC_CELLS || k == LC_TBODIES; }
/* those whose items an attribute decides */
static int sh_lc_by_attr(uint32_t k) {
    return k == LC_BY_CLASS || k == LC_BY_NAME || k == LC_LINKS || k == LC_ANCHORS || k == LC_FORM_ELEMENTS;
}

/* the DOM's versions brought up to its mutation log */
static void sh_versions(struct js_host *h) {
    dom_document *d = h->d;
    size_t n = d->mutation_len;
    int tree = 0, attrs = 0;
    for (size_t i = h->log_pos; i < n; i++) {
        dom_op op = d->mutation[i].op;
        if (op == DOM_OP_APPEND_CHILD || op == DOM_OP_INSERT_BEFORE || op == DOM_OP_REMOVE_CHILD || op == DOM_OP_DESTROY) tree = 1;
        else if (op == DOM_OP_SET_ATTRIBUTE || op == DOM_OP_SET_ATTRIBUTE_NS || op == DOM_OP_REMOVE_ATTRIBUTE) attrs = 1;
    }
    h->log_pos = n;
    if (tree) h->tree_ver++;
    if (attrs) h->attr_ver++;
}

/* whether an attribute's value (s, n) holds the token (t, tn) among its white-space-separated ones */
/* ci: without ASCII case (a quirks-mode document's classes, DOM 4.2.6) */
static int sh_has_token_in(const char *s, size_t n, const char *t, size_t tn, int ci) {
    size_t i = 0;
    while (i < n) {
        while (i < n && sh_ws(s[i])) i++;
        size_t b = i;
        while (i < n && !sh_ws(s[i])) i++;
        if (i <= b || i - b != tn) continue;
        size_t k = 0;
        for (; k < tn; k++) {
            char x = s[b + k], y = t[k];
            if (ci && x >= 'A' && x <= 'Z') x = (char)(x + 32);
            if (ci && y >= 'A' && y <= 'Z') y = (char)(y + 32);
            if (x != y) break;
        }
        if (k == tn) return 1;
    }
    return 0;
}
static int sh_attr_is(const dom_document *d, uint32_t x, const char *name, const char *v, size_t vn) {
    uint32_t at = sh_attr_z(d, x, name);
    return at && d->attr[at].value.len == vn && memcmp(text_ptr(d, d->attr[at].value), v, vn) == 0;
}
/* an input whose type is the one given, ASCII case-insensitively */
static int sh_input_type_is(const dom_document *d, uint32_t x, const char *t) {
    uint32_t ty = sh_attr_z(d, x, "type");
    size_t n = strlen(t);
    return ty && d->attr[ty].value.len == n && sh_ci_eq(text_ptr(d, d->attr[ty].value), t, n);
}

/* whether the collection l holds the node c, one of its root's children or descendants */
static int sh_lc_holds(const struct js_host *h, const sh_list *l, uint32_t c) {
    const dom_document *d = h->d;
    if (d->node[c].kind != DOM_NODE_KIND_ELEMENT) return l->kind == LC_CHILD_NODES;
    const char *key = data(h->keys) + l->koff;
    switch (l->kind) {
    case LC_CHILD_NODES: case LC_CHILDREN: return 1;
    case LC_BY_TAG:
        if (l->klen == 1 && key[0] == '*') return 1;
        /* an HTML element by its name lower-cased, a foreign one by the name as given */
        if (d->node[c].ns == DOM_NAMESPACE_HTML) return l->lower && d->node[c].name == l->lower;
        return l->given && d->node[c].name == l->given;
    case LC_BY_CLASS: {
        uint32_t at = sh_attr_z(d, c, "class");
        if (!at) return 0;
        const char *s = text_ptr(d, d->attr[at].value);
        size_t sn = d->attr[at].value.len, i = 0;
        int any = 0;
        while (i < l->klen) {
            while (i < l->klen && sh_ws(key[i])) i++;
            size_t b = i;
            while (i < l->klen && !sh_ws(key[i])) i++;
            if (i == b) break;
            if (!sh_has_token_in(s, sn, key + b, i - b, d->node[1].mode == DOM_DOCUMENT_MODE_QUIRKS)) return 0;
            any = 1;
        }
        return any;
    }
    case LC_BY_NAME: return d->node[c].ns == DOM_NAMESPACE_HTML && sh_attr_is(d, c, "name", key, l->klen);
    case LC_FORMS: return sh_named(d, c, "form");
    case LC_IMAGES: return sh_named(d, c, "img");
    case LC_LINKS: return (sh_named(d, c, "a") || sh_named(d, c, "area")) && sh_attr_z(d, c, "href");
    case LC_ANCHORS: return sh_named(d, c, "a") && sh_attr_z(d, c, "name");
    case LC_SCRIPTS: return sh_named(d, c, "script");
    case LC_FORM_ELEMENTS:
        /* a form's: the listed elements it owns, in the document; a fieldset's: those in it */
        if (!(sh_named(d, c, "button") || sh_named(d, c, "fieldset") || sh_named(d, c, "object") || sh_named(d, c, "output") ||
              sh_named(d, c, "select") || sh_named(d, c, "textarea") || (sh_named(d, c, "input") && !sh_input_type_is(d, c, "image")) ||
              script_custom_face(h, c)))
            return 0;
        return !sh_named(d, l->root, "form") || script_form_owner(d, c) == l->root;
    case LC_OPTIONS: return sh_named(d, c, "option");
    case LC_ROWS: {
        /* a table's rows: its own, and its sections' (the nearest table above a row is the root) */
        if (!sh_named(d, c, "tr")) return 0;
        uint32_t p = d->node[c].parent;
        while (p && p != l->root && !sh_named(d, p, "table")) p = d->node[p].parent;
        return p == l->root;
    }
    case LC_CELLS: return sh_named(d, c, "td") || sh_named(d, c, "th");
    case LC_TBODIES: return sh_named(d, c, "tbody");
    default: return 0;
    }
}

/* the node before c in tree order within scope (scope itself not): its previous
   sibling's last descendant, or its parent */
uint32_t sh_prev_in(const dom_document *d, uint32_t c, uint32_t scope) {
    if (c == scope) return 0;
    uint32_t p = d->node[c].prev_sibling;
    if (!p) { uint32_t up = d->node[c].parent; return up == scope ? 0 : up; }
    while (d->node[p].last_child) p = d->node[p].last_child;
    return p;
}
/* the subtree a collection's items are found in: its root's, the document's for a form's
   elements when the form is in it (a control's form attribute names its form from anywhere) */
static uint32_t sh_lc_scope(const struct js_host *h, const sh_list *l) {
    return l->kind == LC_FORM_ELEMENTS && sh_named(h->d, l->root, "form") && sh_connected(h->d, l->root) ? 1 : l->root;
}
/* the collection's item after c in its order (its first when c is 0), and before c: 0 when none */
static uint32_t sh_lc_next(const struct js_host *h, const sh_list *l, uint32_t c) {
    const dom_document *d = h->d;
    int shallow = sh_lc_shallow(l->kind);
    uint32_t scope = sh_lc_scope(h, l);
    for (;;) {
        if (!c) c = shallow ? d->node[l->root].first_child : sh_next_in(d, scope, scope);
        else c = shallow ? d->node[c].next_sibling : sh_next_in(d, c, scope);
        if (!c || sh_lc_holds(h, l, c)) return c;
    }
}
static uint32_t sh_lc_prev(const struct js_host *h, const sh_list *l, uint32_t c) {
    const dom_document *d = h->d;
    int shallow = sh_lc_shallow(l->kind);
    uint32_t scope = sh_lc_scope(h, l);
    for (;;) {
        c = shallow ? d->node[c].prev_sibling : sh_prev_in(d, c, scope);
        if (!c || sh_lc_holds(h, l, c)) return c;
    }
}

/* the collection's cache made valid: when the versions it depends on moved, its length
   and its last item forgotten, and a by-tag key's names found again (an element made
   since may have brought the name) */
static void sh_lc_sync(struct js_host *h, uint32_t id) {
    sh_versions(h);
    sh_list l = h->lists[id];
    if (l.tree == h->tree_ver && (!sh_lc_by_attr(l.kind) || l.attrs == h->attr_ver)) return;
    l.tree = h->tree_ver;
    l.attrs = h->attr_ver;
    l.n = ~0u;
    l.ci = 0;
    l.cn = 0;
    if (l.kind == LC_BY_TAG) {
        const dom_document *d = h->d;
        vector<char> low;
        append_range(low, data(h->keys) + l.koff, l.klen);
        for (size_t i = 0; i < len(low); i++) if (low[i] >= 'A' && low[i] <= 'Z') low[i] = (char)(low[i] + 32);
        l.lower = names_find(d, data(low), len(low));
        l.given = names_find(d, data(h->keys) + l.koff, l.klen);
    }
    /* a root the page destroyed holds nothing */
    if (!h->d->node[l.root].live || h->d->node[l.root].gen != l.gen) l.n = 0;
    h->lists[id] = l;
}

/* the collection's item i, or 0: stepped to from the last item read, from its first, or
   back from the last read when that is nearer */
static uint32_t sh_lc_item(struct js_host *h, uint32_t id, uint32_t i) {
    sh_lc_sync(h, id);
    sh_list l = h->lists[id];
    if (l.n != ~0u && i >= l.n) return 0;
    uint32_t c = 0, k = 0;
    if (l.cn && i >= l.ci) { c = l.cn; k = l.ci; }
    else if (l.cn && l.ci - i < i) {
        c = l.cn;
        k = l.ci;
        while (c && k > i) { c = sh_lc_prev(h, &l, c); k--; }
        if (!c) { k = 0; c = sh_lc_next(h, &l, 0); }
    } else c = sh_lc_next(h, &l, 0);
    while (c && k < i) { c = sh_lc_next(h, &l, c); k++; }
    if (c) { h->lists[id].ci = k; h->lists[id].cn = c; }
    else h->lists[id].n = k;
    return c;
}
static uint32_t sh_lc_length(struct js_host *h, uint32_t id) {
    sh_lc_sync(h, id);
    sh_list l = h->lists[id];
    if (l.n != ~0u) return l.n;
    uint32_t c = l.cn, k = l.cn ? l.ci + 1 : 0;
    if (!c) { c = sh_lc_next(h, &l, 0); if (c) { k = 1; h->lists[id].ci = 0; h->lists[id].cn = c; } }
    while (c) { c = sh_lc_next(h, &l, c); if (c) k++; }
    h->lists[id].n = k;
    return k;
}
/* an HTMLCollection's named item: the first element of the id, or an HTML element of the name */
static uint32_t sh_lc_named(struct js_host *h, uint32_t id, const char *name, size_t n) {
    if (!n) return 0;
    sh_lc_sync(h, id);
    sh_list l = h->lists[id];
    if (l.n == 0) return 0;
    const dom_document *d = h->d;
    for (uint32_t c = sh_lc_next(h, &l, 0); c; c = sh_lc_next(h, &l, c)) {
        if (d->node[c].kind != DOM_NODE_KIND_ELEMENT) continue;
        if (sh_attr_is(d, c, "id", name, n)) return c;
        if (d->node[c].ns == DOM_NAMESPACE_HTML && sh_attr_is(d, c, "name", name, n)) return c;
    }
    return 0;
}

/* a collection of a kind and a key under root, new: a NodeList of a node's children or of a name, a form's controls, a
   select's options, else an HTMLCollection. The members that give one keep it (idl.h's same) */
static jv sh_lc_new(js_vm *vm, uint32_t root, uint32_t kind, const char *key, size_t kn) {
    struct js_host *h = vm->host;
    const dom_document *d = h->d;
    if (!len(h->lists)) { sh_list none; memset(&none, 0, sizeof none); push(h->lists, none); }
    sh_list l;
    memset(&l, 0, sizeof l);
    l.root = root;
    l.gen = d->node[root].gen;
    l.kind = kind;
    l.koff = (uint32_t)len(h->keys);
    l.klen = (uint32_t)kn;
    append_range(h->keys, key, kn);
    l.n = ~0u;
    uint32_t id = (uint32_t)len(h->lists);
    uint32_t i = kind == LC_CHILD_NODES || kind == LC_BY_NAME ? IDL_NodeList : kind == LC_FORM_ELEMENTS && sh_named(d, root, "form") ? IDL_HTMLFormControlsCollection :
                 kind == LC_OPTIONS && sh_named(d, root, "select") ? IDL_HTMLOptionsCollection : IDL_HTMLCollection;
    uint32_t o = idl_new(vm, i, HK_LIST);
    vm->objs[o].a = id;
    l.obj = o;
    push(h->lists, l);
    return jv_obj(o);
}
jv sh_collection(js_vm *vm, uint32_t root, uint32_t kind) { return sh_lc_new(vm, root, kind, "", 0); }
/* a collection whose key is a script's value, its text: the one made before for the kind and the key under root (kept on
   its wrapper, in an object by the two), or a new one */
static jv sh_lc_keyed(js_vm *vm, uint32_t root, uint32_t kind, jv arg) {
    vector<char> key, name;
    if (!sh_utf8(vm, arg, &key)) return JV_HOLE;
    jv w = sh_wrap(vm, root);
    if (!jv_is_obj(w)) return JV_NULL;
    push(name, (char)('@' + kind));
    append_range(name, data(key), len(key));
    uint32_t atom = js_atom(vm, js_str_utf8(vm, data(name), len(name))), f;
    jv kept = idl_field(vm, jv_idx(w), KEPT_lists), had;
    if (kept == JV_HOLE) {
        kept = jv_obj(js_obj_new(vm, JK_PLAIN, 0));
        idl_set_field(vm, jv_idx(w), KEPT_lists, kept);
    }
    if (js_get_own(vm, jv_idx(kept), atom, &had, &f)) return had;
    jv v = sh_lc_new(vm, root, kind, data(key), len(key));
    js_define(vm, jv_idx(kept), atom, v, 0);
    return v;
}
/* a list's length; a live one's item i, a node (0 none); a list's item as a value (undefined past its end) */
uint32_t sh_list_length(js_vm *vm, uint32_t o) {
    uint32_t id = vm->objs[o].a;
    return id ? sh_lc_length(vm->host, id) : vm->objs[jv_idx(vm->objs[o].x)].b;
}
uint32_t sh_list_item(js_vm *vm, uint32_t o, uint32_t i) { return vm->objs[o].a ? sh_lc_item(vm->host, vm->objs[o].a, i) : 0; }
static jv sh_list_value(js_vm *vm, uint32_t o, uint32_t i) {
    if (vm->objs[o].a) {
        uint32_t c = sh_lc_item(vm->host, vm->objs[o].a, i);
        return c ? sh_wrap(vm, c) : JV_UNDEF;
    }
    uint32_t a = jv_idx(vm->objs[o].x);
    return i < vm->objs[a].b ? js_array_get(vm, a, i) : JV_UNDEF;
}

/* ---- the members read (src/script/idl/nodes.pl) ---- */

static jv sh_location(js_vm *vm);
static jv sh_location_part(js_vm *vm, uint32_t m);
static jv sh_location_call(js_vm *vm, uint32_t m, jv a0);

/* the text of x's subtree, as textContent and innerText give it */
jv sh_text_get(js_vm *vm, uint32_t x) {
    vector<char> t;
    sh_text_of(vm->host->d, x, &t);
    return sh_str(vm, data(t), len(t));
}
/* the document's title element: its first connected one, 0 for none */
static uint32_t sh_title(const dom_document *d) {
    for (uint32_t y = 1; y < d->node_len; y++) if (d->node[y].live && sh_named(d, y, "title") && sh_connected(d, y)) return y;
    return 0;
}
/* scrollWidth (which 2) and scrollHeight (3): the viewport does not scroll, so the root's is the page's, at least the
   viewport's; an element's its padding box's */
static double sh_scroll_size(js_vm *vm, uint32_t x, uint32_t which) {
    struct js_host *h = vm->host;
    if (x != sh_elem_child(h->d, 1, 0)) return sh_client(vm, x, which);
    double bb[4];
    sh_view(vm);
    double v = which == 2 ? h->view_w : h->view_h;
    if (script_view_border_box(h, x, bb)) { double e = which == 2 ? bb[0] + bb[2] : bb[1] + bb[3]; if (e > v) v = sh_round(e); }
    return v;
}
static jv sh_element_get(js_vm *vm, uint32_t m, uint32_t x) {
    dom_document *d = vm->host->d;
    switch (m) {
    case Element_tagName: return sh_tag_name(vm, d, x);
    case Element_localName: return sh_name(vm, d, d->node[x].name);
    case Element_namespaceURI:
        return sh_cstr(vm, d->node[x].ns == DOM_NAMESPACE_SVG ? "http://www.w3.org/2000/svg" :
                               d->node[x].ns == DOM_NAMESPACE_MATHML ? "http://www.w3.org/1998/Math/MathML" : "http://www.w3.org/1999/xhtml");
    case Element_innerHTML: case Element_outerHTML: {
        /* a shadow root's innerHTML too (DOM's ShadowRoot) */
        vector<char> t;
        sh_html_of(vm->host, d, x, &t, m == Element_outerHTML);
        return sh_str(vm, data(t), len(t));
    }
    case Element_classList: return sh_host_obj(vm, IDL_DOMTokenList, HK_CLASSLIST, x);
    case Element_clientLeft: return jv_num(sh_client(vm, x, 0));
    case Element_clientTop: return jv_num(sh_client(vm, x, 1));
    case Element_clientWidth: return jv_num(sh_client(vm, x, 2));
    case Element_clientHeight: return jv_num(sh_client(vm, x, 3));
    case Element_scrollTop: case Element_scrollLeft: return jv_num(0);
    case Element_scrollWidth: return jv_num(sh_scroll_size(vm, x, 2));
    case Element_scrollHeight: return jv_num(sh_scroll_size(vm, x, 3));
    default: return JV_UNDEF;
    }
}
static jv sh_document_get(js_vm *vm, uint32_t m, uint32_t x) {
    struct js_host *h = vm->host;
    const dom_document *d = h->d;
    switch (m) {
    case Document_documentElement: return sh_wrap(vm, sh_elem_child(d, 1, 0));
    case Document_body: return sh_wrap(vm, sh_doc_child(d, "body"));
    case Document_head: return sh_wrap(vm, sh_doc_child(d, "head"));
    case Document_title: { uint32_t t = sh_title(d); return t ? sh_text_get(vm, t) : jv_str(A_EMPTY); }
    case Document_readyState: return sh_cstr(vm, h->ready >= 3 ? "complete" : h->ready == 2 ? "interactive" : "loading");
    case Document_forms: return sh_collection(vm, x, LC_FORMS);
    case Document_images: return sh_collection(vm, x, LC_IMAGES);
    case Document_links: return sh_collection(vm, x, LC_LINKS);
    case Document_anchors: return sh_collection(vm, x, LC_ANCHORS);
    case Document_scripts: return sh_collection(vm, x, LC_SCRIPTS);
    case Document_currentScript: return sh_wrap(vm, h->cur_script);
    case Document_defaultView: return jv_obj(vm->global);
    case Document_activeElement: return sh_wrap(vm, script_active(vm));
    case Document_location: return sh_location(vm);
    default: return JV_UNDEF;
    }
}
static jv sh_node_get(js_vm *vm, uint32_t m, uint32_t x) {
    dom_document *d = vm->host->d;
    dom_node_kind k = d->node[x].kind;
    int el = k == DOM_NODE_KIND_ELEMENT, text = k == DOM_NODE_KIND_TEXT || k == DOM_NODE_KIND_COMMENT;
    switch (m) {
    case Node_nodeType:
        return jv_num(k == DOM_NODE_KIND_ELEMENT ? 1 : k == DOM_NODE_KIND_TEXT ? 3 : k == DOM_NODE_KIND_COMMENT ? 8 : k == DOM_NODE_KIND_DOCUMENT ? 9 :
                      k == DOM_NODE_KIND_FRAGMENT ? 11 : 10);
    case Node_nodeName:
        if (el) return sh_tag_name(vm, d, x);
        return sh_cstr(vm, k == DOM_NODE_KIND_TEXT ? "#text" : k == DOM_NODE_KIND_COMMENT ? "#comment" : k == DOM_NODE_KIND_DOCUMENT ? "#document" :
                           k == DOM_NODE_KIND_FRAGMENT ? "#document-fragment" : "html");
<<<<<<< HEAD
    case HA_TAGNAME: if (el) return sh_tag_name(vm, d, x); break;
    case HA_LOCALNAME:
        if (el) return sh_name(vm, d, d->node[x].name);
        break;
    case HA_NAMESPACEURI:
        if (el) return sh_cstr(vm, d->node[x].ns == DOM_NAMESPACE_SVG ? "http://www.w3.org/2000/svg" :
                                   d->node[x].ns == DOM_NAMESPACE_MATHML ? "http://www.w3.org/1998/Math/MathML" : "http://www.w3.org/1999/xhtml");
        break;
    case HA_TEXTCONTENT: case HA_INNERTEXT: {
        if (k == DOM_NODE_KIND_DOCUMENT) return JV_NULL;
        vector<char> t;
        sh_text_of(d, x, &t);
        return sh_str(vm, data(t), len(t));
    }
    case HA_NODEVALUE: case HA_DATA:
        if (k == DOM_NODE_KIND_TEXT || k == DOM_NODE_KIND_COMMENT) return sh_span(vm, d, d->node[x].data);
        if (ha == HA_NODEVALUE) return JV_NULL;
        return script_link_get(vm, x, LN_DATA, handled);
    case HA_LENGTH:
        if (k == DOM_NODE_KIND_TEXT || k == DOM_NODE_KIND_COMMENT) {
            jv s = sh_span(vm, d, d->node[x].data);
            return jv_num(vm->strs[jv_idx(s)].len);
        }
        break;
    case HA_INNERHTML: case HA_OUTERHTML: {
        /* a shadow root's innerHTML too (DOM's ShadowRoot) */
        if (!el && !(ha == HA_INNERHTML && k == DOM_NODE_KIND_FRAGMENT && script_shadow_host(d, x))) break;
        vector<char> t;
        sh_html_of(vm->host, d, x, &t, ha == HA_OUTERHTML);
        return sh_str(vm, data(t), len(t));
    }
    case HA_PARENTNODE: return sh_wrap(vm, d->node[x].parent);
    case HA_PARENTELEMENT: { uint32_t p = d->node[x].parent; return sh_is_elem(d, p) ? sh_wrap(vm, p) : JV_NULL; }
    case HA_FIRSTCHILD: return sh_wrap(vm, d->node[x].first_child);
    case HA_LASTCHILD: return sh_wrap(vm, d->node[x].last_child);
    case HA_NEXTSIBLING: return sh_wrap(vm, d->node[x].next_sibling);
    case HA_PREVIOUSSIBLING: return sh_wrap(vm, d->node[x].prev_sibling);
    case HA_FIRSTELEMENTCHILD: return sh_wrap(vm, sh_elem_child(d, x, 0));
    case HA_LASTELEMENTCHILD: return sh_wrap(vm, sh_elem_child(d, x, 1));
    case HA_NEXTELEMENTSIBLING: return sh_wrap(vm, sh_elem_sibling(d, x, 1));
    case HA_PREVIOUSELEMENTSIBLING: return sh_wrap(vm, sh_elem_sibling(d, x, 0));
    case HA_CHILDNODES: return sh_lc_get(vm, x, LC_CHILD_NODES, "", 0);
    case HA_CHILDREN: return k == DOM_NODE_KIND_ELEMENT || k == DOM_NODE_KIND_DOCUMENT ? sh_lc_get(vm, x, LC_CHILDREN, "", 0) : JV_UNDEF;
    case HA_FORMS: if (k == DOM_NODE_KIND_DOCUMENT) return sh_lc_get(vm, x, LC_FORMS, "", 0); break;
    case HA_IMAGES: if (k == DOM_NODE_KIND_DOCUMENT) return sh_lc_get(vm, x, LC_IMAGES, "", 0); break;
    case HA_LINKS: if (k == DOM_NODE_KIND_DOCUMENT) return sh_lc_get(vm, x, LC_LINKS, "", 0); break;
    case HA_ANCHORS: if (k == DOM_NODE_KIND_DOCUMENT) return sh_lc_get(vm, x, LC_ANCHORS, "", 0); break;
    case HA_SCRIPTS: if (k == DOM_NODE_KIND_DOCUMENT) return sh_lc_get(vm, x, LC_SCRIPTS, "", 0); break;
    case HA_ELEMENTS: if (sh_named(d, x, "form") || sh_named(d, x, "fieldset")) return sh_lc_get(vm, x, LC_FORM_ELEMENTS, "", 0); break;
    case HA_OPTIONS: if (sh_named(d, x, "select") || sh_named(d, x, "datalist")) return sh_lc_get(vm, x, LC_OPTIONS, "", 0); break;
    case HA_ROWS:
        if (sh_named(d, x, "table") || sh_named(d, x, "thead") || sh_named(d, x, "tbody") || sh_named(d, x, "tfoot")) return sh_lc_get(vm, x, LC_ROWS, "", 0);
        break;
    case HA_CELLS: if (sh_named(d, x, "tr")) return sh_lc_get(vm, x, LC_CELLS, "", 0); break;
    case HA_TBODIES: if (sh_named(d, x, "table")) return sh_lc_get(vm, x, LC_TBODIES, "", 0); break;
    case HA_CHILDELEMENTCOUNT: {
=======
    case Node_textContent: return el || text || k == DOM_NODE_KIND_FRAGMENT ? sh_text_get(vm, x) : JV_NULL;
    case Node_nodeValue: case CharacterData_data: return text ? sh_span(vm, d, d->node[x].data) : JV_NULL;
    case CharacterData_length: { jv s = sh_span(vm, d, d->node[x].data); return jv_num(vm->strs[jv_idx(s)].len); }
    case Node_parentNode: return sh_wrap(vm, d->node[x].parent);
    case Node_parentElement: { uint32_t p = d->node[x].parent; return sh_is_elem(d, p) ? sh_wrap(vm, p) : JV_NULL; }
    case Node_firstChild: return sh_wrap(vm, d->node[x].first_child);
    case Node_lastChild: return sh_wrap(vm, d->node[x].last_child);
    case Node_nextSibling: return sh_wrap(vm, d->node[x].next_sibling);
    case Node_previousSibling: return sh_wrap(vm, d->node[x].prev_sibling);
    case Node_childNodes: return sh_collection(vm, x, LC_CHILD_NODES);
    case Node_ownerDocument: return k == DOM_NODE_KIND_DOCUMENT ? JV_NULL : sh_wrap(vm, 1);
    case Node_isConnected: return jv_bool(sh_connected(d, x));
    case ParentNode_children: return sh_collection(vm, x, LC_CHILDREN);
    case ParentNode_firstElementChild: return sh_wrap(vm, sh_elem_child(d, x, 0));
    case ParentNode_lastElementChild: return sh_wrap(vm, sh_elem_child(d, x, 1));
    case ParentNode_childElementCount: {
>>>>>>> main
        uint32_t n = 0;
        for (uint32_t c = d->node[x].first_child; c; c = d->node[c].next_sibling) if (d->node[c].kind == DOM_NODE_KIND_ELEMENT) n++;
        return jv_num(n);
    }
<<<<<<< HEAD
    case HA_OWNERDOCUMENT: return k == DOM_NODE_KIND_DOCUMENT ? JV_NULL : sh_wrap(vm, 1);
    case HA_ISCONNECTED: return jv_bool(sh_connected(d, x));
    case HA_BODY: if (k == DOM_NODE_KIND_DOCUMENT) return sh_wrap(vm, sh_doc_child(d, "body")); break;
    case HA_HEAD: if (k == DOM_NODE_KIND_DOCUMENT) return sh_wrap(vm, sh_doc_child(d, "head")); break;
    case HA_DOCUMENTELEMENT: if (k == DOM_NODE_KIND_DOCUMENT) return sh_wrap(vm, sh_elem_child(d, 1, 0)); break;
    case HA_DEFAULTVIEW: if (k == DOM_NODE_KIND_DOCUMENT) return jv_obj(vm->global); break;
    case HA_CURRENTSCRIPT: if (k == DOM_NODE_KIND_DOCUMENT) return sh_wrap(vm, vm->host->cur_script); break;
    case HA_ACTIVEELEMENT: if (k == DOM_NODE_KIND_DOCUMENT) return sh_wrap(vm, script_active(vm)); break;
    case HA_ASYNC: if (sh_script_elem(d, x)) return jv_bool(sh_attr_z(d, x, "async") != 0); break;
    case HA_DEFER: if (sh_script_elem(d, x)) return jv_bool(sh_attr_z(d, x, "defer") != 0); break;
    case HA_READYSTATE: if (k == DOM_NODE_KIND_DOCUMENT) return sh_cstr(vm, vm->host->ready >= 3 ? "complete" : vm->host->ready == 2 ? "interactive" : "loading"); break;
    case HA_TITLE:
        if (k == DOM_NODE_KIND_DOCUMENT) {
            uint32_t t = 0;
            for (uint32_t y = 1; y < d->node_len && !t; y++) if (d->node[y].live && sh_named(d, y, "title") && sh_connected(d, y)) t = y;
            vector<char> s;
            if (t) sh_text_of(d, t, &s);
            return sh_str(vm, data(s), len(s));
        }
        if (el) return sh_attr_value(vm, d, x, "title");
        break;
    case HA_ID: if (el) return sh_attr_value(vm, d, x, "id"); break;
    case HA_CLASSNAME: if (el) return sh_attr_value(vm, d, x, "class"); break;
    /* the members that are URLs, resolved (src/script/links.c); of an element that has none, its attribute's text */
    case HA_HREF: case HA_SRC: case HA_ACTION: {
        jv u = script_link_get(vm, x, ha == HA_HREF ? LN_HREF : ha == HA_SRC ? LN_SRC : LN_ACTION, handled);
        if (*handled) return u;
        *handled = 1;
        if (el) return sh_attr_value(vm, d, x, ha == HA_HREF ? "href" : ha == HA_SRC ? "src" : "action");
        break;
    }
    case HA_BASEURI: case HA_URL: case HA_DOCUMENTURI: case HA_CURRENTSRC: case HA_FORMACTION: case HA_CITE: case HA_POSTER: case HA_TOSTRING:
        return script_link_get(vm, x, LN_BASEURI + (ha - HA_BASEURI), handled);
    case HA_PROTOCOL: case HA_USERNAME: case HA_PASSWORD: case HA_HOST: case HA_HOSTNAME: case HA_PORT: case HA_PATHNAME: case HA_SEARCH: case HA_HASH:
    case HA_ORIGIN:
        return script_link_get(vm, x, LN_PART + URL_PROTOCOL + (ha - HA_PROTOCOL), handled);
    case HA_ALT: if (el) return sh_attr_value(vm, d, x, "alt"); break;
    case HA_NAME: if (el) return sh_attr_value(vm, d, x, "name"); break;
    case HA_PLACEHOLDER: if (el) return sh_attr_value(vm, d, x, "placeholder"); break;
    case HA_LANG: if (el) return sh_attr_value(vm, d, x, "lang"); break;
    case HA_DIR: if (el) return sh_attr_value(vm, d, x, "dir"); break;
    case HA_REL: if (el) return sh_attr_value(vm, d, x, "rel"); break;
    /* a style's, a link's and a source's media attribute (HTML's reflection) */
    case HA_MEDIA: if (sh_named(d, x, "style") || sh_named(d, x, "link") || sh_named(d, x, "source")) return sh_attr_value(vm, d, x, "media"); break;
    case HA_HTMLFOR: if (el) return sh_attr_value(vm, d, x, "for"); break;
    case HA_METHOD: if (el) return sh_attr_value(vm, d, x, "method"); break;
    case HA_TYPE:
        if (el) {
            if (sh_named(d, x, "input") && !sh_attr_z(d, x, "type")) return sh_cstr(vm, "text");
            if (sh_named(d, x, "button") && !sh_attr_z(d, x, "type")) return sh_cstr(vm, "submit");
            return sh_attr_value(vm, d, x, "type");
        }
        break;
    case HA_VALUE:
        if (el) {
            /* a field's value as typed or set, apart from its default (the attribute, the content); an input's as HTML's
               value sanitization leaves it (src/html/forms.c), a check box's or radio button's on without its attribute */
            if (sh_named(d, x, "input") || sh_named(d, x, "textarea")) {
                vector<char> raw, v;
                if (!script_field_raw(vm, x, &raw)) {
                    if (sh_named(d, x, "textarea")) sh_text_of(d, x, &raw);
                    else {
                        int ty = form_input_type(d, x);
                        uint32_t va = sh_attr_z(d, x, "value");
                        if ((ty == FORM_CHECKBOX || ty == FORM_RADIO) && !va) return sh_cstr(vm, "on");
                        if (va && d->attr[va].value.len) append_range(raw, text_ptr(d, d->attr[va].value), d->attr[va].value.len);
                    }
                }
                if (sh_named(d, x, "textarea")) return sh_str(vm, data(raw), len(raw));
                form_sanitize(d, x, data(raw), len(raw), &v);
                return sh_str(vm, data(v), len(v));
            }
            return sh_attr_value(vm, d, x, "value");
        }
        break;
    /* an input's checkedness, the DOM's state (src/html/forms.c); its checked attribute, the default */
    case HA_CHECKED: if (sh_named(d, x, "input")) return jv_bool(form_checked(d, x)); break;
    case HA_DEFAULTCHECKED: if (sh_named(d, x, "input")) return jv_bool(sh_attr_z(d, x, "checked") != 0); break;
    /* constraint validation (src/script/input.c): a listed element's validity state, whether it is a candidate, its
       message */
    case HA_VALIDITY: if (script_listed(d, x)) return script_validity_object(vm, x); break;
    case HA_WILLVALIDATE: if (script_listed(d, x)) return jv_bool(form_will_validate(d, x)); break;
    case HA_VALIDATIONMESSAGE: if (script_listed(d, x)) return script_validation_message(vm, x); break;
    case HA_SELECTED: if (el) return jv_bool(sh_attr_z(d, x, "selected") != 0); break;
    case HA_DISABLED:
        /* a style element's its sheet's (src/script/cssom.c), no attribute's */
        if (el && sh_named(d, x, "style")) return jv_bool(script_cssom_sheet_disabled(vm, x, -1));
        if (el) return jv_bool(sh_attr_z(d, x, "disabled") != 0);
        break;
    case HA_HIDDEN: if (el) return jv_bool(sh_attr_z(d, x, "hidden") != 0); break;
    case HA_READONLY: if (el) return jv_bool(sh_attr_z(d, x, "readonly") != 0); break;
    case HA_REQUIRED: if (el) return jv_bool(sh_attr_z(d, x, "required") != 0); break;
    case HA_TABINDEX:
        if (el) {
            uint32_t ti = sh_attr_z(d, x, "tabindex");
            if (ti) { vector<char> t; append_range(t, text_ptr(d, d->attr[ti].value), d->attr[ti].value.len); push(t, 0); return jv_num(atoi(data(t))); }
            int f = sh_named(d, x, "button") || sh_named(d, x, "input") || sh_named(d, x, "select") || sh_named(d, x, "textarea") ||
                    ((sh_named(d, x, "a") || sh_named(d, x, "area")) && sh_attr_z(d, x, "href"));
            return jv_num(f ? 0 : -1);
        }
        break;
    case HA_OFFSETPARENT: if (el) return sh_wrap(vm, sh_offset_parent(vm, x)); break;
    case HA_OFFSETLEFT: if (el) return jv_num(sh_offset(vm, x, 0)); break;
    case HA_OFFSETTOP: if (el) return jv_num(sh_offset(vm, x, 1)); break;
    case HA_OFFSETWIDTH: if (el) return jv_num(sh_offset(vm, x, 2)); break;
    case HA_OFFSETHEIGHT: if (el) return jv_num(sh_offset(vm, x, 3)); break;
    case HA_CLIENTLEFT: if (el) return jv_num(sh_client(vm, x, 0)); break;
    case HA_CLIENTTOP: if (el) return jv_num(sh_client(vm, x, 1)); break;
    case HA_CLIENTWIDTH: if (el) return jv_num(sh_client(vm, x, 2)); break;
    case HA_CLIENTHEIGHT: if (el) return jv_num(sh_client(vm, x, 3)); break;
    case HA_SCROLLTOP: case HA_SCROLLLEFT: if (el) return jv_num(0); break;
    case HA_SCROLLWIDTH: case HA_SCROLLHEIGHT:
        /* the viewport does not scroll: the root's is the page's, at least the viewport's; an
           element's its padding box's */
        if (el && x == sh_elem_child(d, 1, 0)) {
            double bb[4];
            sh_view(vm);
            double v = ha == HA_SCROLLWIDTH ? vm->host->view_w : vm->host->view_h;
            if (script_view_border_box(vm->host, x, bb)) { double e = ha == HA_SCROLLWIDTH ? bb[0] + bb[2] : bb[1] + bb[3]; if (e > v) v = sh_round(e); }
            return jv_num(v);
        }
        if (el) return jv_num(sh_client(vm, x, ha == HA_SCROLLWIDTH ? 2 : 3));
        break;
    case HA_CLASSLIST: if (el) return sh_host_obj(vm, HK_CLASSLIST, HP_CLASSLIST, x); break;
    case HA_STYLE: if (el) return script_cssom_inline_style(vm, x); break;
    case HA_DATASET: if (el) return sh_host_obj(vm, HK_DATASET, HP_DATASET, x); break;
    default: break;
=======
    case NonDocumentTypeChildNode_nextElementSibling: return sh_wrap(vm, sh_elem_sibling(d, x, 1));
    case NonDocumentTypeChildNode_previousElementSibling: return sh_wrap(vm, sh_elem_sibling(d, x, 0));
    default: return k == DOM_NODE_KIND_DOCUMENT ? sh_document_get(vm, m, x) : sh_element_get(vm, m, x);
>>>>>>> main
    }
}
static jv sh_event_get(js_vm *vm, uint32_t m, uint32_t e) {
    uint32_t f = vm->objs[e].a;
    switch (m) {
    case Event_isTrusted: return jv_bool(f & EV_TRUSTED);
    case Event_bubbles: return jv_bool(f & EV_BUBBLES);
    case Event_cancelable: return jv_bool(f & EV_CANCELABLE);
    case Event_composed: return jv_bool(f & EV_COMPOSED);
    case Event_defaultPrevented: return jv_bool(f & EV_PREVENTED);
    default: return JV_UNDEF;
    }
}
/* the browser's: Chromium's headless shell's, but its user agent, which is Ambitious's own */
static jv sh_navigator_get(js_vm *vm, uint32_t m) {
    switch (m) {
    case Navigator_userAgent: return sh_cstr(vm, "Ambitious/0.1 (a reasoning-native browser)");
    case Navigator_language: return sh_cstr(vm, "en-US");
    case Navigator_languages: {
        uint32_t a = js_array_new(vm, 0);
        js_array_push(vm, a, sh_cstr(vm, "en-US"));
        return idl_frozen(vm, a);
    }
    case Navigator_platform: return sh_cstr(vm, "Linux x86_64");
    case Navigator_vendor: return sh_cstr(vm, "Google Inc.");
    case Navigator_vendorSub: return jv_str(A_EMPTY);
    case Navigator_product: return sh_cstr(vm, "Gecko");
    case Navigator_productSub: return sh_cstr(vm, "20030107");
    case Navigator_appName: return sh_cstr(vm, "Netscape");
    case Navigator_appCodeName: return sh_cstr(vm, "Mozilla");
    case Navigator_cookieEnabled: case Navigator_onLine: return JV_TRUE;
    case Navigator_pdfViewerEnabled: return JV_FALSE;
    case Navigator_maxTouchPoints: return jv_num(0);
    case Navigator_hardwareConcurrency: return jv_num(4);
    case Navigator_doNotTrack: return JV_NULL;
    default: return JV_UNDEF;
    }
}
jv script_nodes_get(js_vm *vm, uint32_t m, uint32_t o) {
    uint32_t kind = vm->objs[o].kind == JK_HOST ? idl_kind(vm->objs[o].c) : 0;
    /* a node's, the most read, first */
    if (kind == HK_NODE) {
        uint32_t x = sh_node(vm, jv_obj(o), 1);
        return x ? sh_node_get(vm, m, x) : JV_HOLE;
    }
    if (kind == HK_EVENT) return sh_event_get(vm, m, o);
    if (kind == HK_LIST) return jv_num(sh_list_length(vm, o));
    if (kind == HK_CLASSLIST) {
        uint32_t x = sh_owner(vm, o);
        if (!x) return JV_HOLE;
        const dom_document *d = vm->host->d;
        if (m == DOMTokenList_value) return sh_attr_value(vm, d, x, "class");
        vector<char> cls;
        vector<uint32_t> tk;
        sh_class_text(d, x, &cls);
        sh_tokens(data(cls), len(cls), &tk);
        return jv_num((double)(len(tk) / 2));
    }
    if (o != vm->global) {
        uint32_t i = idl_iface_of(vm->objs[o].c);
        return i == IDL_Navigator ? sh_navigator_get(vm, m) : i == IDL_Location ? sh_location_part(vm, m) : jv_num(sh_rect_side(vm, o, m));
    }
    switch (m) {
    case window_document: return sh_wrap(vm, 1);
    case window_location: return sh_location(vm);
    case window_navigator: return jv_obj(idl_new(vm, IDL_Navigator, 0));
    case window_performance: return JV_UNDEF;      /* the engine's, given at the set-up */
    default: return jv_obj(vm->global);
    }
}

/* ---- the lists' items, the class list's tokens, the dataset's keys: properties of their own (idl.h's properties) ---- */

/* a data-* attribute's name as the dataset's key (HTML 3.2.6.6): 0 when it is none of its */
static int sh_data_key(const dom_document *d, uint32_t name, vector<char> *out) {
    clear(*out);
    size_t n = names_len(d, name);
    const char *s = names_ptr(d, name);
    if (n < 5 || memcmp(s, "data-", 5) != 0) return 0;
    for (size_t i = 5; i < n; i++) {
        if (s[i] >= 'A' && s[i] <= 'Z') return 0;
        if (s[i] == '-' && i + 1 < n && s[i + 1] >= 'a' && s[i + 1] <= 'z') { push(*out, (char)(s[i + 1] - 32)); i++; }
        else push(*out, s[i]);
    }
    return 1;
}
static int sh_is_collection(js_vm *vm, uint32_t o) {
    uint32_t i = idl_iface_of(vm->objs[o].c);
    return vm->objs[o].a && i >= IDL_HTMLCollection && i <= IDL_IFACES[IDL_HTMLCollection].last;
}
int script_nodes_own(js_vm *vm, uint32_t o, uint32_t key, uint32_t i, jv *v, uint32_t *flags) {
    uint32_t kind = idl_kind(vm->objs[o].c);
    *flags = JS_SHAPE_READONLY;
    if (kind == HK_LIST && i != IDL_NAME) { *v = sh_list_value(vm, o, i); return *v != JV_UNDEF; }
    if (kind == HK_LIST) {
        /* an HTMLCollection's item by its id or name */
        if (!sh_is_collection(vm, o)) return 0;
        vector<char> name;
        js_str_to_utf8(vm, key, &name);
        uint32_t c = sh_lc_named(vm->host, vm->objs[o].a, data(name), len(name));
        if (!c) return 0;
        *v = sh_wrap(vm, c);
        /* the names enumerable in a form's controls and a select's options, not in another collection */
        *flags = JS_SHAPE_READONLY | (idl_iface_of(vm->objs[o].c) == IDL_HTMLCollection ? JS_SHAPE_HIDDEN : 0);
        return 1;
    }
    uint32_t x = sh_owner(vm, o);
    if (!x) return 0;
    const dom_document *d = vm->host->d;
    if (kind == HK_DATASET) {
        vector<char> name, attr;
        js_str_to_utf8(vm, key, &name);
        sh_data_name(&name, &attr);
        uint32_t at = sh_attr(d, x, data(attr), len(attr));
        if (!at) return 0;
        *v = sh_span(vm, d, d->attr[at].value);
        *flags = 0;
        return 1;
    }
    if (i == IDL_NAME) return 0;
    vector<char> cls;
    vector<uint32_t> tk;
    sh_class_text(d, x, &cls);
    sh_tokens(data(cls), len(cls), &tk);
    if ((size_t)i * 2 >= len(tk)) return 0;
    *v = sh_str(vm, data(cls) + tk[(size_t)i * 2], tk[(size_t)i * 2 + 1]);
    return 1;
}
static void sh_push_name(js_vm *vm, uint32_t arr, const vector<char> *name) {
    jv s = jv_str(js_atom(vm, js_str_utf8(vm, data(*name), len(*name))));
    for (uint32_t i = 0; i < vm->objs[arr].b; i++) if (js_array_get(vm, arr, i) == s) return;
    js_array_push(vm, arr, s);
}
void script_nodes_names(js_vm *vm, uint32_t o, int enumerable, uint32_t arr) {
    uint32_t kind = idl_kind(vm->objs[o].c), x = kind == HK_LIST ? 0 : sh_owner(vm, o);
    const dom_document *d = vm->host->d;
    vector<char> t;
    if (kind == HK_DATASET) {
        for (uint32_t at = x ? d->node[x].first_attr : 0; at; at = d->attr[at].next) if (sh_data_key(d, d->attr[at].name, &t)) sh_push_name(vm, arr, &t);
        return;
    }
    vector<uint32_t> tk;
    if (kind != HK_LIST && x) { sh_class_text(d, x, &t); sh_tokens(data(t), len(t), &tk); }
    uint32_t n = kind == HK_LIST ? sh_list_length(vm, o) : (uint32_t)(len(tk) / 2);
    for (uint32_t i = 0; i < n; i++) js_array_push(vm, arr, jv_str(js_num_to_str(vm, (double)i)));
    if (kind != HK_LIST || !sh_is_collection(vm, o) || (enumerable && idl_iface_of(vm->objs[o].c) == IDL_HTMLCollection)) return;
    /* the items' ids and names, each once */
    for (uint32_t i = 0; i < n; i++) {
        uint32_t c = sh_list_item(vm, o, i);
        for (int k = 0; k < 2 && c; k++) {
            uint32_t at = k && d->node[c].ns != DOM_NAMESPACE_HTML ? 0 : sh_attr_z(d, c, k ? "name" : "id");
            if (!at || !d->attr[at].value.len) continue;
            clear(t);
            append_range(t, text_ptr(d, d->attr[at].value), d->attr[at].value.len);
            sh_push_name(vm, arr, &t);
        }
    }
}

/* an attribute of x set to v's string, what an input's form state does then (src/html/forms.c) */
int sh_set_attr_v(js_vm *vm, uint32_t x, const char *name, jv v) {
    vector<char> t;
    if (!sh_utf8(vm, v, &t)) return 0;
    dom_document *d = vm->host->d;
    int m = form_attr_matters(name, strlen(name)), had = m && sh_attr_z(d, x, name) != 0;
    dom_set_attribute(d, node_handle(d, x), name, strlen(name), data(t), len(t));
    if (m) form_attr_changed(d, x, name, strlen(name), had);
    return 1;
}
void sh_set_flag(js_vm *vm, uint32_t x, const char *name, jv v) {
    dom_document *d = vm->host->d;
    int m = form_attr_matters(name, strlen(name)), had = m && sh_attr_z(d, x, name) != 0;
    if (js_truthy(vm, v)) dom_set_attribute(d, node_handle(d, x), name, strlen(name), "", 0);
    else dom_remove_attribute(d, node_handle(d, x), name, strlen(name));
    if (m) form_attr_changed(d, x, name, strlen(name), had);
}

/* a clone's inputs given their originals' state (HTML's cloning steps for input: the value and its dirty flag, the
   checkedness and its): the two subtrees walked in step */
static void sh_clone_state(js_vm *vm, uint32_t from, uint32_t to) {
    dom_document *d = vm->host->d;
    uint32_t a = from, b = to;
    static const uint32_t kept[] = { KEPT_value, KEPT_edited };
    while (a && b) {
        if (sh_named(d, a, "input") || sh_named(d, a, "textarea")) {
            if (d->node[a].checked) dom_set_checked(d, node_handle(d, b), d->node[a].checked);
            for (int k = 0; k < 2; k++) {
                if (a >= len(vm->wrappers) || !vm->wrappers[a]) break;
                jv cur = idl_field(vm, vm->wrappers[a], kept[k]);
                if (cur == JV_HOLE) continue;
                jv wb = sh_wrap(vm, b);
                if (jv_is_obj(wb)) idl_set_field(vm, jv_idx(wb), kept[k], cur);
            }
        }
        a = sh_next_in(d, a, from);
        b = sh_next_in(d, b, to);
    }
}

/* ---- the members written ---- */

/* a script element whose src or text a script changed: run when it may be (HTML 4.12.1.1's prepare) */
void sh_script_changed(js_vm *vm, uint32_t x) { if (sh_script_elem(vm->host->d, x)) sh_prepare(vm, x, SCRIPT_INSERTION_INSERTED); }
/* x's text given (textContent, innerText, nodeValue, data): null the empty string. same: an element's one text child
   already of the text is left as it is (Chromium's Node::setTextContent, so a style element keeps its sheet) */
void sh_text_put(js_vm *vm, uint32_t x, jv v, int same) {
    dom_document *d = vm->host->d;
    vector<char> t;
    if (v != JV_NULL && !sh_utf8(vm, v, &t)) return;
    uint32_t c1 = same && sh_is_elem(d, x) ? d->node[x].first_child : 0;
    if (c1 && len(t) && !d->node[c1].next_sibling && d->node[c1].kind == DOM_NODE_KIND_TEXT && d->node[c1].data.len == len(t) &&
        memcmp(text_ptr(d, d->node[c1].data), data(t), len(t)) == 0)
        return;
    sh_set_text(d, x, data(t), len(t));
    sh_script_changed(vm, x);
}
static void sh_location_put(js_vm *vm, uint32_t m, jv v);
void script_nodes_set(js_vm *vm, uint32_t m, uint32_t o, jv v) {
    dom_document *d = vm->host->d;
    if (idl_kind(vm->objs[o].c) != HK_NODE) {
        if (m == DOMTokenList_value) {
            uint32_t e = sh_owner(vm, o);
            if (e) sh_set_attr_v(vm, e, "class", v);
        } else if (m == window_location) sh_location_put(vm, Location_href, v);
        else if (o != vm->global && idl_iface_of(vm->objs[o].c) == IDL_Location) sh_location_put(vm, m, v);
        return;
    }
    uint32_t x = sh_node(vm, jv_obj(o), 1);
    if (!x) return;
    dom_node_kind k = d->node[x].kind;
    switch (m) {
    case Node_textContent: if (k != DOM_NODE_KIND_DOCUMENT) sh_text_put(vm, x, v == JV_UNDEF ? JV_NULL : v, 1); return;
    case Node_nodeValue: if (k == DOM_NODE_KIND_TEXT || k == DOM_NODE_KIND_COMMENT) sh_text_put(vm, x, v == JV_UNDEF ? JV_NULL : v, 0); return;
    case CharacterData_data: sh_text_put(vm, x, v, 0); return;
    case Element_innerHTML: {
        vector<char> t;
        if (v != JV_NULL && !sh_utf8(vm, v, &t)) return;
        sh_empty(d, x);
        sh_insert_html(vm, x, 0, data(t), len(t));
        return;
    }
    case Element_outerHTML: {
        vector<char> t;
        if (v != JV_NULL && !sh_utf8(vm, v, &t)) return;
        uint32_t p = d->node[x].parent;
        if (!p) { idl_throw_dom(vm, "NoModificationAllowedError", "This element has no parent node."); return; }
        sh_insert_html(vm, p, x, data(t), len(t));
        dom_remove_child(d, node_handle(d, p), node_handle(d, x));
        return;
    }
    case Element_classList: sh_set_attr_v(vm, x, "class", v); return;
    case Document_location: sh_location_put(vm, Location_href, v); return;
    case Document_title: {
        /* its title element's text */
        uint32_t t = sh_title(d);
        vector<char> s;
        if (!sh_utf8(vm, v, &s)) return;
        if (t) sh_set_text(d, t, data(s), len(s));
        return;
    }
    default: return;
    }
}
/* the dataset's keys written and deleted (HTML 3.2.6.6); a list's items, a class list's tokens have no setter: refused */
int script_nodes_put(js_vm *vm, uint32_t o, uint32_t key, uint32_t i, jv v, int *handled) {
    uint32_t kind = idl_kind(vm->objs[o].c), f;
    if (kind != HK_DATASET) {
        jv cur;
        *handled = i != IDL_NAME || script_nodes_own(vm, o, key, i, &cur, &f);
        return *handled ? 2 : 1;
    }
    *handled = 1;
    uint32_t x = sh_owner(vm, o);
    dom_document *d = vm->host->d;
    vector<char> name, attr, t;
    if (!x || !sh_utf8(vm, v, &t)) return 0;
    js_str_to_utf8(vm, key, &name);
    char m[300];
    for (size_t q = 0; q + 1 < len(name); q++)
        if (name[q] == '-' && name[q + 1] >= 'a' && name[q + 1] <= 'z') {
            snprintf(m, sizeof m, "'%.*s' is not a valid property name.", (int)len(name) < 80 ? (int)len(name) : 80, data(name));
            idl_throw_dom(vm, "SyntaxError", m);
            return 0;
        }
    sh_data_name(&name, &attr);
    if (dom_set_attribute(d, node_handle(d, x), data(attr), len(attr), data(t), len(t)) == DOM_OK) return 1;
    snprintf(m, sizeof m, "'data-%.*s' is not a valid attribute name.", (int)len(name) < 80 ? (int)len(name) : 80, data(name));
    idl_throw_dom(vm, "InvalidCharacterError", m);
    return 0;
}
int script_nodes_delete(js_vm *vm, uint32_t o, uint32_t key, uint32_t i) {
    jv cur;
    uint32_t f;
    int there = script_nodes_own(vm, o, key, i, &cur, &f);
    if (idl_kind(vm->objs[o].c) != HK_DATASET) return there ? 0 : i == IDL_NAME ? -1 : 1;
    if (!there) return -1;
    vector<char> name, attr;
    js_str_to_utf8(vm, key, &name);
    sh_data_name(&name, &attr);
    dom_document *d = vm->host->d;
    uint32_t x = vm->objs[o].a;
    dom_remove_attribute(d, node_handle(d, x), data(attr), len(attr));
    return 1;
}

/* ---- the objects of the units whose members are not in the table yet ---- */

/* a property the unit answers of one of its objects, before the object's own: 1 and *v */
int script_unlisted_own(js_vm *vm, uint32_t o, uint32_t atom, jv *v) {
    struct js_host *h = vm->host;
    if (!h->ready) return 0;
    uint32_t kind = idl_kind(vm->objs[o].c);
    int handled = 0;
    jv r = JV_UNDEF;
    if (kind >= HK_RESPONSE && kind <= HK_XHR) r = script_fetch_get(vm, o, atom, &handled);
    *v = r;
    return handled && !vm->throwing;
}
int script_unlisted_put(js_vm *vm, uint32_t o, uint32_t atom, jv v, int *handled) {
    uint32_t kind = idl_kind(vm->objs[o].c);
    *handled = 0;
    if (!vm->host->ready) return 1;
    if (kind >= HK_RESPONSE && kind <= HK_XHR) return script_fetch_set(vm, o, atom, v, handled);
<<<<<<< HEAD
    /* an element's style and a rule's (src/script/cssom.c) */
    if (kind == HK_STYLE || kind == HK_DECL) return script_cssom_set(vm, o, atom, v, handled);
    /* a computed style is read-only */
    if (kind == HK_COMPUTED) {
        uint32_t idx;
        if (js_key_is_sym(atom) || js_atom_index(vm, atom, &idx) || js_has(vm, vm->objs[o].proto, atom)) return 1;
        vector<char> name;
        js_str_to_utf8(vm, atom, &name);
        push(name, 0);
        char msg[300];
        snprintf(msg, sizeof msg, "Failed to set the '%s' property on 'CSSStyleDeclaration': These styles are computed, and therefore the '%s' property is read-only.", data(name), data(name));
        *handled = 1;
        sh_dom_error(vm, "NoModificationAllowedError", msg);
        return 0;
    }
    if (kind == HK_STORAGE) return script_storage_set(vm, o, atom, v, handled);
    /* a collection's items and length have no setter: a write to one does nothing */
    if (kind == HK_LIST) {
        uint32_t idx;
        if (ha1 == HA_LENGTH + 1 || js_atom_index(vm, atom, &idx)) *handled = 1;
        return 1;
    }
    if (kind == HK_NODE) {
        uint32_t x = sh_node(vm, jv_obj(o), 0);
        if (!x) { *handled = 1; return 0; }
        dom_node_kind k = d->node[x].kind;
        int el = k == DOM_NODE_KIND_ELEMENT;
        if (!ha1) {
            /* an on* property given a function: a listener of that event, recorded */
            vector<char> nm;
            js_str_to_utf8(vm, atom, &nm);
            if (len(nm) > 2 && nm[0] == 'o' && nm[1] == 'n' && js_is_callable(vm, v)) {
                uint32_t type = js_atom(vm, js_str_utf8(vm, data(nm) + 2, len(nm) - 2));
                int known = 0;
                for (size_t i = 0; i < len(vm->listeners); i++) {
                    js_listener l = vm->listeners[i];
                    if (l.live && l.attr == 2 && l.target == x && l.type == type) known = 1;
                }
                if (!known) {
                    js_listener l;
                    memset(&l, 0, sizeof l);
                    l.target = x;
                    l.type = type;
                    l.attr = 2;
                    l.live = 0;
                    l.run = vm->cur_run;
                    l.rec = sh_listener_rec(vm, x, type, 0);
                    push(vm->listeners, l);
                }
            }
            return 1;
        }
        uint32_t ha = ha1 - 1;
        *handled = 1;
        switch (ha) {
        case HA_BASEURI: case HA_URL: case HA_DOCUMENTURI: case HA_CURRENTSRC: case HA_FORMACTION: case HA_CITE: case HA_POSTER:
            return script_link_set(vm, x, LN_BASEURI + (ha - HA_BASEURI), v, handled);
        case HA_PROTOCOL: case HA_USERNAME: case HA_PASSWORD: case HA_HOST: case HA_HOSTNAME: case HA_PORT: case HA_PATHNAME: case HA_SEARCH: case HA_HASH:
        case HA_ORIGIN:
            return script_link_set(vm, x, LN_PART + URL_PROTOCOL + (ha - HA_PROTOCOL), v, handled);
        case HA_TEXTCONTENT: case HA_INNERTEXT: case HA_NODEVALUE: case HA_DATA: {
            if (k == DOM_NODE_KIND_DOCUMENT) return 1;
            if (ha == HA_DATA && el) return script_link_set(vm, x, LN_DATA, v, handled);
            if (ha == HA_NODEVALUE && el) return 1;
            vector<char> t;
            if (v != JV_NULL && !sh_utf8(vm, v, &t)) return 0;
            /* an element's one text child already of the text: nothing done (Chromium's
               Node::setTextContent, so a style element keeps its sheet) */
            uint32_t c1 = el && ha == HA_TEXTCONTENT ? d->node[x].first_child : 0;
            if (c1 && len(t) && !d->node[c1].next_sibling && d->node[c1].kind == DOM_NODE_KIND_TEXT && d->node[c1].data.len == len(t) &&
                memcmp(text_ptr(d, d->node[c1].data), data(t), len(t)) == 0)
                return 1;
            sh_set_text(d, x, data(t), len(t));
            if (sh_script_elem(d, x)) sh_prepare(vm, x, SCRIPT_INSERTION_INSERTED);
            return 1;
        }
        case HA_INNERHTML: {
            if (!el && !(k == DOM_NODE_KIND_FRAGMENT && script_shadow_host(d, x))) return 1;
            vector<char> t;
            if (!sh_utf8(vm, v, &t)) return 0;
            sh_empty(d, x);
            sh_insert_html(vm, x, 0, data(t), len(t));
            return 1;
        }
        case HA_ID: if (el) return sh_set_attr_v(vm, x, "id", v); break;
        case HA_CLASSNAME: if (el) return sh_set_attr_v(vm, x, "class", v); break;
        case HA_TITLE: if (el) return sh_set_attr_v(vm, x, "title", v); break;
        case HA_HREF: if (el) return sh_set_attr_v(vm, x, "href", v); break;
        case HA_SRC:
            if (!el) break;
            if (!sh_set_attr_v(vm, x, "src", v)) return 0;
            if (sh_script_elem(d, x)) sh_prepare(vm, x, SCRIPT_INSERTION_INSERTED);
            return 1;
        case HA_ALT: if (el) return sh_set_attr_v(vm, x, "alt", v); break;
        case HA_NAME: if (el) return sh_set_attr_v(vm, x, "name", v); break;
        case HA_TYPE: if (el) return sh_set_attr_v(vm, x, "type", v); break;
        case HA_PLACEHOLDER: if (el) return sh_set_attr_v(vm, x, "placeholder", v); break;
        case HA_LANG: if (el) return sh_set_attr_v(vm, x, "lang", v); break;
        case HA_DIR: if (el) return sh_set_attr_v(vm, x, "dir", v); break;
        case HA_REL: if (el) return sh_set_attr_v(vm, x, "rel", v); break;
        case HA_MEDIA: if (sh_named(d, x, "style") || sh_named(d, x, "link") || sh_named(d, x, "source")) return sh_set_attr_v(vm, x, "media", v); break;
        case HA_HTMLFOR: if (el) return sh_set_attr_v(vm, x, "for", v); break;
        case HA_TABINDEX: if (el) return sh_set_attr_v(vm, x, "tabindex", v); break;
        case HA_VALUE:
            if (el && (sh_named(d, x, "input") || sh_named(d, x, "textarea"))) {
                /* the field's own value, not its default: the attribute is left as it was; the last change a script's, not
                   the user's edit (which constraint validation's too long and too short wait for) */
                uint32_t s0 = jv_is_str(v) ? jv_idx(v) : js_to_string(vm, v);
                if (!s0) return 0;
                js_define(vm, o, sh_atom(vm, HA_VALUE_STATE), jv_str(s0), JS_SHAPE_HIDDEN);
                js_delete(vm, o, js_atom_ascii(vm, "\001edited"));
                return 1;
            }
            if (el) return sh_set_attr_v(vm, x, "value", v);
            break;
        /* the checked IDL attribute sets the checkedness and its dirty flag, the attribute left as it was */
        case HA_CHECKED: if (sh_named(d, x, "input")) { form_set_checked(d, x, js_truthy(vm, v)); return 1; } break;
        case HA_DEFAULTCHECKED: if (sh_named(d, x, "input")) { sh_set_flag(vm, x, "checked", v); return 1; } break;
        case HA_SELECTED: if (el) { sh_set_flag(vm, x, "selected", v); return 1; } break;
        case HA_DISABLED:
            if (el && sh_named(d, x, "style")) { script_cssom_sheet_disabled(vm, x, js_truthy(vm, v) ? 1 : 0); return 1; }
            if (el) { sh_set_flag(vm, x, "disabled", v); return 1; }
            break;
        case HA_HIDDEN: if (el) { sh_set_flag(vm, x, "hidden", v); return 1; } break;
        case HA_READONLY: if (el) { sh_set_flag(vm, x, "readonly", v); return 1; } break;
        case HA_REQUIRED: if (el) { sh_set_flag(vm, x, "required", v); return 1; } break;
        case HA_TITLE + HA_N: break;
        default: break;
        }
        /* the document's title: its title element's text */
        if (ha == HA_TITLE && k == DOM_NODE_KIND_DOCUMENT) {
            uint32_t t = 0;
            for (uint32_t y = 1; y < d->node_len && !t; y++) if (d->node[y].live && sh_named(d, y, "title") && sh_connected(d, y)) t = y;
            vector<char> s;
            if (!sh_utf8(vm, v, &s)) return 0;
            if (t) sh_set_text(d, t, data(s), len(s));
            return 1;
        }
        *handled = 0;
        return 1;
    }
    if (kind == HK_DATASET) {
        uint32_t x = sh_owner(vm, o);
        if (!x) { *handled = 1; return 0; }
        vector<char> name, prop, t;
        js_str_to_utf8(vm, atom, &name);
        *handled = 1;
        if (v != JV_NULL && !sh_utf8(vm, v, &t)) return 0;
        sh_data_name(&name, &prop);
        dom_set_attribute(d, node_handle(d, x), data(prop), len(prop), data(t), len(t));
        return 1;
    }
    if (kind == HK_CLASSLIST && ha1 == HA_VALUE + 1) {
        uint32_t x = sh_owner(vm, o);
        *handled = 1;
        return x ? sh_set_attr_v(vm, x, "class", v) : 0;
    }
=======
>>>>>>> main
    return 1;
}

/* the nodes in tree order under scope (scope itself not) that match: the first only
   when first is set */
static void sh_query(js_vm *vm, uint32_t scope, const vector<char> *sel, int first, vector<uint32_t> *out) {
    dom_document *d = vm->host->d;
    clear(*out);
    for (uint32_t c = sh_next_in(d, scope, scope); c; c = sh_next_in(d, c, scope)) {
        if (d->node[c].kind != DOM_NODE_KIND_ELEMENT) continue;
        if (css_selector_matches(d, c, scope, data(*sel), len(*sel))) { push(*out, c); if (first) return; }
    }
}
/* a selector argument: its text, or a SyntaxError for an empty one */
static int sh_selector(js_vm *vm, uint32_t args, uint32_t argc, vector<char> *sel) {
    if (!sh_utf8(vm, js_arg(vm, args, argc, 0), sel)) return 0;
    size_t i = 0;
    while (i < len(*sel) && sh_ws((*sel)[i])) i++;
    if (i == len(*sel)) { idl_throw_dom(vm, "SyntaxError", "The provided selector is empty."); return 0; }
    int depth = 0;
    for (size_t k = 0; k < len(*sel); k++) {
        char c = (*sel)[k];
        if (c == '(' || c == '[') depth++;
        if (c == ')' || c == ']') depth--;
        if (depth < 0) break;
    }
    if (depth != 0) {
        vector<char> m;
        push(m, '\'');
        append_range(m, data(*sel), len(*sel));
        append_range(m, "' is not a valid selector.", 27);
        idl_throw_dom(vm, "SyntaxError", data(m));
        return 0;
    }
    return 1;
}
/* the nodes of append/prepend/before/after's arguments: a node, or a string as text */
static int sh_arg_nodes(js_vm *vm, uint32_t args, uint32_t argc, vector<uint32_t> *out) {
    dom_document *d = vm->host->d;
    clear(*out);
    for (uint32_t i = 0; i < argc; i++) {
        jv a = js_arg(vm, args, argc, i);
        uint32_t x = sh_node(vm, a, 0);
        if (vm->throwing) return 0;
        if (x) { push(*out, x); continue; }
        vector<char> t;
        if (!sh_utf8(vm, a, &t)) return 0;
        dom_node_h tn = dom_create_text(d, data(t), len(t));
        push(*out, tn.index);
    }
    return 1;
}

/* the end of a call into the host: its changes made records, the custom elements'
   reactions to them run (the standard's [CEReactions]), the reactions' changes recorded */
void script_after_call(js_vm *vm) {
    struct js_host *h = vm->host;
    if (h->mreg_live) script_observe_flush(vm);
    if (len(h->cdefs) && !vm->throwing) {
        script_custom_flush(vm);
        if (h->mreg_live) script_observe_flush(vm);
    }
    /* the slots whose nodes the call changed, signalled */
    if (h->sl_on && !vm->throwing) script_slots_check(vm);
}

/* ---- the members called (src/script/idl/nodes.pl) ---- */

/* child's insertion into parent refused, in Chromium's words */
static jv sh_refused(js_vm *vm, dom_status st, uint32_t parent, uint32_t child) {
    dom_node_kind k = vm->host->d->node[parent].kind;
    if (st == DOM_NOT_A_CHILD) return idl_throw_dom(vm, "NotFoundError", "The node before which the new node is to be inserted is not a child of this node.");
    if (st != DOM_WRONG_KIND || k == DOM_NODE_KIND_TEXT || k == DOM_NODE_KIND_COMMENT || k == DOM_NODE_KIND_DOCTYPE) return sh_status(vm, st);
    vector<char> a, b, m;
    sh_utf8(vm, sh_node_get(vm, Node_nodeName, child), &a);
    sh_utf8(vm, sh_node_get(vm, Node_nodeName, parent), &b);
    append_range(m, "Nodes of type '", 15);
    append_range(m, data(a), len(a));
    append_range(m, "' may not be inserted inside nodes of type '", 44);
    append_range(m, data(b), len(b));
    append_range(m, "'.", 3);
    return idl_throw_dom(vm, "HierarchyRequestError", data(m));
}
<<<<<<< HEAD
static void sh_run_pending(js_vm *vm, uint32_t i);
static jv sh_host_call(js_vm *vm, uint32_t id, jv callee, jv thisv, uint32_t args, uint32_t argc, int *handled) {
    (void)callee;
    *handled = 1;
    jv newt = vm->host_new;
    /* URL's and URLSearchParams's, with a page or without one */
    if (id >= SH_URL_FIRST && id < SH_URL_END) return script_url_call(vm, id, thisv, args, argc, newt, handled);
    if (id >= SH_PAIRS_FIRST && id < SH_PAIRS_END) return script_pairs_call(vm, id, callee, thisv, args, argc, handled);
    if (!vm->host || !vm->host->ready) { *handled = 0; return JV_UNDEF; }
    dom_document *d = vm->host->d;
    if (id >= SH_FETCH_FIRST && id < SH_FETCH_END) return script_fetch_call(vm, id, callee, thisv, args, argc, newt, handled);
    if (id >= SH_INPUT_FIRST && id < SH_INPUT_END) return script_input_call(vm, id, callee, thisv, args, argc, handled);
    if (id >= SH_OBSERVE_FIRST && id < SH_OBSERVE_END) return script_observe_call(vm, id, callee, thisv, args, argc, handled);
    if (id >= SH_CUSTOM_FIRST && id < SH_CUSTOM_END) return script_custom_call(vm, id, callee, thisv, args, argc, handled);
    if (id >= SH_WINDOW_FIRST && id < SH_WINDOW_END) return script_window_call(vm, id, callee, thisv, args, argc, handled);
    if (id >= SH_FRAMES_FIRST && id < SH_FRAMES_END) return script_frames_call(vm, id, callee, thisv, args, argc, newt, handled);
    if (id >= SH_CSSOM_FIRST && id < SH_CSSOM_END) return script_cssom_call(vm, id, callee, thisv, args, argc, handled);
    if (id >= SH_LOCATION_FIRST && id < SH_LOCATION_END) return script_location_call(vm, id, thisv, args, argc, handled);
    if (id == SH_LINK_STRING) return script_link_string(vm, thisv);
    jv a0 = js_arg(vm, args, argc, 0), a1 = js_arg(vm, args, argc, 1);
    /* the host's tasks, from the timers' queue: an argument a number, or an object (sh_task_obj) */
    if (id == H_TASK) {
        uint32_t kind = (uint32_t)js_to_number(vm, a0), arg = jv_is_obj(a1) ? jv_idx(a1) : (uint32_t)js_to_number(vm, a1);
        if (kind >= SH_TASK_FETCH && kind <= SH_TASK_BODY) script_fetch_task(vm, kind, arg);
        else if (kind == SH_TASK_SCRIPT) sh_run_pending(vm, arg);
        else if (kind == SH_TASK_HASH || kind == SH_TASK_NAV) script_input_task(vm, kind, arg);
        else if (kind == SH_TASK_TRAVERSE) script_window_task(vm, kind, arg);
        else if (kind == SH_TASK_MESSAGE) script_frames_task(vm, kind, arg);
=======
/* nodes put into parent before at, in their order: 1, or 0 with the refusal thrown */
static int sh_insert_all(js_vm *vm, uint32_t parent, const vector<uint32_t> *ns, uint32_t at) {
    dom_document *d = vm->host->d;
    for (size_t i = 0; i < len(*ns); i++) {
        dom_status st = sh_insert_vm(vm, parent, (*ns)[i], at == (*ns)[i] ? d->node[at].next_sibling : at);
        if (st != DOM_OK) { sh_refused(vm, st, parent, (*ns)[i]); return 0; }
    }
    return 1;
}
static jv sh_replace_child(js_vm *vm, uint32_t x, jv a0, jv a1) {
    dom_document *d = vm->host->d;
    uint32_t nw = sh_arg_node(vm, a0, 1);
    if (!nw) return JV_HOLE;
    uint32_t old = sh_arg_node(vm, a1, 2);
    if (!old) return JV_HOLE;
    if (d->node[old].parent != x) return idl_throw_dom(vm, "NotFoundError", "The node to be replaced is not a child of this node.");
    if (nw == old) return a1;
    if (children_inclusive_ancestor(d, nw, x)) return sh_status(vm, DOM_WOULD_CYCLE);
    uint32_t next = d->node[old].next_sibling;
    if (next == nw) next = d->node[nw].next_sibling;
    dom_status st = dom_remove_child(d, node_handle(d, x), node_handle(d, old));
    if (st == DOM_OK) st = sh_insert_vm(vm, x, nw, next);
    return st == DOM_OK ? a1 : sh_refused(vm, st, x, nw);
}
/* before, after, replaceWith (DOM 4.2.8) */
static jv sh_beside(js_vm *vm, uint32_t m, uint32_t x, uint32_t args, uint32_t argc) {
    dom_document *d = vm->host->d;
    uint32_t p = d->node[x].parent;
    vector<uint32_t> ns;
    if (!sh_arg_nodes(vm, args, argc, &ns)) return JV_HOLE;
    if (!p) return JV_UNDEF;
    uint32_t at = m == ChildNode_before ? x : d->node[x].next_sibling;
    /* the reference not among those moved */
    for (int moved = 1; moved && at; ) {
        moved = 0;
        for (size_t i = 0; i < len(ns); i++) if (ns[i] == at) moved = 1;
        if (moved) at = d->node[at].next_sibling;
    }
    if (!sh_insert_all(vm, p, &ns, at)) return JV_HOLE;
    if (m == ChildNode_replaceWith) {
        int kept = 0;
        for (size_t i = 0; i < len(ns); i++) if (ns[i] == x) kept = 1;
        if (!kept && d->node[x].parent == p) dom_remove_child(d, node_handle(d, p), node_handle(d, x));
    }
    return JV_UNDEF;
}
/* append, prepend, replaceChildren (DOM 4.2.6) */
static jv sh_children(js_vm *vm, uint32_t m, uint32_t x, uint32_t args, uint32_t argc) {
    dom_document *d = vm->host->d;
    vector<uint32_t> ns;
    if (!sh_arg_nodes(vm, args, argc, &ns)) return JV_HOLE;
    if (m == ParentNode_replaceChildren) {
        /* none of them may hold x */
        for (size_t i = 0; i < len(ns); i++) if (children_inclusive_ancestor(d, ns[i], x)) return sh_status(vm, DOM_WOULD_CYCLE);
        sh_empty(d, x);
    }
    return sh_insert_all(vm, x, &ns, m == ParentNode_prepend ? d->node[x].first_child : 0) ? JV_UNDEF : JV_HOLE;
}
static jv sh_tree_call(js_vm *vm, uint32_t m, uint32_t x, uint32_t args, uint32_t argc) {
    dom_document *d = vm->host->d;
    jv a0 = js_arg(vm, args, argc, 0), a1 = js_arg(vm, args, argc, 1);
    switch (m) {
    case Node_appendChild: case Node_insertBefore: {
        uint32_t c = sh_arg_node(vm, a0, 1);
        if (!c) return JV_HOLE;
        uint32_t b = m == Node_appendChild || jv_is_nullish(a1) ? 0 : sh_arg_node(vm, a1, 2);
        if (vm->throwing) return JV_HOLE;
        dom_status st = sh_insert_vm(vm, x, c, b);
        return st == DOM_OK ? a0 : sh_refused(vm, st, x, c);
    }
    case Node_removeChild: {
        uint32_t c = sh_arg_node(vm, a0, 1);
        if (!c) return JV_HOLE;
        dom_status st = d->node[c].parent == x ? dom_remove_child(d, node_handle(d, x), node_handle(d, c)) : DOM_NOT_A_CHILD;
        return st == DOM_OK ? a0 : sh_status(vm, st);
    }
    case Node_replaceChild: return sh_replace_child(vm, x, a0, a1);
    case Node_contains: {
        if (jv_is_nullish(a0)) return JV_FALSE;
        uint32_t c = sh_arg_node(vm, a0, 1);
        if (!c) return JV_HOLE;
        while (c && c != x) c = d->node[c].parent;
        return jv_bool(c == x);
    }
    case Node_hasChildNodes: return jv_bool(d->node[x].first_child != 0);
    case Node_cloneNode: {
        if (d->node[x].kind == DOM_NODE_KIND_DOCUMENT) return idl_throw_dom(vm, "NotSupportedError", "the document cannot be cloned");
        uint32_t c = sh_import(d, d, x, js_truthy(vm, a0));
        if (c) sh_start_like(vm->host, x, c);
        if (c) sh_clone_state(vm, x, c);
        return sh_wrap(vm, c);
    }
    case ChildNode_remove: {
        uint32_t p = d->node[x].parent;
        if (p) dom_remove_child(d, node_handle(d, p), node_handle(d, x));
        return JV_UNDEF;
    }
    case ChildNode_before: case ChildNode_after: case ChildNode_replaceWith: return sh_beside(vm, m, x, args, argc);
    default: return sh_children(vm, m, x, args, argc);
    }
}
/* a name argument, an ASCII upper-case letter lower-cased (an HTML element's attribute's, a new element's) */
static int sh_name_arg(js_vm *vm, jv v, vector<char> *out) {
    if (!sh_utf8(vm, v, out)) return 0;
    for (size_t i = 0; i < len(*out); i++) if ((*out)[i] >= 'A' && (*out)[i] <= 'Z') (*out)[i] = (char)((*out)[i] + 32);
    return 1;
}
/* setAttributeNS and getAttributeNS: an attribute of a namespace (DOM 4.9), XLink's, XML's or XMLNS's by their URLs; no
   namespace's, or another's, as an attribute of none */
static jv sh_attr_ns(js_vm *vm, uint32_t m, uint32_t x, uint32_t args, uint32_t argc) {
    dom_document *d = vm->host->d;
    vector<char> nsu, nm, v;
    jv a0 = js_arg(vm, args, argc, 0);
    if (!jv_is_nullish(a0) && !sh_utf8(vm, a0, &nsu)) return JV_HOLE;
    if (!sh_utf8(vm, js_arg(vm, args, argc, 1), &nm)) return JV_HOLE;
    static const char *const urls[] = { "", "http://www.w3.org/1999/xlink", "http://www.w3.org/XML/1998/namespace", "http://www.w3.org/2000/xmlns/" };
    uint32_t ns = 0;
    for (uint32_t k = 1; k < 4; k++) if (len(nsu) == strlen(urls[k]) && memcmp(data(nsu), urls[k], len(nsu)) == 0) ns = k;
    if (m == Element_getAttributeNS) {
        /* by its local name: the qualified name's part after the prefix */
        for (uint32_t at = d->node[x].first_attr; at; at = d->attr[at].next) {
            if ((uint32_t)d->attr[at].ns != ns) continue;
            size_t nl = names_len(d, d->attr[at].name), k = 0;
            for (size_t i = 0; ns && i < nl; i++) if (names_ptr(d, d->attr[at].name)[i] == ':') k = i + 1;
            if (nl - k == len(nm) && memcmp(names_ptr(d, d->attr[at].name) + k, data(nm), len(nm)) == 0) return sh_span(vm, d, d->attr[at].value);
        }
        return JV_NULL;
    }
    if (!sh_utf8(vm, js_arg(vm, args, argc, 2), &v)) return JV_HOLE;
    int kept = !ns && form_attr_matters(data(nm), len(nm)), had = kept && sh_attr(d, x, data(nm), len(nm)) != 0;
    dom_status st = ns ? dom_set_attribute_ns(d, node_handle(d, x), (dom_attr_namespace)ns, data(nm), len(nm), data(v), len(v))
                       : dom_set_attribute(d, node_handle(d, x), data(nm), len(nm), data(v), len(v));
    if (st != DOM_OK) return sh_bad_name(vm, st, "'", &nm, "' is an invalid name.");
    if (kept) form_attr_changed(d, x, data(nm), len(nm), had);
    return JV_UNDEF;
}
/* an element's attributes by their names: getAttribute, hasAttribute, setAttribute, removeAttribute, toggleAttribute */
static jv sh_attr_call(js_vm *vm, uint32_t m, uint32_t x, uint32_t args, uint32_t argc) {
    dom_document *d = vm->host->d;
    vector<char> nm, v;
    if (!sh_name_arg(vm, js_arg(vm, args, argc, 0), &nm)) return JV_HOLE;
    if (m == Element_setAttribute && !sh_utf8(vm, js_arg(vm, args, argc, 1), &v)) return JV_HOLE;
    uint32_t at = sh_attr(d, x, data(nm), len(nm));
    if (m == Element_getAttribute) return at ? sh_span(vm, d, d->attr[at].value) : JV_NULL;
    if (m == Element_hasAttribute) return jv_bool(at != 0);
    /* toggleAttribute(name, force): there, or not, as force says, else as it was not */
    int there = m == Element_setAttribute || (m == Element_toggleAttribute && (argc > 1 && js_arg(vm, args, argc, 1) != JV_UNDEF ? js_truthy(vm, js_arg(vm, args, argc, 1)) : !at));
    dom_status st = DOM_OK;
    if (there && (m == Element_setAttribute || !at)) st = dom_set_attribute(d, node_handle(d, x), data(nm), len(nm), data(v), len(v));
    else if (!there && at) dom_remove_attribute(d, node_handle(d, x), data(nm), len(nm));
    if (st != DOM_OK) return sh_bad_name(vm, st, "'", &nm, "' is not a valid attribute name.");
    if (form_attr_matters(data(nm), len(nm))) form_attr_changed(d, x, data(nm), len(nm), at != 0);
    if (m == Element_setAttribute && len(nm) == 3 && memcmp(data(nm), "src", 3) == 0) sh_script_changed(vm, x);
    return m == Element_toggleAttribute ? jv_bool(there) : JV_UNDEF;
}
static jv sh_adjacent_html(js_vm *vm, uint32_t x, jv a0, jv a1) {
    const dom_document *d = vm->host->d;
    vector<char> given, where, html;
    if (!sh_utf8(vm, a0, &given) || !sh_utf8(vm, a1, &html)) return JV_HOLE;
    for (size_t i = 0; i < len(given); i++) push(where, given[i] >= 'A' && given[i] <= 'Z' ? (char)(given[i] + 32) : given[i]);
    push(where, 0);
    int before = strcmp(data(where), "beforebegin") == 0, after = strcmp(data(where), "afterend") == 0;
    uint32_t p = d->node[x].parent;
    if ((before || after) && (!p || p == 1)) return idl_throw_dom(vm, "NoModificationAllowedError", "The element has no parent.");
    if (before) sh_insert_html(vm, p, x, data(html), len(html));
    else if (after) sh_insert_html(vm, p, d->node[x].next_sibling, data(html), len(html));
    else if (strcmp(data(where), "afterbegin") == 0) sh_insert_html(vm, x, d->node[x].first_child, data(html), len(html));
    else if (strcmp(data(where), "beforeend") == 0) sh_insert_html(vm, x, 0, data(html), len(html));
    else {
        vector<char> t;
        append_range(t, "The value provided ('", 21);
        append_range(t, data(given), len(given));
        append_range(t, "') is not one of 'beforeBegin', 'afterBegin', 'beforeEnd', or 'afterEnd'.", 74);
        return idl_throw_dom(vm, "SyntaxError", data(t));
    }
    return JV_UNDEF;
}
static jv sh_element_call(js_vm *vm, uint32_t m, uint32_t x, uint32_t args, uint32_t argc) {
    const dom_document *d = vm->host->d;
    switch (m) {
    case Element_getAttribute: case Element_hasAttribute: case Element_setAttribute: case Element_removeAttribute: case Element_toggleAttribute:
        return sh_attr_call(vm, m, x, args, argc);
    case Element_setAttributeNS: case Element_getAttributeNS: return sh_attr_ns(vm, m, x, args, argc);
    case Element_getAttributeNames: {
        uint32_t a = js_array_new(vm, 0);
        for (uint32_t at = d->node[x].first_attr; at; at = d->attr[at].next) {
            jv s = sh_name(vm, d, d->attr[at].name);
            js_array_push(vm, a, s);
        }
        return jv_obj(a);
    }
    case Element_matches: case Element_closest: {
        vector<char> sel;
        if (!sh_selector(vm, args, argc, &sel)) return JV_HOLE;
        if (m == Element_matches) return jv_bool(css_selector_matches(d, x, x, data(sel), len(sel)));
        for (uint32_t c = x; sh_is_elem(d, c); c = d->node[c].parent) if (css_selector_matches(d, c, x, data(sel), len(sel))) return sh_wrap(vm, c);
        return JV_NULL;
    }
    case Element_getBoundingClientRect: case Element_getClientRects: {
        /* the cascade and the layout as the page is now (run if the DOM changed since) */
        sh_view(vm);
        double r[4 * SH_RECTS_MAX], b[4];
        uint32_t n = script_view_rects(vm->host, x, r, SH_RECTS_MAX);
        if (n > SH_RECTS_MAX) n = SH_RECTS_MAX;
        if (m == Element_getBoundingClientRect) { sh_bounding(r, n, b); return sh_rect(vm, b); }
        uint32_t a = js_array_new(vm, 0);
        for (uint32_t i = 0; i < n; i++) { jv q = sh_rect(vm, r + 4 * i); js_array_push(vm, a, q); }
        return sh_fixed_list(vm, IDL_DOMRectList, a);
    }
    default: return sh_adjacent_html(vm, x, js_arg(vm, args, argc, 0), js_arg(vm, args, argc, 1));
    }
}
static jv sh_create_element(js_vm *vm, uint32_t args, uint32_t argc) {
    vector<char> nm;
    jv a1 = js_arg(vm, args, argc, 1);
    if (!sh_name_arg(vm, js_arg(vm, args, argc, 0), &nm)) return JV_HOLE;
    /* a custom element's name defined: the element its constructor makes */
    uint32_t def = len(vm->host->cdefs) ? script_custom_def(vm, data(nm), len(nm)) : 0;
    if (def) return script_custom_create(vm, def);
    /* options' is: a customized built-in element's is value (src/script/custom.c) */
    if (jv_is_obj(a1)) {
        jv isv = js_get(vm, a1, js_atom_ascii(vm, "is"));
        if (vm->throwing) return JV_HOLE;
        if (isv != JV_UNDEF) {
            vector<char> is;
            if (!sh_utf8(vm, isv, &is)) return JV_HOLE;
            return script_custom_create_is(vm, data(nm), len(nm), data(is), len(is));
        }
    }
    dom_node_h h = dom_create_element(vm->host->d, data(nm), len(nm));
    return h.index ? sh_wrap(vm, h.index) : sh_bad_name(vm, DOM_INVALID_NAME, "The tag name provided ('", &nm, "') is not a valid name.");
}
static jv sh_document_call(js_vm *vm, uint32_t m, uint32_t x, uint32_t args, uint32_t argc) {
    dom_document *d = vm->host->d;
    jv a0 = js_arg(vm, args, argc, 0);
    switch (m) {
    case Document_getElementById: {
        vector<char> want;
        if (!sh_utf8(vm, a0, &want)) return JV_HOLE;
        for (uint32_t c = sh_next_in(d, x, x); c; c = sh_next_in(d, c, x)) {
            uint32_t ia = d->node[c].kind == DOM_NODE_KIND_ELEMENT ? sh_attr_z(d, c, "id") : 0;
            if (ia && len(want) && d->attr[ia].value.len == len(want) && memcmp(text_ptr(d, d->attr[ia].value), data(want), len(want)) == 0) return sh_wrap(vm, c);
        }
        return JV_NULL;
    }
    case Document_createElement: return sh_create_element(vm, args, argc);
    case Document_createTextNode: case Document_createComment: {
        vector<char> t;
        if (!sh_utf8(vm, a0, &t)) return JV_HOLE;
        dom_node_h h = m == Document_createTextNode ? dom_create_text(d, data(t), len(t)) : dom_create_comment(d, data(t), len(t));
        return sh_wrap(vm, h.index);
    }
    case Document_getElementsByName: return sh_lc_keyed(vm, x, LC_BY_NAME, a0);
    case Document_write: case Document_writeln: return sh_write(vm, args, argc, m == Document_writeln);
    case Document_open: sh_open(vm); return sh_wrap(vm, x);
    case Document_close:
        if (vm->host->opened) { vm->host->opened = 0; vm->host->ready = 3; vm->host->wscript = 0; }
        return JV_UNDEF;
    default: return JV_UNDEF;
    }
}

/* an argument as Web IDL's unsigned long: the number modulo 2^32; 0 when it threw */
static int sh_index_arg(js_vm *vm, jv v, uint32_t *i) {
    double n = js_to_number(vm, v);
    if (vm->throwing) return 0;
    *i = (uint32_t)js_to_int32(n);
    return 1;
}
/* a list's item by its index, an HTMLCollection's by its id or name: null for none */
static jv sh_list_call(js_vm *vm, uint32_t m, uint32_t o, jv a0) {
    if (m == NodeList_item) {
        uint32_t i;
        if (!sh_index_arg(vm, a0, &i)) return JV_HOLE;
        jv v = sh_list_value(vm, o, i);
        return v == JV_UNDEF ? JV_NULL : v;
    }
    vector<char> name;
    if (!sh_utf8(vm, a0, &name)) return JV_HOLE;
    return sh_wrap(vm, sh_lc_named(vm->host, vm->objs[o].a, data(name), len(name)));
}
/* replace(old, new): the first of either in the tokens' order the new one, the others of either gone; whether old was there */
static jv sh_tokens_replace(js_vm *vm, uint32_t x, const vector<char> *cls, const vector<char> *t, const vector<char> *nt) {
    dom_document *d = vm->host->d;
    if (!sh_has_token(cls, data(*t), len(*t))) return JV_FALSE;
    vector<uint32_t> tk;
    sh_tokens(data(*cls), len(*cls), &tk);
    vector<char> out;
    int put = 0;
    for (size_t i = 0; i < len(tk); i += 2) {
        const char *w = data(*cls) + tk[i];
        size_t wn = tk[i + 1];
        int is_old = wn == len(*t) && memcmp(w, data(*t), wn) == 0, is_new = wn == len(*nt) && memcmp(w, data(*nt), wn) == 0;
        if ((is_old || is_new) && put) continue;
        if (len(out)) push(out, ' ');
        if (is_old || is_new) { put = 1; append_range(out, data(*nt), len(*nt)); }
        else append_range(out, w, wn);
    }
    dom_set_attribute(d, node_handle(d, x), "class", 5, data(out), len(out));
    return JV_TRUE;
}
static jv sh_tokens_call(js_vm *vm, uint32_t m, uint32_t o, uint32_t args, uint32_t argc) {
    dom_document *d = vm->host->d;
    uint32_t x = sh_owner(vm, o);
    if (!x) return JV_HOLE;
    vector<char> cls, t, nt;
    sh_class_text(d, x, &cls);
    jv a0 = js_arg(vm, args, argc, 0), a1 = js_arg(vm, args, argc, 1);
    switch (m) {
    case DOMTokenList_toString: return sh_str(vm, data(cls), len(cls));
    case DOMTokenList_item: {
        vector<uint32_t> tk;
        uint32_t i;
        sh_tokens(data(cls), len(cls), &tk);
        if (!sh_index_arg(vm, a0, &i)) return JV_HOLE;
        return (size_t)i * 2 < len(tk) ? sh_str(vm, data(cls) + tk[(size_t)i * 2], tk[(size_t)i * 2 + 1]) : JV_NULL;
    }
    case DOMTokenList_add: case DOMTokenList_remove:
        /* every one looked at before the first is put or taken */
        for (int pass = 0; pass < 2; pass++)
            for (uint32_t i = 0; i < argc; i++) {
                if (!sh_utf8(vm, js_arg(vm, args, argc, i), &t) || (!pass && !sh_token_ok(vm, &t))) return JV_HOLE;
                if (pass) sh_class_edit(d, x, data(t), len(t), m == DOMTokenList_add);
            }
>>>>>>> main
        return JV_UNDEF;
    case DOMTokenList_contains: return sh_utf8(vm, a0, &t) ? jv_bool(sh_has_token(&cls, data(t), len(t))) : JV_HOLE;
    case DOMTokenList_toggle: {
        if (!sh_utf8(vm, a0, &t) || !sh_token_ok(vm, &t)) return JV_HOLE;
        int has = sh_has_token(&cls, data(t), len(t)), want = a1 != JV_UNDEF ? js_truthy(vm, a1) : !has;
        if (want != has) sh_class_edit(d, x, data(t), len(t), want);
        return jv_bool(want);
    }
    default:
        if (!sh_utf8(vm, a0, &t) || !sh_utf8(vm, a1, &nt)) return JV_HOLE;
        if (!sh_token_ok(vm, len(nt) ? &t : &nt) || !sh_token_ok(vm, &nt)) return JV_HOLE;
        return sh_tokens_replace(vm, x, &cls, &t, &nt);
    }
}
static jv sh_window_call(js_vm *vm, uint32_t m, uint32_t args, uint32_t argc) {
    jv a0 = js_arg(vm, args, argc, 0);
    switch (m) {
    case window_requestAnimationFrame: {
        if (!js_is_callable(vm, a0)) return idl_throw(vm, "parameter 1 is not of type 'Function'.");
        js_timer t;
        memset(&t, 0, sizeof t);
        t.id = ++vm->timer_id;
        t.due = vm->now + 16;
        t.interval = -1;
        t.fn = a0;
        t.live = 1;
        t.seq = ++vm->timer_seq;
        t.run = vm->cur_run;
        t.rec = 0xFFFFFFFEu;
        push(vm->timers, t);
        return jv_num(t.id);
    }
    case window_cancelAnimationFrame: {
        double tid = js_to_number(vm, a0);
        for (size_t i = 0; i < len(vm->timers); i++) if (vm->timers[i].id == (uint32_t)tid) vm->timers[i].live = 0;
        return JV_UNDEF;
    }
    case window_getComputedStyle: {
        /* the element's resolved values, read when a property is (CSSOM 9.1): live */
        uint32_t x = sh_node(vm, a0, 0);
        if (vm->throwing) return JV_HOLE;
        if (!x || !sh_is_elem(vm->host->d, x)) return idl_throw(vm, "parameter 1 is not of type 'Element'.");
        return sh_host_obj(vm, IDL_CSSStyleDeclaration, HK_COMPUTED, x);
    }
    default: {
        /* alert: a message of the console's */
        vector<char> t;
        if (!sh_utf8(vm, argc ? a0 : jv_str(A_EMPTY), &t)) return JV_HOLE;
        js_console(vm, 1, js_str_utf8(vm, data(t), len(t)));
        return JV_UNDEF;
    }
    }
}
jv script_nodes_call(js_vm *vm, uint32_t m, uint32_t o, uint32_t args, uint32_t argc) {
    jv a0 = js_arg(vm, args, argc, 0);
    switch (m) {
    case EventTarget_addEventListener: return sh_add_listener(vm, sh_target_of(vm, o), args, argc);
    case EventTarget_removeEventListener: return sh_remove_listener(vm, sh_target_of(vm, o), args, argc);
    case EventTarget_dispatchEvent:
        if (!idl_is(vm, a0, IDL_Event)) return idl_throw(vm, "parameter 1 is not of type 'Event'.");
        return jv_bool(sh_dispatch(vm, sh_target_of(vm, o), a0));
    case Event_preventDefault: if ((vm->objs[o].a & EV_CANCELABLE) && !(vm->objs[o].a & EV_PASSIVE)) vm->objs[o].a |= EV_PREVENTED; return JV_UNDEF;
    case Event_stopPropagation: vm->objs[o].a |= EV_STOP; return JV_UNDEF;
    case Event_stopImmediatePropagation: vm->objs[o].a |= EV_STOP | EV_STOP_NOW; return JV_UNDEF;
    case DOMRectReadOnly_toJSON: return sh_rect_json(vm, o);
    case NodeList_item: case HTMLCollection_namedItem: return sh_list_call(vm, m, o, a0);
    case Location_assign: case Location_replace: case Location_reload: case Location_toString: return sh_location_call(vm, m, a0);
    default: break;
    }
    if (o == vm->global) return sh_window_call(vm, m, args, argc);
    if (idl_kind(vm->objs[o].c) == HK_CLASSLIST) return sh_tokens_call(vm, m, o, args, argc);
    uint32_t x = sh_node(vm, jv_obj(o), 1);
    if (!x) return JV_HOLE;
    switch (m) {
    case ParentNode_querySelector: case ParentNode_querySelectorAll: {
        vector<char> sel;
        if (!sh_selector(vm, args, argc, &sel)) return JV_HOLE;
        vector<uint32_t> xs;
        sh_query(vm, x, &sel, m == ParentNode_querySelector, &xs);
        if (m == ParentNode_querySelectorAll) return sh_node_array(vm, &xs);
        return len(xs) ? sh_wrap(vm, xs[0]) : JV_NULL;
    }
    case GetElements_getElementsByTagName: return sh_lc_keyed(vm, x, LC_BY_TAG, a0);
    case GetElements_getElementsByClassName: return sh_lc_keyed(vm, x, LC_BY_CLASS, a0);
    case Element_closest: case Element_getAttribute: case Element_getAttributeNS: case Element_getAttributeNames: case Element_getBoundingClientRect:
    case Element_getClientRects: case Element_hasAttribute: case Element_insertAdjacentHTML: case Element_matches: case Element_removeAttribute:
    case Element_setAttribute: case Element_setAttributeNS: case Element_toggleAttribute: return sh_element_call(vm, m, x, args, argc);
    case Document_getElementById: case Document_close: case Document_createComment: case Document_createElement: case Document_createTextNode:
    case Document_getElementsByName: case Document_open: case Document_write: case Document_writeln: return sh_document_call(vm, m, x, args, argc);
    default: return sh_tree_call(vm, m, x, args, argc);
    }
}

/* an event's constructor's flags, of its init dictionary: 0 when it threw */
static int sh_event_init(js_vm *vm, jv init, uint32_t *flags) {
    static const char *const names[] = { "bubbles", "cancelable", "composed" };
    static const uint32_t bits[] = { EV_BUBBLES, EV_CANCELABLE, EV_COMPOSED };
    *flags = 0;
    for (size_t i = 0; i < 3 && jv_is_obj(init); i++) {
        jv v = js_get(vm, init, js_atom_ascii(vm, names[i]));
        if (vm->throwing) return 0;
        if (js_truthy(vm, v)) *flags |= bits[i];
    }
    return 1;
}
/* new of any event's interface that is what its dictionary gives (the facts' constructor = case('Event_new')) */
jv script_nodes_new(js_vm *vm, uint32_t m, uint32_t iface, uint32_t args, uint32_t argc, jv newt) {
    (void)m;
    (void)newt;
    jv init = js_arg(vm, args, argc, 1);
    uint32_t ts = js_to_string(vm, js_arg(vm, args, argc, 0)), f;
    if (!ts || !idl_is_init(vm, iface, init) || !sh_event_init(vm, init, &f)) return JV_HOLE;
    jv ev = sh_event_of(vm, iface, js_atom(vm, ts), f);
    return idl_init(vm, jv_idx(ev), init) ? ev : JV_HOLE;
}

static void sh_run_pending(js_vm *vm, uint32_t i);
/* the host's tasks, from the timers' queue: an argument a number, or an object (sh_task_obj) */
jv script_nodes_native(js_vm *vm, uint32_t id, jv callee, jv thisv, uint32_t args, uint32_t argc) {
    (void)id; (void)callee; (void)thisv;
    jv a1 = js_arg(vm, args, argc, 1);
    uint32_t kind = (uint32_t)js_to_number(vm, js_arg(vm, args, argc, 0)), arg = jv_is_obj(a1) ? jv_idx(a1) : (uint32_t)js_to_number(vm, a1);
    if (kind >= SH_TASK_FETCH && kind <= SH_TASK_BODY) script_fetch_task(vm, kind, arg);
    else if (kind == SH_TASK_SCRIPT) sh_run_pending(vm, arg);
    else if (kind == SH_TASK_HASH || kind == SH_TASK_NAV) script_input_task(vm, kind, arg);
    else if (kind == SH_TASK_TRAVERSE) script_window_task(vm, kind, arg);
    else if (kind == SH_TASK_MESSAGE) script_frames_task(vm, kind, arg);
    return JV_UNDEF;
}

/* ---- the natives of the units whose members are not in the table yet ---- */

jv script_host_call(js_vm *vm, uint32_t id, jv callee, jv thisv, uint32_t args, uint32_t argc, jv newt, int *handled) {
    *handled = 1;
    if (!vm->host->ready) { *handled = 0; return JV_UNDEF; }
    if (id >= SH_FETCH_FIRST && id < SH_FETCH_END) return script_fetch_call(vm, id, callee, thisv, args, argc, newt, handled);
    *handled = 0;
    return JV_UNDEF;
}

/* the page's methods and interfaces made by hand, by those units */

void sh_method(js_vm *vm, uint32_t o, const char *name, uint32_t id, uint32_t nargs) {
    uint32_t a = js_atom_ascii(vm, name);
    uint32_t f = js_native_new(vm, id, a, nargs);
    js_define(vm, o, a, jv_obj(f), JS_SHAPE_HIDDEN);
}
/* a constructor of the page's interfaces (Node, Element ...): its prototype p */
uint32_t sh_interface(js_vm *vm, const char *name, uint32_t id, uint32_t p) {
    uint32_t a = js_atom_ascii(vm, name);
    uint32_t f = js_native_new(vm, id, a, 0);
    js_define(vm, f, A_PROTOTYPE, jv_obj(p), JS_SHAPE_PROTO);
    js_define(vm, p, A_CONSTRUCTOR, jv_obj(f), JS_SHAPE_HIDDEN);
    js_define(vm, vm->global, a, jv_obj(f), JS_SHAPE_HIDDEN);
    /* an event interface's prototype names it to Object.prototype.toString, as WebIDL's do */
    size_t n = strlen(name);
    if (n >= 5 && strcmp(name + n - 5, "Event") == 0) js_define(vm, p, JS_SYM_KEY | JSYM_TO_STRING_TAG, sh_cstr(vm, name), JS_SHAPE_HIDDEN);
    return f;
}

<<<<<<< HEAD
=======
/* ---- location (HTML 7.2.4): the page's URL, its parts read when they are asked for ---- */

/* its object, one a document (the window's and the document's member, both) */
static jv sh_location(js_vm *vm) {
    struct js_host *h = vm->host;
    if (!h->location) h->location = idl_new(vm, IDL_Location, 0);
    return jv_obj(h->location);
}
/* a part of the page's URL: href, protocol, host, hostname, port, pathname, search, hash, origin -- a file: page's
   origin as Chromium writes it */
static jv sh_location_part(js_vm *vm, uint32_t m) {
    vector<char> u;
    sh_page_url_v(vm, &u);
    size_t n = len(u), i = 0;
    push(u, 0);
    const char *url = data(u);
    while (i < n && url[i] != ':') i++;
    size_t scheme = i < n ? i + 1 : 0, at = scheme, host0 = 0, host1 = 0;
    if (at + 1 < n && url[at] == '/' && url[at + 1] == '/') {
        at += 2;
        host0 = at;
        while (at < n && url[at] != '/' && url[at] != '?' && url[at] != '#') at++;
        host1 = at;
        /* the userinfo is no part of the host */
        for (size_t k = host0; k < host1; k++) if (url[k] == '@') host0 = k + 1;
    }
    size_t path0 = at;
    while (at < n && url[at] != '?' && url[at] != '#') at++;
    size_t path1 = at;
    while (at < n && url[at] != '#') at++;
    size_t q1 = at, colon = host1;
    for (size_t k = host1; k > host0; k--) {
        if (url[k - 1] == ']') break;
        if (url[k - 1] == ':') { colon = k - 1; break; }
    }
    switch (m) {
    case Location_protocol: return sh_str(vm, url, scheme);
    case Location_host: return sh_str(vm, url + host0, host1 - host0);
    case Location_hostname: return sh_str(vm, url + host0, colon - host0);
    case Location_port: return colon < host1 ? sh_str(vm, url + colon + 1, host1 - colon - 1) : jv_str(A_EMPTY);
    case Location_pathname: return sh_str(vm, url + path0, path1 - path0);
    case Location_search: return q1 - path1 > 1 ? sh_str(vm, url + path1, q1 - path1) : jv_str(A_EMPTY);
    case Location_hash: return n - q1 > 1 ? sh_str(vm, url + q1, n - q1) : jv_str(A_EMPTY);
    case Location_origin: {
        char origin[600];
        if (scheme == 5 && memcmp(url, "file:", 5) == 0) return sh_cstr(vm, "file://");
        return sh_cstr(vm, net_url_origin(url, origin, sizeof origin) ? origin : "null");
    }
    default: return sh_str(vm, url, n);
    }
}
/* a part set: a navigation to the page's URL with it changed (URL's setters, 6.1); href the URL given */
static void sh_location_put(js_vm *vm, uint32_t m, jv v) {
    vector<char> u;
    if (!sh_utf8(vm, v, &u)) return;
    if (m == Location_hash) {
        /* the page's URL with the hash given */
        vector<char> full;
        sh_page_url_v(vm, &full);
        size_t cut = 0;
        while (cut < len(full) && full[cut] != '#') cut++;
        resize(full, cut, 0);
        if (!len(u) || u[0] != '#') push(full, '#');
        append_range(full, data(u), len(u));
        script_navigate(vm, SCRIPT_NAV_CAUSE_LOCATION, data(full), len(full));
        return;
    }
    if (m == Location_href) { script_navigate(vm, SCRIPT_NAV_CAUSE_LOCATION, data(u), len(u)); return; }
    int which = m == Location_protocol ? URL_PROTOCOL : m == Location_host ? URL_HOST : m == Location_hostname ? URL_HOSTNAME :
                m == Location_port ? URL_PORT : m == Location_pathname ? URL_PATHNAME : URL_SEARCH;
    vector<char> page;
    sh_page_url_v(vm, &page);
    char href[8400], out[8400];
    url_parts p, np;
    if (!url_parse(data(page), len(page), 0, 0, href, sizeof href, &p)) return;
    if (url_set(href, &p, which, data(u), len(u), out, sizeof out, &np)) script_navigate(vm, SCRIPT_NAV_CAUSE_LOCATION, out, strlen(out));
}
static jv sh_location_call(js_vm *vm, uint32_t m, jv a0) {
    if (m == Location_toString) return sh_location_part(vm, Location_href);
    vector<char> u;
    if (m == Location_reload) sh_page_url_v(vm, &u);
    else if (!sh_utf8(vm, a0, &u)) return JV_HOLE;
    script_navigate(vm, m == Location_reload ? SCRIPT_NAV_CAUSE_RELOAD : SCRIPT_NAV_CAUSE_LOCATION, data(u), len(u));
    return JV_UNDEF;
}
>>>>>>> main
void sh_location_set(js_vm *vm, const char *url) {
    struct js_host *h = vm->host;
    clear(h->docurl);
    append_range(h->docurl, url, strlen(url));
<<<<<<< HEAD
    h->base_rev = 0;
=======
>>>>>>> main
}

/* ---- the collector's roots (vm->host_roots, src/js/gc.c) ---- */

/* each unit's: the engine's values its part of the host holds (script.h says, field by
   field, which are roots) */
void script_fetch_roots(js_vm *vm, vector<jv> *out);
void script_input_roots(js_vm *vm, vector<jv> *out);
void script_observe_roots(js_vm *vm, vector<jv> *out);
void script_custom_roots(js_vm *vm, vector<jv> *out);
void script_window_roots(js_vm *vm, vector<jv> *out);
void script_frames_roots(js_vm *vm, vector<jv> *out);
void script_cssom_roots(js_vm *vm, vector<jv> *out);
/* every engine value the page's host holds outside the VM's tables, which the collector
   marks as roots: this unit's (the prototypes and the interfaces, the live collections' objects, the task
   runner, location; and an object a listener of the VM's listens on, which the host fires
   its events at: an XMLHttpRequest), then each other unit's. The VM's own tables (a node's
   wrapper, the host's names, the listeners' functions, the timers') are the collector's */
static void sh_roots(js_vm *vm, vector<jv> *out) {
    struct js_host *h = vm->host;
    if (!h) return;
    for (uint32_t i = 0; i < SCRIPT_PROTOS; i++) if (h->protos[i]) push(*out, jv_obj(h->protos[i]));
    for (size_t i = 0; i < len(h->lists); i++) if (h->lists[i].obj) push(*out, jv_obj(h->lists[i].obj));
    for (size_t i = 0; i < len(h->idl_protos); i++) if (h->idl_protos[i]) push(*out, jv_obj(h->idl_protos[i]));
    for (size_t i = 0; i < len(h->idl_ctors); i++) if (h->idl_ctors[i]) push(*out, jv_obj(h->idl_ctors[i]));
    for (size_t i = 0; i < len(h->idl_pairs); i++) push(*out, jv_obj(h->idl_pairs[i]));
    if (h->task_fn) push(*out, jv_obj(h->task_fn));
    if (h->location) push(*out, jv_obj(h->location));
    for (size_t i = 0; i < len(vm->listeners); i++) {
        uint32_t t = vm->listeners[i].target;
        if (vm->listeners[i].live && t != JS_WINDOW && (t & SH_OBJECT_TARGET)) push(*out, jv_obj(t & ~SH_OBJECT_TARGET));
    }
    script_fetch_roots(vm, out);
    script_input_roots(vm, out);
    script_observe_roots(vm, out);
    script_custom_roots(vm, out);
    script_window_roots(vm, out);
    script_frames_roots(vm, out);
    script_cssom_roots(vm, out);
}

/* the VM made for the page: its window, and the interfaces' members on it (src/script/idl.c) */
static int sh_load_module(js_vm *vm, uint32_t spec, uint32_t referrer, uint32_t *url, uint32_t *source);
static void sh_ready(js_vm *vm) {
    struct js_host *h = vm->host;
    if (h->ready) return;
    /* the VM was zeroed with its host set (SCRIPT_HOST): made ready, the host kept; its
       modules fetched as a page's are (never the engine's files); the collector run
       between the page's tasks, when its heap has doubled (js_gc_maybe), the host's values
       among its roots */
    js_setup(vm);
    vm->load_module = sh_load_module;
    vm->import_base = script_import_base;
    vm->host_roots = sh_roots;
    vm->gc_enabled = 1;
    /* and inside a running script, at its loops' turns, when the host's own call into it is the only C below: each of
       the host's calls (a script's run, a listener's, a timer's, an observer's, a microtask's, an upgrade's) passes
       what it made as arguments, or holds it among its roots */
    vm->gc_live_depth = 1;
    /* the prototypes the units whose members are not in the table yet add theirs to */
    static const uint32_t hp[] = { HP_NODE, HP_ELEMENT, HP_CHARDATA, HP_DOCUMENT, HP_SHADOWROOT, HP_EVENT, HP_NODELIST };
    static const uint32_t ip[] = { IDL_Node, IDL_Element, IDL_CharacterData, IDL_Document, IDL_ShadowRoot, IDL_Event, IDL_NodeList };
    for (size_t i = 0; i < sizeof hp / sizeof hp[0]; i++) h->protos[hp[i]] = idl_proto(vm, ip[i]);
    /* the window: the global object, the table's members put on it; the engine's performance its performance member's
       value, the viewport's size its innerWidth and innerHeight */
    uint32_t g = vm->global, pa = js_atom_ascii(vm, "performance"), pf = 0;
    jv perf = JV_UNDEF;
    if (js_get_own(vm, g, pa, &perf, &pf)) js_delete(vm, g, pa);
    idl_window(vm);
    idl_set_same(vm, g, AREA_nodes, window_performance, perf);
    idl_set_field(vm, g, window_innerWidth, jv_num(h->view_w));
    idl_set_field(vm, g, window_innerHeight, jv_num(h->view_h));
    h->ready = 1;
    sh_wrap(vm, 1);
    /* the host's task runner, and the units' own parts */
    h->task_fn = idl_native(vm, NATIVE_task, JV_UNDEF);
    script_fetch_setup(vm);
    script_observe_setup(vm);
    script_custom_setup(vm);
    script_window_setup(vm);
<<<<<<< HEAD
    script_cssom_setup(vm);
    if (h->fr) script_frames_setup(vm);
    sh_method(vm, h->protos[HP_SHADOWROOT], "getElementById", H_BY_ID, 1);
    js_define(vm, g, js_atom_ascii(vm, "innerWidth"), jv_num(h->view_w), JS_SHAPE_HIDDEN);
    js_define(vm, g, js_atom_ascii(vm, "innerHeight"), jv_num(h->view_h), JS_SHAPE_HIDDEN);
    /* the viewport does not scroll */
    static const char *const scrolls[] = { "scrollX", "scrollY", "pageXOffset", "pageYOffset" };
    for (size_t i = 0; i < 4; i++) js_define(vm, g, js_atom_ascii(vm, scrolls[i]), jv_num(0), JS_SHAPE_HIDDEN);
    js_define(vm, g, js_atom_ascii(vm, "devicePixelRatio"), jv_num(1), JS_SHAPE_HIDDEN);
    script_url_setup(vm);
    script_location_setup(vm);
    vm->web_protos[JW_LINK_STRING] = js_native_new(vm, SH_LINK_STRING, A_TOSTRING, 0);
    uint32_t nav = js_obj_new(vm, JK_PLAIN, vm->object_proto);
    js_define(vm, nav, js_atom_ascii(vm, "userAgent"), sh_cstr(vm, "Ambitious/0.1 (a reasoning-native browser)"), 0);
    /* Chromium's headless shell's, but its user agent, which is Ambitious's own */
    js_define(vm, nav, js_atom_ascii(vm, "language"), sh_cstr(vm, "en-US"), 0);
    uint32_t langs = js_array_new(vm, 0);
    js_array_push(vm, langs, sh_cstr(vm, "en-US"));
    js_define(vm, nav, js_atom_ascii(vm, "languages"), jv_obj(langs), 0);
    static const char *const nk[] = { "platform", "vendor", "vendorSub", "product", "productSub", "appName", "appCodeName" };
    static const char *const nv[] = { "Linux x86_64", "Google Inc.", "", "Gecko", "20030107", "Netscape", "Mozilla" };
    for (int i = 0; i < 7; i++) js_define(vm, nav, js_atom_ascii(vm, nk[i]), sh_cstr(vm, nv[i]), 0);
    js_define(vm, nav, js_atom_ascii(vm, "cookieEnabled"), JV_TRUE, 0);
    js_define(vm, nav, js_atom_ascii(vm, "onLine"), JV_TRUE, 0);
    js_define(vm, nav, js_atom_ascii(vm, "pdfViewerEnabled"), JV_FALSE, 0);
    js_define(vm, nav, js_atom_ascii(vm, "maxTouchPoints"), jv_num(0), 0);
    js_define(vm, nav, js_atom_ascii(vm, "hardwareConcurrency"), jv_num(4), 0);
    js_define(vm, nav, js_atom_ascii(vm, "doNotTrack"), JV_NULL, 0);
    js_define(vm, g, js_atom_ascii(vm, "navigator"), jv_obj(nav), JS_SHAPE_HIDDEN);
=======
>>>>>>> main
}

/* ---- the page's scripts ---- */

static int sh_script_type_ok(const dom_document *d, uint32_t x) {
    uint32_t ty = sh_attr_z(d, x, "type");
    if (!ty) return 1;
    amb_span v = d->attr[ty].value;
    const char *t = text_ptr(d, v);
    size_t n = v.len;
    while (n && sh_ws(t[n - 1])) n--;
    size_t i = 0;
    while (i < n && sh_ws(t[i])) i++;
    t += i;
    n -= i;
    if (n == 0) return 1;
    static const char *const ok[] = { "text/javascript", "application/javascript", "text/ecmascript", "application/ecmascript",
                                      "application/x-javascript", "text/x-javascript", "text/jscript", "text/livescript" };
    for (size_t k = 0; k < sizeof ok / sizeof ok[0]; k++) if (n == strlen(ok[k]) && sh_ci_eq(t, ok[k], n)) return 1;
    return 0;
}

/* ---- module scripts (HTML 8.1.5) ---- */


/* what a script element is, its type read (HTML 4.12.1.1): 1 a classic script, 2 a module
   script, 3 an import map, 0 none of them (a data block, or a classic script marked
   nomodule, which a browser that runs modules passes over) */
static int sh_script_kind(const dom_document *d, uint32_t x) {
    if (sh_script_type_ok(d, x)) return sh_attr_z(d, x, "nomodule") ? 0 : 1;
    uint32_t ty = sh_attr_z(d, x, "type");
    if (!ty) return 0;
    amb_span v = d->attr[ty].value;
    const char *t = text_ptr(d, v);
    size_t n = v.len;
    while (n && sh_ws(t[n - 1])) n--;
    size_t i = 0;
    while (i < n && sh_ws(t[i])) i++;
    if (n - i == 6 && sh_ci_eq(t + i, "module", 6)) return 2;
    if (n - i == 9 && sh_ci_eq(t + i, "importmap", 9)) return 3;
    return 0;
}

/* JSON's white space passed over */
static void sj_ws(const char *s, size_t n, size_t *i) {
    while (*i < n && (s[*i] == ' ' || s[*i] == '\t' || s[*i] == '\n' || s[*i] == '\r')) (*i)++;
}
/* a code point as UTF-8 */
static void sj_utf8(vector<char> *out, uint32_t c) {
    if (c < 0x80) push(out, (char)c);
    else if (c < 0x800) { push(out, (char)(0xC0 | c >> 6)); push(out, (char)(0x80 | (c & 0x3F))); }
    else if (c < 0x10000) { push(out, (char)(0xE0 | c >> 12)); push(out, (char)(0x80 | (c >> 6 & 0x3F))); push(out, (char)(0x80 | (c & 0x3F))); }
    else {
        push(out, (char)(0xF0 | c >> 18));
        push(out, (char)(0x80 | (c >> 12 & 0x3F)));
        push(out, (char)(0x80 | (c >> 6 & 0x3F)));
        push(out, (char)(0x80 | (c & 0x3F)));
    }
}
static int sj_hex4(const char *s, size_t n, size_t i, uint32_t *v) {
    if (i + 4 > n) return 0;
    *v = 0;
    for (size_t k = 0; k < 4; k++) {
        char c = s[i + k];
        uint32_t d = c >= '0' && c <= '9' ? (uint32_t)(c - '0') : c >= 'a' && c <= 'f' ? (uint32_t)(c - 'a' + 10) : c >= 'A' && c <= 'F' ? (uint32_t)(c - 'A' + 10) : 99;
        if (d > 15) return 0;
        *v = *v << 4 | d;
    }
    return 1;
}
/* a JSON string at s[*i] (at its quote), decoded into out: 1, or 0 when it is none */
static int sj_string(const char *s, size_t n, size_t *i, vector<char> *out) {
    clear(out);
    if (*i >= n || s[*i] != '"') return 0;
    (*i)++;
    while (*i < n && s[*i] != '"') {
        char c = s[*i];
        if ((unsigned char)c < 0x20) return 0;
        if (c != '\\') { push(out, c); (*i)++; continue; }
        if (*i + 1 >= n) return 0;
        char e = s[*i + 1];
        *i += 2;
        if (e == 'n') push(out, '\n');
        else if (e == 't') push(out, '\t');
        else if (e == 'r') push(out, '\r');
        else if (e == 'b') push(out, '\b');
        else if (e == 'f') push(out, '\f');
        else if (e == '/' || e == '\\' || e == '"') push(out, e);
        else if (e == 'u') {
            uint32_t c1 = 0, c2 = 0;
            if (!sj_hex4(s, n, *i, &c1)) return 0;
            *i += 4;
            if (c1 >= 0xD800 && c1 < 0xDC00 && *i + 6 <= n && s[*i] == '\\' && s[*i + 1] == 'u' && sj_hex4(s, n, *i + 2, &c2) && c2 >= 0xDC00 && c2 < 0xE000) {
                c1 = 0x10000 + ((c1 - 0xD800) << 10) + (c2 - 0xDC00);
                *i += 6;
            }
            sj_utf8(out, c1);
        } else return 0;
    }
    if (*i >= n) return 0;
    (*i)++;
    return 1;
}
/* any JSON value at s[*i] passed over: 1, or 0 when it is malformed */
static int sj_skip(const char *s, size_t n, size_t *i, int depth) {
    sj_ws(s, n, i);
    if (*i >= n || depth > 64) return 0;
    char c = s[*i];
    if (c == '"') { vector<char> t; return sj_string(s, n, i, &t); }
    if (c == '{' || c == '[') {
        char close = c == '{' ? '}' : ']';
        (*i)++;
        sj_ws(s, n, i);
        if (*i < n && s[*i] == close) { (*i)++; return 1; }
        for (;;) {
            if (c == '{') {
                vector<char> k;
                sj_ws(s, n, i);
                if (!sj_string(s, n, i, &k)) return 0;
                sj_ws(s, n, i);
                if (*i >= n || s[*i] != ':') return 0;
                (*i)++;
            }
            if (!sj_skip(s, n, i, depth + 1)) return 0;
            sj_ws(s, n, i);
            if (*i < n && s[*i] == ',') { (*i)++; continue; }
            if (*i < n && s[*i] == close) { (*i)++; return 1; }
            return 0;
        }
    }
    size_t b = *i;
    while (*i < n && (s[*i] == '-' || s[*i] == '+' || s[*i] == '.' || (s[*i] >= '0' && s[*i] <= '9') || (s[*i] >= 'a' && s[*i] <= 'z') || (s[*i] >= 'A' && s[*i] <= 'Z'))) (*i)++;
    return *i > b;
}

/* a URL-like specifier resolved (HTML 8.1.5.4): one that begins /, ./ or ../ against base,
   else one that is an absolute URL by itself; into out: 1, or 0 when it is neither */
static int sh_url_like(const char *spec, size_t sn, const char *base, char *out, size_t cap) {
    char ref[8400];
    if (sn >= sizeof ref) return 0;
    memcpy(ref, spec, sn);
    ref[sn] = 0;
    if ((sn >= 1 && spec[0] == '/') || (sn >= 2 && spec[0] == '.' && spec[1] == '/') || (sn >= 3 && spec[0] == '.' && spec[1] == '.' && spec[2] == '/'))
        return net_url_resolve(base, ref, out, cap);
    /* an absolute URL: a scheme, then a colon */
    size_t k = 0;
    if (!(sn && ((spec[0] >= 'a' && spec[0] <= 'z') || (spec[0] >= 'A' && spec[0] <= 'Z')))) return 0;
    while (k < sn && ((spec[k] >= 'a' && spec[k] <= 'z') || (spec[k] >= 'A' && spec[k] <= 'Z') || (spec[k] >= '0' && spec[k] <= '9') || spec[k] == '+' || spec[k] == '-' || spec[k] == '.')) k++;
    if (k >= sn || spec[k] != ':') return 0;
    return net_url_resolve(ref, ref, out, cap);
}

/* an import map's mapping added: in scope (empty: the top level), a key and its address */
static void sh_imap_add(struct js_host *h, const char *sc, size_t scn, const char *k, size_t kn, const char *v, size_t vn, int has) {
    sh_imap e;
    memset(&e, 0, sizeof e);
    e.soff = (uint32_t)len(h->imtext);
    append_range(h->imtext, sc, scn);
    e.slen = (uint32_t)scn;
    e.koff = (uint32_t)len(h->imtext);
    append_range(h->imtext, k, kn);
    e.klen = (uint32_t)kn;
    e.voff = (uint32_t)len(h->imtext);
    append_range(h->imtext, v, vn);
    e.vlen = (uint32_t)vn;
    e.has = (uint32_t)has;
    push(h->imap, e);
}

/* an object of specifier keys and addresses at s[*i] read into the map, in scope (HTML
   8.1.5.3, sort and normalize a module specifier map): a key URL-like taken as its URL
   (else kept as written; an empty one left out), an address a URL-like string resolved
   (else null, as is one for a key ending / whose address does not) */
static int sh_imap_object(struct js_host *h, const char *s, size_t n, size_t *i, const char *base, const char *sc, size_t scn) {
    sj_ws(s, n, i);
    if (*i >= n || s[*i] != '{') return sj_skip(s, n, i, 0);
    (*i)++;
    sj_ws(s, n, i);
    if (*i < n && s[*i] == '}') { (*i)++; return 1; }
    for (;;) {
        vector<char> k, v;
        sj_ws(s, n, i);
        if (!sj_string(s, n, i, &k)) return 0;
        sj_ws(s, n, i);
        if (*i >= n || s[*i] != ':') return 0;
        (*i)++;
        sj_ws(s, n, i);
        int is_str = *i < n && s[*i] == '"';
        if (is_str) { if (!sj_string(s, n, i, &v)) return 0; }
        else if (!sj_skip(s, n, i, 0)) return 0;
        if (len(k)) {
            char key[8400], addr[8400];
            const char *kp = data(k);
            size_t kl = len(k);
            if (sh_url_like(data(k), len(k), base, key, sizeof key)) { kp = key; kl = strlen(key); }
            int has = is_str && sh_url_like(data(v), len(v), base, addr, sizeof addr);
            if (has && kl && kp[kl - 1] == '/' && addr[strlen(addr) - 1] != '/') has = 0;
            /* (an if, not ?: -- a conditional whose arm is an array does not lower: REPORT.md 14) */
            if (has) sh_imap_add(h, sc, scn, kp, kl, addr, strlen(addr), 1);
            else sh_imap_add(h, sc, scn, kp, kl, "", 0, 0);
        }
        sj_ws(s, n, i);
        if (*i < n && s[*i] == ',') { (*i)++; continue; }
        if (*i < n && s[*i] == '}') { (*i)++; return 1; }
        return 0;
    }
}

/* an import map's text read into the host's map (HTML 8.1.5.3): its imports, and its
   scopes' (each scope's prefix a URL against the document's); 1, or 0 when it is no JSON
   object */
static int sh_importmap(js_vm *vm, uint32_t x) {
    struct js_host *h = vm->host;
    vector<char> src;
    sh_text_of(h->d, x, &src);
    char base[8400];
    sh_base_url(vm, base, sizeof base);
    const char *s = data(src);
    size_t n = len(src), i = 0;
    sj_ws(s, n, &i);
    if (i >= n || s[i] != '{') return 0;
    i++;
    sj_ws(s, n, &i);
    if (i < n && s[i] == '}') return 1;
    for (;;) {
        vector<char> k;
        sj_ws(s, n, &i);
        if (!sj_string(s, n, &i, &k)) return 0;
        sj_ws(s, n, &i);
        if (i >= n || s[i] != ':') return 0;
        i++;
        if (len(k) == 7 && memcmp(data(k), "imports", 7) == 0) {
            if (!sh_imap_object(h, s, n, &i, base, "", 0)) return 0;
        } else if (len(k) == 6 && memcmp(data(k), "scopes", 6) == 0) {
            sj_ws(s, n, &i);
            if (i >= n || s[i] != '{') { if (!sj_skip(s, n, &i, 0)) return 0; }
            else {
                i++;
                sj_ws(s, n, &i);
                if (i < n && s[i] == '}') i++;
                else for (;;) {
                    vector<char> sk;
                    char scope[8400];
                    sj_ws(s, n, &i);
                    if (!sj_string(s, n, &i, &sk)) return 0;
                    sj_ws(s, n, &i);
                    if (i >= n || s[i] != ':') return 0;
                    i++;
                    char ref[8400];
                    snprintf(ref, sizeof ref, "%.*s", (int)len(sk), data(sk));
                    if (net_url_resolve(base, ref, scope, sizeof scope)) {
                        if (!sh_imap_object(h, s, n, &i, base, scope, strlen(scope))) return 0;
                    } else if (!sj_skip(s, n, &i, 0)) return 0;
                    sj_ws(s, n, &i);
                    if (i < n && s[i] == ',') { i++; continue; }
                    if (i < n && s[i] == '}') { i++; break; }
                    return 0;
                }
            }
        } else if (!sj_skip(s, n, &i, 0)) return 0;
        sj_ws(s, n, &i);
        if (i < n && s[i] == ',') { i++; continue; }
        if (i < n && s[i] == '}') return 1;
        return 0;
    }
}

/* the address a specifier map of scope gives (HTML 8.1.5.4, resolve an imports match):
   the key equal to the normalized specifier, else the longest key ending / that begins
   it (for a bare name, or a URL whose scheme is special), the rest resolved against its
   address; 1 found (*has 0: a null), 0 none */
static int sh_imap_match(struct js_host *h, const char *sc, size_t scn, const char *norm, size_t nn, int special, char *out, size_t cap, int *has) {
    int64_t best = -1;
    size_t bl = 0;
    for (size_t q = 0; q < len(h->imap); q++) {
        sh_imap e = h->imap[q];
        if (e.slen != scn || (scn && memcmp(data(h->imtext) + e.soff, sc, scn) != 0)) continue;
        const char *k = data(h->imtext) + e.koff;
        if (e.klen == nn && memcmp(k, norm, nn) == 0) { best = (int64_t)q; bl = (size_t)-1; break; }
        if (special && e.klen && k[e.klen - 1] == '/' && e.klen <= nn && memcmp(k, norm, e.klen) == 0 && e.klen > bl) { best = (int64_t)q; bl = e.klen; }
    }
    if (best < 0) return 0;
    sh_imap e = h->imap[(size_t)best];
    *has = (int)e.has;
    if (!e.has) return 1;
    char addr[8400], rest[8400];
    snprintf(addr, sizeof addr, "%.*s", (int)e.vlen, data(h->imtext) + e.voff);
    if (bl == (size_t)-1) { snprintf(out, cap, "%s", addr); return 1; }
    snprintf(rest, sizeof rest, "%.*s", (int)(nn - e.klen), norm + e.klen);
    if (!net_url_resolve(addr, rest, out, cap)) *has = 0;
    return 1;
}

/* a module specifier resolved from base (the referrer's URL, or the document's), as HTML's
   resolve a module specifier does (8.1.5.4): by the import map's scopes base is in, the
   longest prefix first, then its top level, else as a URL-like specifier; into out: 1;
   0 when it resolves to nothing (a bare name no map maps; a map's null) */
static int sh_mod_resolve(js_vm *vm, const char *spec, size_t sn, const char *base, char *out, size_t cap) {
    struct js_host *h = vm->host;
    char as_url[8400];
    int url_like = sh_url_like(spec, sn, base, as_url, sizeof as_url);
    const char *norm = spec;
    size_t nn = sn;
    if (url_like) { norm = as_url; nn = strlen(as_url); }
    int special = !url_like || strncmp(as_url, "http:", 5) == 0 || strncmp(as_url, "https:", 6) == 0 || strncmp(as_url, "file:", 5) == 0;
    size_t bn = strlen(base);
    /* the scopes base is in: the longest first */
    size_t tried = (size_t)-1;
    for (;;) {
        size_t sl = 0, so = 0;
        int any = 0;
        for (size_t q = 0; q < len(h->imap); q++) {
            sh_imap e = h->imap[q];
            if (!e.slen || e.slen >= tried) continue;
            const char *sp = data(h->imtext) + e.soff;
            int in = (e.slen == bn && memcmp(sp, base, bn) == 0) || (sp[e.slen - 1] == '/' && e.slen <= bn && memcmp(sp, base, e.slen) == 0);
            if (in && e.slen > sl) { sl = e.slen; so = e.soff; any = 1; }
        }
        if (!any) break;
        char scope[8400];
        snprintf(scope, sizeof scope, "%.*s", (int)sl, data(h->imtext) + so);
        int has = 0;
        if (sh_imap_match(h, scope, sl, norm, nn, special, out, cap, &has)) return has;
        tried = sl;
    }
    int has = 0;
    if (sh_imap_match(h, "", 0, norm, nn, special, out, cap, &has)) return has;
    if (url_like) { snprintf(out, cap, "%s", as_url); return 1; }
    return 0;
}

/* what a module's failed fetch throws (Chromium's TypeError, which import() rejects
   with): for a module script, no error of its own, only its console lines and its
   element's error event */
#define SH_MOD_FAILED "Failed to fetch dynamically imported module: "

/* a URL whose fetch for a module failed before (reported then) */
static int sh_mod_failed_before(struct js_host *h, const char *url) {
    size_t un = strlen(url), i = 0;
    while (i < len(h->modfail)) {
        size_t e = i;
        while (e < len(h->modfail) && h->modfail[e] != '\n') e++;
        if (e - i == un && memcmp(data(h->modfail) + i, url, un) == 0) return 1;
        i = e + 1;
    }
    return 0;
}

/* a module's source fetched as HTML's fetch a single module script has it (8.1.5.3), with
   Chromium's console lines for each refusal, once a URL: url's response, the loader's
   record res when there is one, else fetched now in CORS mode (another origin's server must
   let the page have it, src/net/cors.c), with the cookies cred says, its referrer the URL of
   the module that imports it (empty: the document's). Refused too: an HTTP error, a response
   whose MIME type is no JavaScript's. Its text and the URL it came from: 1, or 0 */
static int sh_mod_get(js_vm *vm, const char *url, uint32_t res, const char *referrer, net_credentials cred, vector<char> *body, vector<char> *final) {
    struct js_host *h = vm->host;
    if (sh_mod_failed_before(h, url)) return 0;
    if (!res) {
        net_ask ask;
        memset(&ask, 0, sizeof ask);
        ask.mode = NET_MODE_CORS;
        ask.credentials = cred;
        ask.flags = ASK_ORIGIN;
        net_resource_h r = net_fetch_as(h->nt, url, strlen(url), NET_KIND_SCRIPT, &ask, "GET", "", 0, "", 0, h->page, referrer);
        res = r.index;
    }
    int ok = h->nt->resource[res].outcome == NET_OUTCOME_OK;
    if (!ok) script_net_lines(vm, res, "script", NL_BOTH);
    if (ok) {
        /* the MIME type's essence: a JavaScript MIME type, strictly */
        amb_span ty = h->nt->resource[res].type;
        char t[200];
        size_t tn = 0;
        const char *tp = text_ptr(h->nt, ty);
        for (size_t k = 0; k < ty.len && tp[k] != ';' && tn + 1 < sizeof t; k++)
            if (!sh_ws(tp[k])) t[tn++] = (char)(tp[k] >= 'A' && tp[k] <= 'Z' ? tp[k] + 32 : tp[k]);
        t[tn] = 0;
        static const char *const js[] = { "text/javascript", "application/javascript", "text/ecmascript", "application/ecmascript",
                                           "application/x-javascript", "text/x-javascript", "text/jscript", "text/livescript",
                                           "application/x-ecmascript", "text/x-ecmascript", "text/javascript1.0", "text/javascript1.1",
                                           "text/javascript1.2", "text/javascript1.3", "text/javascript1.4", "text/javascript1.5" };
        int is_js = 0;
        for (size_t k = 0; k < sizeof js / sizeof js[0]; k++) if (strcmp(t, js[k]) == 0) is_js = 1;
        if (!is_js) {
            char msg[600];
            snprintf(msg, sizeof msg, "Failed to load module script: Expected a JavaScript-or-Wasm module script but the server responded with a MIME type of \"%s\". Strict MIME type checking is enforced for module scripts per HTML spec.", t);
            script_console_error(vm, msg, strlen(msg));
            ok = 0;
        }
    }
    if (!ok) {
        append_range(h->modfail, url, strlen(url));
        push(h->modfail, '\n');
        return 0;
    }
    clear(body);
    amb_span b = h->nt->resource[res].body;
    append_range(body, (const char *)bytes_ptr(h->nt, b), b.len);
    clear(final);
    amb_span f = h->nt->resource[res].final_url;
    append_range(final, text_ptr(h->nt, f), f.len);
    return 1;
}

/* the loader's resource an element asked for (a script's, of the page's parts), 0 for none */
static uint32_t sh_resource_of(const struct js_host *h, uint32_t x) {
    const net_loader *l = h->nt;
    for (uint32_t r = 1; r < l->resource_len; r++)
        if (l->resource[r].live && l->resource[r].kind == NET_KIND_SCRIPT && l->resource[r].elem.index == x) return r;
    return 0;
}

/* a parse-time external module script's own file asked for early, as Chromium's preload
   scanner asks for it: a refusal no network answers (a file:'s, a scheme's that is not
   fetched) has its console lines written now, once a URL; one an answer refuses (another
   origin's, a MIME type's) is told when its graph is fetched, as Chromium tells it when the
   answer comes (measured: an async inline module runs before another origin's refusal) */
static void sh_module_preload(js_vm *vm, uint32_t x) {
    struct js_host *h = vm->host;
    vector<char> url, body, final;
    if (!sh_src_url(vm, x, &url)) return;
    if (strncmp(data(url), "http:", 5) == 0 || strncmp(data(url), "https:", 6) == 0 || strncmp(data(url), "data:", 5) == 0) return;
    sh_mod_get(vm, data(url), sh_resource_of(h, x), "", NET_CREDENTIALS_SAME_ORIGIN, &body, &final);
}

/* the engine's module loader for a page (vm->load_module): the specifier resolved from its
   referrer (a module's URL, a classic script's; 0: the document's base), then fetched; a fetch that failed throws
   SH_MOD_FAILED, a specifier that resolves to nothing Chromium's TypeError */
static int sh_load_module(js_vm *vm, uint32_t spec, uint32_t referrer, uint32_t *url, uint32_t *source) {
    struct js_host *h = vm->host;
    vector<char> sp, rf;
    js_str_to_utf8(vm, spec, &sp);
    char base[8400], abs[8400];
    if (referrer) {
        js_str_to_utf8(vm, referrer, &rf);
        snprintf(base, sizeof base, "%.*s", (int)len(rf), data(rf));
    } else sh_base_url(vm, base, sizeof base);
    if (!sh_mod_resolve(vm, data(sp), len(sp), base, abs, sizeof abs)) {
        char msg[9000];
        snprintf(msg, sizeof msg, "Failed to resolve module specifier \"%.*s\". Relative references must start with either \"/\", \"./\", or \"../\".", (int)len(sp), data(sp));
        *source = js_str_utf8(vm, msg, strlen(msg));
        return 0;
    }
    *url = js_str_utf8(vm, abs, strlen(abs));
    if (vm->mod_resolve_only) { *source = js_str_ascii(vm, ""); return 1; }
    /* its referrer the module that imports it; its cookies as its script element has them */
    vector<char> body, final;
    if (!sh_mod_get(vm, abs, 0, referrer ? base : "", h->mod_cred ? NET_CREDENTIALS_INCLUDE : NET_CREDENTIALS_SAME_ORIGIN, &body, &final)) {
        char msg[9000];
        snprintf(msg, sizeof msg, "%s%s", SH_MOD_FAILED, abs);
        *source = js_str_utf8(vm, msg, strlen(msg));
        return 0;
    }
    *url = js_str_utf8(vm, data(final), len(final));
    *source = js_str_utf8(vm, data(body), len(body));
    return 1;
}

/* a module script's graph fetched (HTML 8.1.5.2): an inline one's text a module of the
   document's base URL, an external one's source as the loader got it (res), and what they
   import. Its module's number; 0 when it failed, the error its running reports in err
   (empty when its fetch failed: its console lines written, its error event to come) */
static uint32_t sh_module_fetch(js_vm *vm, uint32_t x, uint32_t res, vector<char> *err) {
    struct js_host *h = vm->host;
    clear(err);
    uint32_t sa = sh_attr_z(h->d, x, "src"), m = 0;
    /* what the graph is asked for with: the element's credentials mode (crossorigin's), its
       modules' too */
    net_ask ask;
    net_ask_of(h->d, x, &ask);
    h->mod_cred = ask.credentials == NET_CREDENTIALS_INCLUDE;
    if (sa) {
        vector<char> url, body, final;
        if (res) {
            append_range(url, text_ptr(h->nt, h->nt->resource[res].url), h->nt->resource[res].url.len);
            push(url, 0);
        } else if (!sh_src_url(vm, x, &url)) return 0;
        if (!sh_mod_get(vm, data(url), res, "", ask.credentials, &body, &final)) { h->mod_cred = 0; return 0; }
        m = js_module_fetch(vm, js_str_utf8(vm, data(final), len(final)), data(body), len(body), 0);
    } else {
        vector<char> src;
        sh_text_of(h->d, x, &src);
        char base[8400];
        sh_base_url(vm, base, sizeof base);
        m = js_module_fetch(vm, js_str_utf8(vm, base, strlen(base)), data(src), len(src), 1);
    }
    h->mod_cred = 0;
    if (m) return m;
    jv e = vm->exception;
    vm->throwing = 0;
    vm->exception = JV_UNDEF;
    js_error_text(vm, e, err);
    if (!len(*err)) append_range(err, "Error", 5);
    /* a fetch that failed: its console lines written, no error of the script's */
    size_t fl = strlen("TypeError: ") + strlen(SH_MOD_FAILED);
    if (len(*err) >= fl && memcmp(data(*err), "TypeError: ", 11) == 0 && memcmp(data(*err) + 11, SH_MOD_FAILED, fl - 11) == 0) clear(err);
    return 0;
}

/* a module script run (HTML's run a module script): its record; the error its fetch left
   reported as uncaught, a failed fetch's error event fired; else its module evaluated,
   document.currentScript null meanwhile, and its evaluation's rejection reported as an
   uncaught error of its own (as Chromium reports a module's, not a promise's) */
static void sh_module_run(js_vm *vm, uint32_t x, uint32_t res, uint32_t m, const char *err, size_t en, script_insertion how) {
    struct js_host *h = vm->host;
    uint32_t sa = sh_attr_z(h->d, x, "src");
    vector<char> url;
    if (sa && res) append_range(url, text_ptr(h->nt, h->nt->resource[res].url), h->nt->resource[res].url.len);
    else if (sa) append_range(url, text_ptr(h->d, h->d->attr[sa].value), h->d->attr[sa].value.len);
    uint32_t run = sh_run_new(vm, x, sa ? SCRIPT_SOURCE_EXTERNAL : SCRIPT_SOURCE_INLINE, data(url), len(url));
    h->rt->run[run].insert = how;
    if (!m && !en) {
        h->rt->run[run].outcome = SCRIPT_OUTCOME_NOT_FETCHED;
        sh_fire(vm, x, "error", 0);
        return;
    }
    if (!m) {
        h->rt->run[run].outcome = en >= 12 && memcmp(err, "SyntaxError:", 12) == 0 ? SCRIPT_OUTCOME_SYNTAX_ERROR : SCRIPT_OUTCOME_THREW;
        sh_error_rec(vm, run, SCRIPT_PHASE_SCRIPT, err, en);
        return;
    }
    uint32_t saved_run = vm->cur_run, saved_phase = h->phase, saved_cur = h->cur_script;
    vm->cur_run = run;
    h->phase = SCRIPT_PHASE_SCRIPT;
    h->cur_script = 0;
    h->nscripts++;
    uint32_t cap = js_module_eval(vm, m);
    if (!cap) {
        h->rt->run[run].outcome = SCRIPT_OUTCOME_THREW;
        sh_uncaught(vm, run, SCRIPT_PHASE_SCRIPT);
    } else {
        vm->objs[cap].c |= JPF_HANDLED;
        sh_checkpoint(vm);
        if (vm->objs[cap].a == JP_REJECTED) {
            vector<char> t;
            js_error_text(vm, vm->objs[cap].x, &t);
            h->rt->run[run].outcome = SCRIPT_OUTCOME_THREW;
            sh_error_rec(vm, run, SCRIPT_PHASE_SCRIPT, data(t), len(t));
        }
    }
    vm->cur_run = saved_run;
    h->phase = saved_phase;
    h->cur_script = saved_cur;
}

/* import()'s tasks due now, run as the parse ends (before the deferred scripts), as a
   module a parse-time script asked for comes while the parse goes on */
static void sh_module_tasks(js_vm *vm) {
    for (;;) {
        int64_t best = -1;
        for (size_t i = 0; i < len(vm->timers); i++) {
            js_timer t = vm->timers[i];
            if (!t.live || t.rec != JS_TIMER_MODULE || t.due > vm->now) continue;
            if (best < 0 || t.seq < vm->timers[(size_t)best].seq) best = (int64_t)i;
        }
        if (best < 0) return;
        js_timer t = vm->timers[(size_t)best];
        vm->timers[(size_t)best].live = 0;
        vm->timers[(size_t)best].fired++;
        vector<jv> av;
        uint32_t saved = vm->cur_run;
        vm->cur_run = t.run;
        vm->host->phase = SCRIPT_PHASE_TIMER;
        js_call(vm, t.fn, JV_UNDEF, data(av), 0);
        vm->cur_run = saved;
        if (vm->throwing == 2) return;
        if (vm->throwing) sh_uncaught(vm, t.run, SCRIPT_PHASE_TIMER);
        sh_checkpoint(vm);
        if (vm->throwing == 2) return;
    }
}

/* a script's source run, its record's outcome and its errors set */
static void sh_run_source(js_vm *vm, uint32_t run, const char *src, size_t n) {
    struct js_host *h = vm->host;
    vm->cur_run = run;
    h->phase = SCRIPT_PHASE_SCRIPT;
    h->nscripts++;
    int rc = js_eval(vm, src, n, "page", h->nscripts);
    script_outcome oc = rc == 0 ? SCRIPT_OUTCOME_RAN : rc == -1 ? SCRIPT_OUTCOME_SYNTAX_ERROR : rc == -3 ? SCRIPT_OUTCOME_STOPPED : SCRIPT_OUTCOME_THREW;
    h->rt->run[run].outcome = oc;
    if (rc == -1 || rc == -2) {
        vector<char> msg;   /* the message copied first: sh_error_rec may write to vm->out */
        append_range(msg, data(vm->out), len(vm->out));
        sh_error_rec(vm, run, SCRIPT_PHASE_SCRIPT, data(msg), len(msg));
    }
    if (rc != -3) sh_checkpoint(vm);
}

/* ---- scripts prepared, inserted, written (HTML 4.12.1.1, 8.4.3) ----
   A script element runs once: its "already started" flag, kept by index and generation,
   is set when it is prepared. The parse's scripts are the parser's own; another runs when
   a script connects it (inserted), or document.write writes it, with an src or a text:
   an inline one at once, an external one fetched now and run as a host task, which the
   load event waits for, then its load (or error) event. A script made by innerHTML is
   started, so it never runs; a clone keeps its original's flag. */

static int sh_started(const struct js_host *h, uint32_t x) { return x < len(h->started) && h->started[x] == h->d->node[x].gen + 1; }
static void sh_start(struct js_host *h, uint32_t x) {
    if (x >= len(h->started)) resize(h->started, (size_t)h->d->node_len + 64, 0u);
    h->started[x] = h->d->node[x].gen + 1;
}
/* the scripts of x's subtree (x too) started: innerHTML's and insertAdjacentHTML's */
static void sh_start_all(struct js_host *h, uint32_t x) {
    const dom_document *d = h->d;
    if (sh_script_elem(d, x)) sh_start(h, x);
    for (uint32_t c = sh_next_in(d, x, x); c; c = sh_next_in(d, c, x)) if (sh_script_elem(d, c)) sh_start(h, c);
}
/* a clone's scripts started where its original's are: the two subtrees walked in step */
static void sh_start_like(struct js_host *h, uint32_t from, uint32_t to) {
    const dom_document *d = h->d;
    uint32_t a = from, b = to;
    while (a && b) {
        if (sh_script_elem(d, a) && sh_started(h, a)) sh_start(h, b);
        a = sh_next_in(d, a, from);
        b = sh_next_in(d, b, to);
    }
}

/* a script's source run as its element's: its record (how it came, its URL for an
   external one), document.currentScript the element meanwhile, and document.write's
   state of the script that runs this one kept for it */
static uint32_t sh_run_elem(js_vm *vm, uint32_t x, script_insertion how, const char *src, size_t n, const char *url, size_t un) {
    struct js_host *h = vm->host;
    uint32_t run = sh_run_new(vm, x, un ? SCRIPT_SOURCE_EXTERNAL : SCRIPT_SOURCE_INLINE, url, un);
    h->rt->run[run].insert = how;
    uint32_t saved_cur = h->cur_script, saved_run = vm->cur_run, saved_phase = h->phase, saved_script = vm->script, saved_w = h->wscript;
    vector<char> wt;
    vector<uint32_t> wn;
    append_range(wt, data(h->wtext), len(h->wtext));
    append_range(wn, data(h->wnodes), len(h->wnodes));
    h->cur_script = x;
    if (un) h->ext_run++;
    else script_base_keep(vm, h->nscripts + 1, "", 0);
    sh_run_source(vm, run, src, n);
    if (un) h->ext_run--;
    h->cur_script = saved_cur;
    vm->cur_run = saved_run;
    h->phase = saved_phase;
    vm->script = saved_script;
    h->wscript = saved_w;
    clear(h->wtext);
    append_range(h->wtext, data(wt), len(wt));
    clear(h->wnodes);
    append_range(h->wnodes, data(wn), len(wn));
    return run;
}

/* an inserted or written script's fetch: the loader's record of its src, for the page */
static uint32_t sh_fetch_script(js_vm *vm, uint32_t x) {
    struct js_host *h = vm->host;
    vector<char> abs;
    if (!sh_src_url(vm, x, &abs)) return 0;
    net_ask ask;
    net_ask_of(h->d, x, &ask);
    net_resource_h r = net_fetch_as(h->nt, data(abs), len(abs) - 1, NET_KIND_SCRIPT, &ask, "GET", "", 0, "", 0, h->page, "");
    h->nt->resource[r.index].elem = node_handle(h->d, x);
    return r.index;
}
/* what waits to run as a host task: an external classic script, a module script (its graph
   fetched then: one a script inserted, which runs as soon as it can), an external import map's
   error event (its kind, in a sh_pend's spare) */
enum { SH_PEND_CLASSIC, SH_PEND_MODULE, SH_PEND_MAP_ERROR };
static void sh_pend_kind(js_vm *vm, uint32_t x, uint32_t res, script_insertion how, double delay, uint32_t kind) {
    struct js_host *h = vm->host;
    sh_pend p;
    memset(&p, 0, sizeof p);
    p.node = x;
    p.gen = h->d->node[x].gen;
    p.resource = res;
    p.how = how;
    p.spare = kind;
    push(h->pending, p);
    sh_task(vm, delay, SH_TASK_SCRIPT, (uint32_t)len(h->pending) - 1);
}
/* an external script to run as a host task, after delay ms */
static void sh_pend_script(js_vm *vm, uint32_t x, uint32_t res, script_insertion how, double delay) {
    sh_pend_kind(vm, x, res, how, delay, SH_PEND_CLASSIC);
}
/* an external script run from what its fetch got, then its load event (an inserted
   one's); or its error event when the fetch failed. 1 when it ran */
static int sh_run_fetched(js_vm *vm, uint32_t x, uint32_t res, script_insertion how) {
    struct js_host *h = vm->host;
    vector<char> url, src;
    if (res) append_range(url, text_ptr(h->nt, h->nt->resource[res].url), h->nt->resource[res].url.len);
    if (!res || h->nt->resource[res].outcome != NET_OUTCOME_OK) {
        if (!len(url)) {
            uint32_t sa = sh_attr_z(h->d, x, "src");
            if (sa) append_range(url, text_ptr(h->d, h->d->attr[sa].value), h->d->attr[sa].value.len);
        }
        uint32_t run = sh_run_new(vm, x, SCRIPT_SOURCE_EXTERNAL, data(url), len(url));
        h->rt->run[run].outcome = SCRIPT_OUTCOME_NOT_FETCHED;
        h->rt->run[run].insert = how;
        script_net_lines(vm, res, "script", NL_BOTH);
        sh_fire(vm, x, "error", 0);
        return 0;
    }
    append_range(src, bytes_ptr(h->nt, h->nt->resource[res].body), h->nt->resource[res].body.len);
    /* its import()s are resolved against its own URL, that of the answer */
    vector<char> from;
    append_range(from, text_ptr(h->nt, h->nt->resource[res].final_url), h->nt->resource[res].final_url.len);
    script_base_keep(vm, h->nscripts + 1, data(from), len(from));
    sh_run_elem(vm, x, how, data(src), len(src), data(url), len(url));
    sh_fire(vm, x, "load", 0);
    return 1;
}
/* a waiting script's task: it runs, if its element is still the one it was */
static void sh_run_pending(js_vm *vm, uint32_t i) {
    struct js_host *h = vm->host;
    if (i >= len(h->pending) || h->pending[i].done) return;
    h->pending[i].done = 1;
    sh_pend p = h->pending[i];
    if (!h->d->node[p.node].live || h->d->node[p.node].gen != p.gen) return;
    h->phase = SCRIPT_PHASE_SCRIPT;
    if (p.spare == SH_PEND_MAP_ERROR) { sh_fire(vm, p.node, "error", 0); return; }
    if (p.spare == SH_PEND_MODULE) {
        /* its graph fetched, then run; an external one's load event after it ran (its evaluation's
           error, if any, its own), its error event when the fetch failed (sh_module_run's) */
        vector<char> err;
        uint32_t m = sh_module_fetch(vm, p.node, p.resource, &err);
        vm->throwing = 0;
        sh_module_run(vm, p.node, p.resource, m, data(err), len(err), (script_insertion)p.how);
        vm->throwing = 0;
        if (m && sh_attr_z(h->d, p.node, "src") && h->d->node[p.node].live) sh_fire(vm, p.node, "load", 0);
        return;
    }
    sh_run_fetched(vm, p.node, p.resource, (script_insertion)p.how);
}
/* the waiting scripts run, in their order, before the load event: it waits for them */
static void sh_run_pending_all(js_vm *vm) {
    for (int guard = 0; guard < 100000 && vm->throwing != 2; guard++) {
        if (guard) sh_between(vm);
        int64_t best = -1;
        for (size_t i = 0; i < len(vm->timers); i++) {
            js_timer t = vm->timers[i];
            if (!t.live || t.rec != SH_TASK_REC || jv_dbl(js_array_get(vm, t.args, 0)) != SH_TASK_SCRIPT) continue;
            if (best < 0 || t.due < vm->timers[(size_t)best].due || (t.due == vm->timers[(size_t)best].due && t.seq < vm->timers[(size_t)best].seq)) best = (int64_t)i;
        }
        if (best < 0) return;
        js_timer t = vm->timers[(size_t)best];
        vm->timers[(size_t)best].live = 0;
        if (t.due > vm->now) vm->now = t.due;
        uint32_t saved = vm->cur_run;
        vm->cur_run = t.run;
        sh_run_pending(vm, (uint32_t)jv_dbl(js_array_get(vm, t.args, 1)));
        vm->cur_run = saved;
        vm->throwing = 0;
        sh_checkpoint(vm);
    }
}

/* a script element prepared, as a script's insertion or document.write's connects it:
   one not started, connected, with an src or a text, of a classic script's type, is
   started; its text runs now, or its src is fetched and run as a host task */
static void sh_prepare(js_vm *vm, uint32_t x, script_insertion how) {
    struct js_host *h = vm->host;
    dom_document *d = h->d;
    if (!sh_script_elem(d, x) || sh_started(h, x) || !sh_connected(d, x)) return;
    uint32_t sa = sh_attr_z(d, x, "src");
    vector<char> src;
    if (!sa) {
        sh_text_of(d, x, &src);
        if (!len(src)) return;
    }
    int kind = sh_script_kind(d, x);
    if (kind == 2 || kind == 3) {
        /* a module script a script inserted: run as soon as its graph is fetched, in a task of
           its own (async, as HTML's non-parser-inserted module scripts are); an import map: an
           inline one's map merged now (the first map's mappings kept, Chromium 153's), an
           external one's error event queued */
        sh_start(h, x);
        uint32_t r = 0;
        if (kind == 3) {
            r = sh_run_new(vm, x, sa ? SCRIPT_SOURCE_EXTERNAL : SCRIPT_SOURCE_INLINE, "", 0);
            h->rt->run[r].insert = how;
            if (sa || !sh_importmap(vm, x)) h->rt->run[r].outcome = SCRIPT_OUTCOME_SYNTAX_ERROR;
            if (sa) sh_pend_kind(vm, x, 0, how, 1, SH_PEND_MAP_ERROR);
            return;
        }
        sh_pend_kind(vm, x, 0, how, 1, SH_PEND_MODULE);
        return;
    }
    if (!sh_script_type_ok(d, x)) return;
    sh_start(h, x);
    if (sa) {
        uint32_t res = sh_fetch_script(vm, x);
        /* a written script waits for its writer to end; an inserted one is async */
        if (how == SCRIPT_INSERTION_WRITTEN && h->parsing) { push(h->wpend, x); push(h->wpend, res); }
        else sh_pend_script(vm, x, res, how, 1);
        return;
    }
    sh_run_elem(vm, x, how, data(src), len(src), "", 0);
}
/* the scripts of a subtree a script connected, prepared in tree order */
static void sh_inserted(js_vm *vm, uint32_t x) {
    dom_document *d = vm->host->d;
    if (!sh_connected(d, x)) return;
    vector<uint32_t> xs;
    if (sh_script_elem(d, x)) push(xs, x);
    for (uint32_t c = sh_next_in(d, x, x); c; c = sh_next_in(d, c, x)) if (sh_script_elem(d, c)) push(xs, c);
    for (size_t i = 0; i < len(xs); i++) if (d->node[xs[i]].live) sh_prepare(vm, xs[i], SCRIPT_INSERTION_INSERTED);
}
/* a node inserted by a script, and the scripts it connected prepared; a script element
   given a child prepared too */
static dom_status sh_insert_vm(js_vm *vm, uint32_t parent, uint32_t child, uint32_t before) {
    dom_document *d = vm->host->d;
    dom_status st = sh_insert(d, parent, child, before);
    if (st != DOM_OK) return st;
    /* its checked radio buttons take their groups (src/html/forms.c), in a document with inputs */
    if (sh_inputs(vm->host)) form_inserted(d, child);
    sh_inserted(vm, child);
    if (sh_script_elem(d, parent)) sh_prepare(vm, parent, SCRIPT_INSERTION_INSERTED);
    return st;
}

/* ---- document.write (HTML 8.4.3) ----
   While a script of the parse runs, its writes are parsed at its place: the text it has
   written so far is parsed again as a fragment of the script's parent and put after the
   script, in place of the nodes its earlier writes made (so a tag one write opens another
   may close), the scripts that already ran among them still started; a written inline
   script runs at once, a written external one after its writer ends. Once the parse is
   over, a write opens a new document: the old one's nodes and listeners gone, the text
   parsed as a whole document in their place. An external script's write when there is
   no parse to write into is ignored, as Chromium has it, with its warning. What is
   simplified: a node an earlier write made is a new node after the next write. */

/* the started scripts among the nodes of a list's subtrees, counted */
static uint32_t sh_count_started(const struct js_host *h, const vector<uint32_t> *ns) {
    const dom_document *d = h->d;
    uint32_t k = 0;
    for (size_t i = 0; i < len(*ns); i++) {
        uint32_t x = (*ns)[i];
        if (!d->node[x].live) continue;
        if (sh_script_elem(d, x) && sh_started(h, x)) k++;
        for (uint32_t c = sh_next_in(d, x, x); c; c = sh_next_in(d, c, x)) if (sh_script_elem(d, c) && sh_started(h, c)) k++;
    }
    return k;
}
/* the first k scripts of the written nodes started; the rest prepared, in tree order */
static void sh_written_scripts(js_vm *vm, uint32_t k) {
    struct js_host *h = vm->host;
    const dom_document *d = h->d;
    vector<uint32_t> xs;
    for (size_t i = 0; i < len(h->wnodes); i++) {
        uint32_t x = h->wnodes[i];
        if (sh_script_elem(d, x)) push(xs, x);
        for (uint32_t c = sh_next_in(d, x, x); c; c = sh_next_in(d, c, x)) if (sh_script_elem(d, c)) push(xs, c);
    }
    for (size_t i = 0; i < len(xs) && i < k; i++) sh_start(h, xs[i]);
    for (size_t i = k; i < len(xs); i++) if (d->node[xs[i]].live) sh_prepare(vm, xs[i], SCRIPT_INSERTION_WRITTEN);
}
/* the children of a parsed document f's node p, copied into the page under parent
   before before (0: at the end), each kept among the written nodes */
static void sh_written_copy(js_vm *vm, const dom_document *f, uint32_t p, uint32_t parent, uint32_t before) {
    struct js_host *h = vm->host;
    dom_document *d = h->d;
    for (uint32_t c = f->node[p].first_child; c; c = f->node[c].next_sibling) {
        uint32_t y = sh_import(d, f, c, 1);
        if (!y) continue;
        if (before) dom_insert_before(d, node_handle(d, parent), node_handle(d, y), node_handle(d, before));
        else dom_append_child(d, node_handle(d, parent), node_handle(d, y));
        if (sh_inputs(h)) form_inserted(d, y);
        push(h->wnodes, y);
    }
}
/* the text written so far parsed in the place of what the earlier writes made */
static void sh_write_here(js_vm *vm, uint32_t script) {
    struct js_host *h = vm->host;
    dom_document *d = h->d;
    uint32_t k = sh_count_started(h, &h->wnodes);
    for (size_t i = 0; i < len(h->wnodes); i++) if (d->node[h->wnodes[i]].live) sh_detach(d, h->wnodes[i]);
    clear(h->wnodes);
    dom_document f;
    html_parser hp;
    dom_init(&f, 2);
    html_init(&hp, 2);
    if (h->opened) {
        /* a document opened anew: its mode the written DOCTYPE's */
        html_parse(&hp, &f, data(h->wtext), len(h->wtext));
        dom_set_mode(d, f.node[1].mode);
        sh_written_copy(vm, &f, 1, 1, 0);
    } else {
        /* the fragment in the document's mode */
        dom_set_mode(&f, d->node[1].mode);
        /* the fragment's context: the script's parent, by its name in its namespace */
        uint32_t parent = d->node[script].parent;
        vector<char> ctx;
        if (sh_is_elem(d, parent)) {
            if (d->node[parent].ns == DOM_NAMESPACE_SVG) append_range(ctx, "svg ", 4);
            if (d->node[parent].ns == DOM_NAMESPACE_MATHML) append_range(ctx, "math ", 5);
            append_range(ctx, names_ptr(d, d->node[parent].name), names_len(d, d->node[parent].name));
        } else append_range(ctx, "body", 4);
        html_parse_fragment(&hp, &f, data(ctx), len(ctx), data(h->wtext), len(h->wtext));
        sh_written_copy(vm, &f, 1, parent, d->node[script].next_sibling);
    }
    sh_written_scripts(vm, k);
}
/* document.open (HTML 8.4.1): the document's nodes out, its and the window's listeners gone */
static void sh_open(js_vm *vm) {
    struct js_host *h = vm->host;
    dom_document *d = h->d;
    sh_empty(d, 1);
    for (size_t i = 0; i < len(vm->listeners); i++) {
        js_listener l = vm->listeners[i];
        if (l.live && (l.target == JS_WINDOW || !(l.target & SH_OBJECT_TARGET))) sh_listener_gone(vm, i);
    }
    h->opened = 1;
    h->ready = 1;
    clear(h->wtext);
    clear(h->wnodes);
    h->wscript = 1;
}
/* document.write and writeln: the arguments' text, written as the moment has it */
static jv sh_write(js_vm *vm, uint32_t args, uint32_t argc, int line) {
    struct js_host *h = vm->host;
    vector<char> text, t;
    for (uint32_t i = 0; i < argc; i++) {
        if (!sh_utf8(vm, js_arg(vm, args, argc, i), &t)) return JV_HOLE;
        append_range(text, data(t), len(t));
    }
    if (line) push(text, '\n');
    script_write_when when = SCRIPT_WRITE_WHEN_AFTER_LOAD;
    uint32_t cur = h->cur_script;
    if (h->parsing && cur && !h->opened) when = SCRIPT_WRITE_WHEN_PARSING;
    else if (h->ext_run && !h->opened) when = SCRIPT_WRITE_WHEN_IGNORED;
    script_write_h w = write_new(h->rt);
    h->rt->write[w.index].run = vm->cur_run;
    h->rt->write[w.index].when = when;
    h->rt->write[w.index].bytes = (uint32_t)len(text);
    if (when == SCRIPT_WRITE_WHEN_IGNORED) {
        static const char msg[] = "Failed to execute 'write' on 'Document': It isn't possible to write into a document from an asynchronously-loaded external script unless it is explicitly opened.";
        js_console(vm, 2, js_str_utf8(vm, msg, sizeof msg - 1));
        return JV_UNDEF;
    }
    if (when == SCRIPT_WRITE_WHEN_AFTER_LOAD && !h->opened) sh_open(vm);
    if (when == SCRIPT_WRITE_WHEN_PARSING && h->wscript != cur) { h->wscript = cur; clear(h->wtext); clear(h->wnodes); }
    append_range(h->wtext, data(text), len(text));
    sh_write_here(vm, cur);
    return JV_UNDEF;
}
/* the external scripts the parse's script wrote, run after it, in their order */
static void sh_run_written(js_vm *vm) {
    struct js_host *h = vm->host;
    while (len(h->wpend) >= 2 && vm->throwing != 2) {
        uint32_t x = h->wpend[0], res = h->wpend[1];
        vector<uint32_t> rest;
        for (size_t i = 2; i < len(h->wpend); i++) push(rest, h->wpend[i]);
        clear(h->wpend);
        append_range(h->wpend, data(rest), len(rest));
        if (!h->d->node[x].live) continue;
        h->cur_script = x;
        sh_run_fetched(vm, x, res, SCRIPT_INSERTION_WRITTEN);
        h->cur_script = 0;
        vm->throwing = 0;
    }
}

/* the on* attributes of the page's elements: each a handler compiled as a function of
   event, a listener and a run of source attribute */
static void sh_attr_handlers(js_vm *vm) {
    struct js_host *h = vm->host;
    dom_document *d = h->d;
    for (uint32_t x = 1; x < d->node_len; x++) {
        if (!d->node[x].live || d->node[x].kind != DOM_NODE_KIND_ELEMENT) continue;
        int body_ = sh_named(d, x, "body") || sh_named(d, x, "frameset");
        for (uint32_t at = d->node[x].first_attr; at; at = d->attr[at].next) {
            uint32_t na = d->attr[at].name;
            size_t nl = names_len(d, na);
            if (nl < 3 || names_ptr(d, na)[0] != 'o' || names_ptr(d, na)[1] != 'n') continue;
            if (!sh_connected(d, x)) break;     /* a template's contents are inert */
            /* a body's onload, onresize, onhashchange ... are the window's */
            uint32_t target = body_ && idl_window_handler(names_ptr(d, na), nl) ? JS_WINDOW : x;
            vector<char> type, body;
            append_range(type, names_ptr(d, na) + 2, nl - 2);
            append_range(body, text_ptr(d, d->attr[at].value), d->attr[at].value.len);
            uint32_t run = sh_run_new(vm, x, SCRIPT_SOURCE_ATTRIBUTE, "", 0);
            uint32_t func = 0;
            vector<char> err;
            h->nscripts++;
            if (!js_compile(vm, data(body), len(body), h->nscripts, 1, &func, &err)) {
                h->rt->run[run].outcome = SCRIPT_OUTCOME_SYNTAX_ERROR;
                sh_error_rec(vm, run, SCRIPT_PHASE_SCRIPT, data(err), len(err));
                continue;
            }
            uint32_t c = js_closure_new(vm, func, 0, JV_UNDEF);
            js_listener l;
            memset(&l, 0, sizeof l);
            l.target = target;
            l.type = js_atom(vm, js_str_utf8(vm, data(type), len(type)));
            l.fn = c;
            l.live = 1;
            l.attr = 1;
            l.run = run;
            vm->cur_run = run;
            l.rec = sh_listener_rec(vm, target, l.type, 0);
            vm->cur_run = 0;
            push(vm->listeners, l);
        }
    }
}

static int sh_has_scripts(const dom_document *d) {
    for (uint32_t x = 1; x < d->node_len; x++) {
        if (!d->node[x].live || d->node[x].kind != DOM_NODE_KIND_ELEMENT) continue;
        if (names_is(d, d->node[x].name, "script", 6)) return 1;
        for (uint32_t at = d->node[x].first_attr; at; at = d->attr[at].next) {
            uint32_t na = d->attr[at].name;
            if (names_len(d, na) > 2 && names_ptr(d, na)[0] == 'o' && names_ptr(d, na)[1] == 'n') return 1;
        }
    }
    return 0;
}

uint32_t script_run_page(js_vm *vm, double horizon) {
    uint32_t ran = script_run_parse(vm);
    script_run_load(vm, horizon);
    return ran;
}

/* the parse's part of the page's run: its scripts, the deferred ones, DOMContentLoaded, the
   async ones; a page without scripts makes no VM (a frame's parent may make it later) */
/* the sheets of the parse's links that did not come, as the console tells of them where the parser
   met them: links holds each link and how many scripts stand before it; those before the script i
   told, from the place *at */
static uint32_t sh_sheet_failed(const struct js_host *h, uint32_t x) {
    const net_loader *l = h->nt;
    for (uint32_t r = 1; r < l->resource_len; r++) {
        if (!l->resource[r].live || l->resource[r].elem.index != x || l->resource[r].kind != NET_KIND_STYLESHEET) continue;
        return l->resource[r].outcome != NET_OUTCOME_OK ? r : 0;
    }
    return 0;
}
static void sh_sheets_tell(js_vm *vm, const vector<uint32_t> *links, size_t *at, uint32_t i) {
    for (; *at + 1 < len(*links) && (*links)[*at + 1] <= i; *at += 2) {
        uint32_t r = sh_sheet_failed(vm->host, (*links)[*at]);
        if (r) script_net_lines(vm, r, "CSS stylesheet", NL_BOTH);
    }
}
uint32_t script_run_parse(js_vm *vm) {
    struct js_host *h = vm->host;
    dom_document *d = h->d;
    if (!sh_has_scripts(d)) return 0;
    sh_ready(vm);
    sh_attr_handlers(vm);
    /* the scripts there were when the parse ended, in document order: the parser's own,
       started before any runs, so a script that moves a later one does not run it */
    /* deferred: each deferred script and its resource, and whether it is a module (dmod);
       amods: the async module scripts and their resources */
    vector<uint32_t> xs, deferred, dmod, amods, links;
    size_t told = 0;
    for (uint32_t x = sh_next_in(d, 1, 1); x; x = sh_next_in(d, x, 1)) {
        if (sh_script_elem(d, x)) { push(xs, x); sh_start(h, x); }
        else if (sh_named(d, x, "link")) { push(links, x); push(links, (uint32_t)len(xs)); }
        else if (sh_named(d, x, "base")) script_base_begin(vm, x, (uint32_t)len(xs));
    }
    uint32_t ran = 0;
    h->parsing = 1;
    for (size_t i = 0; i < len(xs) && vm->throwing != 2; i++) {
        uint32_t x = xs[i];
        script_base_reach(vm, (uint32_t)i);
        if (!d->node[x].live) continue;
        uint32_t sa = sh_attr_z(d, x, "src");
        int kind = sh_script_kind(d, x);
        if (kind == 0) {
            uint32_t r = sh_run_new(vm, x, sa ? SCRIPT_SOURCE_EXTERNAL : SCRIPT_SOURCE_INLINE, "", 0);
            h->rt->run[r].outcome = SCRIPT_OUTCOME_NOT_RUN;
            continue;
        }
        /* the loader's fetch of it: the resource this element asked for */
        uint32_t res = sa ? sh_resource_of(h, x) : 0;
        if (kind == 3) {
            /* an import map, read now: an external one is not read, its error event queued
               (Chromium 153 writes no console line for it: measured) */
            uint32_t r = sh_run_new(vm, x, sa ? SCRIPT_SOURCE_EXTERNAL : SCRIPT_SOURCE_INLINE, "", 0);
            h->rt->run[r].insert = SCRIPT_INSERTION_PARSED;
            if (sa || !sh_importmap(vm, x)) h->rt->run[r].outcome = SCRIPT_OUTCOME_SYNTAX_ERROR;
            if (sa) sh_pend_kind(vm, x, 0, SCRIPT_INSERTION_PARSED, 1, SH_PEND_MAP_ERROR);
            continue;
        }
        if (kind == 2) {
            /* a module script: run once its graph is fetched, after the parse (deferred, in
               order with the deferred scripts), or async as soon as it is */
            if (sh_attr_z(d, x, "async")) { push(amods, x); push(amods, res); }
            else { push(deferred, x); push(deferred, res); push(dmod, 1); }
            continue;
        }
        if (sa) {
            /* async: when it comes, before load; defer: after the parse, in order; else now */
            if (sh_attr_z(d, x, "async")) { sh_pend_script(vm, x, res, SCRIPT_INSERTION_PARSED, 1); continue; }
            if (sh_attr_z(d, x, "defer")) { push(deferred, x); push(deferred, res); push(dmod, 0); continue; }
            sh_sheets_tell(vm, &links, &told, (uint32_t)i);
            h->cur_script = x;
            sh_run_fetched(vm, x, res, SCRIPT_INSERTION_PARSED);
        } else {
            sh_sheets_tell(vm, &links, &told, (uint32_t)i);
            vector<char> src;
            sh_text_of(d, x, &src);
            sh_run_elem(vm, x, SCRIPT_INSERTION_PARSED, data(src), len(src), "", 0);
        }
        h->cur_script = 0;
        vm->throwing = 0;
        sh_run_written(vm);
        script_base_moved(vm, x);
        ran++;
        sh_between(vm);
    }
    script_base_reach(vm, (uint32_t)len(xs));
    h->parsing = 0;
    vm->throwing = 0;
    sh_sheets_tell(vm, &links, &told, (uint32_t)len(xs));
    /* the parse's external module scripts' own files first, in document order, as Chromium's
       preload scanner asks for them before the parser reaches an inline module's imports (so
       a refused one's console lines come first: measured over file:) */
    for (size_t i = 0; i < len(xs); i++)
        if (d->node[xs[i]].live && sh_script_kind(d, xs[i]) == 2 && sh_attr_z(d, xs[i], "src")) sh_module_preload(vm, xs[i]);
    /* the modules as the parse ends: import()'s tasks due, the async module scripts (each
       run as its graph comes), then the deferred module scripts' graphs fetched, in order */
    sh_module_tasks(vm);
    vm->throwing = 0;
    for (size_t i = 0; i + 1 < len(amods) && vm->throwing != 2; i += 2) {
        if (!d->node[amods[i]].live) continue;
        vector<char> err;
        uint32_t m = sh_module_fetch(vm, amods[i], amods[i + 1], &err);
        sh_module_run(vm, amods[i], amods[i + 1], m, data(err), len(err), SCRIPT_INSERTION_PARSED);
        vm->throwing = 0;
        ran++;
        sh_between(vm);
    }
    vector<uint32_t> dm, deoff, delen;
    vector<char> derr;
    for (size_t i = 0, k = 0; i + 1 < len(deferred); i += 2, k++) {
        uint32_t mn = 0;
        size_t eo = len(derr);
        if (dmod[k] && d->node[deferred[i]].live && vm->throwing != 2) {
            vector<char> err;
            mn = sh_module_fetch(vm, deferred[i], deferred[i + 1], &err);
            append_range(derr, data(err), len(err));
            vm->throwing = 0;
        }
        push(dm, mn);
        push(deoff, (uint32_t)eo);
        push(delen, (uint32_t)(len(derr) - eo));
    }
    /* the parse over (interactive): the deferred scripts (the module scripts among them, in
       order), then DOMContentLoaded at the document; the waiting scripts, then the
       document complete and load at the window */
    h->ready = 2;
    for (size_t i = 0, k = 0; i + 1 < len(deferred) && vm->throwing != 2; i += 2, k++) {
        if (!d->node[deferred[i]].live) continue;
        if (dmod[k]) {
            /* (a module's number outlives a collection: the engine keeps every module) */
            sh_module_run(vm, deferred[i], deferred[i + 1], dm[k], data(derr) + deoff[k], delen[k], SCRIPT_INSERTION_PARSED);
            vm->throwing = 0;
            ran++;
            sh_between(vm);
            continue;
        }
        h->cur_script = deferred[i];
        sh_run_fetched(vm, deferred[i], deferred[i + 1], SCRIPT_INSERTION_PARSED);
        h->cur_script = 0;
        vm->throwing = 0;
        ran++;
        sh_between(vm);
    }
    h->phase = SCRIPT_PHASE_EVENT;
    sh_fire(vm, 1, "DOMContentLoaded", EV_BUBBLES);
    vm->throwing = 0;
    sh_between(vm);
    sh_run_pending_all(vm);
    /* the sheets the parse's scripts changed, as the page's next cascade sees them; the base, as its frames do */
    script_cssom_sync(h);
    script_base_sync(vm);
    return ran;
}

/* the load's part: the document complete, load at the window, then the timers as far as
   horizon (those due now for 0; none for a horizon below 0: a page with frames runs its
   frames' timers with its own, script_frames_run). Nothing for a VM never made (a page
   without scripts, whose window none read) */
void script_run_load(js_vm *vm, double horizon) {
    struct js_host *h = vm->host;
    if (!h->ready) return;
    h->phase = SCRIPT_PHASE_EVENT;
    h->ready = 3;
    sh_fire(vm, JS_WINDOW, "load", 0);
    vm->throwing = 0;
    if (horizon >= 0) js_run_timers(vm, vm->now + horizon, 100000);
    vm->throwing = 0;
    sh_timers_seen(vm);
}

/* load at the iframe x of the VM's document: its frame's document loaded */
void script_frame_loaded(js_vm *vm, uint32_t x) {
    struct js_host *h = vm->host;
    if (!h->ready || !sh_named(h->d, x, "iframe")) return;
    uint32_t ph = h->phase;
    h->phase = SCRIPT_PHASE_EVENT;
    sh_fire(vm, x, "load", 0);
    h->phase = ph;
    vm->throwing = 0;
    sh_checkpoint(vm);
    vm->throwing = 0;
}

/* each timer recorded as the page comes to rest (script_frames_run's, for each frame) */
void script_timers_record(js_vm *vm) {
    if (vm->host && vm->host->ready) sh_timers_seen(vm);
}

uint32_t script_console_order(const js_vm *vm, uint32_t c) {
    const struct js_host *h = vm->host;
    if (!h || c >= len(h->cseq)) return 0;
    return h->cseq[c];
}

int script_click(js_vm *vm, uint32_t x, double horizon) { return script_action(vm, SCRIPT_ACT_CLICK, x, "", 0, horizon); }

/* the VM made for a page whose own scripts made none, for a user's action; and the
   timers an action set, run for the horizon and recorded */
void script_ready(js_vm *vm) { if (!vm->host->ready) sh_ready(vm); }
void script_timers_after(js_vm *vm, double horizon) {
    vm->throwing = 0;
    js_run_timers(vm, vm->now + horizon, 100000);
    vm->throwing = 0;
    sh_timers_seen(vm);
}

uint32_t script_select(const dom_document *d, const char *sel, size_t n) {
    for (uint32_t c = sh_next_in(d, 1, 1); c; c = sh_next_in(d, c, 1))
        if (d->node[c].kind == DOM_NODE_KIND_ELEMENT && css_selector_matches(d, c, 0, sel, n)) return c;
    return 0;
}

void script_settle(js_vm *vm) {
    struct js_host *h = vm->host;
    if (!h || !h->ready) return;
    script_base_sync(vm);
    sh_timers_seen(vm);
    for (size_t i = 0; i < len(vm->timers); i++) {
        js_timer t = vm->timers[i];
        if (!t.rec || t.rec >= JS_TIMER_MODULE || !h->rt->timer[t.rec].live) continue;
        h->rt->timer[t.rec].fired = t.fired;
        h->rt->timer[t.rec].state = t.live ? SCRIPT_TIMER_STATE_PENDING : (t.fired && t.interval < 0 ? SCRIPT_TIMER_STATE_FIRED : SCRIPT_TIMER_STATE_CLEARED);
    }
    /* a property handler is a listener as long as its function is there */
    for (size_t i = 0; i < len(vm->listeners); i++) {
        js_listener l = vm->listeners[i];
        if (l.attr != 2 || !l.rec || !h->rt->listener[l.rec].live) continue;
        if (!js_is_callable(vm, sh_handler(vm, l.target, l.type, idl_handler_key(vm, l.type), 0))) listener_free(h->rt, listener_handle(h->rt, l.rec));
    }
    /* localStorage kept in the profile */
    script_storage_save(vm);
    /* the nodes no tree holds: destroyed, their subtrees with them */
    dom_document *d = h->d;
    for (uint32_t x = 2; x < d->node_len; x++) {
        if (!d->node[x].live || d->node[x].parent || d->node[x].kind == DOM_NODE_KIND_DOCUMENT) continue;
        dom_destroy(d, node_handle(d, x));
    }
    /* a listener on a destroyed node listens on nothing: its record goes with it */
    for (uint32_t l = 1; l < h->rt->listener_len; l++) {
        if (!h->rt->listener[l].live || h->rt->listener[l].on != SCRIPT_LISTEN_ON_NODE) continue;
        dom_node_h t = h->rt->listener[l].target;
        if (t.index >= d->node_len || !d->node[t.index].live || d->node[t.index].gen != t.gen) listener_free(h->rt, listener_handle(h->rt, l));
    }
    /* the sheets the scripts changed, as the page's cascade at rest sees them */
    script_cssom_sync(h);
}
