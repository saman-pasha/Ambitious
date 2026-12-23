/* src/css/nesting.c -- nested rules for the cascade (CSS Nesting 1; src/css/nesting.h): text in, text
   out, no store. The cascade's matcher reads a selector's text (src/css/css.c), and its index and the
   reasoner's facts take a rule by it, so a nested rule is given the selector that says alone what it
   matches: the parent rule's in the place of its &.
   THE &. It is :is() of the parent's list (CSS Nesting 1, 3.1), and is written shorter where that says
   the same, with the same specificity: a parent of one compound selector is joined to the & 's
   (.a { .b & { } } .b .a, .a { &:hover { } } .a:hover); one of several joined where the & is in the
   first compound of a selector that is relative to nothing (.a .b { & > .c { } } .a .b > .c, but
   .a .b { .q & { } } .q :is(.a .b)); a list alone in a :is(), :where() or :not() given as a list. A
   type selector stands first in its compound, and two of them do not join (div { span& { } }
   span:is(div)), nor do a :host pseudo-class and a :has(), which would then ask of the shadow tree what
   Chromium asks of the host's own (:host { &:has(p) { } } :is(:host):has(p)), nor a * and a function: a *
   alone holds of no host, before others it says nothing (* { &:not(:has(p)) { } } :is(*):not(:has(p))).
   Nor does a parent with an & of its own, an @scope's scoping root: a shadow tree's host is one to an &
   that is a function's whole argument alone (@scope { & { > p { } } } :is(&) > p).
   The selector lists are read by the CSSOM's parser (css_om_selector, src/css/cssom.c), Chromium's
   canonical text of them being what is resolved here. */
#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include <vector.pl>
#include "cssom.h"
#include "nesting.h"

/* the most a list's resolved text may be: each & of a list's writes the parent's list again, so nested
   rules of several &s grow it as fast as their depth */
enum { NEST_MOST = 262144, NEST_PARTS = 32, NEST_DEPTH = 32 };

/* ---- text ---- */

