/* src/css/oldattr.c -- the old attributes of HTML's elements as declarations (src/css/oldattr.h says which; Blink's
   HTMLHRElement, HTMLImageElement, HTMLEmbedElement, HTMLObjectElement, HTMLIFrameElement, HTMLBRElement, HTMLUListElement,
   HTMLOListElement, HTMLLIElement, HTMLPreElement, HTMLTextAreaElement, HTMLFontElement, HTMLBodyElement and
   HTMLTablePartElement). In the attributes' order, a later one's over an earlier one's */
#include <stdio.h>
#include <string.h>
#include <vector.pl>
#include <string.pl>
#include <amb.pl>

amb_interface(dom);
#include "oldattr.h"
#include "tableattr.h"

enum { OA_NONE, OA_HR, OA_IMG, OA_INPUT, OA_OBJECT, OA_EMBED, OA_IFRAME, OA_BR, OA_UL, OA_OL, OA_LI, OA_PRE, OA_TEXTAREA, OA_FONT,
       OA_BODY, OA_TABLE };
/* the element named nm: which of those it is */
static int oa_kind(const char *nm) {
    static const struct { const char *name; int kind; } kinds[] = {
        { "li", OA_LI }, { "img", OA_IMG }, { "td", OA_TABLE }, { "tr", OA_TABLE }, { "ul", OA_UL }, { "br", OA_BR },
        { "input", OA_INPUT }, { "table", OA_TABLE }, { "th", OA_TABLE }, { "tbody", OA_TABLE }, { "thead", OA_TABLE },
        { "tfoot", OA_TABLE }, { "col", OA_TABLE }, { "colgroup", OA_TABLE }, { "ol", OA_OL }, { "hr", OA_HR }, { "font", OA_FONT },
        { "body", OA_BODY }, { "iframe", OA_IFRAME }, { "object", OA_OBJECT }, { "embed", OA_EMBED }, { "pre", OA_PRE },
        { "textarea", OA_TEXTAREA } };
    for (size_t k = 0; k < sizeof kinds / sizeof kinds[0]; k++)
        if (kinds[k].name[0] == nm[0] && kinds[k].name[1] == nm[1] && strcmp(kinds[k].name, nm) == 0) return kinds[k].kind;
    return OA_NONE;
}
static int oa_ws(char c) { return c == ' ' || c == '\t' || c == '\n' || c == '\f' || c == '\r'; }
static int oa_digit(char c) { return c >= '0' && c <= '9'; }
/* t[0, n) is the word w, in any case */
static int oa_is(const char *t, size_t n, const char *w) {
    if (strlen(w) != n) return 0;
    for (size_t i = 0; i < n; i++) if ((t[i] >= 'A' && t[i] <= 'Z' ? t[i] + 32 : t[i]) != w[i]) return 0;
    return 1;
}
static void oa_put(vector<char> *out, const char *t) { append_range(out, t, strlen(t)); }
/* a dimension (HTML 2.4.4.4) t[0, n) for the two properties a and b: digits and a fraction, a percentage or px; none of a
   relative one */
