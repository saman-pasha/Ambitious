/* src/script/cors.c -- what the script module's units share of a request's rules: the lines the
   console says of a resource that was not got (fetch.c's requests, script.c's scripts and
   modules, the page's sheets, images and fonts), the guards on the headers a script gives a
   request, and the headers of a response it may read. The rules are src/net/cors.c's, which the
   loader holds each response to; these are what a page sees of them, as Chromium 159 has it
   (measured: tests/pages/cors*.html).

   THE LINES. A resource that CORS kept from its page has two: why ("Access to fetch at 'URL'
   from origin 'ORIGIN' has been blocked by CORS policy: ..."), its URL the one that refused, its
   fragment too, and the one first asked for when a redirect came between; then the network's
   ("Failed to load resource: net::ERR_FAILED"). Another failure has the network's alone, by the
   name of its error; an HTTP error the server's own words for its status. A file: URL a page of
   the network asks for has a line of its own, and a redirect to a URL with a name and a password
   in it none. An XMLHttpRequest's second line comes after its events, so a caller asks for one or
   for both. */
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <vector.pl>
#include <amb.pl>
#include "../net/url.h"
amb_interface(dom);
amb_interface(net);
amb_interface(script);
#include "../net/ask.h"
#include "../net/cors.h"
#include "../js/js.h"
#include "host.h"
#include "script.h"

void script_console_error(js_vm *vm, const char *msg, size_t n) { js_console(vm, 3, js_str_utf8(vm, msg, n)); }

/* whether a redirect was taken on the way to a resource */
int script_redirected(const net_loader *l, uint32_t res) {
    for (uint32_t k = 1; k < l->hop_len; k++) if (l->hop[k].live && l->hop[k].resource == res) return 1;
    return 0;
}

/* the reason phrase of a response's status line, as its server wrote it (HTTP/2 has none), into out */
void script_status_text(const net_loader *l, uint32_t res, vector<char> *out) {
    amb_span h = l->resource[res].head;
    const char *p = text_ptr(l, h);
    size_t i = 0;
    clear(out);
    while (i < h.len && p[i] != ' ' && p[i] != '\r') i++;
    while (i < h.len && p[i] == ' ') i++;
    while (i < h.len && p[i] >= '0' && p[i] <= '9') i++;
    while (i < h.len && p[i] == ' ') i++;
    for (; i < h.len && p[i] != '\r' && p[i] != '\n'; i++) push(out, p[i]);
}

static void sc_add(vector<char> *m, const char *s) { append_range(m, s, strlen(s)); }

/* an HTTP error's words: its status, and the reason its server gave */
static void sc_status(const net_loader *l, uint32_t res, vector<char> *m) {
    char st[80];
    vector<char> t;
    snprintf(st, sizeof st, "the server responded with a status of %u (", l->resource[res].status);
    sc_add(m, st);
    script_status_text(l, res, &t);
    append_range(m, data(t), len(t));
    push(m, ')');
}
void script_status_note(js_vm *vm, const net_loader *l, uint32_t res) {
    vector<char> m;
    sc_add(&m, "Failed to load resource: ");
    sc_status(l, res, &m);
    push(m, 0);
    script_console_note(vm, 3, data(m));
}

