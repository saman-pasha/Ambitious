/* src/script/handlers.c -- event handlers that are text: the elements' on* attributes (HTML 8.1.8.1), as Chromium has them.

   WHICH. An attribute of no namespace whose name is a handler's in Chromium, on an HTML, an SVG or a MathML element. A
   body's and a frameset's of the window's events are the window's handlers, and a few of the outermost svg's.

   WHEN. The parser's attributes become handlers as far as the parser has come when a script runs (script_handlers_parsed),
   so that what a script in the head adds to the window is heard before what the body's attribute does. Those set, changed
   or removed later are read from the DOM's log, each in its turn, before anything asks for a target's listeners
   (script_handlers_sync): a change that nothing asks after costs a look at its record. A handler's place is where its
   attribute was first set; its attribute changed, it keeps it; removed, it gives it up.

   THE FUNCTION is made when the event comes or the property is read, once a text and a name (js_eval_code's cache): named as
   the attribute, its scope the document, the form owner and the element, each as with() has it (none of them for the
   window's). A text that does not compile is an error reported then, and no handler from then on. */
#include <stdio.h>
#include <string.h>
#include <vector.pl>
#include <amb.pl>
amb_interface(dom);
amb_interface(net);
amb_interface(script);
#include "../js/js.h"
#include "../html/forms.h"
#include "host.h"
#include "script.h"
#include "idl.h"

/* Chromium's handler attributes: any element's of HTML, SVG and MathML (its body's own lack ha_window's), and the window's,
   which a body's name; a frameset's name two more and not messageerror */
static const char ha_any[] =
    "abort animationcancel animationend animationiteration animationstart auxclick beforecopy beforecut beforeinput beforepaste beforetoggle"
    " blur cancel canplay canplaythrough change click close command contentvisibilityautostatechange contextlost contextmenu contextrestored"
    " copy cuechange cut dblclick drag dragend dragenter dragleave dragover dragstart drop durationchange emptied ended error focus focusin"
    " focusout formdata gotpointercapture input installresult invalid keydown keypress keyup load loadeddata loadedmetadata loadstart location"
    " lostpointercapture mousedown mouseenter mouseleave mousemove mouseout mouseover mouseup mousewheel paste pause play playing pointercancel"
    " pointerdown pointerenter pointerleave pointermove pointerout pointerover pointerrawupdate pointerup progress promptaction promptdismiss"
    " ratechange reset resize scroll scrollend scrollsnapchange scrollsnapchanging securitypolicyviolation seeked seeking select selectionchange"
    " selectstart slotchange stalled stream submit suspend timeupdate toggle touchcancel touchend touchmove touchstart validationstatuschange"
    " volumechange waiting webkitanimationend webkitanimationiteration webkitanimationstart webkitfullscreenchange webkitfullscreenerror"
    " webkittransitionend wheel";
static const char ha_window[] =
    "afterprint beforeprint beforeunload blur error focus hashchange languagechange load message messageerror offline online pagehide pageshow"
    " popstate resize scroll storage unload";

static int ha_in(const char *list, const char *s, size_t n) {
    for (const char *q = list; *q;) {
        const char *e = q;
        while (*e && *e != ' ') e++;
        if ((size_t)(e - q) == n && memcmp(q, s, n) == 0) return 1;
        q = *e ? e + 1 : e;
    }
    return 0;
}
static int ha_is(const char *s, size_t n, const char *z) { return strlen(z) == n && memcmp(s, z, n) == 0; }