static void oa_length(vector<char> *out, const char *t, size_t n, const char *a, const char *b) {
    size_t i = 0;
    while (i < n && oa_ws(t[i])) i++;
    size_t e = i;
    while (e < n && oa_digit(t[e])) e++;
    if (e == i) return;
    if (e + 1 < n && t[e] == '.' && oa_digit(t[e + 1])) { e++; while (e < n && oa_digit(t[e])) e++; }
    if (e < n && t[e] == '*') return;
    for (int k = 0; k < 2; k++) {
        oa_put(out, k ? b : a);
        push(out, ':');
        append_range(out, t + i, e - i);
        oa_put(out, e < n && t[e] == '%' ? "%;" : "px;");
    }
}
/* the integer t[0, n) begins with, in *v (0 for none, and no more than max) */
static int oa_int(const char *t, size_t n, int max, int *v) {
    size_t i = 0;
    while (i < n && oa_ws(t[i])) i++;
    int neg = i < n && t[i] == '-', x = 0;
    if (i < n && (t[i] == '-' || t[i] == '+')) i++;
    size_t from = i;
    for (; i < n && oa_digit(t[i]); i++) x = x > max / 10 ? max : x * 10 + (t[i] - '0');
    *v = neg ? -x : x > max ? max : x;
    return i > from;
}
/* background: an image's address, a string in url() */
static void oa_background(vector<char> *out, const char *t, size_t n) {
    while (n > 0 && oa_ws(t[n - 1])) n--;
    while (n > 0 && oa_ws(t[0])) { t++; n--; }
    if (!n) return;
    oa_put(out, "background-image:url(\"");
    for (size_t i = 0; i < n; i++) {
        if (t[i] == '\n' || t[i] == '\r' || t[i] == '\f') continue;
        if (t[i] == '"' || t[i] == '\\') push(out, '\\');
        push(out, t[i]);
    }
    oa_put(out, "\");");
}
/* an hr's: its size (its border and what is between, 2 less), noshade and color (solid, in one colour), its place */
static void oa_hr(vector<char> *out, const char *nm, const char *t, size_t n, int coloured) {
    char one[128];
    uint32_t c;
    if (strcmp(nm, "size") == 0) {
        int v;
        oa_int(t, n, 1000000, &v);
        if (v <= 1) { oa_put(out, "border-bottom-width:0;"); return; }
        snprintf(one, sizeof one, "height:%dpx;", v - 2);
        oa_put(out, one);
    } else if (strcmp(nm, "color") == 0) {
        oa_put(out, "border-style:solid;");
        if (!css_legacy_color(t, n, &c)) return;
        snprintf(one, sizeof one, "border-color:#%06x;background-color:#%06x;", (unsigned)(c >> 8), (unsigned)(c >> 8));
        oa_put(out, one);
    } else if (strcmp(nm, "noshade") == 0) {
        if (!coloured) oa_put(out, "border-style:solid;border-color:#808080;background-color:#808080;");
    } else if (strcmp(nm, "align") == 0) {
        oa_put(out, oa_is(t, n, "left") ? "margin-left:0;" : "margin-left:auto;");
        oa_put(out, oa_is(t, n, "right") ? "margin-right:0;" : "margin-right:auto;");
    }
}
/* align of an image and its kind: a float at its line's top, or a place in its line */
static void oa_align(vector<char> *out, const char *t, size_t n) {
    static const char *const at[][2] = {
        { "left", "float:left;vertical-align:top;" }, { "right", "float:right;vertical-align:top;" },
        { "top", "vertical-align:top;" }, { "middle", "vertical-align:-webkit-baseline-middle;" },
        { "center", "vertical-align:-webkit-baseline-middle;" }, { "bottom", "vertical-align:baseline;" },
        { "absmiddle", "vertical-align:middle;" }, { "absbottom", "vertical-align:bottom;" },
        { "texttop", "vertical-align:text-top;" } };
    for (size_t k = 0; k < sizeof at / sizeof at[0]; k++) if (oa_is(t, n, at[k][0])) { oa_put(out, at[k][1]); return; }
}
/* the attribute nm of an image, a button of one, an object, an embed or an iframe (kind) */
static void oa_image(vector<char> *out, int kind, const char *nm, const char *t, size_t n) {
    if (strcmp(nm, "align") == 0) { oa_align(out, t, n); return; }
    if (kind == OA_IFRAME) return;
    if (strcmp(nm, "hspace") == 0) oa_length(out, t, n, "margin-left", "margin-right");
    else if (strcmp(nm, "vspace") == 0) oa_length(out, t, n, "margin-top", "margin-bottom");
    else if (strcmp(nm, "border") == 0 && kind != OA_EMBED) {
        char one[64];
        int v;
        oa_int(t, n, 1000000, &v);
        snprintf(one, sizeof one, "border:%dpx solid;", v > 0 ? v : 0);
        oa_put(out, one);
    }
}
/* the counter style a type t[0, n) names, on a list or an item of the kind: an item's either's; 0 for none */
static const char *oa_type(int kind, const char *t, size_t n) {
    if (kind != OA_UL && n == 1) {
        char c = t[0];
        if (c == '1') return "decimal";
        if (c == 'a') return "lower-alpha";
        if (c == 'A') return "upper-alpha";
        if (c == 'i') return "lower-roman";
        if (c == 'I') return "upper-roman";
    }
    if (kind == OA_OL) return 0;
    static const char *const words[] = { "disc", "circle", "square", "none" };
    for (int k = 0; k < 4; k++) if (oa_is(t, n, words[k])) return words[k];
    return 0;
}

