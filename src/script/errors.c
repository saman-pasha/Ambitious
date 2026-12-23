/* src/script/errors.c -- what nothing catches, told to the page before its console (HTML 8.1.4.6, 8.1.4.7), as Chromium
   tells it.

   AN EXCEPTION is an ErrorEvent at the window as it comes out of the script, the listener or the timer that threw it (its
   handler's onerror gets five arguments: src/script/events.c); one that cancels it keeps it off the console. Its place is
   the first call an error keeps, else where it was thrown (src/js/stack.c: js_error_place); what does not compile has its own.
   One thrown while another is being told is the console's alone. An exception of another origin's script, got without its
   leave, is "Script error." and no more.

   A REJECTION no handler took by the end of the checkpoint is kept (js_rejected) and told in a task of its own as
   unhandledrejection, unless one took it meanwhile; a handler that comes after that is told as rejectionhandled. Those of
   the parser's scripts are told where it stops, for a script of its own file (src/script/script.c: sh_stopped). */
#include <stdio.h>
#include <string.h>
#include <vector.pl>
#include <amb.pl>
amb_interface(dom);
amb_interface(net);
amb_interface(script);
#include "../js/js.h"
#include "../net/url.h"
#include "host.h"
#include "script.h"
#include "idl.h"
#include "idl/eventkinds.h"

void script_errors_roots(js_vm *vm, vector<jv> *out);

/* the text of an exception as its event has it (V8's MessageHandler): of an error its name and its message, each when it is
   a string, without running anything of the page's; of a symbol and a proxy as V8 names them; of another object what its
   toString() gives, "exception" when that throws */
static void er_text(js_vm *vm, jv e, vector<char> *out) {
    uint32_t o = jv_is_obj(e) ? jv_idx(e) : 0, k = o ? vm->objs[o].kind : JK_FREE;
    if (k == JK_ERROR && !idl_is(vm, e, IDL_DOMException)) {
        jv name = js_data_prop(vm, o, A_NAME), m = js_data_prop(vm, o, A_MESSAGE);
        size_t from = len(*out);
        if (jv_is_str(name)) js_str_to_utf8(vm, jv_idx(name), out);
        if (jv_is_str(m) && vm->strs[jv_idx(m)].len) {
            if (len(*out) > from) append_range(*out, ": ", 2);
            js_str_to_utf8(vm, jv_idx(m), out);
        }
    } else if (k == JK_PROXY || jv_is_sym(e)) js_value_text(vm, e, out);
    else {
        uint32_t s = js_to_string(vm, e);
        if (s && !vm->throwing) js_str_to_utf8(vm, s, out);
        else append_range(*out, "exception", 9);
    }
    if (vm->throwing == 1) { vm->throwing = 0; vm->exception = JV_UNDEF; }
}
/* where an exception came from, for the page that is told: a URL ("" for a text that has none), a line and a column from 1
   (0: no script's); muted: another origin's script, got without its leave */
typedef struct er_at { uint32_t line, col; int muted; char url[8400]; } er_at;

/* two URLs are the same but for their fragments */
static int er_same(const char *a, const char *b) {
    size_t n = strcspn(a, "#");
    return n == strcspn(b, "#") && memcmp(a, b, n) == 0;
}
/* whether a script of that name is another origin's, got without asking it (no crossorigin on its element, no module); each
   file is an origin of its own */
static int er_muted(js_vm *vm, const char *url) {
    struct js_host *h = vm->host;
    char page[8400], a[300], b[300];
    size_t n = strlen(url);
    /* (a name a sourceURL comment gives, which is no URL, is of the page's origin) */
    if (!n || !strchr(url, ':') || strncmp(url, "data:", 5) == 0 || strncmp(url, "blob:", 5) == 0) return 0;
    sh_page_url(vm, page, sizeof page);
    if (er_same(url, page)) return 0;
    if (strncmp(url, "file:", 5) != 0 && net_url_origin(page, a, sizeof a) && net_url_origin(url, b, sizeof b) && strcmp(a, b) == 0) return 0;
    for (uint32_t r = 1; r < h->rt->run_len; r++) {
        amb_span u = h->rt->run[r].url;
        if (!h->rt->run[r].live || h->rt->run[r].source != SCRIPT_SOURCE_EXTERNAL || u.len != n || memcmp(text_ptr(h->rt, u), url, n) != 0) continue;
        uint32_t x = h->rt->run[r].elem.index;
        if (x && x < h->d->node_len && h->d->node[x].live && (sh_attr_z(h->d, x, "crossorigin") || sh_script_kind(h->d, x) == 2)) return 0;
    }
    for (size_t m = 1; m < len(vm->modules); m++) {
        vector<char> t;
        js_str_to_utf8(vm, vm->modules[m].url, &t);
        if (len(t) == n && memcmp(data(t), url, n) == 0) return 0;
    }
    return 1;
}
/* a place's source named: its own, or for a text that has none (page) the page */
static void er_name(js_vm *vm, const vector<char> *name, int page, er_at *at) {
    if (page && !len(*name)) sh_page_url(vm, at->url, sizeof at->url);
    else snprintf(at->url, sizeof at->url, "%.*s", (int)len(*name), data(*name));
    at->muted = er_muted(vm, at->url);
}
static void er_place(js_vm *vm, jv e, int how, er_at *at) {
    vector<char> name;
    at->line = at->col = 0;
    int k = js_error_place(vm, e, how, &name, &at->line, &at->col);
    er_name(vm, &name, k == JS_NOWHERE || k == JS_AT_TEXT, at);
}

