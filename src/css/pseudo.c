/* src/css/pseudo.c -- the pseudo-classes and pseudo-elements Chromium 159 knows (Selectors 4, HTML 4.16.3), and which
   elements a pseudo-class holds of for what the document says of them.

   The names are one table, which the cascade's matcher (src/css/css.c), the CSSOM's parser of selectors (src/css/cssom.c)
   and @supports ask by number: a name that is not in it is no selector's, and its rule is dropped, as Chromium drops it.
   Those of the tree and of the page's state are the matcher's; here are the others: :defined by the custom element's state
   the scripts left on its node (src/dom/dom.h's DOM_STATE_*), :lang() and :dir() by the attributes of the element and of
   those it is in (dir=auto by its text's first strong character), and the form controls' by HTML's rules
   (src/html/forms.c). A form's default button, a radio button group that has none checked, a select's chosen options and
   which controls are invalid, with their forms and fieldsets, are found in one walk of the document and kept until it
   changes, so that ten thousand elements asked cost one walk.

   A control's value is its attribute's (a text area's its text) unless the scripts have said another (css_live_value).

   Not done: a form-associated custom element is no :valid or :invalid one; a control changed by :user-valid's user is one
   the scripts marked (DOM_STATE_EDITED); an element's language is not read from the HTTP header Content-Language; an open
   picker's select is not :open. */
#include <stdint.h>
#include <string.h>
#include <vector.pl>
#include <amb.pl>

amb_interface(dom);

#include "../dom/dom.h"
#include "../html/forms.h"
#include "../layout/bidi_data.h"
#include "pseudo.h"

void form_sanitize(const dom_document *d, uint32_t x, const char *raw, size_t n, vector<char> *out);
void form_options(const dom_document *d, uint32_t s, vector<uint32_t> *opts, vector<uint8_t> *how);
void form_radio_groups(const dom_document *d, vector<uint8_t> *how);

/* ---- the names ---- */

typedef struct ps_name { const char *name; uint8_t id, fn; } ps_name;
static const ps_name ps_classes[] = {
    { "first-child", CSS_PC_FIRST_CHILD, 0 }, { "last-child", CSS_PC_LAST_CHILD, 0 }, { "only-child", CSS_PC_ONLY_CHILD, 0 },
    { "first-of-type", CSS_PC_FIRST_OF_TYPE, 0 }, { "last-of-type", CSS_PC_LAST_OF_TYPE, 0 }, { "only-of-type", CSS_PC_ONLY_OF_TYPE, 0 },
    { "root", CSS_PC_ROOT, 0 }, { "empty", CSS_PC_EMPTY, 0 }, { "scope", CSS_PC_SCOPE, 0 }, { "host", CSS_PC_HOST, 0 },
    { "hover", CSS_PC_HOVER, 0 }, { "active", CSS_PC_ACTIVE, 0 }, { "focus", CSS_PC_FOCUS, 0 }, { "focus-visible", CSS_PC_FOCUS_VISIBLE, 0 },
    { "focus-within", CSS_PC_FOCUS_WITHIN, 0 }, { "target", CSS_PC_TARGET, 0 }, { "link", CSS_PC_LINK, 0 }, { "any-link", CSS_PC_LINK, 0 },
    { "-webkit-any-link", CSS_PC_LINK, 0 }, { "checked", CSS_PC_CHECKED, 0 }, { "disabled", CSS_PC_DISABLED, 0 },
    { "enabled", CSS_PC_ENABLED, 0 }, { "defined", CSS_PC_DEFINED, 0 }, { "required", CSS_PC_REQUIRED, 0 }, { "optional", CSS_PC_OPTIONAL, 0 },
    { "read-only", CSS_PC_READ_ONLY, 0 }, { "read-write", CSS_PC_READ_WRITE, 0 }, { "placeholder-shown", CSS_PC_PLACEHOLDER, 0 },
    { "default", CSS_PC_DEFAULT, 0 }, { "indeterminate", CSS_PC_INDETERMINATE, 0 }, { "valid", CSS_PC_VALID, 0 },
    { "invalid", CSS_PC_INVALID, 0 }, { "user-valid", CSS_PC_USER_VALID, 0 }, { "user-invalid", CSS_PC_USER_INVALID, 0 },
    { "in-range", CSS_PC_IN_RANGE, 0 }, { "out-of-range", CSS_PC_OUT_OF_RANGE, 0 }, { "open", CSS_PC_OPEN, 0 }, { "modal", CSS_PC_MODAL, 0 },
    { "popover-open", CSS_PC_POPOVER, 0 }, { "paused", CSS_PC_PAUSED, 0 }, { "muted", CSS_PC_MUTED, 0 },
    { "not", CSS_PC_NOT, 1 }, { "is", CSS_PC_IS, 1 }, { "where", CSS_PC_WHERE, 1 }, { "-webkit-any", CSS_PC_ANY, 1 }, { "has", CSS_PC_HAS, 1 },
    { "nth-child", CSS_PC_NTH_CHILD, 1 }, { "nth-last-child", CSS_PC_NTH_LAST_CHILD, 1 }, { "nth-of-type", CSS_PC_NTH_OF_TYPE, 1 },
    { "nth-last-of-type", CSS_PC_NTH_LAST_OF_TYPE, 1 }, { "host", CSS_PC_HOST_FN, 1 }, { "host-context", CSS_PC_HOST_CONTEXT, 1 },
    { "lang", CSS_PC_LANG, 1 }, { "dir", CSS_PC_DIR, 1 }, { "state", CSS_PC_STATE, 1 },
    { "active-view-transition-type", CSS_PC_TRANSITION_TYPE, 1 },
    /* no history is read, and no page here plays, prints, fills a form or fills the screen */
    { "visited", CSS_PC_NEVER, 0 }, { "active-view-transition", CSS_PC_NEVER, 0 }, { "autofill", CSS_PC_NEVER, 0 },
    { "-webkit-autofill", CSS_PC_NEVER, 0 }, { "buffering", CSS_PC_NEVER, 0 }, { "playing", CSS_PC_NEVER, 0 }, { "seeking", CSS_PC_NEVER, 0 },
    { "stalled", CSS_PC_NEVER, 0 }, { "volume-locked", CSS_PC_NEVER, 0 }, { "current", CSS_PC_NEVER, 0 }, { "past", CSS_PC_NEVER, 0 },
    { "future", CSS_PC_NEVER, 0 }, { "granted", CSS_PC_NEVER, 0 }, { "-webkit-full-page-media", CSS_PC_NEVER, 0 },
    { "-internal-dialog-in-top-layer", CSS_PC_NEVER, 0 }, { "-internal-popover-in-top-layer", CSS_PC_NEVER, 0 },
    { "-internal-autofill-previewed", CSS_PC_NEVER, 0 },
    { "fullscreen", CSS_PC_NEVER, 0 }, { "picture-in-picture", CSS_PC_NEVER, 0 }, { "xr-overlay", CSS_PC_NEVER, 0 },
    { "interest-source", CSS_PC_NEVER, 0 }, { "interest-target", CSS_PC_NEVER, 0 }, { "target-after", CSS_PC_NEVER, 0 },
    { "target-before", CSS_PC_NEVER, 0 }, { "target-current", CSS_PC_NEVER, 0 }, { "-webkit-drag", CSS_PC_NEVER, 0 },
    { "-webkit-full-screen", CSS_PC_NEVER, 0 }, { "-webkit-full-screen-ancestor", CSS_PC_NEVER, 0 },
    { "window-inactive", CSS_PC_NEVER, 0 }, { "horizontal", CSS_PC_NEVER, 0 }, { "vertical", CSS_PC_NEVER, 0 },
    { "decrement", CSS_PC_NEVER, 0 }, { "increment", CSS_PC_NEVER, 0 }, { "start", CSS_PC_NEVER, 0 }, { "end", CSS_PC_NEVER, 0 },
    { "double-button", CSS_PC_NEVER, 0 }, { "single-button", CSS_PC_NEVER, 0 }, { "no-button", CSS_PC_NEVER, 0 },
    { "corner-present", CSS_PC_NEVER, 0 } };