/* t[0, n) can stand as font-family's value: nothing that ends a declaration or makes it important */
static int oa_family(const char *t, size_t n) {
    for (size_t i = 0; i < n; i++) if (t[i] == ';' || t[i] == '{' || t[i] == '}' || t[i] == '!') return 0;
    return n > 0;
}

int css_old_attrs(const dom_document *d, uint32_t x, vector<char> *out) {
    int kind = oa_kind(names_ptr(d, d->node[x].name));
    if (kind == OA_NONE) return 0;
    if (kind == OA_INPUT || kind == OA_HR) {
        /* an input that is an image's button alone has an image's attributes; an hr's noshade gives way to its color */
        int found = 0;
        for (uint32_t a = d->node[x].first_attr; a; a = d->attr[a].next) {
            const char *nm = names_ptr(d, d->attr[a].name), *t = text_ptr(d, d->attr[a].value);
            if (d->attr[a].ns != DOM_ATTR_NAMESPACE_NULL) continue;
            if (kind == OA_HR) found |= strcmp(nm, "color") == 0;
            else found |= strcmp(nm, "type") == 0 && oa_is(t, d->attr[a].value.len, "image");
        }
        if (kind == OA_INPUT && !found) return 0;
        if (kind == OA_HR) {
            for (uint32_t a = d->node[x].first_attr; a; a = d->attr[a].next)
                if (d->attr[a].ns == DOM_ATTR_NAMESPACE_NULL)
                    oa_hr(out, names_ptr(d, d->attr[a].name), text_ptr(d, d->attr[a].value), d->attr[a].value.len, found);
            return len(*out) > 0;
        }
    }
    for (uint32_t a = d->node[x].first_attr; a; a = d->attr[a].next) {
        if (d->attr[a].ns != DOM_ATTR_NAMESPACE_NULL) continue;
        const char *nm = names_ptr(d, d->attr[a].name), *t = text_ptr(d, d->attr[a].value);
        size_t n = d->attr[a].value.len;
        if (kind >= OA_IMG && kind <= OA_IFRAME) oa_image(out, kind, nm, t, n);
        else if (kind == OA_BR && strcmp(nm, "clear") == 0) {
            if (oa_is(t, n, "all") || oa_is(t, n, "both")) oa_put(out, "clear:both;");
            else if (oa_is(t, n, "left") || oa_is(t, n, "right")) oa_put(out, oa_is(t, n, "left") ? "clear:left;" : "clear:right;");
        } else if (kind >= OA_UL && kind <= OA_LI && strcmp(nm, "type") == 0) {
            const char *w = oa_type(kind, t, n);
            if (w) { oa_put(out, "list-style-type:"); oa_put(out, w); push(out, ';'); }
        } else if (kind == OA_PRE && strcmp(nm, "wrap") == 0) oa_put(out, "white-space:pre-wrap;");
        else if (kind == OA_TEXTAREA && strcmp(nm, "wrap") == 0) {
            if (oa_is(t, n, "off")) oa_put(out, "white-space:pre;overflow-wrap:normal;");
        } else if (kind == OA_FONT && strcmp(nm, "face") == 0 && oa_family(t, n)) {
            oa_put(out, "font-family:");
            append_range(out, t, n);
            push(out, ';');
        } else if ((kind == OA_TABLE || kind == OA_BODY) && strcmp(nm, "background") == 0) oa_background(out, t, n);
    }
    if (kind == OA_BODY) {
        /* its margins: marginwidth and marginheight, leftmargin and topmargin over them, whatever their order */
        static const char *const names[] = { "marginwidth", "leftmargin", "marginheight", "topmargin" };
        for (int k = 0; k < 4; k++)
            for (uint32_t a = d->node[x].first_attr; a; a = d->attr[a].next) {
                if (d->attr[a].ns != DOM_ATTR_NAMESPACE_NULL || strcmp(names_ptr(d, d->attr[a].name), names[k]) != 0) continue;
                const char *t = text_ptr(d, d->attr[a].value);
                if (k < 2) oa_length(out, t, d->attr[a].value.len, "margin-left", "margin-right");
                else oa_length(out, t, d->attr[a].value.len, "margin-top", "margin-bottom");
            }
    }
    return len(*out) > 0;
}
