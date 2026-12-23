/* src/layout/text.c -- a document's text as it is rendered: what innerText reads (HTML 3.2.7, its "rendered text
   collection steps"), as Chromium computes it (its ElementInnerTextCollector, measured: tests/pages/innertext*.html).

   TWO PASSES. page_text_make walks the flat tree once over the cascade's styles: what each node is in the rendering --
   the display its box is used with, whether it is visible, whether what is in it is rendered at all -- and each text
   node's text as its line boxes hold it: its letters cased as text-transform has them, its white space kept (a pre's
   tabs and line ends) or collapsed over its whole inline formatting context, whatever lines the width broke it into.
   page_text_inner then walks an element's own tree (what a shadow tree holds is no text of its host's; a slotted node is
   where its host has it) and joins what is visible:

     a paragraph is set off by two line ends at least, a block, a caption, a float, a flex item and an absolutely
     positioned box by one, none at the text's own start and end; a br is one; a table's cells are set apart by a tab, its
     rows by a line end; a select is its options, a line each. A replaced element (an image, a field, a frame) has none,
     nor has what CSS generates.

   An element that is not rendered (display: none, one in no document) gives its textContent.

   NOT DONE: content-visibility (its hidden and its far parts' text is here), an object whose data did not load,
   -webkit-text-security's dots, Lithuanian's case rules. */
#include <string.h>
#include <vector.pl>
#include <amb.pl>
amb_interface(dom);
amb_interface(net);
amb_interface(css);
amb_interface(layout);
#include "../css/css.h"
#include "../dom/dom.h"
#include "../paint/font.h"
#include "layout.h"
#include "text.h"

void page_text_make(const dom_document *d, const css_style *st, const layout_tree *lt, page_text *pt);

/* the engine's Unicode case tables (src/js/regexp.c; src/js/js.h says what each is) */
uint32_t js_uni_upper(uint32_t c);
uint32_t js_uni_lower(uint32_t c);
uint32_t js_uni_special(uint32_t c, int upper, uint32_t *out);
int js_uni_cased(uint32_t c);
int js_uni_case_ignorable(uint32_t c);
int js_uni_id_start(uint32_t c);

/* what a node is in the rendering: a kind, and what more is to know of it */
enum {
    TX_NONE,            /* no box: display: none and all in it, white space no line holds, a shadow host's child in no slot */
    TX_CONTENTS,        /* display: contents: no box, but its children's */
    TX_INLINE,          /* an inline box, a text's */
    TX_ATOMIC,          /* an atomic inline: an inline-block, a replaced element */
    TX_BLOCK, TX_CAPTION, TX_ROWS, TX_ROW, TX_CELL, TX_COLUMN,
    TX_KIND = 0xF,
    TX_HIDDEN = 0x10,   /* its visibility is not visible */
    TX_APART = 0x20,    /* out of the flow: a float, an absolutely positioned box */
    TX_ITEMS = 0x40,    /* its children are boxes each (a flex or grid container): white space alone is none */
    TX_TABLED = 0x80,   /* its children are a table's parts (a table, its row groups, its rows): the same */
    TX_CLOSED = 0x100,  /* what is in it is not rendered: a replaced element, a form's field */
    TX_DUMB = 0x200,    /* text directly in it is not rendered: an SVG or MathML element that is none of text's, a closed details */
    TX_BLANK = 0x400,   /* a text of white space alone */
    TX_P = 0x800, TX_BR = 0x1000, TX_SELECT = 0x2000, TX_OPTION = 0x4000, TX_WBR = 0x8000,
    TX_WS = 0x30000, TX_WS_LINE = 0x10000, TX_WS_PRE = 0x20000,     /* white space kept: pre-line's line ends, or all */
    TX_TT = 0x700000, TX_UPPER = 0x100000, TX_LOWER = 0x200000, TX_CAPS = 0x300000, TX_MATH = 0x400000,
    TX_PLACED = 0x1000000,  /* it is absolutely positioned */
    TX_FIRST = 0x800000 /* until the walk comes to it: it has a ::first-letter or a ::first-line cased another way (tx_firsts) */
};
/* a language whose letters are cased another way (its lang attribute's) */
enum { TX_ROOT, TX_TURKIC, TX_GREEK, TX_DUTCH };

/* ---- letters cased ---- */

static void tx_cp(vector<char> *out, uint32_t c) {
    if (c < 0x80) push(out, (char)c);
    else if (c < 0x800) { push(out, (char)(0xC0 | c >> 6)); push(out, (char)(0x80 | (c & 0x3F))); }
    else if (c < 0x10000) { push(out, (char)(0xE0 | c >> 12)); push(out, (char)(0x80 | (c >> 6 & 0x3F))); push(out, (char)(0x80 | (c & 0x3F))); }
    else {
        push(out, (char)(0xF0 | c >> 18));
        push(out, (char)(0x80 | (c >> 12 & 0x3F)));
        push(out, (char)(0x80 | (c >> 6 & 0x3F)));
        push(out, (char)(0x80 | (c & 0x3F)));
    }
}
/* the last code point of s[0, n), 0 for none */
static uint32_t tx_last(const char *s, size_t n) {
    size_t i = n;
    if (!n) return 0;
    do i--; while (i > 0 && ((unsigned char)s[i] & 0xC0) == 0x80);
    return amb_utf8_next(s, n, &i);
}
/* a Greek vowel or consonant with an accent or a dialytika: its capital without them, and which it had (1 an accent, 2 a
   dialytika); any other Greek letter its capital; 0 for what is no Greek letter */
static uint32_t tx_greek(uint32_t c, int *marks) {
    static const uint16_t t[][3] = { { 0x386, 0x391, 1 }, { 0x388, 0x395, 1 }, { 0x389, 0x397, 1 }, { 0x38A, 0x399, 1 }, { 0x38C, 0x39F, 1 },
                                     { 0x38E, 0x3A5, 1 }, { 0x38F, 0x3A9, 1 }, { 0x390, 0x399, 3 }, { 0x3AA, 0x399, 2 }, { 0x3AB, 0x3A5, 2 },
                                     { 0x3AC, 0x391, 1 }, { 0x3AD, 0x395, 1 }, { 0x3AE, 0x397, 1 }, { 0x3AF, 0x399, 1 }, { 0x3B0, 0x3A5, 3 },
                                     { 0x3CA, 0x399, 2 }, { 0x3CB, 0x3A5, 2 }, { 0x3CC, 0x39F, 1 }, { 0x3CD, 0x3A5, 1 }, { 0x3CE, 0x3A9, 1 } };
    *marks = 0;
    for (size_t i = 0; i < sizeof t / sizeof t[0]; i++) if (t[i][0] == c) { *marks = t[i][2]; return t[i][1]; }
    return (c >= 0x391 && c <= 0x3A9) || (c >= 0x3B1 && c <= 0x3C9) ? js_uni_upper(c) : 0;
}
static int tx_greek_vowel(uint32_t up) {
    return up == 0x391 || up == 0x395 || up == 0x397 || up == 0x399 || up == 0x39F || up == 0x3A5 || up == 0x3A9;
}
/* Greek in capitals (ICU's): no accents but a dialytika, which an iota or upsilon after an accented vowel takes; a lone
   eta's accent kept */