static const ps_name ps_elements[] = {
    { "before", CSS_PE_BEFORE, 0 }, { "after", CSS_PE_AFTER, 0 }, { "first-line", CSS_PE_FIRST_LINE, 0 }, { "first-letter", CSS_PE_FIRST_LETTER, 0 },
    { "marker", CSS_PE_MARKER, 0 }, { "placeholder", CSS_PE_PLACEHOLDER, 0 }, { "slotted", CSS_PE_SLOTTED, 1 }, { "part", CSS_PE_PART, 1 },
    { "-webkit-input-placeholder", CSS_PE_PLACEHOLDER, 0 },
    { "backdrop", CSS_PE_OTHER, 0 }, { "checkmark", CSS_PE_OTHER, 0 }, { "column", CSS_PE_OTHER, 0 }, { "cue", CSS_PE_OTHER, 0 },
    { "details-content", CSS_PE_OTHER, 0 }, { "file-selector-button", CSS_PE_OTHER, 0 }, { "grammar-error", CSS_PE_OTHER, 0 },
    { "interest-button", CSS_PE_OTHER, 0 },
    { "permission-icon", CSS_PE_OTHER, 0 }, { "picker-icon", CSS_PE_OTHER, 0 }, { "scroll-marker", CSS_PE_OTHER, 0 },
    { "scroll-marker-group", CSS_PE_OTHER, 0 }, { "search-text", CSS_PE_OTHER, 0 }, { "selection", CSS_PE_OTHER, 0 },
    { "spelling-error", CSS_PE_OTHER, 0 }, { "target-text", CSS_PE_OTHER, 0 }, { "view-transition", CSS_PE_OTHER, 0 },
    { "cue", CSS_PE_OTHER, 1 }, { "highlight", CSS_PE_OTHER, 1 }, { "picker", CSS_PE_OTHER, 1 }, { "scroll-button", CSS_PE_OTHER, 1 },
    { "view-transition-group", CSS_PE_OTHER, 1 }, { "view-transition-group-children", CSS_PE_OTHER, 1 },
    { "view-transition-image-pair", CSS_PE_OTHER, 1 }, { "view-transition-new", CSS_PE_OTHER, 1 }, { "view-transition-old", CSS_PE_OTHER, 1 } };
enum { PS_NCLASSES = (int)(sizeof ps_classes / sizeof ps_classes[0]), PS_NELEMENTS = (int)(sizeof ps_elements / sizeof ps_elements[0]), PS_SLOTS = 512,
       PS_LONGEST = 40 };
/* the two lists by their names' hashes: a slot's entry plus one, the classes' first */
static uint8_t ps_slot[2][PS_SLOTS];
static int ps_ready;