/* the ErrorEvent at the window, of an exception from that place: 1 when a listener kept it off the console */
static int er_tell_error(js_vm *vm, jv e, const er_at *at, int reported) {
    struct js_host *h = vm->host;
    if (!h || !h->ready || h->telling || vm->throwing) return 0;
    uint32_t type = js_atom_ascii(vm, "error"), was = vm->cur_run;
    script_handlers_sync(vm);
    if (!script_listens(vm, JS_WINDOW, type)) return 0;
    vector<char> m;
    int muted = !reported && at->muted;
    if (muted) append_range(m, "Script error.", 13);
    else {
        append_range(m, "Uncaught ", 9);
        /* reportError() is given a DOMException without a text, another object that is no error by its class: "#<Object>" (Chromium's) */
        if (reported && jv_is_obj(e) && vm->objs[jv_idx(e)].kind != JK_ERROR) js_value_text(vm, e, &m);
        else if (!reported || !idl_is(vm, e, IDL_DOMException)) er_text(vm, e, &m);
    }
    jv ev = sh_event_of(vm, IDL_ErrorEvent, type, EV_TRUSTED | EV_CANCELABLE);
    uint32_t o = jv_idx(ev);
    idl_set_field(vm, o, ErrorEvent_message, jv_str(js_str_utf8(vm, data(m), len(m))));
    idl_set_field(vm, o, ErrorEvent_filename, sh_cstr(vm, muted ? "" : at->url));
    idl_set_field(vm, o, ErrorEvent_lineno, jv_num(muted ? 0 : (double)at->line));
    idl_set_field(vm, o, ErrorEvent_colno, jv_num(muted ? 0 : (double)at->col));
    idl_set_field(vm, o, ErrorEvent_error, muted ? JV_NULL : e);
    uint32_t next = h->rt->error_len ? h->rt->error_len : 1;
    h->telling = 1;
    int prevented = !sh_dispatch(vm, JS_WINDOW, ev);
    h->telling = 0;
    vm->cur_run = was;
    /* the console has it before those thrown while it was told */
    if (!prevented && h->rt->error_len > next) h->err_first = next;
    return prevented;
}
int script_error_event(js_vm *vm, jv e, uint32_t run, int how) {
    (void)run;
    if (!vm->host || !vm->host->ready) return 0;
    er_at at;
    er_place(vm, e, how, &at);
    return er_tell_error(vm, e, &at, how == ER_REPORTED);
}

/* where the compiler's text of what does not compile ends, its line left out: "Unexpected token ')' (line 3)" */
static size_t er_words(const char *text, size_t from, size_t n) {
    if (n <= from || text[n - 1] != ')') return n;
    size_t q = n - 1;
    while (q > from && text[q - 1] >= '0' && text[q - 1] <= '9') q--;
    return q >= from + 7 && q < n - 1 && memcmp(text + q - 7, " (line ", 7) == 0 ? q - 7 : n;
}
/* its error's stack begins with those words; its message with the member's that runs it (an element's script put in the
   page, a handler's text asked for), which the console has too. A script the parser runs keeps its line there */
void script_syntax_report(js_vm *vm, uint32_t run, const char *text, size_t n) {
    int deep = n > 12 && memcmp(text, "RangeError: ", 12) == 0;
    size_t from = deep ? 12 : n > 13 && memcmp(text, "SyntaxError: ", 13) == 0 ? 13 : 0, to = er_words(text, from, n);
    char by[200];
    er_at at;
    vector<char> name, m;
    js_syntax_place(vm, &name, &at.line, &at.col);
    er_name(vm, &name, 1, &at);
    idl_where(vm, by, sizeof by);
    uint32_t e = js_error_new(vm, deep ? vm->range_error_proto : vm->syntax_error_proto, js_str_utf8(vm, text + from, to - from));
    if (by[0]) {
        append_range(m, by, strlen(by));
        append_range(m, text + from, to - from);
        js_define(vm, e, A_MESSAGE, jv_str(js_str_utf8(vm, data(m), len(m))), JS_SHAPE_HIDDEN);
    }
    if (er_tell_error(vm, jv_obj(e), &at, 0)) return;
    if (by[0]) script_error_record(vm, jv_obj(e), run, SCRIPT_PHASE_SCRIPT);
    else script_error_text(vm, run, text, n);
}