/* why a resource was refused by CORS, in Chromium's words */
static void sc_refusal(js_vm *vm, uint32_t res, const char *what) {
    struct js_host *h = vm->host;
    const net_loader *l = h->nt;
    amb_span first = l->resource[res].url, last = l->resource[res].final_url, value = l->resource[res].cors_value;
    amb_span origin = l->resource[h->page].origin, page = l->resource[h->page].final_url;
    int moved = script_redirected(l, res);
    vector<char> m, at, why;
    if (moved) {
        /* the URL a redirect led to has the fragment of the URL asked for */
        append_range(at, text_ptr(l, last), last.len);
        const char *f = text_ptr(l, first);
        uint32_t k = 0;
        while (k < first.len && f[k] != '#') k++;
        append_range(at, f + k, first.len - k);
    } else append_range(at, text_ptr(l, first), first.len);
    if (l->resource[res].cors == NET_CORS_SAME_ORIGIN_MODE) {
        sc_add(&m, moved ? "Unsafe attempt to load URL " : "Fetch API cannot load ");
        append_range(m, data(at), len(at));
        if (moved) {
            sc_add(&m, " from frame with URL ");
            append_range(m, text_ptr(l, page), page.len);
            sc_add(&m, ". Domains, protocols and ports must match.\n");
        } else {
            sc_add(&m, ". Request mode is \"same-origin\" but the URL's origin is not same as the request origin ");
            append_range(m, text_ptr(l, origin), origin.len);
            sc_add(&m, ".");
        }
        script_console_error(vm, data(m), len(m));
        return;
    }
    sc_add(&m, "Access to ");
    sc_add(&m, what);
    sc_add(&m, " at '");
    append_range(m, data(at), len(at));
    sc_add(&m, "' ");
    if (moved) {
        sc_add(&m, "(redirected from '");
        append_range(m, text_ptr(l, first), first.len);
        sc_add(&m, "') ");
    }
    sc_add(&m, "from origin '");
    append_range(m, text_ptr(l, origin), origin.len);
    sc_add(&m, "' has been blocked by CORS policy: ");
    cors_words(l->resource[res].cors, text_ptr(l, value), value.len, l->resource[res].cors_preflight, strcmp(what, "XMLHttpRequest") == 0, &why);
    append_range(m, data(why), len(why));
    script_console_error(vm, data(m), len(m));
}

/* the error Chromium names an answer that is no HTTP by, from the loader's words for what is wrong */
static const char *sc_malformed(const net_loader *l, uint32_t res) {
    static const char *const words[] = { "a data: URL", "net::ERR_INVALID_URL", "the server sent nothing", "net::ERR_EMPTY_RESPONSE",
        "the body ended", "net::ERR_CONTENT_LENGTH_MISMATCH", "a chunk's size", "net::ERR_INVALID_CHUNKED_ENCODING",
        "the chunks ended", "net::ERR_INCOMPLETE_CHUNKED_ENCODING", "the response has no HTTP", "net::ERR_INVALID_HTTP_RESPONSE" };
    amb_span why = l->resource[res].reason;
    for (int i = 0; i < 12; i += 2) {
        size_t n = strlen(words[i]);
        if (why.len >= n && memcmp(text_ptr(l, why), words[i], n) == 0) return words[i + 1];
    }
    return net_error_name(NET_OUTCOME_MALFORMED);
}

void script_net_lines(js_vm *vm, uint32_t res, const char *what, uint32_t lines) {
    struct js_host *h = vm->host;
    const net_loader *l = h->nt;
    vector<char> m, t;
    sc_add(&m, "Failed to load resource: ");
    if (!res || res >= l->resource_len) {
        if (!(lines & NL_NETWORK)) return;
        sc_add(&m, "net::ERR_FAILED");
        script_console_error(vm, data(m), len(m));
        return;
    }
    net_outcome o = l->resource[res].outcome;
    amb_span u = l->resource[res].final_url, no = l->resource[res].reason;
    if (o == NET_OUTCOME_OK) return;
    /* what is no URL was never asked for (one past the bytes the loader reads would have been) */
    if (o == NET_OUTCOME_BAD_URL && !(no.len > 24 && memcmp(text_ptr(l, no), "not a URL, or one longer", 24) == 0)) return;
    if (o == NET_OUTCOME_CORS_REFUSED) {
        if (lines & NL_REFUSAL) sc_refusal(vm, res, what);
        if (l->resource[res].cors == NET_CORS_SAME_ORIGIN_MODE) return;
    } else if (o == NET_OUTCOME_BLOCKED && u.len > 5 && memcmp(text_ptr(l, u), "file:", 5) == 0) {
        if (!(lines & NL_REFUSAL)) return;
        clear(m);
        sc_add(&m, "Not allowed to load local resource: ");
        append_range(m, text_ptr(l, u), u.len);
        script_console_error(vm, data(m), len(m));
        return;
    } else if (o == NET_OUTCOME_BLOCKED && l->resource[res].reason.len > 10 && memcmp(text_ptr(l, l->resource[res].reason), "a redirect", 10) == 0) return;
    if (!(lines & NL_NETWORK)) return;
    if (o == NET_OUTCOME_HTTP_ERROR) sc_status(l, res, &m);
    else if (o == NET_OUTCOME_DECODING_FAILED) {
        /* a dictionary's header that names another dictionary has an error of its own (measured) */
        amb_span why = l->resource[res].reason;
        append_range(t, text_ptr(l, why), why.len);
        push(t, 0);
        sc_add(&m, strstr(data(t), "UNEXPECTED_CONTENT_DICTIONARY_HEADER") ? "net::ERR_UNEXPECTED_CONTENT_DICTIONARY_HEADER" : net_error_name(o));
    } else if (o == NET_OUTCOME_MALFORMED) sc_add(&m, sc_malformed(l, res));
    else sc_add(&m, net_error_name(o));
    script_console_error(vm, data(m), len(m));
}