static void tx_upper_greek(const char *s, size_t n, vector<char> *out) {
    int after = 0, word = 0;            /* an accented vowel without a dialytika is before; a letter is */
    for (size_t i = 0; i < n;) {
        int m;
        uint32_t c = amb_utf8_next(s, n, &i), up = tx_greek(c, &m);
        if (!up) {
            uint32_t to[3], k = js_uni_special(c, 1, to);
            if (!k) { to[0] = js_uni_upper(c); k = 1; }
            for (uint32_t q = 0; q < k; q++) tx_cp(out, to[q]);
            word = js_uni_cased(c) || (word && js_uni_case_ignorable(c));
            after = 0;
            continue;
        }
        int plain = m;
        for (;;) {
            size_t j = i;
            uint32_t mark = j < n ? amb_utf8_next(s, n, &j) : 0;
            if (mark == 0x300 || mark == 0x301 || mark == 0x342) m |= 1;
            else if (mark == 0x308) m |= 2;
            else break;
            i = j;
        }
        if (after && (up == 0x399 || up == 0x3A5)) m |= 2;
        after = tx_greek_vowel(up) && (m & 1) && !(m & 2);
        size_t j = i;
        uint32_t nx = j < n ? amb_utf8_next(s, n, &j) : 0;
        if (up == 0x397 && plain == 1 && !word && !js_uni_cased(nx)) up = 0x389;
        else if ((m & 2) && up == 0x399) up = 0x3AA;
        else if ((m & 2) && up == 0x3A5) up = 0x3AB;
        tx_cp(out, up);
        word = 1;
    }
}
/* a cased letter beside s's byte i, what case ignores passed over: before it, or from it on (a sigma is final between
   one and none) */
static int tx_cased_near(const char *s, size_t n, size_t i, int back) {
    if (back) {
        while (i > 0) {
            size_t j = i;
            do j--; while (j > 0 && ((unsigned char)s[j] & 0xC0) == 0x80);
            size_t k = j;
            uint32_t c = amb_utf8_next(s, n, &k);
            if (!js_uni_case_ignorable(c)) return js_uni_cased(c);
            i = j;
        }
        return 0;
    }
    while (i < n) {
        uint32_t c = amb_utf8_next(s, n, &i);
        if (!js_uni_case_ignorable(c)) return js_uni_cased(c);
    }
    return 0;
}
/* a word's first letter as a title has it: a digraph's titled form, an expansion's (a sharp s, a ligature) first letter */
static void tx_title(uint32_t c, vector<char> *out) {
    if ((c >= 0x1C4 && c <= 0x1CC) || (c >= 0x1F1 && c <= 0x1F3)) {
        tx_cp(out, c >= 0x1F1 ? 0x1F2 : 0x1C5 + (c - 0x1C4) / 3 * 3);
        return;
    }
    if (c >= 0x10D0 && c <= 0x10FF) { tx_cp(out, c); return; }      /* Georgian: a title's letters are the small ones */
    uint32_t to[3], k = js_uni_special(c, 1, to);
    /* a Greek vowel with an iota below it keeps it there */
    if (!k || (k == 2 && to[1] == 0x399 && js_uni_upper(c) != c)) { tx_cp(out, js_uni_upper(c)); return; }
    int had = 0;
    for (uint32_t q = 0; q < k; q++) {
        tx_cp(out, had ? js_uni_lower(to[q]) : to[q]);
        had |= js_uni_cased(to[q]);
    }
}
/* the class of a code point in a word, as Chromium splits words for capitalize (UAX #29's, a full stop and a colon
   splitting letters): 1 a letter, 2 a digit, 3 _, 4 ' or a right single quote, 5 the middle dot, 6 . , or ;, 7 a word of
   its own (an ideograph, a kana), 0 anything else */
static int tx_word_class(uint32_t c) {
    if (c < 0x80) {
        if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z')) return 1;
        if (c >= '0' && c <= '9') return 2;
        return c == '_' ? 3 : c == '\'' ? 4 : c == '.' || c == ',' || c == ';' ? 6 : 0;
    }
    if (c == 0xB7) return 5;
    if (c == 0x2018 || c == 0x2019) return 4;
    if ((c >= 0x3041 && c <= 0x30FF) || (c >= 0x3400 && c <= 0x9FFF) || (c >= 0xF900 && c <= 0xFAFF) || (c >= 0x20000 && c <= 0x3FFFF)) return 7;
    if (js_uni_id_start(c)) return 1;
    return c >= 0x300 && (c < 0x2000 || c > 0x20FF) && js_uni_case_ignorable(c) ? 8 : 0;    /* 8: a mark, of the letter before it */
}
/* s[0, n)'s words with a capital first, prev the code point before it (a word that begins with _ has its first letter
   after that a capital) */
