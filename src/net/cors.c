/* src/net/cors.c -- cross-origin resource sharing, as Chromium 159's network service has it
   (each rule measured against servers on two ports: tests/net/cors.js, tests/pages/cors-*.html).

   THE CORS CHECK (Fetch 4.9): Access-Control-Allow-Origin, its values joined by a comma when a
   server sends more than one, must be * or the request's origin to the byte; with credentials
   included * is no leave, and Access-Control-Allow-Credentials must be true, to the byte. What it
   says of another value follows Chromium: a space or a comma in it makes it several, what no URL
   parser reads makes it invalid, else it is another origin's.

   A PREFLIGHT goes before a request whose method is not GET, HEAD or POST, or with a header that
   is not safelisted: Accept, Accept-Language, Content-Language, Content-Type (of a form's three
   types), Range (one plain range) and the client hints, each of the values Chromium takes for
   safe, 128 bytes at most, and 1024 in all. Its answer must pass the CORS check, then have an ok
   status, then its Access-Control-Allow-Methods and -Headers must be lists of tokens (an empty
   item is passed over) that hold the method, its case as sent, and each such header. A * holds
   them all when credentials are not included -- Authorization too, as Chromium has it.

   An answer that passes is kept for its origin and URL, in the process, as Chromium keeps it in
   its own: for Access-Control-Max-Age, 5 seconds when that is none or no number, two hours at
   most; 1,024 of them, the one that ends first making room. One that does not allow a later
   request is forgotten, and the server asked again. (Chromium's key holds the URL's fragment;
   the loader's URLs have none.)

   A REQUEST'S HEADERS: the forbidden names (Fetch 2.2.2) are the browser's to write, a script's
   are dropped; a no-cors request carries the safelisted four alone, so that no page can send
   another origin what a form could not. A RESPONSE'S: seven names and those the server exposes;
   a list that does not parse exposes none. */
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <vector.pl>
#include <amb.pl>
#include "url.h"
amb_interface(dom);
amb_interface(net);
#include "cors.h"

static char cors_low(char c) { return c >= 'A' && c <= 'Z' ? (char)(c + 32) : c; }
static int cors_ws(char c) { return c == ' ' || c == '\t'; }
static int cors_digit(char c) { return c >= '0' && c <= '9'; }
/* s, n bytes, is the word w (lower case), its own case aside */
static int cors_is(const char *s, size_t n, const char *w) {
    if (strlen(w) != n) return 0;
    for (size_t i = 0; i < n; i++) if (cors_low(s[i]) != w[i]) return 0;
    return 1;
}
/* a token (RFC 9110 5.6.2) */
static int cors_token(const char *s, size_t n) {
    for (size_t i = 0; i < n; i++) {
        unsigned char c = (unsigned char)s[i];
        if (c <= 32 || c >= 127 || strchr("()<>@,;:\\\"/[]?={}", c)) return 0;
    }
    return n > 0;
}

int cors_line_next(const char *head, size_t n, size_t *at, size_t *name, size_t *name_n, size_t *value, size_t *value_n) {
    size_t i = *at;
    while (i < n) {
        size_t e = i, c;
        while (e < n && head[e] != '\n') e++;
        c = i;
        while (c < e && head[c] != ':') c++;
        size_t a = i, b = c;
        while (b > a && cors_ws(head[b - 1])) b--;
        size_t line = i;
        i = e + 1;
        if (c >= e || cors_ws(head[line]) || !cors_token(head + a, b - a)) continue;
        size_t va = c + 1, vb = e;
        while (va < vb && cors_ws(head[va])) va++;
        while (vb > va && (cors_ws(head[vb - 1]) || head[vb - 1] == '\r')) vb--;
        *name = a;
        *name_n = b - a;
        *value = va;
        *value_n = vb - va;
        *at = i;
        return 1;
    }
    *at = n;
    return 0;
}