static char ps_lower(char c) { return c >= 'A' && c <= 'Z' ? (char)(c + 32) : c; }
static uint32_t ps_hash(const char *p, size_t n, int fn) {
    uint32_t h = (uint32_t)n * 2 + (uint32_t)fn;
    for (size_t i = 0; i < n; i++) h = h * 33 + (uint32_t)((unsigned char)p[i] | 32);
    return (h ^ h >> 11) & (PS_SLOTS - 1);
}
static void ps_begin(void) {
    for (int l = 0; l < 2; l++)
        for (int k = 0; k < (l ? PS_NELEMENTS : PS_NCLASSES); k++) {
            const ps_name *e = l ? &ps_elements[k] : &ps_classes[k];
            uint32_t h = ps_hash(e->name, strlen(e->name), e->fn);
            while (ps_slot[l][h]) h = (h + 1) & (PS_SLOTS - 1);
            ps_slot[l][h] = (uint8_t)(k + 1);
        }
    ps_ready = 1;
}
static int ps_find(int l, const char *p, size_t n, int fn) {
    if (!n || n > PS_LONGEST) return 0;
    if (!ps_ready) ps_begin();
    for (uint32_t h = ps_hash(p, n, fn); ps_slot[l][h]; h = (h + 1) & (PS_SLOTS - 1)) {
        int k = ps_slot[l][h] - 1;
        const ps_name *e = l ? &ps_elements[k] : &ps_classes[k];
        if (e->fn != fn) continue;
        size_t i = 0;
        while (i < n && e->name[i] && ps_lower(p[i]) == e->name[i]) i++;
        if (i == n && !e->name[i]) return e->id;
    }
    return 0;
}
int css_pc_of(const char *p, size_t n, int fn) { return ps_find(0, p, n, fn ? 1 : 0); }
int css_pe_of(const char *p, size_t n, int fn) { return ps_find(1, p, n, fn ? 1 : 0); }

/* ---- the document read ---- */

static uint32_t ps_attr(const dom_document *d, uint32_t x, const char *name) {
    uint32_t a = d->node[x].first_attr;
    if (!a) return 0;
    uint32_t id = names_find(d, name, strlen(name));
    if (!id) return 0;
    for (; a; a = d->attr[a].next) if (d->attr[a].name == id) return a;
    return 0;
}
/* the text v without case is the word w (lower case) */
static int ps_is(const char *v, size_t n, const char *w) {
    size_t i = 0;
    for (; i < n && w[i]; i++) if (ps_lower(v[i]) != w[i]) return 0;
    return i == n && !w[i];
}
static int ps_attr_is(const dom_document *d, uint32_t a, const char *w) {
    amb_span v = d->attr[a].value;
    return v.len ? ps_is(text_ptr(d, v), v.len, w) : !w[0];
}
/* the node after y in tree order in top's subtree, over y's own when past; 0 at its end */
static uint32_t ps_next(const dom_document *d, uint32_t y, uint32_t top, int past) {
    if (!past && d->node[y].first_child) return d->node[y].first_child;
    while (y && y != top) {
        if (d->node[y].next_sibling) return d->node[y].next_sibling;
        y = d->node[y].parent;
    }
    return 0;
}
/* x's parent element, a shadow root's host for what is at its top; 0 for none */
static uint32_t ps_up(const dom_document *d, uint32_t x) {
    uint32_t p = d->node[x].parent;
    if (p && d->node[p].kind == DOM_NODE_KIND_FRAGMENT) p = dom_shadow_root_host(d, p);
    return p && d->node[p].kind == DOM_NODE_KIND_ELEMENT ? p : 0;
}

/* ---- what the scripts alone know ---- */

enum { PS_LIVE_VALUE = 1, PS_LIVE_STATES };
/* an entry: given 0, one that is gone; bare, a value that is the attribute's still, what is known of it (how) alone said */
typedef struct ps_live { uintptr_t doc; uint32_t id, node, gen, kind, how, off, n; int given, bare; } ps_live;
static vector<ps_live> ps_lives;
static vector<uint32_t> ps_lhash;   /* their places plus one, by document, node and kind; a power of two, half empty */
static vector<char> ps_ltext;
static uint32_t ps_lgone, ps_lrev;  /* how many are gone; counts their changes */

