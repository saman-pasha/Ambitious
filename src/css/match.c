/* src/css/match.c -- what the selector matcher (src/css/css.c) keeps between its tests
   (src/css/match.h), and the scoping roots of the @scopes an element is in.

   HEAVY MATCHES. A rule's match reads the selector right to left, a test a compound selector, and
   keeps nothing: most take a few tests. One that takes hundreds asks the same of the same elements
   again and again -- each ancestor of each paragraph whether it is of a parent rule's hundred
   selectors, a list in a list in a list, as nested rules write them, at each of its places -- and so
   does the rule's match of the next element. The matcher makes such a rule's matches with what they
   find kept, for the whole cascade, in which no element changes:
   - of a compound and the element a combinator leads to: whether it holds with all that is before it
     in its selector; for a space and a ~ whether it does of that element or of one beyond it, so that
     the next element's match ends its way up where this one's went before it;
   - of a list (an :is()'s, a :not()'s, an @scope's roots) and an element: whether one of its selectors
     matches. A list is known by its text, wherever it stands: the parent's list in each of a parent's
     hundred nested rules is one, and the & of a & in a & are not two to the power of their depth;
   - of a list (a :has()'s too): its selectors, split; one of many has them filed by a key of their
     subject's (an id, a class, an attribute, a type), as the rules are, so that an element is asked
     those alone whose key it has;
   - of an element and a list: how many of its siblings before it the list matches (:nth-child(An+B of S)).
   A selector's place is its bytes' in the store's text, which only grows. The tables are of a bounded
   size: past it they begin anew, and the tests are made again.

   SCOPES. The scoping roots an element has of an @scope are found as Chromium finds them, down the tree
   and the outer @scope first: those of the element above it that no limit of the scope is met by at
   this one, and the element itself when it matches the scope's roots under one of the outer scope's
   roots; none when the outer scope has none here (a limit of it was passed), and none above the
   outer scope's highest. Kept for each element and @scope, one look at the parent's gives them. */
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include <vector.pl>
#include <amb.pl>

amb_interface(dom);
amb_interface(net);
amb_interface(css);
#include "css.h"
#include "../dom/dom.h"
#include "match.h"

/* ---- a table: four numbers' (the first not 0) to one ---- */

typedef struct css_ment { uint32_t a, b, c, d, v; } css_ment;
typedef struct css_mtab { vector<css_ment> e; uint32_t n; } css_mtab;

static size_t mt_hash(uint32_t a, uint32_t b, uint32_t c, uint32_t d) {
    uint64_t h = ((uint64_t)a << 32 | b) * 0x9e3779b97f4a7c15ull ^ ((uint64_t)c << 32 | d) * 0xc2b2ae3d27d4eb4full;
    h ^= h >> 29;
    h *= 0xbf58476d1ce4e5b9ull;
    return (size_t)(h ^ h >> 32);
}
/* the number of a, b, c, d; -1: none */
static int64_t mt_get(const css_mtab *t, uint32_t a, uint32_t b, uint32_t c, uint32_t d) {
    size_t cap = len(t->e);
    if (!cap) return -1;
    const css_ment *e = data(t->e);
    for (size_t i = mt_hash(a, b, c, d) & (cap - 1); e[i].a; i = (i + 1) & (cap - 1))
        if (e[i].a == a && e[i].b == b && e[i].c == c && e[i].d == d) return e[i].v;
    return -1;
}
/* m put in e, which has room: 1 when it is new there */
static int mt_set(vector<css_ment> *e, css_ment m) {
    size_t cap = len(*e), i = mt_hash(m.a, m.b, m.c, m.d) & (cap - 1);
    for (;; i = (i + 1) & (cap - 1)) {
        css_ment o = at(*e, i);
        if (o.a && (o.a != m.a || o.b != m.b || o.c != m.c || o.d != m.d)) continue;
        (*e)[i] = m;
        return o.a == 0;
    }
}
static int mt_full(const css_mtab *t) { return ((size_t)t->n + 1) * 8 > len(t->e) * 5; }
static void mt_put(css_mtab *t, uint32_t a, uint32_t b, uint32_t c, uint32_t d, uint32_t v) {
    if (mt_full(t)) {
        vector<css_ment> e;
        resize(e, len(t->e) ? 2 * len(t->e) : 1024);
        for (size_t i = 0; i < len(t->e); i++) if (at(t->e, i).a) mt_set(&e, at(t->e, i));
        swap(&t->e, &e);
    }
    css_ment m = { a, b, c, d, v };
    t->n += (uint32_t)mt_set(&t->e, m);
}

