/* src/css/tableattr.c -- a table's attributes as declarations (src/css/tableattr.h says which). Blink's HTMLTableElement:
   border is its width (1 where it has no number) and gives each cell an edge of 1px; frame names the sides it is drawn on,
   solid, the others hidden, with a width of its own that a border after it replaces; rules collapses the borders and
   says which edges the cells or the groups have in place of border's; bordercolor makes them solid. A table of no border and
   of rules has hidden ones, which win over the cells' on its outer edges. The cells' take the table's colour */
#include <stdio.h>
#include <string.h>
#include <vector.pl>
#include <string.pl>
#include <amb.pl>

amb_interface(dom);
amb_interface(net);
amb_interface(css);
#include "css.h"
#include "tableattr.h"

enum { TA_UNSET, TA_NONE, TA_GROUPS, TA_ROWS, TA_COLS, TA_ALL };
/* the sides a frame names, a bit each: top, right, bottom, left */
enum { TA_TOP = 1, TA_RIGHT = 2, TA_BOTTOM = 4, TA_LEFT = 8 };

static int ta_ws(char c) { return c == ' ' || c == '\t' || c == '\n' || c == '\f' || c == '\r'; }
static int ta_is(const char *t, size_t n, const char *w) {
    if (strlen(w) != n) return 0;
    for (size_t i = 0; i < n; i++) if ((t[i] >= 'A' && t[i] <= 'Z' ? t[i] + 32 : t[i]) != w[i]) return 0;
    return 1;
}
/* an integer (HTML 2.4.4.1): white space, a sign, digits; what follows them is passed over. 1 and it in *v, or 0 where there
   is none or it is over max */
static int ta_int(const char *t, size_t n, double max, double *v) {
    size_t i = 0;
    while (i < n && ta_ws(t[i])) i++;
    int neg = i < n && t[i] == '-';
    if (i < n && (t[i] == '-' || t[i] == '+')) i++;
    size_t from = i;
    double x = 0;
    for (; i < n && t[i] >= '0' && t[i] <= '9'; i++) if (x <= max) x = x * 10 + (t[i] - '0');
    if (i == from || x > max) return 0;
    *v = neg ? -x : x;
    return 1;
}
/* border's width: a number of no sign below it, else 1 */
static double ta_border(const char *t, size_t n) {
    double v;
    return ta_int(t, n, 4294967295.0, &v) && v >= 0 ? v : 1;
}
/* the sides a frame's value names, or -1 for none it is */
static int ta_frame(const char *t, size_t n) {
    static const struct { const char *name; int sides; } kinds[] = {
        { "void", 0 }, { "above", TA_TOP }, { "below", TA_BOTTOM }, { "hsides", TA_TOP | TA_BOTTOM }, { "vsides", TA_LEFT | TA_RIGHT },
        { "lhs", TA_LEFT }, { "rhs", TA_RIGHT }, { "box", 15 }, { "border", 15 } };
    for (size_t k = 0; k < sizeof kinds / sizeof kinds[0]; k++) if (ta_is(t, n, kinds[k].name)) return kinds[k].sides;
    return -1;
}
static int ta_rules(const char *t, size_t n) {
    static const char *const names[] = { "none", "groups", "rows", "cols", "all" };
    for (int k = 0; k < 5; k++) if (ta_is(t, n, names[k])) return TA_NONE + k;
    return TA_UNSET;
}
/* one more piece of text at the end of out, which holds n of cap */
static size_t ta_put(char *out, size_t n, size_t cap, const char *t) {
    size_t k = strlen(t);
    if (n + k >= cap) return n;
    memcpy(out + n, t, k);
    out[n + k] = 0;
    return n + k;
}