static size_t ps_lplace(uintptr_t doc, uint32_t x, uint32_t kind) {
    uint64_t h = ((uint64_t)doc >> 4) * 0x9E3779B97F4A7C15ull ^ ((uint64_t)x << 2 | kind) * 0xC2B2AE3D27D4EB4Full;
    h ^= h >> 29;
    size_t mask = len(ps_lhash) - 1, k = (size_t)h & mask;
    while (ps_lhash[k]) {
        ps_live e = ps_lives[ps_lhash[k] - 1];
        if (e.doc == doc && e.node == x && e.kind == kind) break;
        k = (k + 1) & mask;
    }
    return k;
}
/* the entries there still are, their texts one after another, their places found anew, with room for one more */
static void ps_lpack(void) {
    vector<ps_live> e;
    vector<char> t;
    for (size_t k = 0; k < len(ps_lives); k++) {
        ps_live l = ps_lives[k];
        if (!l.given) continue;
        uint32_t off = (uint32_t)len(t);
        if (l.n) append_range(t, data(ps_ltext) + l.off, l.n);
        l.off = off;
        push(e, l);
    }
    swap(ps_lives, e);
    swap(ps_ltext, t);
    ps_lgone = 0;
    size_t room = 16;
    while (room < 4 * (len(ps_lives) + 1)) room *= 2;
    clear(ps_lhash);
    resize(ps_lhash, room, 0);
    for (size_t k = 0; k < len(ps_lives); k++) {
        size_t at0 = ps_lplace(ps_lives[k].doc, ps_lives[k].node, ps_lives[k].kind);
        ps_lhash[at0] = (uint32_t)k + 1;
    }
}
static void ps_live_put(const dom_document *d, uint32_t x, uint32_t gen, uint32_t kind, const char *v, size_t n, uint32_t how, int gone) {
    uintptr_t doc = (uintptr_t)(const void *)d;
    ps_lrev++;
    if (2 * (len(ps_lives) + 1) > len(ps_lhash)) ps_lpack();
    size_t k = ps_lplace(doc, x, kind);
    if (gone) {
        if (ps_lhash[k] && ps_lives[ps_lhash[k] - 1].given) { ps_lives[ps_lhash[k] - 1].given = 0; ps_lgone++; }
        return;
    }
    ps_live e = { doc, d->id, x, gen, kind, how, (uint32_t)len(ps_ltext), (uint32_t)n, 1, v == NULL };
    if (n) append_range(ps_ltext, v, n);
    if (!ps_lhash[k]) { push(ps_lives, e); ps_lhash[k] = (uint32_t)len(ps_lives); }
    else {
        if (!ps_lives[ps_lhash[k] - 1].given) ps_lgone--;
        ps_lives[ps_lhash[k] - 1] = e;
    }
    /* the texts no entry has any more left behind, once they are the most of them */
    size_t used = 0;
    if (len(ps_ltext) < 65536 || (len(ps_ltext) & (len(ps_ltext) - 1)) >> 12) return;
    for (size_t q = 0; q < len(ps_lives); q++) if (ps_lives[q].given) used += ps_lives[q].n;
    if (len(ps_ltext) > 2 * used) ps_lpack();
}
void css_live_value(const dom_document *d, uint32_t x, uint32_t gen, const char *v, size_t n, uint32_t how) {
    ps_live_put(d, x, gen, PS_LIVE_VALUE, v, n, how, v == NULL && !how);
}
void css_live_states(const dom_document *d, uint32_t x, uint32_t gen, const char *names, size_t n) {
    ps_live_put(d, x, gen, PS_LIVE_STATES, names, n, 0, n == 0);
}
/* the entry of x's of a kind, plus one; 0 for none */
static uint32_t ps_live_of(const dom_document *d, uint32_t x, uint32_t kind) {
    if (!len(ps_lives)) return 0;
    uint32_t e = ps_lhash[ps_lplace((uintptr_t)(const void *)d, x, kind)];
    return e && ps_lives[e - 1].given && ps_lives[e - 1].gen == d->node[x].gen && ps_lives[e - 1].id == d->id ? e : 0;
}

/* ---- what one walk finds ---- */

/* each node's bits: a form's submit button has been met, its default button; a radio whose group misses a checked button
   it needs, one whose group has none checked; an option chosen; a control, a form or a fieldset that is invalid */
enum { PS_MET = 1, PS_DEFAULT = 2, PS_MISSING = 4, PS_UNCHECKED = 8, PS_CHOSEN = 16, PS_BAD = 32 };
enum { PS_HAVE_BUTTONS = 1, PS_HAVE_RADIOS = 2, PS_HAVE_OPTIONS = 4, PS_HAVE_VALID = 8, PS_HAVE_LANG = 16 };
typedef struct ps_facts { uintptr_t doc; uint64_t revision; uint32_t id, nodes, live, have, dir_of, dir; } ps_facts;
static ps_facts ps_f;
static vector<uint8_t> ps_bits;
static vector<char> ps_doclang;

uint32_t css_live_turn(void) { return ps_lrev; }
/* a document that ends: another may come at its address */
void css_live_clear(const dom_document *d) {
    uintptr_t doc = (uintptr_t)(const void *)d;
    if (!doc || ps_f.doc == doc) ps_f.doc = 0;
    if (!len(ps_lives)) return;
    for (size_t k = 0; k < len(ps_lives); k++) if (!doc || ps_lives[k].doc == doc) ps_lives[k].given = 0;
    ps_lrev++;
    ps_lpack();
}