/* ---- what is kept of heavy matches ---- */

/* a list of selectors: its first place in the text, its length, how deep in functions it stands (deeper than the matcher
   reads, nothing holds; MEMO_REL more: a :has()'s), another of the same hash; its selectors [first, first + count), filed by
   their keys or not */
typedef struct css_mlist { uint32_t at, n, same, first, count; int depth, filed; } css_mlist;
/* a selector of a list: its compounds, each one's start from the list's; the next one with its key (from 1); the combinator a
   relative one begins with */
typedef struct css_malt { uint32_t parts, nparts, next; char lead; } css_malt;

/* the most places of the table of what was found (20 bytes each), and the most selectors of lists kept: past them a table
   begins anew. A list longer than MEMO_LONGEST is read as it is written; one of more than MEMO_FEW selectors has them filed */
enum { MEMO_MOST = 1 << 20, MEMO_ALTS = 1 << 19, MEMO_LONGEST = 1 << 20, MEMO_FEW = 4 };
/* what an entry of memo_known is of: a compound with what is before it; a list; a :has(), and one of the host's own tree
   (light); a count of siblings before, and after */
enum { MEMO_PART, MEMO_LIST, MEMO_HAS, MEMO_LIGHT, MEMO_NTH, MEMO_NTH_END };
/* what an entry of memo_places is of: a list at its place, or by its text's hash; a function's end */
enum { MEMO_AT = 1, MEMO_TEXT, MEMO_CLOSE };
/* the depth of a list of relative selectors, a :has()'s: this more than it is */
enum { MEMO_REL = 64 };

int css_memo_on;
static uintptr_t memo_pool;
static css_mtab memo_known, memo_places, memo_filed;
static vector<css_mlist> memo_lists;        /* from 1 */
static vector<css_malt> memo_alts;
static vector<css_part> memo_parts;

static css_mtab scope_known;                /* an @scope, an element, its state's tree, a slot's or not: a list of roots */
/* a scoping root of a list: the next, one further up, and the furthest of them */
typedef struct css_mroot { uint32_t root, next, far; } css_mroot;
static vector<css_mroot> scope_list;        /* from 1 */

static void memo_clear(void) {
    memo_known = (css_mtab){0};
    memo_places = (css_mtab){0};
    memo_filed = (css_mtab){0};
    memo_lists = (vector<css_mlist>){0};
    memo_alts = (vector<css_malt>){0};
    memo_parts = (vector<css_part>){0};
}
void css_memo_reset(void) {
    css_memo_on = 0;
    memo_clear();
    scope_known = (css_mtab){0};
    scope_list = (vector<css_mroot>){0};
}
void css_memo_open(const char *pool) {
    memo_pool = (uintptr_t)pool;
    css_memo_on = 1;
    if (len(memo_alts) > MEMO_ALTS || memo_places.n > MEMO_ALTS) memo_clear();
}
void css_memo_shut(void) { css_memo_on = 0; }

/* a place in the text, from 1 */
static uint32_t memo_place(const char *p) { return (uint32_t)((uintptr_t)p - memo_pool) + 1; }

static int64_t memo_get(uint32_t kind, uint32_t what, uint32_t x, const css_mstate *ms) {
    return mt_get(&memo_known, what, x, ms->scope, ms->tree << 4 | (ms->has ? 8u : 0u) | kind);
}
static void memo_put(uint32_t kind, uint32_t what, uint32_t x, const css_mstate *ms, uint32_t v) {
    if (len(memo_known.e) >= MEMO_MOST && mt_full(&memo_known)) memo_known = (css_mtab){0};
    mt_put(&memo_known, what, x, ms->scope, ms->tree << 4 | (ms->has ? 8u : 0u) | kind, v);
}