/* the event type a handler's name (on aside) hears: its own, but for four of WebKit's and SVG's three of animations */
static uint32_t ha_heard(js_vm *vm, const char *s, size_t n) {
    static const char *const other[] = { "webkitanimationend", "webkitAnimationEnd", "webkitanimationiteration", "webkitAnimationIteration",
        "webkitanimationstart", "webkitAnimationStart", "webkittransitionend", "webkitTransitionEnd", "begin", "beginEvent", "end", "endEvent",
        "repeat", "repeatEvent" };
    for (size_t i = 0; i < sizeof other / sizeof other[0]; i += 2) if (ha_is(s, n, other[i])) return js_atom_ascii(vm, other[i + 1]);
    return js_atom(vm, js_str_utf8(vm, s, n));
}
/* the handler that attribute at of element x is: its event's type, 0 for none, and its target */
static uint32_t ha_of(js_vm *vm, uint32_t x, uint32_t at, uint32_t *target) {
    const dom_document *d = vm->host->d;
    dom_attr a = d->attr[at];
    size_t n = names_len(d, a.name);
    char s[40];          /* the longest of them has 34 characters */
    if (a.ns != DOM_ATTR_NAMESPACE_NULL || n < 3 || n > sizeof s || names_ptr(d, a.name)[0] != 'o' || names_ptr(d, a.name)[1] != 'n') return 0;
    n -= 2;
    memcpy(s, names_ptr(d, a.name) + 2, n);
    dom_namespace ns = d->node[x].ns;
    *target = x;
    if (ns == DOM_NAMESPACE_HTML) {
        int fs = sh_named(d, x, "frameset");
        if (fs || sh_named(d, x, "body")) {
            if ((ha_in(ha_window, s, n) && !(fs && ha_is(s, n, "messageerror"))) || (fs && ha_in("focusin focusout", s, n))) {
                *target = JS_WINDOW;
                return ha_heard(vm, s, n);
            }
            if (ha_is(s, n, "selectionchange")) return 0;
        } else if ((ha_is(s, n, "search") && sh_named(d, x, "input")) || (ha_is(s, n, "beforeunload") && sh_named(d, x, "iframe"))) return ha_heard(vm, s, n);
    } else if (ns == DOM_NAMESPACE_SVG) {
        uint32_t p = d->node[x].parent;
        if (names_is(d, d->node[x].name, "svg", 3) && !(p && d->node[p].ns == DOM_NAMESPACE_SVG) && ha_in("abort error resize scroll unload", s, n))
            *target = JS_WINDOW;
        else if (ha_in("begin end repeat", s, n) && (names_is(d, d->node[x].name, "set", 3) || (names_len(d, d->node[x].name) >= 7 && memcmp(names_ptr(d, d->node[x].name), "animate", 7) == 0)))
            return ha_heard(vm, s, n);
    } else if (ns != DOM_NAMESPACE_MATHML) return 0;
    return *target == JS_WINDOW || ha_in(ha_any, s, n) ? ha_heard(vm, s, n) : 0;
}

/* in ha_attr: the window's handler, whatever element the attribute is of */
#define HA_WINDOW 0x80000000u

/* whether x is in a template's contents, whose document runs no script */
static int ha_inert(const dom_document *d, uint32_t x) {
    while (d->node[x].parent) x = d->node[x].parent;
    return d->node[x].kind == DOM_NODE_KIND_FRAGMENT && d->node[x].host && !script_shadow_host(d, x);
}

/* ---- the attributes read ---- */

/* attribute at of x, there now: the handler it is, its function to come. It takes its target's handler's place, or the
   last one. Each is a run of the page's and, in the page's tree, a listener of it */
static void ha_put(js_vm *vm, uint32_t x, uint32_t at) {
    struct js_host *h = vm->host;
    uint32_t target = 0, type = ha_of(vm, x, at, &target);
    if (!type) return;
    if (len(h->ha_attr) <= at) resize(h->ha_attr, (size_t)at + 1 + at / 2, 0u);
    h->ha_attr[at] = type | (target == JS_WINDOW ? HA_WINDOW : 0);
    uint32_t run = script_run_attribute(vm, x);
    script_handler_attr(vm, target, type, at, run, sh_connected(h->d, x) && !ha_inert(h->d, x));
}
void script_handlers_parsed(js_vm *vm, uint32_t upto) {
    struct js_host *h = vm->host;
    const dom_document *d = h->d;
    if (!h->ha_end) {
        /* the page's own nodes: from now on the log says what changes */
        h->ha_end = d->node_len;
        h->ha_node = 1;
        h->ha_pos = (uint32_t)d->mutation_len;
    }
    script_handlers_sync(vm);
    uint32_t end = upto && upto < h->ha_end ? upto : h->ha_end;
    for (; h->ha_node < end; h->ha_node++) {
        uint32_t x = h->ha_node;
        if (!d->node[x].live || d->node[x].kind != DOM_NODE_KIND_ELEMENT) continue;
        for (uint32_t at = d->node[x].first_attr; at; at = d->attr[at].next) ha_put(vm, x, at);
    }
}
void script_handlers_sync(js_vm *vm) {
    struct js_host *h = vm->host;
    const dom_document *d = h->d;
    if (h->ha_pos == d->mutation_len || !h->ha_end) return;
    while (h->ha_pos < d->mutation_len) {
        dom_mutation e = d->mutation[h->ha_pos++];
        uint32_t x = e.target, at = e.other;
        if (e.op == DOM_OP_SET_ATTRIBUTE || e.op == DOM_OP_SET_ATTRIBUTE_NS) {
            if (at < d->attr_len && d->attr[at].live && d->attr[at].owner == x && d->node[x].live) ha_put(vm, x, at);
        } else if (e.op == DOM_OP_REMOVE_ATTRIBUTE && at < len(h->ha_attr) && h->ha_attr[at]) {
            uint32_t type = h->ha_attr[at] & ~HA_WINDOW;
            int window = (h->ha_attr[at] & HA_WINDOW) != 0;
            h->ha_attr[at] = 0;
            script_handler_gone(vm, window ? JS_WINDOW : x, type);
        }
    }
}