static int ps_submits(const dom_document *d, uint32_t x) {
    if (form_is(d, x, "input")) { int ty = form_input_type(d, x); return ty == FORM_SUBMIT || ty == FORM_IMAGE; }
    if (!form_is(d, x, "button")) return 0;
    uint32_t a = ps_attr(d, x, "type");
    return !a || !(ps_attr_is(d, a, "button") || ps_attr_is(d, a, "reset"));
}
/* each form's default button: the first in the tree's order that submits it */
static void ps_buttons(const dom_document *d) {
    for (uint32_t r = 1; r < d->node_len; r++) {
        if (!d->node[r].live || d->node[r].parent) continue;
        for (uint32_t y = r; y; y = ps_next(d, y, r, 0)) {
            if (d->node[y].kind != DOM_NODE_KIND_ELEMENT || !ps_submits(d, y)) continue;
            uint32_t f = form_owner(d, y);
            if (!f || (ps_bits[f] & PS_MET)) continue;
            ps_bits[f] |= PS_MET;
            ps_bits[y] |= PS_DEFAULT;
        }
    }
}
static void ps_radios(const dom_document *d) {
    vector<uint8_t> how;
    form_radio_groups(d, &how);
    for (uint32_t x = 1; x < d->node_len && x < len(how); x++) ps_bits[x] |= (uint8_t)((at(how, x) & 1 ? PS_MISSING : 0) | (at(how, x) & 2 ? PS_UNCHECKED : 0));
}
static void ps_options(const dom_document *d) {
    uint32_t sel = names_find(d, "select", 6), op = names_find(d, "option", 6);
    if (!op) return;
    vector<uint32_t> opts;
    vector<uint8_t> how;
    for (uint32_t x = 1; x < d->node_len; x++) {
        if (!d->node[x].live || d->node[x].kind != DOM_NODE_KIND_ELEMENT || d->node[x].ns != DOM_NAMESPACE_HTML) continue;
        if (d->node[x].name == op) {
            /* one of no select: its attribute's */
            uint32_t p = d->node[x].parent;
            if (p && form_is(d, p, "optgroup")) p = d->node[p].parent;
            if (!(p && sel && form_is(d, p, "select")) && ps_attr(d, x, "selected")) ps_bits[x] |= PS_CHOSEN;
        } else if (sel && d->node[x].name == sel) {
            form_options(d, x, &opts, &how);
            for (size_t k = 0; k < len(opts); k++) if (at(how, k)) ps_bits[at(opts, k)] |= PS_CHOSEN;
        }
    }
}
/* the value of the input or text area x as its flags read it, sanitized, and what is known of it (FORM_HOW_*) */
static uint32_t ps_value(const dom_document *d, uint32_t x, vector<char> *v) {
    uint32_t l = ps_live_of(d, x, PS_LIVE_VALUE), how = 0;
    vector<char> raw;
    ps_live e;
    memset(&e, 0, sizeof e);
    if (l) { e = at(ps_lives, l - 1); how = e.how; }
    if (l && !e.bare) {
        if (e.n) append_range(raw, data(ps_ltext) + e.off, e.n);
    } else if (form_is(d, x, "textarea")) {
        for (uint32_t c = d->node[x].first_child; c; c = d->node[c].next_sibling)
            if (d->node[c].kind == DOM_NODE_KIND_TEXT && d->node[c].data.len) append_range(raw, text_ptr(d, d->node[c].data), d->node[c].data.len);
    } else {
        uint32_t a = ps_attr(d, x, "value");
        if (a && d->attr[a].value.len) append_range(raw, text_ptr(d, d->attr[a].value), d->attr[a].value.len);
    }
    form_sanitize(d, x, data(raw), len(raw), v);
    return how;
}
/* x's flags of constraint validation (form_validity's), its radio group's found before */
static uint32_t ps_flags(const dom_document *d, uint32_t x) {
    vector<char> v;
    uint32_t how = FORM_HOW_GROUP_KNOWN | (ps_bits[x] & PS_MISSING ? FORM_HOW_GROUP_MISSING : 0);
    if (form_is(d, x, "input") || form_is(d, x, "textarea")) how |= ps_value(d, x, &v);
    return form_validity(d, x, data(v), len(v), how);
}
/* each invalid control, with its form and the fieldsets it is in */
static void ps_invalids(const dom_document *d) {
    for (uint32_t x = 1; x < d->node_len; x++) {
        if (!d->node[x].live || d->node[x].kind != DOM_NODE_KIND_ELEMENT || !form_will_validate(d, x) || !ps_flags(d, x)) continue;
        ps_bits[x] |= PS_BAD;
        uint32_t f = form_owner(d, x);
        if (f) ps_bits[f] |= PS_BAD;
        for (uint32_t p = d->node[x].parent; p; p = d->node[p].parent) if (form_is(d, p, "fieldset")) ps_bits[p] |= PS_BAD;
    }
}
/* the document's language: its <meta http-equiv=content-language>'s, the last's */
static void ps_language(const dom_document *d) {
    clear(ps_doclang);
    uint32_t meta = names_find(d, "meta", 4);
    if (!meta || !names_find(d, "http-equiv", 10)) return;
    for (uint32_t y = 1; y; y = ps_next(d, y, 1, 0)) {
        if (d->node[y].name != meta || !form_is(d, y, "meta")) continue;
        uint32_t e = ps_attr(d, y, "http-equiv"), c = ps_attr(d, y, "content");
        if (!e || !c || !ps_attr_is(d, e, "content-language")) continue;
        clear(ps_doclang);
        if (d->attr[c].value.len) append_range(ps_doclang, text_ptr(d, d->attr[c].value), d->attr[c].value.len);
    }
}
/* the facts of a kind known of d as it is */
static void ps_need(const dom_document *d, uint32_t what) {
    uintptr_t doc = (uintptr_t)(const void *)d;
    if (ps_f.doc != doc || ps_f.revision != d->revision || ps_f.id != d->id || ps_f.nodes != d->node_len || ps_f.live != ps_lrev) {
        ps_facts f = { doc, d->revision, d->id, d->node_len, ps_lrev, 0, 0, 0 };
        ps_f = f;
        clear(ps_bits);
        resize(ps_bits, (size_t)d->node_len, 0);
    }
    what &= ~ps_f.have;
    if (!what) return;
    ps_f.have |= what;
    if (what & PS_HAVE_BUTTONS) ps_buttons(d);
    if (what & PS_HAVE_RADIOS) ps_radios(d);
    if (what & PS_HAVE_OPTIONS) ps_options(d);
    if (what & PS_HAVE_VALID) ps_invalids(d);
    if (what & PS_HAVE_LANG) ps_language(d);
}
static int ps_bit(const dom_document *d, uint32_t x, uint32_t what, uint32_t bit) {
    ps_need(d, what);
    return x < len(ps_bits) && (at(ps_bits, x) & bit) != 0;
}

/* ---- the pseudo-classes ---- */