size_t css_memo_close(const char *s, size_t n, size_t i) {
    if (n - i < 256) return css_sel_close(s, n, i);
    uint32_t here = memo_place(s + i);
    int64_t e = mt_get(&memo_places, here, 0, 0, MEMO_CLOSE);
    if (e >= 0) return i + (size_t)e;
    size_t z = css_sel_close(s, n, i);
    mt_put(&memo_places, here, 0, 0, MEMO_CLOSE, (uint32_t)(z - i));
    return z;
}

/* ---- lists ---- */

/* the selectors of the list t[0, n), split, those of a list of more than a few filed: l's */
static void memo_cut(const char *t, size_t n, uint32_t id, css_mlist *l) {
    l->first = (uint32_t)len(memo_alts);
    for (size_t a = 0; a < n;) {
        size_t b = css_sel_comma(t, n, a);
        css_part ps[CSS_MAXPARTS];
        char lead = 0;
        size_t k = l->depth >= MEMO_REL ? css_sel_relative(t, a, b, ps, &lead) : css_sel_split(t + a, b - a, ps);
        if (k) {
            css_malt m = { (uint32_t)len(memo_parts), (uint32_t)k, 0, lead };
            if (!lead) for (size_t j = 0; j < k; j++) ps[j].start += (uint32_t)a;
            for (size_t j = 0; j < k; j++) push(memo_parts, ps[j]);
            push(memo_alts, m);
        }
        a = b + 1;
    }
    l->count = (uint32_t)len(memo_alts) - l->first;
    l->filed = l->count > MEMO_FEW && l->depth < MEMO_REL;
    for (uint32_t q = l->first; l->filed && q < l->first + l->count; q++) {
        css_malt m = at(memo_alts, q);
        css_part p = at(memo_parts, m.parts + m.nparts - 1);
        uint32_t kl, h, kind = css_sel_key(t + p.start, p.len, &kl, &h);
        int64_t was = mt_get(&memo_filed, id, kind, kl, h);
        memo_alts[q].next = was > 0 ? (uint32_t)was : 0;
        mt_put(&memo_filed, id, kind, kl, h, q + 1);
    }
}
/* the number of the list s[0, n), that of the first one of its text; 0 when it is not kept */
static uint32_t memo_list(const char *s, size_t n, int depth) {
    uint32_t here = memo_place(s), h = 2166136261u;
    int64_t got = mt_get(&memo_places, here, (uint32_t)n, (uint32_t)depth, MEMO_AT);
    if (got >= 0) return (uint32_t)got;
    if (n > MEMO_LONGEST) return 0;
    for (size_t i = 0; i < n; i++) { h ^= (uint8_t)s[i]; h *= 16777619u; }
    h |= 1;
    int64_t first = mt_get(&memo_places, h, (uint32_t)n, (uint32_t)depth, MEMO_TEXT);
    uint32_t id = first > 0 ? (uint32_t)first : 0;
    while (id && memcmp(s + ((ptrdiff_t)at(memo_lists, id).at - (ptrdiff_t)here), s, n) != 0) id = at(memo_lists, id).same;
    if (!id) {
        css_mlist l = { here, (uint32_t)n, first > 0 ? (uint32_t)first : 0, 0, 0, depth, 0 };
        if (!len(memo_lists)) push(memo_lists, l);
        id = (uint32_t)len(memo_lists);
        memo_cut(s, n, id, &l);
        push(memo_lists, l);
        mt_put(&memo_places, h, (uint32_t)n, (uint32_t)depth, MEMO_TEXT, id);
    }
    mt_put(&memo_places, here, (uint32_t)n, (uint32_t)depth, MEMO_AT, id);
    return id;
}