/* every value of a field, joined by ", ": 0 when it has none */
static int cors_all(const char *head, size_t n, const char *field, vector<char> *out) {
    size_t at = 0, a, an, v, vn;
    int any = 0;
    clear(*out);
    while (cors_line_next(head, n, &at, &a, &an, &v, &vn)) {
        if (!cors_is(head + a, an, field)) continue;
        if (any) append_range(out, ", ", 2);
        append_range(out, head + v, vn);
        any = 1;
    }
    return any;
}
static int cors_same(const vector<char> *a, const char *b) { return len(*a) == strlen(b) && memcmp(data(*a), b, len(*a)) == 0; }

/* ---- the CORS check ---- */

net_cors cors_check(const char *head, size_t n, const char *origin, int include, vector<char> *value) {
    clear(*value);
    vector<char> v;
    if (!cors_all(head, n, "access-control-allow-origin", &v)) return NET_CORS_NO_ALLOW_ORIGIN;
    if (cors_same(&v, "*")) {
        if (include) return NET_CORS_WILDCARD_CREDENTIALS;
    } else if (!cors_same(&v, origin)) {
        append_range(value, data(v), len(v));
        for (size_t i = 0; i < len(v); i++) if (v[i] == ' ' || v[i] == ',') return NET_CORS_SEVERAL_ORIGINS;
        if (cors_same(&v, "null")) return NET_CORS_OTHER_ORIGIN;
        char url[4096];
        url_parts p;
        return len(v) < 2048 && url_parse(data(v), len(v), 0, 0, url, sizeof url, &p) ? NET_CORS_OTHER_ORIGIN : NET_CORS_INVALID_ORIGIN;
    }
    if (include) {
        cors_all(head, n, "access-control-allow-credentials", &v);
        if (!cors_same(&v, "true")) {
            append_range(value, data(v), len(v));
            return NET_CORS_NO_ALLOW_CREDENTIALS;
        }
    }
    return NET_CORS_ALLOWED;
}

/* ---- what wants a preflight ---- */

int cors_safe_method(const char *method) { return strcmp(method, "GET") == 0 || strcmp(method, "HEAD") == 0 || strcmp(method, "POST") == 0; }

/* a number as the client hints write one */
static int cors_number(const char *v, size_t n) {
    size_t i = 0;
    while (i < n && cors_digit(v[i])) i++;
    if (!i) return 0;
    if (i < n && v[i] == '.') {
        size_t f = ++i;
        while (i < n && cors_digit(v[i])) i++;
        if (i == f) return 0;
    }
    return i == n;
}
/* bytes=FIRST- or bytes=FIRST-LAST, one range */
static int cors_plain_range(const char *v, size_t n) {
    if (n < 8 || memcmp(v, "bytes=", 6) != 0) return 0;
    size_t i = 6;
    unsigned long long a = 0, b = 0;
    while (i < n && cors_digit(v[i]) && i < 24) a = a * 10 + (unsigned long long)(v[i++] - '0');
    if (i == 6 || i >= n || v[i] != '-') return 0;
    size_t f = ++i;
    while (i < n && cors_digit(v[i]) && i < f + 18) b = b * 10 + (unsigned long long)(v[i++] - '0');
    return i == n && (i == f || b >= a);
}
/* a form's three types, their parameters aside */
static int cors_form_type(const char *v, size_t n) {
    size_t a = 0, b;
    while (a < n && cors_ws(v[a])) a++;
    b = a;
    while (b < n && !cors_ws(v[b]) && v[b] != ';' && v[b] != '(') b++;
    return cors_is(v + a, b - a, "text/plain") || cors_is(v + a, b - a, "multipart/form-data") ||
           cors_is(v + a, b - a, "application/x-www-form-urlencoded");
}
/* no byte Fetch calls unsafe in a request header */
static int cors_plain_bytes(const char *v, size_t n) {
    for (size_t i = 0; i < n; i++) {
        unsigned char c = (unsigned char)v[i];
        if ((c < 32 && c != '\t') || c == 127 || (c < 127 && c > 32 && strchr("\"():<>?@[\\]{}", c))) return 0;
    }
    return 1;
}
static int cors_language_bytes(const char *v, size_t n) {
    for (size_t i = 0; i < n; i++) {
        char c = cors_low(v[i]);
        if (!cors_digit(c) && !(c >= 'a' && c <= 'z') && (!c || !strchr(" *,-.;=", c))) return 0;
    }
    return 1;
}