size_t css_table_attrs(const dom_document *d, uint32_t x, css_table_part part, char *out, size_t cap) {
    static const char *const side[] = { "top", "right", "bottom", "left" };
    char one[96];
    int rules = TA_UNSET, framed = 0, coloured = 0, padded = 0;
    double border = 0, pad = 1;
    size_t n = 0;
    out[0] = 0;
    for (uint32_t a = d->node[x].first_attr; a; a = d->attr[a].next) {
        if (d->attr[a].ns != DOM_ATTR_NAMESPACE_NULL) continue;
        const char *nm = names_ptr(d, d->attr[a].name);
        size_t vn = d->attr[a].value.len;
        const char *v = text_ptr(d, d->attr[a].value);
        if (strcmp(nm, "border") == 0) {
            border = ta_border(v, vn);
            snprintf(one, sizeof one, "border-width:%.0fpx;", border);
            if (part == CSS_TABLE_ITSELF) n = ta_put(out, n, cap, one);
        } else if (strcmp(nm, "frame") == 0) {
            int sides = ta_frame(v, vn);
            if (sides < 0) continue;
            framed = 1;
            if (part != CSS_TABLE_ITSELF) continue;
            n = ta_put(out, n, cap, "border-width:1px;");
            for (int k = 0; k < 4; k++) {
                snprintf(one, sizeof one, "border-%s-style:%s;", side[k], sides >> k & 1 ? "solid" : "hidden");
                n = ta_put(out, n, cap, one);
            }
        } else if (strcmp(nm, "rules") == 0) {
            rules = ta_rules(v, vn);
            if (rules != TA_UNSET && part == CSS_TABLE_ITSELF) n = ta_put(out, n, cap, "border-collapse:collapse;");
        } else if (strcmp(nm, "bordercolor") == 0) coloured = vn > 0;
        else if (strcmp(nm, "cellpadding") == 0) {
            padded = 1;
            pad = vn == 0 ? 1 : ta_int(v, vn, 2147483647.0, &pad) && pad > 0 ? pad : 0;
            if (pad > 65535) pad = 65535;
        }
    }
    if (part == CSS_TABLE_ITSELF) {
        if (!framed && border > 0) n = ta_put(out, n, cap, coloured ? "border-style:solid;" : "border-style:outset;");
        else if (!framed && rules != TA_UNSET) n = ta_put(out, n, cap, "border-style:hidden;");
        return n;
    }
    if (part != CSS_TABLE_CELLS) {
        if (rules != TA_GROUPS) return 0;
        return ta_put(out, n, cap, part == CSS_TABLE_GROUPS ? "border-top:1px solid;border-bottom:1px solid;" : "border-left:1px solid;border-right:1px solid;");
    }
    if (rules == TA_ALL) n = ta_put(out, n, cap, "border:1px solid;");
    else if (rules == TA_ROWS) n = ta_put(out, n, cap, "border-top:1px solid;border-bottom:1px solid;");
    else if (rules == TA_COLS) n = ta_put(out, n, cap, "border-left:1px solid;border-right:1px solid;");
    else if (rules == TA_UNSET && border > 0) n = ta_put(out, n, cap, coloured ? "border:1px solid;" : "border:1px inset;");
    if (n) n = ta_put(out, n, cap, "border-color:inherit;");
    if (padded) {
        snprintf(one, sizeof one, "padding:%.0fpx;", pad);
        n = ta_put(out, n, cap, one);
    }
    return n;
}

static int ta_hex(char c) { return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : 0; }
int css_legacy_color(const char *t, size_t n, uint32_t *rgba) {
    char s[136];
    size_t a = 0, k = 0;
    if (!n) return 0;
    while (n > 0 && ta_ws(t[n - 1])) n--;
    while (a < n && ta_ws(t[a])) a++;
    t += a;
    n -= a;
    if (ta_is(t, n, "transparent")) return 0;
    int letters = n > 0;
    for (size_t i = 0; i < n && letters; i++) letters = (t[i] >= 'a' && t[i] <= 'z') || (t[i] >= 'A' && t[i] <= 'Z');
    if (letters && css_color_parse(t, n, rgba)) return 1;
    if (n == 4 && t[0] == '#' && css_color_parse(t, n, rgba)) return 1;
    /* every character a hexadecimal digit, 0 for another (two of them for one past the basic plane), its # off */
    for (size_t i = n && t[0] == '#' ? 1 : 0; i < n && k < 128 + (size_t)(t[0] != '#') - 1; i++) {
        unsigned char c = (unsigned char)t[i];
        if (c >= 0x80 && c < 0xc0) continue;
        s[k++] = c < 0x80 ? t[i] : '0';
        if (c >= 0xf0) s[k++] = '0';
    }
    while (k == 0 || k % 3) s[k++] = '0';
    /* three components of one length: at most their last eight digits, no zero that all begin with, then the first two */
    size_t len = k / 3, from = len > 8 ? len - 8 : 0;
    while (len - from > 2 && s[from] == '0' && s[len + from] == '0' && s[2 * len + from] == '0') from++;
    uint32_t v = 0;
    for (size_t c = 0; c < 3; c++) {
        size_t p = c * len + from;
        uint32_t x = len - from > 1 ? (uint32_t)(ta_hex(s[p]) * 16 + ta_hex(s[p + 1])) : (uint32_t)ta_hex(s[p]);
        v = v << 8 | x;
    }
    *rgba = v << 8 | 255;
    return 1;
}