/* the selector q of a list whose text is at t matches x */
static int memo_alt(const dom_document *d, uint32_t x, const css_mstate *ms, const char *t, uint32_t q, int depth, int *budget) {
    css_malt m = at(memo_alts, q);
    css_part ps[CSS_MAXPARTS];
    for (uint32_t j = 0; j < m.nparts; j++) ps[j] = at(memo_parts, m.parts + j);
    return css_sel_parts(d, x, ms, t, ps, m.nparts, depth, budget);
}
/* one of a list's selectors of one key matches x: got, the first of them (from 1; none: 0 or less) */
static int memo_chain(const dom_document *d, uint32_t x, const css_mstate *ms, const char *t, int64_t got, int depth, int *budget) {
    for (uint32_t q = got > 0 ? (uint32_t)got : 0; q && *budget >= 0; q = at(memo_alts, q - 1).next)
        if (memo_alt(d, x, ms, t, q - 1, depth, budget)) return 1;
    return 0;
}
int css_memo_list(const dom_document *d, uint32_t x, const css_mstate *ms, const char *s, size_t n, int depth, int *budget) {
    uint32_t l = memo_list(s, n, depth);
    if (!l) return css_sel_each(d, x, ms, s, n, depth, budget);
    int64_t got = memo_get(MEMO_LIST, l, x, ms);
    if (got >= 0) return (int)got;
    css_mlist m = at(memo_lists, l);
    const char *t = s + ((ptrdiff_t)m.at - (ptrdiff_t)memo_place(s));
    uint32_t kind[CSS_MAX_KEYS], kl[CSS_MAX_KEYS], h[CSS_MAX_KEYS];
    int ok = 0, nk = m.filed ? css_sel_keys(d, x, kind, kl, h) : -1;
    if (nk < 0) for (uint32_t q = 0; q < m.count && !ok && *budget >= 0; q++) ok = memo_alt(d, x, ms, t, m.first + q, depth, budget);
    else {
        ok = memo_chain(d, x, ms, t, mt_get(&memo_filed, l, 0, 0, 0), depth, budget);
        for (int q = 0; q < nk && !ok && *budget >= 0; q++) ok = memo_chain(d, x, ms, t, mt_get(&memo_filed, l, kind[q], kl[q], h[q]), depth, budget);
    }
    if (*budget < 0) return 0;
    memo_put(MEMO_LIST, l, x, ms, (uint32_t)ok);
    return ok;
}

/* ---- combinators ---- */

int css_memo_before(const dom_document *d, uint32_t x, const css_mstate *ms, const char *s, const css_part *parts, size_t k, char comb, int depth,
                    int *budget) {
    uint32_t what = memo_place(s + parts[k - 1].start), asked = 0;
    int back = comb == '+' || comb == '~', far = comb != '+' && comb != '>';
    uint32_t y = back ? css_sel_back(d, x, ms) : css_sel_up(d, x, ms), first = y;
    int64_t got = 0;
    while (y) {
        got = memo_get(MEMO_PART, what, y, ms);
        if (got >= 0) break;
        got = css_sel_parts(d, y, ms, s, parts, k, depth, budget);
        if (*budget < 0) return 0;
        asked++;
        if (got || !far) break;
        y = back ? css_sel_back(d, y, ms) : css_sel_up(d, y, ms);
    }
    /* so it is of each of them that was asked on the way */
    for (y = first; asked; asked--) {
        memo_put(MEMO_PART, what, y, ms, (uint32_t)got);
        y = back ? css_sel_back(d, y, ms) : css_sel_up(d, y, ms);
    }
    return (int)got;
}

/* ---- :nth-child(An+B of S), :has() ---- */

static uint32_t memo_beside(const dom_document *d, uint32_t x, int after) {
    uint32_t y = x;
    do y = after ? d->node[y].next_sibling : d->node[y].prev_sibling;
    while (y && d->node[y].kind != DOM_NODE_KIND_ELEMENT);
    return y;
}
int css_memo_nth(const dom_document *d, uint32_t x, const css_mstate *ms, const char *s, size_t n, int from_end, int depth, int *budget) {
    uint32_t l = memo_list(s, n, depth), kind = from_end ? MEMO_NTH_END : MEMO_NTH, y = x;
    int64_t c = l ? memo_get(kind, l, x, ms) : -1;
    if (c >= 0) return (int)c;
    for (;;) {
        uint32_t p = memo_beside(d, y, from_end);
        c = !p ? 0 : l ? memo_get(kind, l, p, ms) : -1;
        if (c >= 0) break;
        y = p;
    }
    for (;; y = memo_beside(d, y, !from_end)) {
        c += css_memo_list(d, y, ms, s, n, depth, budget);
        if (*budget < 0) return 0;
        if (l) memo_put(kind, l, y, ms, (uint32_t)c);
        if (y == x) return (int)c;
    }
}