static int nest_ws(char c) { return c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\f'; }
static int nest_name(char c) {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-' || c == '_' || (unsigned char)c >= 0x80;
}
static int nest_hex(char c) { return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F'); }
static char nest_low(char c) { return c >= 'A' && c <= 'Z' ? (char)(c + 32) : c; }
static int nest_is(const char *s, size_t n, const char *w) {
    size_t k = strlen(w);
    if (n != k) return 0;
    for (size_t i = 0; i < k; i++) if (nest_low(s[i]) != w[i]) return 0;
    return 1;
}
/* past the escape at i (CSS Syntax 3, 4.3.7): a backslash and a character, or up to six hex digits and one white space (a
   line's end of two characters one) */
static size_t nest_escape(const char *s, size_t n, size_t i) {
    i++;
    if (i >= n) return n;
    if (!nest_hex(s[i])) return i + 1;
    for (int k = 0; k < 6 && i < n && nest_hex(s[i]); k++) i++;
    if (i + 1 < n && s[i] == '\r' && s[i + 1] == '\n') return i + 2;
    return i < n && nest_ws(s[i]) ? i + 1 : i;
}
/* the text ends in the hex digits of an escape, which white space after it would end, as a part of it */
static int nest_escaped(const char *s, size_t n) {
    size_t k = n, b;
    while (k > 0 && n - k < 6 && nest_hex(s[k - 1])) k--;
    if (k == n || k == 0 || s[k - 1] != '\\') return 0;
    for (b = k - 1; b > 0 && s[b - 1] == '\\';) b--;
    return (k - 1 - b) % 2 == 0;            /* the backslash is no escape's second character itself */
}
/* past the name (an ident's characters and escapes) at i */
static size_t nest_word(const char *s, size_t n, size_t i) {
    while (i < n) {
        if (nest_name(s[i])) i++;
        else if (s[i] == '\\') i = nest_escape(s, n, i);
        else break;
    }
    return i;
}
/* past the string at i: a line's end ends one too (a bad string) */
static size_t nest_string(const char *s, size_t n, size_t i) {
    char q = s[i];
    i++;
    while (i < n && s[i] != q && s[i] != '\n' && s[i] != '\r' && s[i] != '\f') i += s[i] != '\\' ? 1 : i + 2 < n && s[i + 1] == '\r' && s[i + 2] == '\n' ? 3 : 2;
    return i < n ? i + 1 : n;
}
/* the ( at i opens an unquoted url(), whose text no quote or bracket in it parts */
static int nest_url(const char *s, size_t n, size_t i) {
    if (i < 3 || !nest_is(s + i - 3, 3, "url") || (i > 3 && nest_name(s[i - 4]))) return 0;
    i++;
    while (i < n && nest_ws(s[i])) i++;
    return i < n && s[i] != '"' && s[i] != '\'';
}
/* past what begins at i: a string, an escape, a block in brackets with all it holds (*closed 0: it is not closed), or a
   character */
static size_t nest_past(const char *s, size_t n, size_t i, int *closed) {
    char c = s[i];
    *closed = 1;
    if (c == '\\') return nest_escape(s, n, i);
    if (c == '"' || c == '\'') return nest_string(s, n, i);
    if (c != '(' && c != '[' && c != '{') return i + 1;
    vector<char> st;                       /* the brackets open, each by what closes it */
    while (i < n) {
        c = s[i];
        if (c == '\\') { i = nest_escape(s, n, i); continue; }
        if (c == '"' || c == '\'') { i = nest_string(s, n, i); continue; }
        if (c == '(' && nest_url(s, n, i)) {
            while (i < n && s[i] != ')') i += s[i] == '\\' ? 2 : 1;
            if (i < n && len(st) == 0) return i + 1;
            i++;
            continue;
        }
        if (c == '(') push(st, ')');
        else if (c == '[') push(st, ']');
        else if (c == '{') push(st, '}');
        else if (len(st) && c == st[len(st) - 1]) {
            pop(st);
            if (len(st) == 0) return i + 1;
        }
        i++;
    }
    *closed = 0;
    return n;
}

/* ---- a block's items ---- */

/* the ; or the { (not a custom property's value's: braces 0) from i at its level, or n */
static size_t nest_stop(const char *s, size_t n, size_t i, int braces) {
    int closed;
    while (i < n && s[i] != ';' && !(braces && s[i] == '{')) i = nest_past(s, n, i, &closed);
    return i < n ? i : n;
}
int css_nest_item(const char *s, size_t n, size_t *pi, css_nitem *it) {
    size_t i = *pi;
    memset(it, 0, sizeof *it);
    while (i < n && (nest_ws(s[i]) || s[i] == ';')) i++;
    if (i >= n) { *pi = n; return CSS_ITEM_END; }
    size_t e;
    if (s[i] == '@') {
        it->kind = CSS_ITEM_AT;
        it->na = i + 1;
        it->nb = nest_word(s, n, i + 1);
        it->a = it->nb;
        e = nest_stop(s, n, it->nb, 1);
    } else {
        /* a declaration is a name and a colon with no block before its ;, but a custom property's value takes anything */
        size_t w = nest_word(s, n, i), c = w;
        while (c < n && nest_ws(s[c])) c++;
        int custom = w > i + 2 && s[i] == '-' && s[i + 1] == '-' && c < n && s[c] == ':';
        /* a function begins neither: what is up to the ; is read past (as Chromium's parser does) */
        int fn = w > i && w < n && s[w] == '(' && !(s[i] >= '0' && s[i] <= '9') && !nest_url(s, n, w);
        e = nest_stop(s, n, i, !custom && !fn);
        it->kind = e < n && s[e] == '{' ? CSS_ITEM_RULE : CSS_ITEM_DECL;
        it->a = i;
    }
    it->b = e;
    if (e < n && s[e] == '{') {
        int closed;
        size_t end = nest_past(s, n, e, &closed);
        it->block = 1;
        it->ba = e + 1;
        it->bb = closed ? end - 1 : n;
        *pi = end;
    } else *pi = e < n ? e + 1 : n;
    return it->kind;
}

size_t css_nest_lead(const char *s, size_t n) {
    size_t i = 0;
    css_nitem it;
    for (;;) {
        size_t at = i;
        int k = css_nest_item(s, n, &i, &it);
        if (k == CSS_ITEM_END) return n;
        if (k != CSS_ITEM_DECL) return at;
    }
}

/* ---- selectors: their parts ---- */

/* the comma from i at its level, or n */
static size_t nest_comma(const char *s, size_t n, size_t i) {
    int closed;
    while (i < n && s[i] != ',') i = nest_past(s, n, i, &closed);
    return i < n ? i : n;
}
/* past the compound selector at i */
static size_t nest_compound_end(const char *s, size_t n, size_t i) {
    int closed;
    while (i < n && !nest_ws(s[i]) && s[i] != '>' && s[i] != '+' && s[i] != '~') i = nest_past(s, n, i, &closed);
    return i < n ? i : n;
}
/* the compound selectors of a complex one: their count, and the last one's start */
static size_t nest_parts(const char *s, size_t n, size_t *last) {
    size_t i = 0, k = 0;
    *last = 0;
    while (i < n) {
        while (i < n && (nest_ws(s[i]) || s[i] == '>' || s[i] == '+' || s[i] == '~')) i++;
        if (i >= n) break;
        *last = i;
        i = nest_compound_end(s, n, i);
        k++;
    }
    return k;
}
/* a compound selector's type selector's length (* one too), 0 for none */
static size_t nest_type(const char *s, size_t n) {
    if (n && s[0] == '*') return 1;
    return nest_word(s, n, 0);
}
/* the text names an & (in a function's argument or not) */
static int nest_amp(const char *s, size_t n) {
    for (size_t i = 0; i < n;) {
        if (s[i] == '&') return 1;
        if (s[i] == '\\') i = nest_escape(s, n, i);
        else if (s[i] == '"' || s[i] == '\'') i = nest_string(s, n, i);
        else i++;
    }
    return 0;
}
/* the text names :scope */
static int nest_scoped(const char *s, size_t n) {
    for (size_t i = 0; i < n;) {
        if (s[i] == ':' && i + 6 <= n && nest_is(s + i + 1, 5, "scope") && nest_word(s, n, i + 1) == i + 6) return 1;
        if (s[i] == '\\') i = nest_escape(s, n, i);
        else if (s[i] == '"' || s[i] == '\'') i = nest_string(s, n, i);
        else i++;
    }
    return 0;
}
int css_nest_names(const char *s, size_t n) { return nest_amp(s, n) || nest_scoped(s, n); }
/* a selector's subject is a pseudo-element: a :: outside its functions' arguments */
static int nest_pseudo(const char *s, size_t n) {
    int closed;
    for (size_t i = 0; i < n; i = nest_past(s, n, i, &closed)) {
        if (s[i] != ':') continue;
        if (i + 1 < n && s[i + 1] == ':') return 1;
        size_t e = nest_word(s, n, i + 1);
        if (nest_is(s + i + 1, e - i - 1, "before") || nest_is(s + i + 1, e - i - 1, "after") || nest_is(s + i + 1, e - i - 1, "first-line") ||
            nest_is(s + i + 1, e - i - 1, "first-letter")) return 1;
    }
    return 0;
}

/* what of a compound selector tells how a shadow tree's host is asked it: of its own simple selectors (none in a
   function's argument) a :host pseudo-class, 1, a :has(), 2; it is a * alone, which holds of no host, 4; it has a
   function, 8; an &, 16 */
static int nest_hosts(const char *s, size_t n) {
    int got = n == 1 && s[0] == '*' ? 4 : 0, closed;
    for (size_t i = 0; i < n; i = nest_past(s, n, i, &closed)) {
        if (s[i] == '&') got |= 16;
        if (s[i] != ':') continue;
        size_t e = nest_word(s, n, i + 1);
        if (nest_is(s + i + 1, e - i - 1, "host") || nest_is(s + i + 1, e - i - 1, "host-context")) got |= 1;
        else if (nest_is(s + i + 1, e - i - 1, "has")) got |= 2;
        if (e < n && s[e] == '(') got |= 8;
    }
    return got;
}

void css_nest_add(css_nest *p, const char *s, size_t n) {
    if (nest_pseudo(s, n)) return;
    append_range(p->t, s, n);
    if (nest_escaped(s, n)) push(p->t, ' ');            /* what is written after it does not end its last escape */
    push(p->ends, (uint32_t)len(p->t));
}

/* ---- the & ---- */

/* the parent's list, a comma between its selectors */
static void nest_list(const css_nest *p, vector<char> *out) {
    size_t a = 0;
    for (size_t k = 0; k < len(p->ends); k++) {
        size_t b = p->ends[k];
        if (k) append_range(*out, ", ", 2);
        append_range(*out, data(p->t) + a, b - a);
        a = b;
    }
}
static void nest_is_list(const css_nest *p, vector<char> *out) {
    append_range(*out, ":is(", 4);
    nest_list(p, out);
    push(*out, ')');
}

static void nest_complex(const css_nest *p, const char *s, size_t n, int relative, int depth, vector<char> *out);

/* a function's argument a[0, n), its name f, with the &s in it: of a list each selector (a :has()'s relative to the
   element it is asked of, so that nothing before the parent's last compound may be joined there); an :nth-child()'s after
   its of; another's (:host(), ::slotted()) a compound selector */
static void nest_args(const css_nest *p, const char *f, size_t fn, const char *a, size_t n, int depth, vector<char> *out) {
    int has = nest_is(f, fn, "has"), nth = nest_is(f, fn, "nth-child") || nest_is(f, fn, "nth-last-child");
    if (!nest_amp(a, n) || depth > NEST_DEPTH) { append_range(*out, a, n); return; }
    size_t i = 0;
    if (nth) {
        while (i + 4 <= n && memcmp(a + i, " of ", 4) != 0) i++;
        i = i + 4 <= n ? i + 4 : n;
        append_range(*out, a, i);
    } else if (!has && !nest_is(f, fn, "is") && !nest_is(f, fn, "where") && !nest_is(f, fn, "not") && !nest_is(f, fn, "-webkit-any")) {
        nest_complex(p, a, n, 1, depth + 1, out);
        return;
    }
    int k = 0;
    while (i < n && len(*out) <= NEST_MOST) {
        size_t b = nest_comma(a, n, i);
        while (i < b && nest_ws(a[i])) i++;
        if (k++) append_range(*out, ", ", 2);
        if (!has && b == i + 1 && a[i] == '&' && len(p->ends)) nest_list(p, out);
        else nest_complex(p, a + i, b - i, has, depth + 1, out);
        i = b + 1;
    }
}

/* a compound selector's text s[i, n) past its type selector, its functions' arguments resolved, its &s given: the first
   by join (the parent's one compound's text past its type, where it may be joined; *joined then), the others, and where
   it may not, by :is() -- but a parent of one compound with no type by itself each time. What comes to more than NEST_MOST
   is written no further: its rule is dropped */
static void nest_rest(const css_nest *p, const char *s, size_t i, size_t n, const char *join, size_t jn, int again, int depth, vector<char> *out) {
    int given = join == 0, closed;
    while (i < n && len(*out) <= NEST_MOST) {
        if (s[i] == '&') {
            if (!given || again) append_range(*out, join, jn);
            else nest_is_list(p, out);
            given = 1;
            i++;
            continue;
        }
        if (s[i] == ':') {
            size_t f = i + 1;
            while (f < n && s[f] == ':') f++;
            size_t e = nest_word(s, n, f);
            append_range(*out, s + i, e - i);
            if (e < n && s[e] == '(') {
                size_t end = nest_past(s, n, e, &closed);
                push(*out, '(');
                nest_args(p, s + f, e - f, s + e + 1, (closed ? end - 1 : end) - e - 1, depth, out);
                push(*out, ')');
                e = end;
            }
            i = e;
            continue;
        }
        size_t e = nest_past(s, n, i, &closed);
        append_range(*out, s + i, e - i);
        i = e;
    }
}
/* a compound selector s[0, n) with its &s given. first: it is the first of a selector relative to nothing, with room for
   `room` compounds more before it, so that a parent of several may be joined there */
static void nest_compound(const css_nest *p, const char *s, size_t n, int first, size_t room, int depth, vector<char> *out) {
    size_t tl = nest_type(s, n);
    int amp = 0, closed;
    for (size_t i = tl; i < n; i = nest_past(s, n, i, &closed)) if (s[i] == '&') amp = 1;
    if (!amp || len(p->ends) != 1) {
        append_range(*out, s, tl);
        nest_rest(p, s, tl, n, 0, 0, 0, depth, out);
        return;
    }
    const char *q = data(p->t);
    size_t qn = p->ends[0], last, k = nest_parts(q, qn, &last), qt = nest_type(q + last, qn - last);
    int mine = nest_hosts(s, n), its = nest_hosts(q + last, qn - last);
    if ((k > 1 && (!first || k - 1 > room)) || (tl && qt) || (mine & 1 && its & 2) || (mine & 2 && its & 1) || (mine & 8 && its & 4) || its & 16) {
        append_range(*out, s, tl);
        nest_rest(p, s, tl, n, 0, 0, 0, depth, out);
        return;
    }
    append_range(*out, q, last);
    if (tl) append_range(*out, s, tl);
    else append_range(*out, q + last, qt);
    nest_rest(p, s, tl, n, q + last + qt, qn - last - qt, k == 1 && !qt, depth, out);
}
/* a complex selector s[0, n), canonical, with its &s given, into out; relative: to what is not written in it */
static void nest_complex(const css_nest *p, const char *s, size_t n, int relative, int depth, vector<char> *out) {
    size_t i = 0, last, k = nest_parts(s, n, &last);
    int first = 1;
    while (i < n && len(*out) <= NEST_MOST) {
        char comb = 0;
        while (i < n && (nest_ws(s[i]) || s[i] == '>' || s[i] == '+' || s[i] == '~')) { if (!nest_ws(s[i])) comb = s[i]; i++; }
        if (i >= n) break;
        if (!first) push(*out, ' ');
        if (comb) { push(*out, comb); push(*out, ' '); }
        size_t e = nest_compound_end(s, n, i);
        nest_compound(p, s + i, e - i, first && !relative && !comb, k < NEST_PARTS ? NEST_PARTS - k : 0, depth, out);
        first = 0;
        i = e;
    }
}

/* a canonical selector of an @scope's rule, of its limits, or of another's roots in it: below the scoping root where a
   combinator leads it or it names neither & nor :scope */
static void nest_in_scope(const char *s, size_t n, vector<char> *out) {
    if (n && (s[0] == '>' || s[0] == '+' || s[0] == '~' || !css_nest_names(s, n))) append_range(*out, ":where(:scope) ", 15);
    append_range(*out, s, n);
}

int css_nest_selectors(int where, const css_nest *p, const char *s, size_t n, vector<char> *out, vector<uint32_t> *ends) {
    vector<char> can;
    if (!css_om_selector(s, n, where == CSS_NEST_RULE ? 1 : where == CSS_NEST_SCOPE ? 2 : 0, p->prefixes ? CSS_SEL_PREFIX : 0, &can)) return 0;
    const char *c = data(can);
    size_t cn = len(can), i = 0;
    while (i < cn) {
        size_t b = nest_comma(c, cn, i);
        while (i < b && nest_ws(c[i])) i++;
        if (where == CSS_NEST_RULE) nest_complex(p, c + i, b - i, 0, 0, out);
        else if (where == CSS_NEST_SCOPE) nest_in_scope(c + i, b - i, out);
        else append_range(*out, c + i, b - i);
        if (len(*out) > NEST_MOST) return 0;
        push(*ends, (uint32_t)len(*out));
        i = b + 1;
    }
    return len(*ends) > 0;
}
int css_nest_scope(int where, const css_nest *p, int limits, const char *s, size_t n, vector<char> *out) {
    vector<char> can;
    if (limits) where = CSS_NEST_SCOPE;
    if (!css_om_selector(s, n, where == CSS_NEST_RULE || where == CSS_NEST_ROOTS ? 1 : where == CSS_NEST_SCOPE ? 2 : 0,
                         CSS_SEL_PRELUDE | (p->prefixes ? CSS_SEL_PREFIX : 0), &can)) return 0;
    const char *c = data(can);
    size_t cn = len(can), i = 0;
    int k = 0;
    while (i < cn) {
        size_t b = nest_comma(c, cn, i);
        while (i < b && nest_ws(c[i])) i++;
        if (k++) append_range(*out, ", ", 2);
        if (where == CSS_NEST_RULE) nest_complex(p, c + i, b - i, 0, 0, out);
        else if (where == CSS_NEST_SCOPE) nest_in_scope(c + i, b - i, out);
        else append_range(*out, c + i, b - i);
        if (len(*out) > NEST_MOST) return 0;
        i = b + 1;
    }
    return k > 0;
}