int cors_safe_header(const char *name, size_t nn, const char *value, size_t vn) {
    if (vn > 128) return 0;
    if (cors_is(name, nn, "accept")) return cors_plain_bytes(value, vn);
    if (cors_is(name, nn, "accept-language") || cors_is(name, nn, "content-language")) return cors_language_bytes(value, vn);
    if (cors_is(name, nn, "content-type")) return cors_plain_bytes(value, vn) && cors_form_type(value, vn);
    if (cors_is(name, nn, "range")) return cors_plain_range(value, vn);
    if (cors_is(name, nn, "save-data")) return cors_is(value, vn, "on");
    if (cors_is(name, nn, "ect")) return cors_is(value, vn, "slow-2g") || cors_is(value, vn, "2g") || cors_is(value, vn, "3g") || cors_is(value, vn, "4g");
    static const char *const hints[6] = { "device-memory", "dpr", "width", "viewport-width", "rtt", "downlink" };
    for (int i = 0; i < 6; i++) if (cors_is(name, nn, hints[i])) return cors_number(value, vn);
    return 0;
}

/* the name at a[an] lower case, put into the sorted list of names out (each in its place, once) */
typedef struct cors_name { size_t at, len; } cors_name;
static int cors_name_order(const char *head, cors_name a, cors_name b) {
    size_t m = a.len < b.len ? a.len : b.len;
    for (size_t i = 0; i < m; i++) {
        int d = (int)(unsigned char)cors_low(head[a.at + i]) - (int)(unsigned char)cors_low(head[b.at + i]);
        if (d) return d;
    }
    return a.len < b.len ? -1 : a.len > b.len;
}
uint32_t cors_unsafe_names(const char *lines, size_t n, vector<char> *out) {
    clear(*out);
    size_t at = 0, a, an, v, vn, safe = 0;
    vector<cors_name> names, plain;
    while (cors_line_next(lines, n, &at, &a, &an, &v, &vn)) {
        cors_name w = { a, an };
        if (cors_safe_header(lines + a, an, lines + v, vn)) {
            push(plain, w);
            safe += vn;
        } else push(names, w);
    }
    if (safe > 1024) for (size_t i = 0; i < len(plain); i++) push(names, at(plain, i));
    for (size_t i = 1; i < len(names); i++) {
        cors_name w = at(names, i);
        size_t j = i;
        for (; j > 0 && cors_name_order(lines, at(names, j - 1), w) > 0; j--) names[j] = at(names, j - 1);
        names[j] = w;
    }
    uint32_t k = 0;
    for (size_t i = 0; i < len(names); i++) {
        cors_name w = at(names, i);
        if (i && cors_name_order(lines, at(names, i - 1), w) == 0) continue;
        if (k++) push(out, ',');
        for (size_t q = 0; q < w.len; q++) push(out, cors_low(lines[w.at + q]));
    }
    return k;
}

/* ---- the preflight's answer, and the ones kept ---- */