int css_custom_name(const char *s, size_t n) {
    static const char *const kept[] = { "annotation-xml", "color-profile", "font-face", "font-face-src", "font-face-uri", "font-face-format",
                                        "font-face-name", "missing-glyph" };
    if (!n || s[0] < 'a' || s[0] > 'z') return 0;
    int hyphen = 0;
    for (size_t i = 0; i < n; i++) {
        unsigned char c = (unsigned char)s[i];
        if (c == '-') hyphen = 1;
        else if (c < 0x80 && !((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '.' || c == '_')) return 0;
    }
    for (size_t i = 0; hyphen && i < sizeof kept / sizeof kept[0]; i++) if (n == strlen(kept[i]) && memcmp(s, kept[i], n) == 0) return 0;
    return hyphen;
}
/* every element but an HTML one of a custom element's name, or that an is attribute asks to be one, whose state is not
   custom (HTML 4.13.1.3) */
static int ps_defined(const dom_document *d, uint32_t x) {
    if (d->node[x].ns != DOM_NAMESPACE_HTML || (d->node[x].state & DOM_STATE_CUSTOM)) return 1;
    return !css_custom_name(names_ptr(d, d->node[x].name), names_len(d, d->node[x].name)) && !ps_attr(d, x, "is");
}
/* an input's type that a value is typed or picked into, which readonly is of */
static int ps_field(int ty) { return form_texty(ty) || ty == FORM_NUMBER || form_dated(ty); }
/* x may be edited: its own contenteditable's or that of what it is in */
static int ps_editable(const dom_document *d, uint32_t x) {
    for (uint32_t y = x; y; y = ps_up(d, y)) {
        uint32_t a = d->node[y].ns == DOM_NAMESPACE_HTML ? ps_attr(d, y, "contenteditable") : 0;
        if (!a) continue;
        if (ps_attr_is(d, a, "") || ps_attr_is(d, a, "true") || ps_attr_is(d, a, "plaintext-only")) return 1;
        if (ps_attr_is(d, a, "false")) return 0;
    }
    return 0;
}
static int ps_read_write(const dom_document *d, uint32_t x) {
    int area = form_is(d, x, "textarea");
    if (area || form_is(d, x, "input")) return (area || ps_field(form_input_type(d, x))) && !ps_attr(d, x, "readonly") && !form_disabled(d, x);
    return d->node[x].ns == DOM_NAMESPACE_HTML && ps_editable(d, x);
}
static int ps_required(const dom_document *d, uint32_t x) {
    if (!ps_attr(d, x, "required")) return 0;
    if (form_is(d, x, "select") || form_is(d, x, "textarea")) return 1;
    if (!form_is(d, x, "input")) return 0;
    int ty = form_input_type(d, x);
    return ps_field(ty) || ty == FORM_CHECKBOX || ty == FORM_RADIO || ty == FORM_FILE;
}
static int ps_control(const dom_document *d, uint32_t x) {
    return form_is(d, x, "input") || form_is(d, x, "button") || form_is(d, x, "select") || form_is(d, x, "textarea");
}
/* its placeholder shows: there is one, an empty one too, and no value */
static int ps_placeholder(const dom_document *d, uint32_t x) {
    if (form_is(d, x, "input")) {
        int ty = form_input_type(d, x);
        if (!form_texty(ty) && ty != FORM_NUMBER) return 0;
    } else if (!form_is(d, x, "textarea")) return 0;
    uint32_t a = ps_attr(d, x, "placeholder");
    if (!a) return 0;
    vector<char> v;
    ps_value(d, x, &v);
    return len(v) == 0;
}
/* a limit its attribute name gives, one its type can read */
static int ps_limit(const dom_document *d, uint32_t x, const char *name) {
    uint32_t a = ps_attr(d, x, name);
    if (!a) return 0;
    vector<char> raw, v;
    append_range(raw, text_ptr(d, d->attr[a].value), d->attr[a].value.len);
    form_sanitize(d, x, data(raw), len(raw), &v);
    return len(v) != 0;
}
/* it takes steps, and will validate: 1 without a value, or with one within its limits, 2 with one past them; 0 for another, and
   for one with a value and no limit (as Blink's IsInRange and IsOutOfRange have it) */
static int ps_range(const dom_document *d, uint32_t x) {
    if (!form_is(d, x, "input")) return 0;
    int ty = form_input_type(d, x);
    if ((ty != FORM_NUMBER && ty != FORM_RANGE && !form_dated(ty)) || !form_will_validate(d, x)) return 0;
    vector<char> v;
    uint32_t how = ps_value(d, x, &v);
    if (!len(v)) return 1;
    if (ty != FORM_RANGE && !ps_limit(d, x, "min") && !ps_limit(d, x, "max")) return 0;
    return form_validity(d, x, data(v), len(v), how | FORM_HOW_GROUP_KNOWN) & (FORM_V_UNDER | FORM_V_OVER) ? 2 : 1;
}
/* it is one constraint validation is of, or the form or the fieldset of such: 1 valid, 2 invalid; 0 for another */
static int ps_valid(const dom_document *d, uint32_t x) {
    if (!form_is(d, x, "form") && !form_is(d, x, "fieldset") && !form_will_validate(d, x)) return 0;
    ps_need(d, PS_HAVE_RADIOS);
    return ps_bit(d, x, PS_HAVE_VALID, PS_BAD) ? 2 : 1;
}
static int ps_indeterminate(const dom_document *d, uint32_t x) {
    if (form_is(d, x, "progress")) return !ps_attr(d, x, "value");
    if (!form_is(d, x, "input")) return 0;
    int ty = form_input_type(d, x);
    if (ty == FORM_CHECKBOX) return (d->node[x].state & DOM_STATE_INDETERMINATE) != 0;
    return ty == FORM_RADIO && ps_bit(d, x, PS_HAVE_RADIOS, PS_UNCHECKED);
}
static int ps_default(const dom_document *d, uint32_t x) {
    if (form_is(d, x, "option")) return ps_attr(d, x, "selected") != 0;
    if (form_is(d, x, "input")) {
        int ty = form_input_type(d, x);
        if (ty == FORM_CHECKBOX || ty == FORM_RADIO) return ps_attr(d, x, "checked") != 0;
    }
    return ps_submits(d, x) && ps_bit(d, x, PS_HAVE_BUTTONS, PS_DEFAULT);
}
/* a control that is of the disabled ones when it is disabled, else of the enabled */
static int ps_can_disable(const dom_document *d, uint32_t x) {
    return ps_control(d, x) || form_is(d, x, "option") || form_is(d, x, "optgroup") || form_is(d, x, "fieldset");
}
static int ps_disabled(const dom_document *d, uint32_t x) {
    if (form_is(d, x, "option")) {
        uint32_t p = d->node[x].parent;
        return ps_attr(d, x, "disabled") || (p && form_is(d, p, "optgroup") && ps_attr(d, p, "disabled"));
    }
    return form_is(d, x, "optgroup") ? ps_attr(d, x, "disabled") != 0 : form_disabled(d, x);
}
static int ps_checked(const dom_document *d, uint32_t x) {
    if (form_is(d, x, "option")) return ps_bit(d, x, PS_HAVE_OPTIONS, PS_CHOSEN);
    if (!form_is(d, x, "input")) return 0;
    int ty = form_input_type(d, x);
    return (ty == FORM_CHECKBOX || ty == FORM_RADIO) && form_checked(d, x);
}
static int ps_link(const dom_document *d, uint32_t x) {
    if (d->node[x].ns == DOM_NAMESPACE_SVG && names_is(d, d->node[x].name, "a", 1)) return ps_attr(d, x, "href") || ps_attr(d, x, "xlink:href");
    return (form_is(d, x, "a") || form_is(d, x, "area")) && ps_attr(d, x, "href");
}
static int ps_media(const dom_document *d, uint32_t x) { return form_is(d, x, "video") || form_is(d, x, "audio"); }

int css_pc_holds(const dom_document *d, uint32_t x, int pc) {
    switch (pc) {
    case CSS_PC_LINK: return ps_link(d, x);
    case CSS_PC_CHECKED: return ps_checked(d, x);
    case CSS_PC_DISABLED: return ps_can_disable(d, x) && ps_disabled(d, x);
    case CSS_PC_ENABLED: return ps_can_disable(d, x) && !ps_disabled(d, x);
    case CSS_PC_DEFINED: return ps_defined(d, x);
    case CSS_PC_REQUIRED: return ps_required(d, x);
    case CSS_PC_OPTIONAL: return ps_control(d, x) && !ps_required(d, x);
    case CSS_PC_READ_WRITE: return ps_read_write(d, x);
    case CSS_PC_READ_ONLY: return d->node[x].ns == DOM_NAMESPACE_HTML && !ps_read_write(d, x);
    case CSS_PC_PLACEHOLDER: return ps_placeholder(d, x);
    case CSS_PC_DEFAULT: return ps_default(d, x);
    case CSS_PC_INDETERMINATE: return ps_indeterminate(d, x);
    case CSS_PC_VALID: return ps_valid(d, x) == 1;
    case CSS_PC_INVALID: return ps_valid(d, x) == 2;
    case CSS_PC_USER_VALID: return (d->node[x].state & DOM_STATE_EDITED) && ps_control(d, x) && ps_valid(d, x) == 1;
    case CSS_PC_USER_INVALID: return (d->node[x].state & DOM_STATE_EDITED) && ps_control(d, x) && ps_valid(d, x) == 2;
    case CSS_PC_IN_RANGE: return ps_range(d, x) == 1;
    case CSS_PC_OUT_OF_RANGE: return ps_range(d, x) == 2;
    case CSS_PC_OPEN: return (form_is(d, x, "details") || form_is(d, x, "dialog")) && ps_attr(d, x, "open");
    case CSS_PC_MODAL: return (d->node[x].state & DOM_STATE_MODAL) != 0;
    case CSS_PC_POPOVER: return (d->node[x].state & DOM_STATE_POPOVER) != 0;
    case CSS_PC_PAUSED: return ps_media(d, x);
    case CSS_PC_MUTED: return ps_media(d, x) && ps_attr(d, x, "muted");
    default: return 0;
    }
}

int css_pc_lang(const dom_document *d, uint32_t x, const char *t, size_t n) {
    const char *v = 0;
    size_t vn = 0;
    int got = 0;
    vector<char> doc;
    for (uint32_t y = x; y && !got; y = ps_up(d, y)) {
        /* xml:lang, in its namespace as the parser gives it a foreign element, before lang */
        uint32_t a = 0, l = 0;
        for (uint32_t q = d->node[y].first_attr; q; q = d->attr[q].next) {
            if (d->attr[q].ns == DOM_ATTR_NAMESPACE_XML && names_is(d, d->attr[q].name, "xml:lang", 8)) a = q;
            else if (names_is(d, d->attr[q].name, "lang", 4)) l = q;
        }
        if (!a && l && (d->node[y].ns == DOM_NAMESPACE_HTML || d->node[y].ns == DOM_NAMESPACE_SVG)) a = l;
        if (!a) continue;
        got = 1;
        vn = d->attr[a].value.len;
        if (vn) v = text_ptr(d, d->attr[a].value);
    }
    if (!got) {
        ps_need(d, PS_HAVE_LANG);
        append_range(doc, data(ps_doclang), len(ps_doclang));
        v = data(doc);
        vn = len(doc);
    }
    if (!vn || !n || vn < n) return 0;
    for (size_t i = 0; i < n; i++) if (ps_lower(v[i]) != ps_lower(t[i])) return 0;
    return vn == n || v[n] == '-';
}

/* ---- directionality (HTML 3.2.6.4) ---- */

/* the direction the text s gives, its first strong character's: 1 right to left, 0 left to right, -1 none */
static int ps_strong(const char *s, size_t n) {
    for (size_t i = 0; i < n;) {
        unsigned char c = (unsigned char)s[i];
        uint32_t cp = c;
        size_t l = c < 0x80 ? 1 : c < 0xE0 ? 2 : c < 0xF0 ? 3 : 4;
        if (l > 1 && i + l <= n) {
            cp = c & (0xFF >> (l + 1));
            for (size_t k = 1; k < l; k++) cp = cp << 6 | ((unsigned char)s[i + k] & 63);
        }
        i += l;
        size_t lo = 0, hi = sizeof amb_bidi_class / sizeof amb_bidi_class[0];
        while (hi - lo > 1) {
            size_t mid = (lo + hi) / 2;
            if ((amb_bidi_class[mid] >> 5) <= cp) lo = mid;
            else hi = mid;
        }
        uint32_t cl = amb_bidi_class[lo] & 31;
        if (cl == 0) return 0;
        if (cl == 1 || cl == 2) return 1;
    }
    return -1;
}
/* x's dir attribute: 1 ltr, 2 rtl, 3 auto, 0 none it knows */
static int ps_dir_attr(const dom_document *d, uint32_t x) {
    uint32_t a = d->node[x].ns == DOM_NAMESPACE_HTML ? ps_attr(d, x, "dir") : 0;
    return !a ? 0 : ps_attr_is(d, a, "ltr") ? 1 : ps_attr_is(d, a, "rtl") ? 2 : ps_attr_is(d, a, "auto") ? 3 : 0;
}
static int ps_text(const dom_document *d, uint32_t x) {
    amb_span v = d->node[x].data;
    return v.len ? ps_strong(text_ptr(d, v), v.len) : -1;
}
/* what the text in x says (the contained text auto directionality), -1 nothing: the elements that have a direction of their
   own left out, x too when it is one of a slot's (self) */
static int ps_contained(const dom_document *d, uint32_t x, int self) {
    int past = 0;
    for (uint32_t y = x; y; y = ps_next(d, y, x, past)) {
        past = 0;
        if (d->node[y].kind == DOM_NODE_KIND_TEXT) {
            int r = ps_text(d, y);
            if (r >= 0) return r;
            continue;
        }
        if (d->node[y].kind != DOM_NODE_KIND_ELEMENT || (y == x && !self)) continue;
        if (form_is(d, y, "bdi") || form_is(d, y, "script") || form_is(d, y, "style") || form_is(d, y, "textarea") || ps_dir_attr(d, y)) {
            if (y == x) return -1;
            past = 1;
        } else if (form_is(d, y, "slot")) {
            uint32_t h = dom_shadow_root_host(d, dom_tree_root(d, y));
            if (h) return css_directionality(d, h);
        }
    }
    return -1;
}
/* what dir=auto makes of x */
static int ps_auto(const dom_document *d, uint32_t x) {
    int area = form_is(d, x, "textarea"), in = form_is(d, x, "input"), ty = in ? form_input_type(d, x) : 0;
    if (area || (in && (form_texty(ty) || ty == FORM_HIDDEN || ty == FORM_SUBMIT || ty == FORM_RESET || ty == FORM_BUTTON))) {
        vector<char> v;
        ps_value(d, x, &v);
        return ps_strong(data(v), len(v)) == 1;
    }
    if (d->node[x].assigned_first && form_is(d, x, "slot")) {
        for (uint32_t c = d->node[x].assigned_first; c; c = d->node[c].assigned_next) {
            int r = d->node[c].kind == DOM_NODE_KIND_TEXT ? ps_text(d, c) : ps_contained(d, c, 1);
            if (r >= 0) return r;
        }
        return 0;
    }
    return ps_contained(d, x, 0) == 1;
}
int css_directionality(const dom_document *d, uint32_t x) {
    for (uint32_t y = x; y; y = ps_up(d, y)) {
        int a = ps_dir_attr(d, y);
        if (a == 1 || a == 2) return a - 1;
        if (a == 3 || form_is(d, y, "bdi")) {
            /* the last one asked is kept: its descendants ask it again, one after another */
            ps_need(d, 0);
            if (ps_f.dir_of != y) {
                int r = ps_auto(d, y);
                ps_need(d, 0);
                ps_f.dir_of = y;
                ps_f.dir = (uint32_t)r;
            }
            return (int)ps_f.dir;
        }
        if (form_is(d, y, "input") && form_input_type(d, y) == FORM_TEL) return 0;
    }
    return 0;
}
int css_pc_dir(const dom_document *d, uint32_t x, const char *t, size_t n) {
    int ltr = ps_is(t, n, "ltr");
    return (ltr || ps_is(t, n, "rtl")) && css_directionality(d, x) == !ltr;
}

int css_pc_state(const dom_document *d, uint32_t x, const char *t, size_t n) {
    uint32_t l = ps_live_of(d, x, PS_LIVE_STATES);
    if (!l) return 0;
    ps_live e = at(ps_lives, l - 1);
    const char *s = data(ps_ltext) + e.off;
    for (size_t i = 0; i < e.n;) {
        size_t k = strnlen(s + i, e.n - i);
        if (k == n && memcmp(s + i, t, n) == 0) return 1;
        i += k + 1;
    }
    return 0;
}