static void tx_capitalize(const char *s, size_t n, int lang, uint32_t prev, vector<char> *out) {
    int cl0 = prev ? tx_word_class(prev) : 0, in = cl0 == 1 || cl0 == 2, last = in ? cl0 : 0;
    for (size_t i = 0; i < n;) {
        uint32_t c = amb_utf8_next(s, n, &i);
        int cl = tx_word_class(c), first = 0;
        if (cl == 1 || cl == 2) {
            first = !in;
            in = 1;
            last = cl;
        } else if (cl == 3) last = cl;
        else if (in && cl >= 4 && cl <= 6) {
            size_t j = i;
            int nc = j < n ? tx_word_class(amb_utf8_next(s, n, &j)) : 0;
            if (!((cl != 6 && last == 1 && nc == 1) || (cl != 5 && last == 2 && nc == 2))) in = 0;
        } else if (cl != 8) in = 0;
        if (!first) { tx_cp(out, c); continue; }
        size_t j = i;
        if (lang == TX_DUTCH && (c == 'i' || c == 'I') && j < n && (s[j] == 'j' || s[j] == 'J')) { append_range(out, "IJ", 2); i++; }
        else if (lang == TX_TURKIC && c == 'i') tx_cp(out, 0x130);
        else tx_title(c, out);
    }
}
/* s[0, n) cased as the text-transform tt (TX_UPPER ...) has it, in lang, prev the code point before it, into out */
static void tx_case(const char *s, size_t n, uint32_t tt, int lang, uint32_t prev, vector<char> *out) {
    if (tt == TX_CAPS) { tx_capitalize(s, n, lang, prev, out); return; }
    if (tt == TX_MATH) {
        /* math-auto: a text of one letter italic (as Chromium has it) */
        size_t i = 0;
        uint32_t c = n ? amb_utf8_next(s, n, &i) : 0;
        if (n && i == n) tx_cp(out, lay_math_italic(c));
        else append_range(out, s, n);
        return;
    }
    if (tt == TX_UPPER && lang == TX_GREEK) { tx_upper_greek(s, n, out); return; }
    for (size_t i = 0; i < n;) {
        size_t b = i;
        uint32_t c = amb_utf8_next(s, n, &i), to[3], k;
        if (c < 0x80 && (lang != TX_TURKIC || (c | 0x20) != 'i')) { tx_cp(out, tt == TX_UPPER ? js_uni_upper(c) : js_uni_lower(c)); continue; }
        if (lang == TX_TURKIC && (c == 'i' || c == 0x130 || c == 'I')) {
            if (tt == TX_UPPER) tx_cp(out, c == 'i' ? 0x130 : c);
            else if (c == 'I' && i + 1 < n && (unsigned char)s[i] == 0xCC && (unsigned char)s[i + 1] == 0x87) { push(out, 'i'); i += 2; }
            else tx_cp(out, c == 'I' ? 0x131 : 'i');
            continue;
        }
        k = js_uni_special(c, tt == TX_UPPER, to);
        if (!k) {
            to[0] = tt == TX_UPPER ? js_uni_upper(c) : js_uni_lower(c);
            k = 1;
            if (tt == TX_LOWER && c == 0x3A3 && tx_cased_near(s, n, b, 1) && !tx_cased_near(s, n, i, 0)) to[0] = 0x3C2;
        }
        for (uint32_t q = 0; q < k; q++) tx_cp(out, to[q]);
    }
}
/* x's language, of those cased another way: its nearest lang attribute's */
static int tx_lang(const dom_document *d, uint32_t x) {
    uint32_t a = names_find(d, "lang", 4);
    for (uint32_t y = a ? x : 0; y; y = dom_flat_parent(d, y)) {
        for (uint32_t at = d->node[y].kind == DOM_NODE_KIND_ELEMENT ? d->node[y].first_attr : 0; at; at = d->attr[at].next) {
            if (d->attr[at].name != a) continue;
            const char *v = text_ptr(d, d->attr[at].value);
            size_t n = d->attr[at].value.len;
            char l[3] = { n > 0 ? (char)(v[0] | 0x20) : 0, n > 1 ? (char)(v[1] | 0x20) : 0, 0 };
            if (n > 2 && v[2] != '-' && v[2] != '_') return TX_ROOT;
            return strcmp(l, "tr") == 0 || strcmp(l, "az") == 0 ? TX_TURKIC : strcmp(l, "el") == 0 ? TX_GREEK : strcmp(l, "nl") == 0 ? TX_DUTCH : TX_ROOT;
        }
    }
    return TX_ROOT;
}

/* ---- what each element is ---- */