/* a comma list of tokens, each between newlines (lower case when lower): 0 when one is no token */
static int cors_list(const vector<char> *v, int lower, vector<char> *out) {
    clear(*out);
    push(out, '\n');
    size_t n = len(*v), a = 0;
    while (a <= n) {
        size_t b = a;
        while (b < n && (*v)[b] != ',') b++;
        size_t x = a, y = b;
        while (x < y && cors_ws((*v)[x])) x++;
        while (y > x && cors_ws((*v)[y - 1])) y--;
        if (y > x) {
            if (!cors_token(data(*v) + x, y - x)) return 0;
            for (size_t i = x; i < y; i++) push(out, lower ? cors_low((*v)[i]) : (*v)[i]);
            push(out, '\n');
        }
        a = b + 1;
    }
    return 1;
}
/* whether such a list holds the word (its own case as given) */
static int cors_holds(const vector<char> *list, const char *w, size_t wn) {
    size_t n = len(*list), a = 1;
    while (a < n) {
        size_t b = a;
        while (b < n && (*list)[b] != '\n') b++;
        if (b - a == wn && memcmp(data(*list) + a, w, wn) == 0) return 1;
        a = b + 1;
    }
    return 0;
}

/* an answer kept: whose it is (its origin, a space, its URL), whether it was asked with
   credentials, what it allows, till when */
#define CORS_KEPT 1024
typedef struct cors_entry {
    int live, include;
    int64_t until;
    vector<char> key, methods, headers;
} cors_entry;
static cors_entry cors_kept[CORS_KEPT];

/* whether what is allowed holds the method and every name wanted: NET_CORS_ALLOWED, or which it
   lacks, named in value */
static net_cors cors_allows(const vector<char> *methods, const vector<char> *headers, int include, const char *method, const char *names,
                            size_t names_n, vector<char> *value) {
    if (!cors_safe_method(method) && !cors_holds(methods, method, strlen(method)) && (include || !cors_holds(methods, "*", 1))) {
        append_range(value, method, strlen(method));
        return NET_CORS_METHOD_REFUSED;
    }
    if (!include && cors_holds(headers, "*", 1)) return NET_CORS_ALLOWED;
    size_t a = 0;
    while (a < names_n) {
        size_t b = a;
        while (b < names_n && names[b] != ',') b++;
        if (!cors_holds(headers, names + a, b - a)) {
            append_range(value, names + a, b - a);
            return NET_CORS_HEADER_REFUSED;
        }
        a = b + 1;
    }
    return NET_CORS_ALLOWED;
}

static void cors_key(const char *origin, const char *url, vector<char> *out) {
    clear(*out);
    append_range(out, origin, strlen(origin));
    push(out, ' ');
    append_range(out, url, strlen(url));
}
/* the place an origin and URL's answer is kept at, or -1 */
static int cors_kept_at(const vector<char> *key) {
    for (int k = 0; k < CORS_KEPT; k++)
        if (cors_kept[k].live && len(cors_kept[k].key) == len(*key) && memcmp(data(cors_kept[k].key), data(*key), len(*key)) == 0) return k;
    return -1;
}

/* Access-Control-Max-Age in seconds: 5 when there is none or it is no number, 0 below that, two
   hours at most */
static int64_t cors_max_age(const char *head, size_t n) {
    vector<char> v;
    if (!cors_all(head, n, "access-control-max-age", &v) || !len(v)) return 5;
    size_t i = v[0] == '-' || v[0] == '+' ? 1 : 0;
    if (i == len(v)) return 5;
    int64_t t = 0;
    for (size_t k = i; k < len(v); k++) {
        if (!cors_digit(v[k])) return 5;
        if (t < 100000) t = t * 10 + (v[k] - '0');
    }
    if (v[0] == '-') return 0;
    return t > 7200 ? 7200 : t;
}

