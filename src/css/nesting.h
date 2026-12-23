/* src/css/nesting.h -- nested rules for the cascade (CSS Nesting 1): a style rule's block read as
   declarations and rules in their order, and a nested rule's selectors made ones that stand alone
   (src/css/nesting.c); src/css/css.c makes the records. Include it after <vector.pl>. */
#ifndef AMB_NESTING_H
#define AMB_NESTING_H
#include <stdint.h>
#include <stddef.h>

/* the rule a nested rule is in, to its &: its selectors that stand alone, one after another in t, each
   ending at its place in ends (one whose subject is a pseudo-element is none of them: an & is an
   element). prefixes: the sheet has an @namespace, and a selector may have a prefix */
typedef struct css_nest {
    vector<char> t;
    vector<uint32_t> ends;
    int prefixes;
} css_nest;
/* a selector of that rule added */
void css_nest_add(css_nest *p, const char *s, size_t n);

/* where a rule stands: outside every style rule and @scope, in a style rule's block (or a grouping
   rule's in one), in an @scope's; an @scope's roots alone (css_nest_scope) in a style rule's in an
   @scope, read as a style rule's nested selectors there, their & left (that scope's :scope) */
enum { CSS_NEST_NONE, CSS_NEST_RULE, CSS_NEST_SCOPE, CSS_NEST_ROOTS };
/* a rule's selector list as written, s[0, n), read as Chromium's parser reads it there and made one
   that stands alone, each selector into out ending at its place in ends: in a style rule (p, its
   selectors) each & what that rule matches; in an @scope one that names neither & nor :scope below the
   scoping root (:where(:scope) before it), an & left, which the matcher takes for :where(:scope). 0
   when it is no such list, or its selectors grow past what is kept (256 KB) */
int css_nest_selectors(int where, const css_nest *p, const char *s, size_t n, vector<char> *out, vector<uint32_t> *ends);
/* an @scope's roots' selector list (limits 0) or its limits' (1), s[0, n), so made, into out, a comma
   between its selectors: the roots' as a rule's there, the limits' as a rule's in the scope itself */
int css_nest_scope(int where, const css_nest *p, int limits, const char *s, size_t n, vector<char> *out);

/* the selector text s[0, n) names the scoping root: an & in it, or a :scope */
int css_nest_names(const char *s, size_t n);

/* an item of a block that holds declarations and rules (CSS Syntax 3, 5.4.5, as Chromium reads one): a
   declaration (or what is none, up to its ;), a style rule, an at-rule. Its text s[a, b): the
   declaration, or the rule's prelude; an at-rule's name s[na, nb); block: it has one, s[ba, bb) */
enum { CSS_ITEM_END, CSS_ITEM_DECL, CSS_ITEM_RULE, CSS_ITEM_AT };
typedef struct css_nitem { int kind, block; size_t a, b, na, nb, ba, bb; } css_nitem;
/* the item at *i, which is moved past it: its kind, CSS_ITEM_END past the last */
int css_nest_item(const char *s, size_t n, size_t *i, css_nitem *it);
/* the declarations a block begins with end where its first rule begins, or at n */
size_t css_nest_lead(const char *s, size_t n);

#endif