/* ---- the rejections ---- */

/* one more to tell: in a task of its own, after the timers due now that were set before it (one told before its task's turn
   leaves it nothing) */
static int er_keep(js_vm *vm, uint32_t p, uint32_t run) {
    struct js_host *h = vm->host;
    if (!h || !h->rt || !h->ready) return 0;
    push(h->rejs, p);
    push(h->rejs, run);
    sh_task(vm, 0, SH_TASK_REJECTED, 0);
    return 1;
}
int js_rejected(js_vm *vm, uint32_t p, uint32_t run) { return er_keep(vm, p, run); }
void js_rejected_late(js_vm *vm, uint32_t p) { er_keep(vm, p | ER_LATE, vm->cur_run); }
static int er_rejection(js_vm *vm, uint32_t p, const char *name, uint32_t flags) {
    uint32_t type = js_atom_ascii(vm, name);
    script_handlers_sync(vm);
    if (!script_listens(vm, JS_WINDOW, type)) return 1;
    jv ev = sh_event_of(vm, IDL_PromiseRejectionEvent, type, EV_TRUSTED | flags);
    idl_set_field(vm, jv_idx(ev), PromiseRejectionEvent_promise, jv_obj(p));
    idl_set_field(vm, jv_idx(ev), PromiseRejectionEvent_reason, vm->objs[p].x);
    return sh_dispatch(vm, JS_WINDOW, ev);
}
/* whether a rejection is of another origin's script, and so told to no listener: by its error's place, or its run's */
static int er_foreign(js_vm *vm, jv e, uint32_t run) {
    struct js_host *h = vm->host;
    vector<char> name;
    uint32_t line, col;
    char url[8400];
    int k = js_error_place(vm, e, ER_KEPT, &name, &line, &col);
    if (k != JS_NOWHERE) snprintf(url, sizeof url, "%.*s", (int)len(name), data(name));
    else if (run && run < h->rt->run_len && h->rt->run[run].live) snprintf(url, sizeof url, "%.*s", (int)h->rt->run[run].url.len, text_ptr(h->rt, h->rt->run[run].url));
    else url[0] = 0;
    return er_muted(vm, url);
}
/* the first of them told; quiet: on the console alone, the page over */
static void er_tell(js_vm *vm, int quiet) {
    struct js_host *h = vm->host;
    uint32_t p = h->rejs[h->rej_at] & ~ER_LATE, run = h->rejs[h->rej_at + 1], was = vm->cur_run;
    int late = (h->rejs[h->rej_at] & ER_LATE) != 0;
    vm->cur_run = run;
    if (late) { if (!quiet) er_rejection(vm, p, "rejectionhandled", 0); }
    else if (!(vm->objs[p].c & JPF_HANDLED)) {
        vm->objs[p].c |= JPF_REPORTED;
        if (quiet || er_foreign(vm, vm->objs[p].x, run) || er_rejection(vm, p, "unhandledrejection", EV_CANCELABLE)) {
            vm->cur_run = run;
            script_error_record(vm, vm->objs[p].x, run, SCRIPT_PHASE_PROMISE);
        }
    }
    vm->cur_run = was;
    /* (among the roots until it is told) */
    h->rej_at += 2;
    if (h->rej_at >= len(h->rejs)) { clear(h->rejs); h->rej_at = 0; }
}
void script_rejections_tell(js_vm *vm, script_tell how) {
    struct js_host *h = vm->host;
    if (!h || vm->throwing) return;
    /* (what a listener rejects while the ones there now are told waits for the next time) */
    size_t n = how == SCRIPT_TELL_ONE ? (len(h->rejs) ? 1 : 0) : (len(h->rejs) - h->rej_at) / 2;
    for (size_t i = 0; i < n && vm->throwing != 2 && len(h->rejs); i++) er_tell(vm, how == SCRIPT_TELL_QUIET);
}
void script_errors_roots(js_vm *vm, vector<jv> *out) {
    struct js_host *h = vm->host;
    for (size_t i = h->rej_at; i + 1 < len(h->rejs); i += 2) push(*out, jv_obj(h->rejs[i] & ~ER_LATE));
    for (size_t i = 0; i < len(h->merr); i++) push(*out, h->merr[i]);
}

/* ---- reportError(e) ---- */

jv script_report_error(js_vm *vm, jv e) {
    if (!script_error_event(vm, e, vm->cur_run, ER_REPORTED)) script_error_record(vm, e, vm->cur_run, SCRIPT_PHASE_SCRIPT);
    return JV_UNDEF;
}