static int tx_word(const css_style *st, uint32_t c, const char *w) {
    return st->cval[c].unit == CSS_UNIT_KEYWORD && names_is(st, st->cval[c].word, w, strlen(w));
}
static uint32_t tx_transform(const css_style *st, uint32_t c) {
    return tx_word(st, c, "uppercase") ? TX_UPPER : tx_word(st, c, "lowercase") ? TX_LOWER : tx_word(st, c, "capitalize") ? TX_CAPS :
           tx_word(st, c, "math-auto") ? TX_MATH : 0;
}
/* a style's part of it: its values from first */
static uint32_t tx_style(const css_style *st, uint32_t first) {
    uint32_t c = first + CSS_PROP_DISPLAY, f = 0;
    if (tx_word(st, c, "none")) return TX_NONE;
    if (tx_word(st, c, "contents")) f = TX_CONTENTS;
    else if (tx_word(st, c, "inline")) f = TX_INLINE;
    else if (tx_word(st, c, "flex") || tx_word(st, c, "grid")) f = TX_BLOCK | TX_ITEMS;
    else if (tx_word(st, c, "inline-flex") || tx_word(st, c, "inline-grid")) f = TX_ATOMIC | TX_ITEMS;
    else if (tx_word(st, c, "inline-block") || tx_word(st, c, "-webkit-inline-box")) f = TX_ATOMIC;
    else if (tx_word(st, c, "table")) f = TX_BLOCK | TX_TABLED;
    else if (tx_word(st, c, "inline-table")) f = TX_ATOMIC | TX_TABLED;
    else if (tx_word(st, c, "table-row-group") || tx_word(st, c, "table-header-group") || tx_word(st, c, "table-footer-group")) f = TX_ROWS | TX_TABLED;
    else if (tx_word(st, c, "table-row")) f = TX_ROW | TX_TABLED;
    else if (tx_word(st, c, "table-cell")) f = TX_CELL;
    else if (tx_word(st, c, "table-caption")) f = TX_CAPTION;
    else if (tx_word(st, c, "table-column") || tx_word(st, c, "table-column-group")) f = TX_COLUMN;
    else f = TX_BLOCK;
    c = first + CSS_PROP_VISIBILITY;
    if (tx_word(st, c, "hidden") || tx_word(st, c, "collapse")) f |= TX_HIDDEN;
    if (tx_word(st, first + CSS_PROP_POSITION, "absolute") || tx_word(st, first + CSS_PROP_POSITION, "fixed")) f |= TX_APART | TX_PLACED;
    else if (!tx_word(st, first + CSS_PROP_FLOAT, "none")) f |= TX_APART;
    c = first + CSS_PROP_WHITE_SPACE;
    if (tx_word(st, c, "pre") || tx_word(st, c, "pre-wrap") || tx_word(st, c, "break-spaces")) f |= TX_WS_PRE;
    else if (tx_word(st, c, "pre-line")) f |= TX_WS_LINE;
    return f | tx_transform(st, first + CSS_PROP_TEXT_TRANSFORM);
}
static int tx_named(const dom_document *d, uint32_t x, const char *w) { return names_is(d, d->node[x].name, w, strlen(w)); }
static uint32_t tx_attr(const dom_document *d, uint32_t x, const char *w) {
    uint32_t a = names_find(d, w, strlen(w));
    for (uint32_t at = a ? d->node[x].first_attr : 0; at; at = d->attr[at].next) if (d->attr[at].name == a) return at;
    return 0;
}
static int tx_attr_is(const dom_document *d, uint32_t at, const char *w) {
    amb_span v = d->attr[at].value;
    return at && v.len == strlen(w) && memcmp(text_ptr(d, v), w, v.len) == 0;
}
/* a select drawn as a list, its options in it: with multiple, or a size of more than one */
static int tx_listbox(const dom_document *d, uint32_t x) {
    uint32_t at = tx_attr(d, x, "size");
    amb_span v = d->attr[at].value;
    long n = 0;
    for (size_t i = 0; at && i < v.len && n < 1000; i++) {
        char c = text_ptr(d, v)[i];
        if (c < '0' || c > '9') break;
        n = n * 10 + (c - '0');
    }
    return n > 1 || (n == 0 && tx_attr(d, x, "multiple"));
}
/* the element x of HTML's, f its style's */
static uint32_t tx_html(const dom_document *d, uint32_t x, uint32_t f) {
    static const char *const closed[] = { "img", "input", "textarea", "iframe", "video", "audio", "canvas", "embed", "meter", "progress", "frame" };
    const char *n = names_ptr(d, d->node[x].name);
    /* the first letters' look keeps most elements from the comparisons */
    if (n[0] == 'p' && !n[1]) return f | TX_P;
    if (n[0] == 'd' && tx_named(d, x, "details")) return tx_attr(d, x, "open") ? f : f | TX_DUMB;
    if (n[0] == 'b' && n[1] == 'r' && !n[2]) return f | TX_BR;
    if (n[0] == 'w' && tx_named(d, x, "wbr")) return f | TX_WBR;
    if (n[0] == 'o' && tx_named(d, x, "option")) return (f & ~(uint32_t)TX_KIND) | TX_BLOCK | TX_OPTION;
    if (n[0] == 'o' && tx_named(d, x, "optgroup")) return (f & ~(uint32_t)TX_KIND) | TX_BLOCK;
    int shut = 0;
    if (n[0] == 's' && tx_named(d, x, "select")) { f |= TX_SELECT; shut = !tx_listbox(d, x); f |= shut ? 0 : TX_DUMB; }
    else if (n[0] == 'o' && tx_named(d, x, "object")) shut = tx_attr(d, x, "data") != 0;
    else for (size_t i = 0; i < sizeof closed / sizeof closed[0] && !shut; i++) shut = n[0] == closed[i][0] && tx_named(d, x, closed[i]);
    if (n[0] == 'i' && shut && tx_named(d, x, "input") && tx_attr_is(d, tx_attr(d, x, "type"), "hidden")) return TX_NONE;
    if (shut) f |= TX_CLOSED;
    /* an atomic inline whatever its display says, when that is inline */
    if ((shut || (f & TX_SELECT)) && (f & TX_KIND) == TX_INLINE) f = (f & ~(uint32_t)TX_KIND) | TX_ATOMIC;
    return f;
}
/* x is the first element among its parent's children */
static int tx_first_child(const dom_document *d, uint32_t x) {
    for (uint32_t y = d->node[x].prev_sibling; y; y = d->node[y].prev_sibling) if (d->node[y].kind == DOM_NODE_KIND_ELEMENT) return 0;
    return 1;
}
/* the element x of SVG's, in the element whose is pf: text is drawn in a text element and a foreignObject alone */
static uint32_t tx_svg(const dom_document *d, uint32_t x, uint32_t f, uint32_t pf) {
    static const char *const groups[] = { "g", "a", "switch", "svg", "defs", "symbol", "clipPath", "mask", "pattern", "marker" };
    static const char *const texts[] = { "tspan", "textPath", "a" };
    uint32_t keep = f & ~(uint32_t)TX_KIND, p = d->node[x].parent;
    int inner = d->node[p].kind == DOM_NODE_KIND_ELEMENT && d->node[p].ns == DOM_NAMESPACE_SVG && !tx_named(d, p, "foreignObject");
    int in_text = inner && !(pf & TX_DUMB);
    /* a switch draws one of its children: the first (what each asks for is not asked) */
    if (inner && tx_named(d, p, "switch") && !tx_first_child(d, x)) return TX_NONE;
    if (tx_named(d, x, "text")) {
        uint32_t sp = tx_attr(d, x, "xml:space");
        return keep | TX_BLOCK | (tx_attr_is(d, sp, "preserve") ? TX_WS_PRE : 0);
    }
    if (tx_named(d, x, "foreignObject")) return keep | TX_BLOCK;
    for (size_t i = 0; in_text && i < 3; i++) if (tx_named(d, x, texts[i])) return keep | TX_INLINE;
    if (in_text) return TX_NONE;
    for (size_t i = 0; i < sizeof groups / sizeof groups[0]; i++) {
        if (!tx_named(d, x, groups[i])) continue;
        /* an outer svg element is a replaced one, a box as its display says */
        int outer = i == 3 && !inner;
        return (outer ? (f & TX_KIND) == TX_INLINE ? keep | TX_ATOMIC : f : keep | TX_INLINE) | TX_DUMB;
    }
    return TX_NONE;
}
/* the element x of MathML's, in the element whose is pf (no layout of ours: its tokens and rows are blocks each, as
   Chromium's boxes of them are, a table's cells cells) */
static uint32_t tx_math(const dom_document *d, uint32_t x, uint32_t f, uint32_t pf) {
    static const char *const tokens[] = { "mi", "mn", "mo", "ms", "mtext" };
    uint32_t keep = (f & ~(uint32_t)TX_KIND) | (pf & TX_HIDDEN), p = d->node[x].parent;
    int first = tx_first_child(d, x);
    if (tx_named(d, x, "math")) {
        int block = tx_attr_is(d, tx_attr(d, x, "display"), "block") || (f & TX_KIND) == TX_BLOCK;
        return keep | (block ? TX_BLOCK : TX_ATOMIC) | TX_DUMB;
    }
    if (tx_named(d, x, "annotation") || tx_named(d, x, "annotation-xml") || (!first && (tx_named(d, p, "semantics") || tx_named(d, p, "maction")))) return TX_NONE;
    for (size_t i = 0; i < sizeof tokens / sizeof tokens[0]; i++)
        if (tx_named(d, x, tokens[i])) return keep | TX_BLOCK | (i == 0 && !(f & TX_TT) ? TX_MATH : 0);
    if (tx_named(d, x, "mtable")) return keep | TX_BLOCK | TX_TABLED | TX_DUMB;
    if (tx_named(d, x, "mtr")) return keep | TX_ROW | TX_TABLED | TX_DUMB;
    if (tx_named(d, x, "mtd")) return keep | TX_CELL | TX_DUMB;
    return keep | TX_BLOCK | TX_DUMB | (tx_named(d, x, "mphantom") ? TX_HIDDEN : 0);
}

