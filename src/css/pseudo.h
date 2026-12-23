/* src/css/pseudo.h -- the pseudo-classes and pseudo-elements Chromium 159 knows, one table of them (src/css/pseudo.c)
   that the cascade's matcher, the CSSOM's parser of selectors and @supports share, and which elements the document alone
   makes one hold of: a custom element's, a form control's, a language's, a direction's. Those of the page's state (:hover,
   :focus, :target, :scope ...) and of the tree (:first-child ...) are the matcher's own (src/css/css.c). A unit that includes
   this has said amb_interface(dom) first */
#ifndef AMB_CSS_PSEUDO_H
#define AMB_CSS_PSEUDO_H
#include <stdint.h>
#include <stddef.h>

/* the pseudo-classes: CSS_PC_NEVER one that is known and holds of no element here (a video's cue's, a printed page's, a
   scrollbar's, a full screen's, an autofilled control's ...) */
enum { CSS_PC_NONE, CSS_PC_NEVER,
       /* the tree's */
       CSS_PC_FIRST_CHILD, CSS_PC_LAST_CHILD, CSS_PC_ONLY_CHILD, CSS_PC_FIRST_OF_TYPE, CSS_PC_LAST_OF_TYPE, CSS_PC_ONLY_OF_TYPE,
       CSS_PC_ROOT, CSS_PC_EMPTY, CSS_PC_SCOPE, CSS_PC_HOST,
       /* the page's state */
       CSS_PC_HOVER, CSS_PC_ACTIVE, CSS_PC_FOCUS, CSS_PC_FOCUS_VISIBLE, CSS_PC_FOCUS_WITHIN, CSS_PC_TARGET,
       /* what the document alone says (css_pc_holds) */
       CSS_PC_LINK, CSS_PC_CHECKED, CSS_PC_DISABLED, CSS_PC_ENABLED, CSS_PC_DEFINED, CSS_PC_REQUIRED, CSS_PC_OPTIONAL,
       CSS_PC_READ_ONLY, CSS_PC_READ_WRITE, CSS_PC_PLACEHOLDER, CSS_PC_DEFAULT, CSS_PC_INDETERMINATE, CSS_PC_VALID, CSS_PC_INVALID,
       CSS_PC_USER_VALID, CSS_PC_USER_INVALID, CSS_PC_IN_RANGE, CSS_PC_OUT_OF_RANGE, CSS_PC_OPEN, CSS_PC_MODAL, CSS_PC_POPOVER,
       CSS_PC_PAUSED, CSS_PC_MUTED,
       /* functions */
       CSS_PC_NOT, CSS_PC_IS, CSS_PC_WHERE, CSS_PC_ANY, CSS_PC_HAS, CSS_PC_NTH_CHILD, CSS_PC_NTH_LAST_CHILD, CSS_PC_NTH_OF_TYPE,
       CSS_PC_NTH_LAST_OF_TYPE, CSS_PC_HOST_FN, CSS_PC_HOST_CONTEXT, CSS_PC_LANG, CSS_PC_DIR, CSS_PC_STATE, CSS_PC_TRANSITION_TYPE };
/* the pseudo-elements: those with a box of their own, ::slotted() and ::part(), and every other known one */
enum { CSS_PE_NONE, CSS_PE_OTHER, CSS_PE_BEFORE, CSS_PE_AFTER, CSS_PE_FIRST_LINE, CSS_PE_FIRST_LETTER, CSS_PE_MARKER, CSS_PE_PLACEHOLDER,
       CSS_PE_SLOTTED, CSS_PE_PART };

/* the pseudo-class, or the pseudo-element, named p[0, n) without case, a function's when fn: its number, 0 for none. Of
   the pseudo-elements written ::-webkit- only what is another's old name has one: Chromium takes any */
int css_pc_of(const char *p, size_t n, int fn);
int css_pe_of(const char *p, size_t n, int fn);

/* the pseudo-class pc, one the document alone decides, holds of the element x. What a whole form, a radio button's group or
   a select says is found once for a revision of the document */
int css_pc_holds(const dom_document *d, uint32_t x, int pc);
/* :lang(t), :dir(t) and :state(t) of x, t as the selector writes it (its escapes read) */
int css_pc_lang(const dom_document *d, uint32_t x, const char *t, size_t n);
int css_pc_dir(const dom_document *d, uint32_t x, const char *t, size_t n);
int css_pc_state(const dom_document *d, uint32_t x, const char *t, size_t n);
/* x's directionality (HTML 3.2.6.4): 1 right to left, 0 left to right */
int css_directionality(const dom_document *d, uint32_t x);
/* a valid custom element name (HTML 4.13.2) */
int css_custom_name(const char *s, size_t n);

/* ---- what the page's scripts alone know of an element, which they say here (src/script/) for the cascades to come ----
   A control's value that is no longer its attribute's, or its text's (css_live_value: how is form_validity's FORM_HOW_*
   bits; v 0: it still is, and how alone is said, 0 to forget what was), and a custom element's states (css_live_states:
   each followed by a zero byte, none to forget them). Of the document d, its node x in its generation gen.
   css_live_clear forgets a document's (0: every one's) */
void css_live_value(const dom_document *d, uint32_t x, uint32_t gen, const char *v, size_t n, uint32_t how);
void css_live_states(const dom_document *d, uint32_t x, uint32_t gen, const char *names, size_t n);
void css_live_clear(const dom_document *d);
/* how many times they were told: what was found of a document holds as long as this and its revision stand */
uint32_t css_live_turn(void);

#endif