/* ---- the headers a script gives, and those it may read ---- */

int script_header_guard(js_vm *vm, uint32_t guard, const char *name, size_t nn, const char *value, size_t vn, const char *what) {
    char msg[200];
    if (guard == HG_IMMUTABLE) {
        snprintf(msg, sizeof msg, "Failed to execute '%s' on 'Headers': Headers are immutable", what);
        js_throw_msg(vm, vm->type_error_proto, msg);
        return -1;
    }
    if (guard == HG_REQUEST || guard == HG_NO_CORS) if (cors_forbidden(name, nn, value, vn)) return 0;
    if (guard == HG_NO_CORS) return cors_no_cors_header(name, nn, value, vn);
    if (guard == HG_RESPONSE && ((nn == 10 && sh_ci_eq(name, "set-cookie", 10)) || (nn == 11 && sh_ci_eq(name, "set-cookie2", 11)))) return 0;
    return 1;
}

int script_forbidden_header(const char *name, size_t nn, const char *value, size_t vn) { return cors_forbidden(name, nn, value, vn); }

void script_response_lines(const net_loader *l, uint32_t res, vector<char> *out) {
    net_tainting t = l->resource[res].tainting;
    amb_span h = l->resource[res].head;
    vector<char> head, exposed;
    clear(out);
    if (t == NET_TAINTING_OPAQUE) return;
    append_range(head, text_ptr(l, h), h.len);
    if (t == NET_TAINTING_CORS) cors_exposed(data(head), len(head), l->resource[res].credentials == NET_CREDENTIALS_INCLUDE, &exposed);
    size_t at = 0, a, an, v, vn;
    while (cors_line_next(data(head), len(head), &at, &a, &an, &v, &vn)) {
        const char *p = data(head);
        if ((an == 10 && sh_ci_eq(p + a, "set-cookie", 10)) || (an == 11 && sh_ci_eq(p + a, "set-cookie2", 11))) continue;
        if (t == NET_TAINTING_CORS && !cors_is_exposed(&exposed, p + a, an)) continue;
        append_range(out, p + a, an);
        append_range(out, ": ", 2);
        append_range(out, p + v, vn);
        append_range(out, "\r\n", 2);
    }
}
int script_header_exposed(const net_loader *l, uint32_t res, const char *name, size_t nn) {
    amb_span h = l->resource[res].head;
    vector<char> head, exposed;
    append_range(head, text_ptr(l, h), h.len);
    cors_exposed(data(head), len(head), l->resource[res].credentials == NET_CREDENTIALS_INCLUDE, &exposed);
    return cors_is_exposed(&exposed, name, nn);
}
int script_line_next(const char *head, size_t n, size_t *at, size_t *name, size_t *name_n, size_t *value, size_t *value_n) {
    return cors_line_next(head, n, at, name, name_n, value, value_n);
}