uint32_t css_memo_args(const char *s, size_t n, int depth, uint32_t *first) {
    uint32_t l = memo_list(s, n, depth + MEMO_REL);
    if (!l) return 0;
    *first = at(memo_lists, l).first;
    return at(memo_lists, l).count;
}
size_t css_memo_arg(uint32_t q, css_part *parts, char *lead) {
    css_malt m = at(memo_alts, q);
    for (uint32_t j = 0; j < m.nparts; j++) parts[j] = at(memo_parts, m.parts + j);
    *lead = m.lead;
    return m.nparts;
}
int css_memo_has(uint32_t x, const css_mstate *ms, const char *s, size_t n, int depth) {
    uint32_t l = memo_list(s, n, depth + MEMO_REL);
    return l ? (int)memo_get(ms->light ? MEMO_LIGHT : MEMO_HAS, l, x, ms) : -1;
}
void css_memo_had(uint32_t x, const css_mstate *ms, const char *s, size_t n, int depth, int holds) {
    uint32_t l = memo_list(s, n, depth + MEMO_REL);
    if (l) memo_put(ms->light ? MEMO_LIGHT : MEMO_HAS, l, x, ms, (uint32_t)holds);
}

/* ---- @scope ---- */

/* the element above x on the way to an @scope's roots: its parent, or the host of the shadow tree it is at the top of; past
   the host of the rule's tree too, up through the trees around it, whose elements the state m, x's, is then for: as Chromium
   walks them, so that a root may be outside the tree, where :scope is none of the tree's elements (measured) */
static uint32_t scope_up(const dom_document *d, uint32_t x, css_mstate *m) {
    if (m->host && x == m->host) m->tree = m->host = 0;
    uint32_t p = d->node[x].parent;
    return p && d->node[p].kind == DOM_NODE_KIND_ELEMENT ? p : p ? dom_shadow_root_host(d, p) : 0;
}
uint32_t css_scope_far(const dom_document *d, uint32_t x, uint32_t root, const css_mstate *ms) {
    css_mstate m = *ms;
    uint32_t gen = 1;
    for (uint32_t e = x; e && e != root && gen < 255; gen++) e = scope_up(d, e, &m);
    return gen;
}
uint32_t css_scope_next(uint32_t list, uint32_t *root) {
    css_mroot r = at(scope_list, list);
    *root = r.root;
    return r.next;
}
/* the list of the root x and, further up, those of next */
static uint32_t scope_push(uint32_t x, uint32_t next) {
    css_mroot r = { x, next, x };
    if (!len(scope_list)) push(scope_list, r);
    if (next) r.far = at(scope_list, next).far;
    push(scope_list, r);
    return (uint32_t)len(scope_list) - 1;
}

/* an element on the way up from the one asked of, and the state it is asked in: the tree of the rule and its host */
typedef struct css_mway { uint32_t node, tree, host; } css_mway;

