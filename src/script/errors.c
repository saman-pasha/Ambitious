/* src/script/errors.c -- what nothing catches, told to the page before its console (HTML 8.1.4.6, 8.1.4.7), as Chromium
   tells it.

   AN EXCEPTION is an ErrorEvent at the window as it comes out of the script, the listener or the timer that threw it (its
   handler's onerror gets five arguments: src/script/events.c); one that cancels it keeps it off the console. One thrown
   while another is being told is the console's alone. An exception of another origin's script, got without its leave, is
   "Script error." and no more.

   A REJECTION no handler took by the end of the checkpoint is kept (js_rejected) and told in a task of its own as
   unhandledrejection, unless one took it meanwhile; a handler that comes after that is told as rejectionhandled. While the
   parser's scripts run, their turn is between two of them. */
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

/* the text of an exception as the console and the event have it: its getters' own exceptions passed over */
static void er_text(js_vm *vm, jv e, vector<char> *out) {
    js_error_text(vm, e, out);
    if (vm->throwing == 1) { vm->throwing = 0; vm->exception = JV_UNDEF; }
}
/* whether a run's script is another origin's, got without asking it (an external classic script with no crossorigin) */
static int er_muted(js_vm *vm, uint32_t run) {
    struct js_host *h = vm->host;
    if (!run || run >= h->rt->run_len || !h->rt->run[run].live || h->rt->run[run].source != SCRIPT_SOURCE_EXTERNAL) return 0;
    uint32_t x = h->rt->run[run].elem.index;
    if (x && x < h->d->node_len && h->d->node[x].live && (sh_attr_z(h->d, x, "crossorigin") || sh_script_kind(h->d, x) == 2)) return 0;
    char url[8400], page[8400];
    amb_span u = h->rt->run[run].url;
    snprintf(url, sizeof url, "%.*s", (int)(u.len < 8000 ? u.len : 8000), text_ptr(h->rt, u));
    if (strncmp(url, "data:", 5) == 0 || strncmp(url, "blob:", 5) == 0) return 0;
    sh_page_url(vm, page, sizeof page);
    char a[300], b[300];
    return !net_url_origin(page, a, sizeof a) || !net_url_origin(url, b, sizeof b) || strcmp(a, b) != 0;
}

int script_error_event(js_vm *vm, jv e, uint32_t run, int reported) {
    struct js_host *h = vm->host;
    if (!h || !h->ready || h->telling || vm->throwing) return 0;
    uint32_t type = js_atom_ascii(vm, "error");
    script_handlers_sync(vm);
    if (!script_listens(vm, JS_WINDOW, type)) return 0;
    vector<char> m;
    char url[8400];
    uint32_t line = 0, col = 0, was = vm->cur_run;
    int muted = !reported && er_muted(vm, run);
    url[0] = 0;
    if (muted) append_range(m, "Script error.", 13);
    else {
        append_range(m, "Uncaught ", 9);
        /* a DOMException that reportError() is given has no text of its own (Chromium's) */
        if (!reported || !idl_is(vm, e, IDL_DOMException)) er_text(vm, e, &m);
        script_error_place(vm, e, run, url, sizeof url, &line, &col);
    }
    jv ev = sh_event_of(vm, IDL_ErrorEvent, type, EV_TRUSTED | EV_CANCELABLE);
    uint32_t o = jv_idx(ev);
    idl_set_field(vm, o, ErrorEvent_message, jv_str(js_str_utf8(vm, data(m), len(m))));
    idl_set_field(vm, o, ErrorEvent_filename, sh_cstr(vm, url));
    idl_set_field(vm, o, ErrorEvent_lineno, jv_num((double)line));
    idl_set_field(vm, o, ErrorEvent_colno, jv_num((double)col));
    idl_set_field(vm, o, ErrorEvent_error, muted ? JV_NULL : e);
    h->telling = 1;
    int prevented = !sh_dispatch(vm, JS_WINDOW, ev);
    h->telling = 0;
    vm->cur_run = was;
    return prevented;
}
/* the text without the name the compiler gives it and its line */
jv script_syntax_error(js_vm *vm, const char *text, size_t n) {
    size_t from = n > 13 && memcmp(text, "SyntaxError: ", 13) == 0 ? 13 : 0, to = n;
    if (to > from && text[to - 1] == ')') {
        size_t q = to - 1;
        while (q > from && text[q - 1] >= '0' && text[q - 1] <= '9') q--;
        if (q >= from + 7 && q < to - 1 && memcmp(text + q - 7, " (line ", 7) == 0) to = q - 7;
    }
    return jv_obj(js_error_new(vm, vm->syntax_error_proto, js_str_utf8(vm, text + from, to - from)));
}
/* where an exception came from: the script of the run whose code it was, or the page */
void script_error_place(js_vm *vm, jv e, uint32_t run, char *url, size_t cap, uint32_t *line, uint32_t *col) {
    struct js_host *h = vm->host;
    (void)e;
    *line = *col = 0;
    amb_span u = { 0, 0 };
    if (run && run < h->rt->run_len && h->rt->run[run].live) u = h->rt->run[run].url;
    if (u.len) snprintf(url, cap, "%.*s", (int)(u.len < cap - 1 ? u.len : cap - 1), text_ptr(h->rt, u));
    else sh_page_url(vm, url, cap);
}

/* ---- the rejections ---- */

/* one more to tell: in a task of its own, after the timers due now that were set before it; while the parser's scripts run,
   between two of them */
static int er_keep(js_vm *vm, uint32_t p, uint32_t run) {
    struct js_host *h = vm->host;
    if (!h || !h->rt || !h->ready) return 0;
    push(h->rejs, p);
    push(h->rejs, run);
    if (!h->parsing) sh_task(vm, 0, SH_TASK_REJECTED, 0);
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
/* the first of them told; quiet: on the console alone, the page over */
static void er_tell(js_vm *vm, int quiet) {
    struct js_host *h = vm->host;
    uint32_t p = h->rejs[h->rej_at] & ~ER_LATE, run = h->rejs[h->rej_at + 1], was = vm->cur_run;
    int late = (h->rejs[h->rej_at] & ER_LATE) != 0;
    vm->cur_run = run;
    if (late) { if (!quiet) er_rejection(vm, p, "rejectionhandled", 0); }
    else if (!(vm->objs[p].c & JPF_HANDLED)) {
        vm->objs[p].c |= JPF_REPORTED;
        /* one of another origin's script is told to no listener */
        if (quiet || er_muted(vm, run) || er_rejection(vm, p, "unhandledrejection", EV_CANCELABLE)) {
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
}

/* ---- reportError(e) ---- */

jv script_report_error(js_vm *vm, jv e) {
    if (!script_error_event(vm, e, vm->cur_run, 1)) script_error_record(vm, e, vm->cur_run, SCRIPT_PHASE_SCRIPT);
    return JV_UNDEF;
}