net_cors cors_preflight(int status, const char *head, size_t n, const char *origin, const char *url, int include, const char *method,
                        const char *names, size_t names_n, int64_t now, vector<char> *value) {
    net_cors c = cors_check(head, n, origin, include, value);
    if (c != NET_CORS_ALLOWED) return c;
    if (status < 200 || status > 299) return NET_CORS_PREFLIGHT_STATUS;
    vector<char> v, methods, headers, key;
    cors_all(head, n, "access-control-allow-methods", &v);
    if (!cors_list(&v, 0, &methods)) return NET_CORS_BAD_ALLOW_METHODS;
    cors_all(head, n, "access-control-allow-headers", &v);
    if (!cors_list(&v, 1, &headers)) return NET_CORS_BAD_ALLOW_HEADERS;
    c = cors_allows(&methods, &headers, include, method, names, names_n, value);
    int64_t age = cors_max_age(head, n);
    if (c != NET_CORS_ALLOWED || age <= 0) return c;
    cors_key(origin, url, &key);
    int k = cors_kept_at(&key);
    for (int q = 0; q < CORS_KEPT && k < 0; q++) if (!cors_kept[q].live || cors_kept[q].until <= now) k = q;
    if (k < 0) {
        k = 0;
        for (int q = 1; q < CORS_KEPT; q++) if (cors_kept[q].until < cors_kept[k].until) k = q;
    }
    cors_entry *e = &cors_kept[k];
    e->live = 1;
    e->include = include;
    e->until = now + age * 1000;
    clear(e->key);
    append_range(e->key, data(key), len(key));
    clear(e->methods);
    append_range(e->methods, data(methods), len(methods));
    clear(e->headers);
    append_range(e->headers, data(headers), len(headers));
    return c;
}

int cors_preflight_kept(const char *origin, const char *url, int include, const char *method, const char *names, size_t names_n, int64_t now) {
    vector<char> key, value;
    cors_key(origin, url, &key);
    int k = cors_kept_at(&key);
    if (k < 0) return 0;
    if (cors_kept[k].until > now && (cors_kept[k].include || !include) &&
        cors_allows(&cors_kept[k].methods, &cors_kept[k].headers, cors_kept[k].include, method, names, names_n, &value) == NET_CORS_ALLOWED)
        return 1;
    cors_kept[k].live = 0;
    return 0;
}

/* ---- the words ---- */

static void cors_say(vector<char> *o, const char *s) { append_range(o, s, strlen(s)); }

/* a server's value as the words quote it: a byte that is no printable ASCII escaped (measured) */
static void cors_quote(vector<char> *o, const char *value, size_t vn) {
    char esc[8];
    for (size_t i = 0; i < vn; i++) {
        unsigned char c = (unsigned char)value[i];
        if (c >= 0x20 && c < 0x7f) { push(o, (char)c); continue; }
        snprintf(esc, sizeof esc, "\\u%04X", c);
        cors_say(o, esc);
    }
}