/* the element at w is a limit of the @scope sc under its root (Cascade 6, 2.5) */
static int scope_limited(const css_style *s, const dom_document *d, const css_mway *w, uint32_t sc, uint32_t root, const css_mstate *ms,
                         const css_mstate *slot, int *budget) {
    amb_span et = s->cscope[sc].limits;
    if (!et.len) return 0;
    css_mstate m = *ms;
    m.tree = w->tree;
    m.host = w->host;
    if (slot && root == slot->host) m = *slot;
    m.pe = 0;
    m.scope = root;
    return css_sel_list(d, w->node, &m, text_ptr(s, et), et.len, 0, budget);
}
/* those of the scoping roots above, a list, of sc that the element at w is no limit under */
static uint32_t scope_kept(const css_style *s, const dom_document *d, const css_mway *w, uint32_t sc, uint32_t above, const css_mstate *ms,
                           const css_mstate *slot, int *budget) {
    if (!s->cscope[sc].limits.len) return above;
    vector<uint32_t> kept;
    int all = 1;
    for (uint32_t q = above; q && *budget >= 0;) {
        uint32_t root;
        q = css_scope_next(q, &root);
        if (scope_limited(s, d, w, sc, root, ms, slot, budget)) all = 0;
        else push(kept, root);
    }
    if (all) return above;
    uint32_t got = 0;
    for (size_t k = len(kept); k-- > 0;) got = scope_push(at(kept, k), got);
    return got;
}
/* the roots of the @scope sc at the element at w: above, a list, those of the element above it; outer those of the @scope that
   sc is in, at this element */
static uint32_t scope_at(const css_style *s, const dom_document *d, const css_mway *w, uint32_t sc, uint32_t above, uint32_t outer,
                         const css_mstate *ms, const css_mstate *slot, int *budget) {
    amb_span st = s->cscope[sc].start;
    int in = s->cscope[sc].parent != 0, is = 0;
    uint32_t got = 0;
    if (--*budget < 0 || (in && !outer)) return 0;
    if (above && !(in && at(scope_list, outer).far == w->node)) got = scope_kept(s, d, w, sc, above, ms, slot, budget);
    css_mstate m = *ms;
    m.tree = w->tree;
    m.host = w->host;
    m.pe = 0;
    if (!st.len) is = w->node == s->cscope[sc].host.index;
    else if (!in) is = css_sel_list(d, w->node, &m, text_ptr(s, st), st.len, 0, budget);
    else for (uint32_t o = outer; o && !is && *budget >= 0;) {
        o = css_scope_next(o, &m.scope);
        is = css_sel_list(d, w->node, &m, text_ptr(s, st), st.len, 0, budget);
    }
    /* it may be a limit under itself (@scope (.a) to (.a)) */
    if (is && !scope_limited(s, d, w, sc, w->node, ms, slot, budget)) got = scope_push(w->node, got);
    return got;
}
uint32_t css_scope_roots(const css_style *s, const dom_document *d, uint32_t x, uint32_t sc, const css_mstate *ms, const css_mstate *slot, int *budget) {
    uint32_t sl = slot ? 1 : 0;
    int64_t got = mt_get(&scope_known, sc, x, ms->tree, sl);
    if (got >= 0) return (uint32_t)got;
    if (scope_known.n > MEMO_MOST / 2 || len(scope_list) > MEMO_MOST) {
        scope_known = (css_mtab){0};
        scope_list = (vector<css_mroot>){0};
    }
    vector<uint32_t> in;                    /* sc, the @scope it is in, the one that is in ... */
    for (uint32_t c = sc; c; c = s->cscope[c].parent) push(in, c);
    vector<css_mway> way;                   /* x and the elements above it, up to one whose roots are known */
    css_mstate m = *ms;
    for (uint32_t e = x; e; e = scope_up(d, e, &m)) {
        css_mway w = { e, m.tree, m.host };
        push(way, w);
        if (e != x && mt_get(&scope_known, sc, e, m.tree, sl) >= 0) break;
    }
    for (size_t k = len(in); k-- > 0;) {
        uint32_t c = at(in, k);
        got = 0;
        for (size_t i = len(way); i-- > 0;) {
            css_mway w = at(way, i);
            uint32_t above = (uint32_t)got;
            got = mt_get(&scope_known, c, w.node, w.tree, sl);
            if (got >= 0) continue;
            int64_t outer = k + 1 < len(in) ? mt_get(&scope_known, at(in, k + 1), w.node, w.tree, sl) : 0;
            got = scope_at(s, d, &w, c, above, outer > 0 ? (uint32_t)outer : 0, ms, slot, budget);
            if (*budget < 0) return 0;
            mt_put(&scope_known, c, w.node, w.tree, sl, (uint32_t)got);
        }
    }
    return (uint32_t)got;
}
