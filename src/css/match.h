/* src/css/match.h -- what the selector matcher (src/css/css.c) keeps between its tests, and the
   scoping roots of the @scopes an element is in (src/css/match.c). For src/css/css.c alone, which
   src/css/match.c calls back. A unit that includes this has said amb_interface(dom), amb_interface(net)
   and amb_interface(css), or amb_implementation(css). */
#ifndef AMB_CSS_MATCH_H
#define AMB_CSS_MATCH_H
#include <stdint.h>
#include <stddef.h>
#include <vector.pl>

/* the most compounds a complex selector has */
#define CSS_MAXPARTS 32
/* the most keys an element is known by (its type, its id, its classes, its attributes' names) */
#define CSS_MAX_KEYS 32
/* a compound of a complex selector: its place in the selector's text, and the combinator before it (0: it is the first) */
typedef struct css_part { uint32_t start, len; char comb; } css_part;

/* the page's state the pseudo-classes of state read: the element hovered, focused (and
   whether visibly), active, and the URL's target; 0 for none. scope: the scoping root a
   scoped rule is matched under (:scope), 0 for none (the root element then), CSS_NO_SCOPE where no element is
   it. pe: the rule's subject compound is matched with its pseudo-element cut (no :hover quirk for it) */
/* tree: the shadow root of the tree the rule being matched is in (0: the document's), host its host, which
   is featureless to the rule's compounds (CSS Scoping 1, 3.1): only :host, :host() and :host-context()
   match it, and it is the top of the tree, the parent of the root's elements, to the combinators. Above the
   rule's own tree (CSS_ALL_TREES, no host) every tree's host is that to them, an element as any other is.
   has: in a :has(), where another, an &'s, holds of no element (Selectors 4, 14.1, as Chromium). light: the
   :has() asked of the host is of its own tree's elements, not of those of the tree it hosts */
#define CSS_NO_SCOPE 0xffffffffu
#define CSS_ALL_TREES 0xffffffffu
typedef struct css_mstate { uint32_t hover, focus, focus_visible, active, target, scope, pe, tree, host, has, light; } css_mstate;

/* ---- what is kept of a heavy match (src/css/match.c says when) ---- */

/* the match under way keeps what it finds: the matcher asks the functions below first */
extern int css_memo_on;
/* a cascade begins, or is over: nothing is kept, of its matches or of its @scopes' roots */
void css_memo_reset(void);
/* a heavy match begins, its selectors in the text at pool; and is over */
void css_memo_open(const char *pool);
void css_memo_shut(void);
/* one of the complex selectors of the list s[0, n) matches x */
int css_memo_list(const dom_document *d, uint32_t x, const css_mstate *ms, const char *s, size_t n, int depth, int *budget);
/* the compounds parts[0..k) hold of an element that the combinator comb leads to from x (one of them, for a space or a ~) */
int css_memo_before(const dom_document *d, uint32_t x, const css_mstate *ms, const char *s, const css_part *parts, size_t k, char comb, int depth,
                    int *budget);
/* how many of x and its siblings before it (from_end: after it) the list s[0, n) matches, which x is one of; 0 when the tests ran out */
int css_memo_nth(const dom_document *d, uint32_t x, const css_mstate *ms, const char *s, size_t n, int from_end, int depth, int *budget);
/* whether x is known to have what the :has() of the argument s[0, n) asks (-1: not known); and told */
int css_memo_has(uint32_t x, const css_mstate *ms, const char *s, size_t n, int depth);
void css_memo_had(uint32_t x, const css_mstate *ms, const char *s, size_t n, int depth, int holds);
/* the relative selectors of the argument s[0, n) of a :has(), split: how many they are (0: read them as they are written), the
   first's number in *first; the compounds of one by its number, and the combinator it begins with */
uint32_t css_memo_args(const char *s, size_t n, int depth, uint32_t *first);
size_t css_memo_arg(uint32_t q, css_part *parts, char *lead);
/* the close of the (, the [ or the quote at s[i], or n; the end of the name that begins there */
size_t css_memo_close(const char *s, size_t n, size_t i);

/* ---- @scope (Cascade 6, 2.5) ---- */

/* the scoping roots of the @scope sc that x is in the scope of, the nearest first: a list (0: none), of which
   css_scope_next gives the first root and what follows it. ms: the state x and what is above it is asked in, up to its
   host. What was found of the elements before x is kept for the cascade, so that each is asked once; nothing when the
   tests run out */
uint32_t css_scope_roots(const css_style *s, const dom_document *d, uint32_t x, uint32_t sc, const css_mstate *ms, int *budget);
uint32_t css_scope_next(uint32_t list, uint32_t *root);
/* the generations from x up to its scoping root, plus one; no more than 255 */
uint32_t css_scope_far(const dom_document *d, uint32_t x, uint32_t root, const css_mstate *ms);

/* ---- the matcher (src/css/css.c), called back ---- */

/* the comma from i at its level, or n; a complex selector's compounds (at most CSS_MAXPARTS; 0: it is none), a relative one's,
   s[a, b), after the combinator *lead; the close of the (, the [ or the quote at i, or the end of the name there */
size_t css_sel_comma(const char *s, size_t n, size_t i);
size_t css_sel_split(const char *s, size_t n, css_part *parts);
size_t css_sel_relative(const char *s, size_t a, size_t b, css_part *parts, char *lead);
size_t css_sel_close(const char *s, size_t n, size_t i);
/* the key an element has that the compound s[0, n) matches (its kind, 0 for none; its name's length and hash), and x's keys
   (their number, or -1: more than CSS_MAX_KEYS) */
uint32_t css_sel_key(const char *s, size_t n, uint32_t *kl, uint32_t *h);
int css_sel_keys(const dom_document *d, uint32_t x, uint32_t *kind, uint32_t *kl, uint32_t *h);
/* a combinator's way from x in its rule's tree: up, or back */
uint32_t css_sel_up(const dom_document *d, uint32_t x, const css_mstate *ms);
uint32_t css_sel_back(const dom_document *d, uint32_t x, const css_mstate *ms);
/* the compounds parts[0..k), the last x's, hold; a selector list matches x: as css_memo_on has it, or read as it is written */
int css_sel_parts(const dom_document *d, uint32_t x, const css_mstate *ms, const char *s, const css_part *parts, size_t k, int depth, int *budget);
int css_sel_list(const dom_document *d, uint32_t x, const css_mstate *ms, const char *s, size_t n, int depth, int *budget);
int css_sel_each(const dom_document *d, uint32_t x, const css_mstate *ms, const char *s, size_t n, int depth, int *budget);

#endif