void cors_words(net_cors why, const char *value, size_t vn, int preflight, int xhr, vector<char> *out) {
    static const char resend[] = " Have the server send the header with a valid value.";
    static const char the_value[] = "The 'Access-Control-Allow-Origin' header ";
    int check = why >= NET_CORS_NO_ALLOW_ORIGIN && why <= NET_CORS_NO_ALLOW_CREDENTIALS;
    if (preflight && (check || why == NET_CORS_PREFLIGHT_STATUS || why == NET_CORS_PREFLIGHT_REDIRECT))
        cors_say(out, "Response to preflight request doesn't pass access control check: ");
    switch (why) {
    case NET_CORS_NO_ALLOW_ORIGIN: cors_say(out, "No 'Access-Control-Allow-Origin' header is present on the requested resource."); break;
    case NET_CORS_OTHER_ORIGIN:
        cors_say(out, the_value);
        cors_say(out, "has a value '");
        cors_quote(out, value, vn);
        cors_say(out, "' that is not equal to the supplied origin.");
        cors_say(out, resend);
        break;
    case NET_CORS_SEVERAL_ORIGINS:
        cors_say(out, the_value);
        cors_say(out, "contains multiple values '");
        cors_quote(out, value, vn);
        cors_say(out, "', but only one is allowed.");
        cors_say(out, resend);
        break;
    case NET_CORS_INVALID_ORIGIN:
        cors_say(out, the_value);
        cors_say(out, "contains the invalid value '");
        cors_quote(out, value, vn);
        cors_say(out, "'.");
        cors_say(out, resend);
        break;
    case NET_CORS_WILDCARD_CREDENTIALS:
        cors_say(out, "The value of the 'Access-Control-Allow-Origin' header in the response must not be the wildcard '*' when the request's credentials mode is 'include'.");
        break;
    case NET_CORS_NO_ALLOW_CREDENTIALS:
        cors_say(out, "The value of the 'Access-Control-Allow-Credentials' header in the response is '");
        cors_quote(out, value, vn);
        cors_say(out, "' which must be 'true' when the request's credentials mode is 'include'.");
        break;
    case NET_CORS_REDIRECT_CREDENTIALS:
        cors_say(out, "Redirect location '' contains a username and password, which is disallowed for cross-origin requests.");
        break;
    case NET_CORS_PREFLIGHT_STATUS: cors_say(out, "It does not have HTTP ok status."); break;
    case NET_CORS_PREFLIGHT_REDIRECT: cors_say(out, "Redirect is not allowed for a preflight request."); break;
    case NET_CORS_BAD_ALLOW_METHODS: cors_say(out, "Cannot parse Access-Control-Allow-Methods response header field in preflight response."); break;
    case NET_CORS_BAD_ALLOW_HEADERS: cors_say(out, "Cannot parse Access-Control-Allow-Headers response header field in preflight response."); break;
    case NET_CORS_METHOD_REFUSED:
        cors_say(out, "Method ");
        cors_quote(out, value, vn);
        cors_say(out, " is not allowed by Access-Control-Allow-Methods in preflight response.");
        break;
    case NET_CORS_HEADER_REFUSED:
        cors_say(out, "Request header field ");
        cors_quote(out, value, vn);
        cors_say(out, " is not allowed by Access-Control-Allow-Headers in preflight response.");
        break;
    case NET_CORS_SCHEME:
        cors_say(out, "Cross origin requests are only supported for protocol schemes: chrome, chrome-untrusted, data, http, https.");
        break;
    case NET_CORS_SAME_ORIGIN_MODE: cors_say(out, "Request mode is \"same-origin\" but the URL's origin is not same as the request origin."); break;
    default: break;
    }
    if (xhr && (why == NET_CORS_WILDCARD_CREDENTIALS || why == NET_CORS_NO_ALLOW_CREDENTIALS))
        cors_say(out, " The credentials mode of requests initiated by the XMLHttpRequest is controlled by the withCredentials attribute.");
}

/* ---- the headers a script may give a request, and read of a response ---- */

/* one of a comma list's items is CONNECT, TRACE or TRACK */
static int cors_bad_override(const char *v, size_t n) {
    size_t a = 0;
    while (a <= n) {
        size_t b = a;
        while (b < n && v[b] != ',') b++;
        size_t x = a, y = b;
        while (x < y && cors_ws(v[x])) x++;
        while (y > x && cors_ws(v[y - 1])) y--;
        if (cors_is(v + x, y - x, "connect") || cors_is(v + x, y - x, "trace") || cors_is(v + x, y - x, "track")) return 1;
        a = b + 1;
    }
    return 0;
}

int cors_forbidden(const char *name, size_t nn, const char *value, size_t vn) {
    static const char *const names[] = { "accept-charset", "accept-encoding", "access-control-request-headers", "access-control-request-method",
                                         "connection", "content-length", "cookie", "cookie2", "date", "dnt", "expect", "host", "keep-alive",
                                         "origin", "referer", "set-cookie", "te", "trailer", "transfer-encoding", "upgrade", "user-agent", "via" };
    if ((nn >= 6 && cors_is(name, 6, "proxy-")) || (nn >= 4 && cors_is(name, 4, "sec-"))) return 1;
    for (size_t i = 0; i < sizeof names / sizeof names[0]; i++) if (cors_is(name, nn, names[i])) return 1;
    if (cors_is(name, nn, "x-http-method") || cors_is(name, nn, "x-http-method-override") || cors_is(name, nn, "x-method-override"))
        return cors_bad_override(value, vn);
    return 0;
}