/* ---- the function ---- */

/* the text of a handler's attribute as the source of its function in its scope, its name left to be written: the function
   that makes it, which compiles once a name and a text */
static void ha_source(const char *name, size_t nn, const char *params, int scopes, const char *body, size_t n, vector<char> *out) {
    char head[400];
    static const char *const with[] = { "", "with(arguments[0])", "with(arguments[0])with(arguments[1])", "with(arguments[0])with(arguments[1])with(arguments[2])" };
    int k = snprintf(head, sizeof head, "/*%.*s*/(function(){%sreturn function%*s(%s) {\n", (int)nn, name, with[scopes], (int)nn + 1, "", params);
    append_range(*out, head, (size_t)k);
    append_range(*out, body, n);
    append_range(*out, "\n}})", 4);
}
/* what does not compile, in the words of what asked for it (Failed to read the 'onclick' property from ...): reported */
static uint32_t ha_failed(js_vm *vm, const char *body, size_t n, uint32_t run) {
    uint32_t func = 0;
    vector<char> err, m;
    vm->throwing = 0;
    vm->exception = JV_UNDEF;
    if (js_compile(vm, body, n, vm->host->ha_script, JS_CC_HANDLER, &func, &err)) append_range(err, "SyntaxError: Unexpected token '}'", 33);
    jv said = js_get(vm, script_syntax_error(vm, data(err), len(err)), A_MESSAGE);
    js_str_to_utf8(vm, jv_idx(said), &m);
    push(m, 0);
    idl_throw_of(vm, vm->syntax_error_proto, data(m));
    script_run_broken(vm, run);
    sh_uncaught(vm, run, SCRIPT_PHASE_SCRIPT);
    return 0;
}
uint32_t script_handler_compile(js_vm *vm, uint32_t target, uint32_t at, uint32_t run) {
    struct js_host *h = vm->host;
    const dom_document *d = h->d;
    uint32_t x = d->attr[at].owner;
    if (ha_inert(d, x)) return 0;
    vector<char> name, body, src;
    append_range(name, names_ptr(d, d->attr[at].name), names_len(d, d->attr[at].name));
    append_range(body, text_ptr(d, d->attr[at].value), d->attr[at].value.len);
    uint32_t nm = js_atom(vm, js_str_utf8(vm, data(name), len(name)));
    /* an empty text: a function of the browser's own that does nothing */
    if (!len(body)) return js_native_new(vm, 0, nm, 0);
    /* the scope: the document, the form it is of, the element; the window's handler has none */
    jv scope[3];
    int n = 0;
    if (target != JS_WINDOW) {
        uint32_t form = script_form_owner(d, x);
        scope[n++] = sh_wrap(vm, 1);
        if (form) scope[n++] = sh_wrap(vm, form);
        scope[n++] = sh_wrap(vm, x);
    }
    int error = target == JS_WINDOW && ha_is(data(name), len(name), "onerror");
    ha_source(data(name), len(name), error ? "event, source, lineno, colno, error" : d->node[x].ns == DOM_NAMESPACE_SVG ? "evt" : "event", n,
              data(body), len(body), &src);
    if (!h->ha_script) h->ha_script = ++h->nscripts;
    uint32_t was = vm->script;
    vm->script = h->ha_script;
    jv maker = js_eval_code(vm, jv_str(js_str_utf8(vm, data(src), len(src))), JS_CC_FUNCTION, 0, JV_UNDEF, 0);
    vm->script = was;
    if (vm->throwing == 2) return 0;
    if (vm->throwing) return ha_failed(vm, data(body), len(body), run);
    /* the function in it, whose text must end where the maker's does: a text that closed it and went on is none */
    uint32_t f = vm->objs[jv_idx(maker)].a, g = f + 1;
    if (g >= len(vm->funcs) || vm->funcs[g].src_off + vm->funcs[g].src_len + 1 != vm->funcs[f].src_off + vm->funcs[f].src_len)
        return ha_failed(vm, data(body), len(body), run);
    vm->funcs[g].name = nm;
    for (size_t i = 0; i < len(name); i++) vm->src[vm->funcs[g].src_off + 9 + i] = name[i];
    jv fn = js_call(vm, maker, JV_UNDEF, scope, (uint32_t)n);
    if (vm->throwing || !jv_is_obj(fn)) {
        if (vm->throwing != 2) vm->throwing = 0;
        return 0;
    }
    return jv_idx(fn);
}