/* ---- the first pass: each text as its lines hold it ---- */

/* an inline formatting context's text so far: what it ends with */
typedef struct tx_flow {
    int sp;             /* 0 nothing, or a forced break: white space after it goes; 1 a collapsible space; 2 anything else */
    int nl;             /* that space had a line end in it */
    int zw;             /* a zero width space is last: a line end beside one is nothing */
    uint32_t node;      /* the text node that space ends */
} tx_flow;
/* a casing a first letter or a first line has to itself: the element whose it is, its text-transform, and of a line how
   many characters (white space not counted) are still to come */
typedef struct tx_first { uint32_t node, tt, left; } tx_first;

static int tx_ws(char c) { return c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\f'; }
static int tx_zwsp(const char *s, size_t n) {
    return n >= 3 && (unsigned char)s[0] == 0xE2 && (unsigned char)s[1] == 0x80 && (unsigned char)s[2] == 0x8B;
}
/* the collapsible space a line or a block ends in, gone */
static void tx_trim(page_text *pt, tx_flow *f, uint32_t cur) {
    if (f->sp != 1) return;
    if (f->node == cur) pop(pt->buf);
    pt->cnt[f->node]--;
    f->sp = 2;
}
static void tx_add(page_text *pt, uint32_t x, const char *s, size_t n) {
    append_range(pt->buf, s, n);
    pt->cnt[x] += (uint32_t)n;
}
/* the text s[0, n) of the node x, whose white space ws says to keep (TX_WS_PRE), its line ends alone (TX_WS_LINE) or
   none of */
static void tx_put(page_text *pt, uint32_t x, const char *s, size_t n, uint32_t ws, tx_flow *f) {
    size_t i = 0;
    while (i < n) {
        size_t j = i;
        if (ws == TX_WS_PRE) {
            while (j < n && s[j] != '\n') j++;
            if (j > i) { tx_add(pt, x, s + i, j - i); f->sp = 2; f->zw = j - i >= 3 && tx_zwsp(s + j - 3, 3); }
            if (j < n) { tx_add(pt, x, "\n", 1); f->sp = 0; f->zw = 0; j++; }
            i = j;
            continue;
        }
        if (s[i] == '\n' && ws == TX_WS_LINE) {
            tx_trim(pt, f, x);
            tx_add(pt, x, "\n", 1);
            f->sp = 0;
            f->zw = 0;
            i++;
            continue;
        }
        int nl = 0;
        while (j < n && (s[j] == ' ' || s[j] == '\t' || s[j] == '\r' || (s[j] == '\n' && ws != TX_WS_LINE))) { nl |= s[j] == '\n'; j++; }
        if (j > i) {
            if (f->sp == 2 && !(nl && (f->zw || tx_zwsp(s + j, n - j)))) {
                tx_add(pt, x, " ", 1);
                f->sp = 1;
                f->nl = nl;
                f->node = x;
            }
            i = j;
            continue;
        }
        while (j < n && s[j] != ' ' && s[j] != '\t' && s[j] != '\r' && s[j] != '\n') j++;
        if (f->sp == 1 && f->nl && tx_zwsp(s + i, n - i)) tx_trim(pt, f, x);
        tx_add(pt, x, s + i, j - i);
        f->sp = 2;
        f->zw = j - i >= 3 && tx_zwsp(s + j - 3, 3);
        i = j;
    }
}

/* the bytes of s a ::first-letter takes: *b where it begins (after white space), its end returned; 0 when s has none.
   Its punctuation, before and after its letter, is its (CSS Pseudo 4, 2.3) */
static int tx_punct(uint32_t c) {
    if (c < 0x80) return c > ' ' && !((c | 0x20) >= 'a' && (c | 0x20) <= 'z') && !(c >= '0' && c <= '9') && c != '$' && c != '+' && c != '<' && c != '=' && c != '>' && c != '^' && c != '`' && c != '|' && c != '~' && c != '-' && c != '_';
    return c == 0xA1 || c == 0xA7 || c == 0xAB || c == 0xB6 || c == 0xB7 || c == 0xBB || c == 0xBF || (c >= 0x2010 && c <= 0x2027) ||
           (c >= 0x2030 && c <= 0x205E && c != 0x203F && c != 0x2040 && c != 0x2044 && c != 0x2052 && c != 0x2054) || (c >= 0x3001 && c <= 0x3003) ||
           (c >= 0x3008 && c <= 0x3011);
}
static size_t tx_letter(const char *s, size_t n, size_t *b) {
    size_t i = 0;
    while (i < n && tx_ws(s[i])) i++;
    *b = i;
    if (i >= n) return 0;
    size_t j = i;
    while (j < n) {
        size_t k = j;
        if (!tx_punct(amb_utf8_next(s, n, &k))) break;
        j = k;
    }
    if (j < n) amb_utf8_next(s, n, &j);
    while (j < n) {
        size_t k = j;
        if (!tx_punct(amb_utf8_next(s, n, &k))) break;
        j = k;
    }
    return j;
}
/* where the first `left' characters of s that are not white space end, and how many are then still to come */
static size_t tx_chars(const char *s, size_t n, uint32_t *left) {
    size_t i = 0;
    while (i < n && *left) {
        int ws = tx_ws(s[i]);
        amb_utf8_next(s, n, &i);
        if (!ws) (*left)--;
    }
    return i;
}

/* the text node x under p: whether a box holds it, and its text */
static void tx_text(const dom_document *d, page_text *pt, uint32_t x, uint32_t p, tx_flow *f, tx_first *fl, tx_first *ln, uint32_t *prev) {
    uint32_t pf = at(pt->is, p);
    amb_span sp = d->node[x].data;
    const char *s = text_ptr(d, sp);
    size_t n = sp.len, k = 0;
    while (k < n && tx_ws(s[k])) k++;
    if (!n || (pf & (TX_CLOSED | TX_DUMB)) || (k == n && (pf & (TX_ITEMS | TX_TABLED)))) return;
    pt->is[x] = TX_INLINE | (k == n ? TX_BLANK : 0) | (pf & TX_HIDDEN);
    pt->off[x] = (uint32_t)len(pt->buf);
    uint32_t tt = pf & TX_TT, ws = pf & TX_WS;
    size_t a = 0, b = 0;            /* s[b, a) cased as the first letter or line is */
    uint32_t ft = 0;
    if (fl->node && k < n) { a = tx_letter(s, n, &b); ft = fl->tt; fl->node = 0; }
    else if (ln->node && ln->left) { a = tx_chars(s, n, &ln->left); ft = ln->tt; }
    if (!tt && !a) tx_put(pt, x, s, n, ws, f);
    else {
        int lang = tx_lang(d, p);
        vector<char> t;
        if (tt && b) tx_case(s, b, tt, lang, *prev, &t);
        else append_range(t, s, b);
        if (ft && a > b) tx_case(s + b, a - b, ft, lang, b ? tx_last(s, b) : *prev, &t);
        else append_range(t, s + b, a > b ? a - b : 0);
        size_t c = a > b ? a : b;
        if (tt && c < n) tx_case(s + c, n - c, tt, lang, c ? tx_last(s, c) : *prev, &t);
        else append_range(t, s + c, n - c);
        tx_put(pt, x, data(t), len(t), ws, f);
    }
    *prev = tx_last(s, n);
}

/* a node's kind; whether its box stands among its parent's as a block does: its line before it ended */
static uint32_t tx_kind(const page_text *pt, uint32_t x) { return at(pt->is, x) & TX_KIND; }

/* the characters (white space not counted) of the first line box in the box b */
static uint32_t tx_line_chars(const layout_tree *lt, uint32_t b) {
    while (b && !lt->box[b].first_line) {
        uint32_t c = lt->box[b].first_child;
        while (c && (lt->box[c].float_side != LAYOUT_FLOAT_SIDE_UNFLOATED || lt->box[c].position == LAYOUT_POSITION_ABSOLUTE ||
                     lt->box[c].position == LAYOUT_POSITION_FIXED)) c = lt->box[c].next;
        b = c;
    }
    uint32_t l = b ? lt->box[b].first_line : 0, n = 0;
    for (uint32_t g = l ? lt->line[l].first_frag : 0; g; g = lt->frag[g].next) {
        if (lt->frag[g].kind != LAYOUT_FRAG_KIND_TEXT) continue;
        const char *s = text_ptr(lt, lt->frag[g].text);
        for (size_t i = 0; i < lt->frag[g].text.len; i++) if (!tx_ws(s[i]) && ((unsigned char)s[i] & 0xC0) != 0x80) n++;
    }
    return n;
}
/* the ::first-letter's and ::first-line's whose text-transform cases them: each into all (from 1), its element told of it
   until the walk comes to it (TX_FIRST; its place in all in the element's off, a line's in its cnt) */
static void tx_firsts(const dom_document *d, const css_style *st, const layout_tree *lt, page_text *pt, vector<tx_first> *all) {
    vector<uint32_t> box;
    tx_first none = { 0, 0, 0 };
    push(all, none);
    for (uint32_t i = 1; i < st->pstyle_len; i++) {
        int line = st->pstyle[i].pseudo == CSS_PSEUDO_FIRST_LINE;
        if (!st->pstyle[i].live || !st->pstyle[i].first || (!line && st->pstyle[i].pseudo != CSS_PSEUDO_FIRST_LETTER)) continue;
        uint32_t tt = tx_transform(st, st->pstyle[i].first + CSS_PROP_TEXT_TRANSFORM), x = st->pstyle[i].node.index;
        if (!tt || x >= d->node_len) continue;
        tx_first e = { x, tt, 0 };
        if (line) {
            if (!len(box)) {
                resize(&box, (size_t)d->node_len, 0u);
                for (uint32_t b = 1; b < lt->box_len; b++)
                    if (lt->box[b].live && lt->box[b].node.index < d->node_len && !box[lt->box[b].node.index]) box[lt->box[b].node.index] = b;
            }
            e.left = tx_line_chars(lt, box[x]);
        }
        pt->is[x] = TX_FIRST;
        if (line) pt->cnt[x] = (uint32_t)len(*all);
        else pt->off[x] = (uint32_t)len(*all);
        push(all, e);
    }
}

/* the element x as its style (first its values, by its style's part so far in by) and its place under p make it */
static uint32_t tx_element(const dom_document *d, const css_style *st, const page_text *pt, uint32_t x, uint32_t p, uint32_t sid, uint32_t first,
                           vector<uint32_t> *by) {
    if (!first) return TX_NONE;
    if (sid >= len(*by)) resize(by, (size_t)sid + 1, ~0u);
    if (at(*by, sid) == ~0u) (*by)[sid] = tx_style(st, first);
    uint32_t f = at(*by, sid), pf = at(pt->is, p);
    if ((f & TX_KIND) == TX_NONE) return TX_NONE;
    if (d->node[x].ns == DOM_NAMESPACE_HTML) f = tx_html(d, x, f);
    else if (d->node[x].ns == DOM_NAMESPACE_SVG) f = tx_svg(d, x, f, pf);
    else if (d->node[x].ns == DOM_NAMESPACE_MATHML) f = tx_math(d, x, f, pf);
    /* a box out of the flow among a flex container's or a table's is one of its boxes; display: contents hands its
       parent's way with its children on */
    if (pf & (TX_ITEMS | TX_TABLED)) f &= ~(uint32_t)TX_APART;
    if ((f & TX_KIND) == TX_CONTENTS) f |= pf & (TX_ITEMS | TX_TABLED | TX_DUMB);
    return f;
}

void page_text_make(const dom_document *d, const css_style *st, const layout_tree *lt, page_text *pt) {
    clear(pt->is);
    clear(pt->off);
    clear(pt->cnt);
    clear(pt->buf);
    resize(pt->is, (size_t)d->node_len, 0u);
    resize(pt->off, (size_t)d->node_len, 0u);
    resize(pt->cnt, (size_t)d->node_len, 0u);
    if (d->node_len < 2) return;
    vector<uint32_t> es, by;
    resize(es, (size_t)d->node_len, 0u);
    for (uint32_t e = 1; e < st->estyle_len; e++) if (st->estyle[e].live && st->estyle[e].node.index < d->node_len) es[st->estyle[e].node.index] = e;
    vector<tx_first> firsts;
    tx_firsts(d, st, lt, pt, &firsts);
    vector<tx_flow> outer;              /* the inline formatting contexts about this one */
    tx_flow f = { 0, 0, 0, 0 };
    tx_first fl = { 0, 0, 0 }, ln = { 0, 0, 0 };
    uint32_t prev = ' ', x = dom_flat_first(d, 1);
    pt->is[1] = TX_BLOCK;
    int down = 1;
    while (x) {
        uint32_t k;
        if (down) {
            uint32_t p = dom_flat_parent(d, x), in = 0;
            if (!p) p = 1;
            if (d->node[x].kind == DOM_NODE_KIND_TEXT) tx_text(d, pt, x, p, &f, &fl, &ln, &prev);
            else if (d->node[x].kind == DOM_NODE_KIND_ELEMENT) {
                uint32_t cased = at(pt->is, x) & TX_FIRST, e = at(es, x);
                pt->is[x] = tx_element(d, st, pt, x, p, e ? st->estyle[e].style : 0, e ? st->estyle[e].first : 0, &by);
                k = tx_kind(pt, x);
                in = k != TX_NONE && k != TX_COLUMN && !(at(pt->is, x) & TX_CLOSED);
                if (k >= TX_ATOMIC && k != TX_COLUMN) {
                    /* a box of its own lines: the line before one of the flow's blocks ends there */
                    int atomic = k == TX_ATOMIC || (k > TX_BLOCK && tx_kind(pt, p) == TX_INLINE);
                    if (!atomic && !(at(pt->is, x) & TX_APART)) { tx_trim(pt, &f, 0); f.sp = 0; }
                    push(outer, f);
                    tx_flow fresh = { 0, 0, 0, 0 };
                    f = fresh;
                    if (!(at(pt->is, x) & TX_PLACED)) prev = ' ';
                    if (atomic || (at(pt->is, x) & TX_CLOSED)) fl.node = 0;
                } else if (k != TX_NONE && (at(pt->is, x) & TX_BR)) { tx_trim(pt, &f, 0); f.sp = 0; f.zw = 0; prev = '\n'; fl.node = 0; ln.left = 0; }
                else if (k != TX_NONE && (at(pt->is, x) & TX_WBR)) f.zw = 1;
                if (cased && in) {
                    if (at(pt->off, x)) fl = at(firsts, at(pt->off, x));
                    if (at(pt->cnt, x)) ln = at(firsts, at(pt->cnt, x));
                }
            }
            uint32_t c = in ? dom_flat_first(d, x) : 0;
            if (c) { x = c; continue; }
        }
        /* x is done: its lines' last space goes, and what is about it goes on */
        k = tx_kind(pt, x);
        if (d->node[x].kind == DOM_NODE_KIND_ELEMENT && k >= TX_ATOMIC && k != TX_COLUMN) {
            uint32_t p = dom_flat_parent(d, x);
            tx_trim(pt, &f, 0);
            f = back(outer);
            pop(outer);
            /* what follows a box among a line's text has the box's last letter before it (as Chromium looks for the word
               a capital begins); what follows a block, a line's start */
            if (k == TX_ATOMIC || (k > TX_BLOCK && p && tx_kind(pt, p) == TX_INLINE)) { f.sp = 2; f.zw = 0; }
            else if (!(at(pt->is, x) & TX_APART)) prev = ' ';
            if (fl.node == x) fl.node = 0;
            if (ln.node == x) ln.node = 0;
        }
        down = 1;
        uint32_t n = dom_flat_next(d, x);
        if (n) { x = n; continue; }
        x = dom_flat_parent(d, x);
        down = 0;
        if (x == 1) break;
    }
}

/* ---- the second pass: an element's text ---- */

/* the text being joined: from where, and the line ends that must come before the next piece of it (none at its start) */
typedef struct tx_out { size_t from; int need; } tx_out;
static void tx_need(const vector<char> *out, tx_out *r, int n) { if (len(*out) > r->from && n > r->need) r->need = n; }
static void tx_say(vector<char> *out, tx_out *r, const char *s, size_t n) {
    if (!n) return;
    for (; r->need > 0; r->need--) push(out, '\n');
    append_range(out, s, n);
}
/* the box after x among its parent's, the children of a display: contents in its place; 0 for none */
static uint32_t tx_next(const dom_document *d, const page_text *pt, uint32_t x) {
    for (;;) {
        uint32_t n = dom_flat_next(d, x);
        while (!n) {
            uint32_t p = dom_flat_parent(d, x);
            if (!p || tx_kind(pt, p) != TX_CONTENTS) return 0;
            x = p;
            n = dom_flat_next(d, x);
        }
        x = n;
        while (tx_kind(pt, x) == TX_CONTENTS && dom_flat_first(d, x)) x = dom_flat_first(d, x);
        if (tx_kind(pt, x) > TX_CONTENTS && !(at(pt->is, x) & TX_BLANK)) return x;
    }
}
/* the box x is in */
static uint32_t tx_parent(const dom_document *d, const page_text *pt, uint32_t x) {
    uint32_t p = dom_flat_parent(d, x);
    while (p && tx_kind(pt, p) == TX_CONTENTS) p = dom_flat_parent(d, p);
    return p;
}
/* another cell after the cell x in its row: in a row whatever is there (a cell is made about it); elsewhere, where the
   row is one made about x, a cell */
static int tx_cell_after(const dom_document *d, const page_text *pt, uint32_t x) {
    uint32_t p = tx_parent(d, pt, x), n = tx_next(d, pt, x), k = n ? tx_kind(pt, n) : 0;
    if (!n) return 0;
    if (tx_kind(pt, p) == TX_ROW) return 1;
    if (at(pt->is, p) & TX_TABLED) return k != TX_ROW && k != TX_ROWS && k != TX_COLUMN && k != TX_CAPTION;
    return k == TX_CELL;
}
/* another row after the row x in its table: in its row group, or in one after that. A row whose parent is a row stands in
   a table of its own, with the rows after it, up to the next cell */
static int tx_row_after(const dom_document *d, const page_text *pt, uint32_t x) {
    uint32_t p = tx_parent(d, pt, x);
    if (tx_kind(pt, p) == TX_ROWS) {
        if (tx_next(d, pt, x)) return 1;
        x = p;
        p = tx_parent(d, pt, x);
    }
    int row = tx_kind(pt, p) == TX_ROW, in = (at(pt->is, p) & TX_TABLED) != 0 && !row;
    for (uint32_t n = tx_next(d, pt, x); n; n = tx_next(d, pt, n)) {
        uint32_t k = tx_kind(pt, n), c;
        if (k == TX_COLUMN || k == TX_CAPTION) continue;
        if (k != TX_ROWS) return in || k == TX_ROW || (k == TX_CELL && !row);
        for (c = dom_flat_first(d, n); c; c = dom_flat_next(d, c)) if (tx_kind(pt, c) != TX_NONE && !(at(pt->is, c) & TX_BLANK)) return 1;
    }
    return 0;
}
/* x's descendants' text (its textContent) */
static void tx_content(const dom_document *d, uint32_t x, vector<char> *out) {
    uint32_t y = d->node[x].first_child;
    while (y) {
        if (d->node[y].kind == DOM_NODE_KIND_TEXT) append_range(out, text_ptr(d, d->node[y].data), d->node[y].data.len);
        uint32_t n = d->node[y].first_child;
        while (!n && y && y != x) { n = d->node[y].next_sibling; if (!n) { y = d->node[y].parent; if (y == x) break; } }
        y = n;
    }
}
/* an option's text (HTML 4.10.10): its descendants' but a script's, white space stripped and collapsed */
static void tx_option(const dom_document *d, uint32_t x, vector<char> *out, tx_out *r) {
    vector<char> all, t;
    tx_content(d, x, &all);
    for (size_t i = 0; i < len(all); i++) {
        if (!tx_ws(at(all, i))) push(t, at(all, i));
        else if (len(t) && back(t) != ' ') push(t, ' ');
    }
    while (len(t) && back(t) == ' ') pop(t);
    tx_need(out, r, 1);
    tx_say(out, r, data(t), len(t));
    tx_need(out, r, 1);
}
/* a select's: a line for each option in it, and one for each option group about its own */
static void tx_select(const dom_document *d, uint32_t x, vector<char> *out, tx_out *r) {
    uint32_t y = d->node[x].first_child;
    int down = 1;
    while (y) {
        int group = d->node[y].kind == DOM_NODE_KIND_ELEMENT && d->node[y].ns == DOM_NAMESPACE_HTML && tx_named(d, y, "optgroup");
        if (down) {
            int option = d->node[y].kind == DOM_NODE_KIND_ELEMENT && d->node[y].ns == DOM_NAMESPACE_HTML && tx_named(d, y, "option");
            if (option) tx_option(d, y, out, r);
            if (group) tx_need(out, r, 1);
            uint32_t c = option ? 0 : d->node[y].first_child;
            if (c) { y = c; continue; }
        }
        if (group) tx_need(out, r, 1);
        uint32_t n = d->node[y].next_sibling;
        down = 1;
        if (n) { y = n; continue; }
        y = d->node[y].parent;
        down = 0;
        if (y == x) break;
    }
}
/* what comes before the element y's own text, and after it (the standard's steps) */
static void tx_before(uint32_t f, vector<char> *out, tx_out *r) {
    uint32_t k = f & TX_KIND;
    if (f & TX_BR) return;
    if (f & TX_P) tx_need(out, r, 2);
    else if (k == TX_BLOCK || k == TX_CAPTION || k == TX_COLUMN) tx_need(out, r, 1);
}
static void tx_after(const dom_document *d, const page_text *pt, uint32_t y, uint32_t f, vector<char> *out, tx_out *r) {
    uint32_t k = f & TX_KIND;
    if (f & TX_BR) tx_say(out, r, "\n", 1);
    else if (k == TX_CELL) { if (tx_cell_after(d, pt, y)) tx_say(out, r, "\t", 1); }
    else if (k == TX_ROW) { if (tx_row_after(d, pt, y)) tx_say(out, r, "\n", 1); }
    else tx_before(f, out, r);
}
void page_text_inner(const dom_document *d, const page_text *pt, uint32_t x, vector<char> *out) {
    uint32_t f = x < len(pt->is) ? at(pt->is, x) : 0;
    tx_out r = { len(*out), 0 };
    if ((f & TX_KIND) == TX_NONE) { tx_content(d, x, out); return; }
    if (f & TX_SELECT) { tx_select(d, x, out, &r); return; }
    if (f & TX_OPTION) { tx_option(d, x, out, &r); return; }
    uint32_t y = d->node[x].first_child;
    int down = 1;
    while (y) {
        f = at(pt->is, y);
        /* an element not visible, and one with no box of its own, is its children alone */
        int shown = (f & TX_KIND) > TX_CONTENTS && !(f & TX_HIDDEN);
        if (down) {
            uint32_t c = 0;
            if (d->node[y].kind == DOM_NODE_KIND_TEXT) { if (shown) tx_say(out, &r, data(pt->buf) + at(pt->off, y), at(pt->cnt, y)); }
            else if (d->node[y].kind == DOM_NODE_KIND_ELEMENT && (f & TX_KIND) != TX_NONE) {
                if (shown && (f & TX_SELECT)) tx_select(d, y, out, &r);
                else if (shown && (f & TX_OPTION)) tx_option(d, y, out, &r);
                else { if (shown) tx_before(f, out, &r); c = d->node[y].first_child; }
            }
            if (c) { y = c; continue; }
        }
        if (shown && d->node[y].kind == DOM_NODE_KIND_ELEMENT && !(f & (TX_SELECT | TX_OPTION))) tx_after(d, pt, y, f, out, &r);
        uint32_t n = d->node[y].next_sibling;
        down = 1;
        if (n) { y = n; continue; }
        y = d->node[y].parent;
        down = 0;
        if (y == x) break;
    }
}

/* ---- the title ---- */

void page_text_title(const dom_document *d, vector<char> *out) {
    uint32_t x = d->node_len > 1 ? d->node[1].first_child : 0;
    /* the first title element in tree order, HTML's (a template's contents are none of the document's) */
    while (x) {
        if (d->node[x].kind == DOM_NODE_KIND_ELEMENT && d->node[x].ns == DOM_NAMESPACE_HTML && tx_named(d, x, "title")) break;
        uint32_t n = d->node[x].first_child;
        while (!n && x > 1) { n = d->node[x].next_sibling; if (!n) x = d->node[x].parent; }
        x = n;
    }
    if (!x) return;
    size_t from = len(*out);
    for (uint32_t c = d->node[x].first_child; c; c = d->node[c].next_sibling) {
        if (d->node[c].kind != DOM_NODE_KIND_TEXT) continue;
        const char *s = text_ptr(d, d->node[c].data);
        for (size_t i = 0; i < d->node[c].data.len; i++) {
            if (!tx_ws(s[i])) push(out, s[i]);
            else if (len(*out) > from && back(*out) != ' ') push(out, ' ');
        }
    }
    while (len(*out) > from && back(*out) == ' ') pop(out);
}