int cors_no_cors_header(const char *name, size_t nn, const char *value, size_t vn) {
    if (!cors_is(name, nn, "accept") && !cors_is(name, nn, "accept-language") && !cors_is(name, nn, "content-language") &&
        !cors_is(name, nn, "content-type"))
        return 0;
    return cors_safe_header(name, nn, value, vn);
}

void cors_exposed(const char *head, size_t n, int include, vector<char> *out) {
    vector<char> v;
    if (!cors_all(head, n, "access-control-expose-headers", &v) || !cors_list(&v, 1, out)) {
        clear(*out);
        push(out, '\n');
    }
    static const char *const safe[7] = { "cache-control", "content-language", "content-length", "content-type", "expires", "last-modified", "pragma" };
    int all = !include && cors_holds(out, "*", 1);
    for (int i = 0; i < 7; i++) {
        cors_say(out, safe[i]);
        push(out, '\n');
    }
    size_t at = 0, a, an, w, wn;
    while (all && cors_line_next(head, n, &at, &a, &an, &w, &wn)) {
        for (size_t q = 0; q < an; q++) push(out, cors_low(head[a + q]));
        push(out, '\n');
    }
}
int cors_is_exposed(const vector<char> *exposed, const char *name, size_t nn) {
    if (cors_is(name, nn, "set-cookie") || cors_is(name, nn, "set-cookie2")) return 0;
    vector<char> low;
    for (size_t i = 0; i < nn; i++) push(low, cors_low(name[i]));
    return cors_holds(exposed, data(low), nn);
}

/* ---- the ports, and the errors' names ---- */

int net_port_unsafe(int port) {
    static const uint16_t ports[80] = { 1, 7, 9, 11, 13, 15, 17, 19, 20, 21, 22, 23, 25, 37, 42, 43, 53, 69, 77, 79, 87, 95, 101, 102, 103, 104,
                                        109, 110, 111, 113, 115, 117, 119, 123, 135, 137, 139, 143, 161, 179, 389, 427, 465, 512, 513, 514, 515,
                                        526, 530, 531, 532, 540, 548, 554, 556, 563, 587, 601, 636, 989, 990, 993, 995, 1719, 1720, 1723, 2049,
                                        3659, 4045, 5060, 5061, 6000, 6566, 6665, 6666, 6667, 6668, 6669, 6697, 10080 };
    for (int i = 0; i < 80; i++) if (ports[i] == port) return 1;
    return 0;
}

const char *net_error_name(net_outcome o) {
    switch (o) {
    case NET_OUTCOME_NO_SUCH_FILE: return "net::ERR_FILE_NOT_FOUND";
    case NET_OUTCOME_REFUSED: return "net::ERR_CONNECTION_REFUSED";
    case NET_OUTCOME_UNREACHABLE: return "net::ERR_NAME_NOT_RESOLVED";
    case NET_OUTCOME_TOO_MANY_REDIRECTS: return "net::ERR_TOO_MANY_REDIRECTS";
    case NET_OUTCOME_UNSUPPORTED_SCHEME: return "net::ERR_UNKNOWN_URL_SCHEME";
    case NET_OUTCOME_BAD_URL: return "net::ERR_INVALID_URL";
    case NET_OUTCOME_DECODING_FAILED: return "net::ERR_CONTENT_DECODING_FAILED";
    case NET_OUTCOME_UNSAFE_REDIRECT: return "net::ERR_UNSAFE_REDIRECT";
    case NET_OUTCOME_INVALID_REDIRECT: return "net::ERR_INVALID_REDIRECT";
    case NET_OUTCOME_UNSAFE_PORT: return "net::ERR_UNSAFE_PORT";
    case NET_OUTCOME_HEADERS_TOO_LARGE: return "net::ERR_RESPONSE_HEADERS_TOO_BIG";
    case NET_OUTCOME_CACHE_MISS: return "net::ERR_CACHE_MISS";
    default: return "net::ERR_FAILED";
    }
}
