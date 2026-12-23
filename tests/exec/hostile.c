/* tests/exec/hostile.c -- documents made to break an engine: nesting deeper than
   any walk of the tree can recurse, a selector nested deeper than its matcher can,
   and one whose descendant combinators would backtrack without end. Each is parsed,
   cascaded, laid out, made an accessibility tree and drawn; the DOM's depth stays
   bounded (512 open elements, as Blink's parser keeps it), and a selector past the
   matcher's bounds matches nothing. Then style sheets that ask much for little: nested
   rules that would write their parent's selector out fifty thousand times (the
   selectors' text is bounded), a compound of forty thousand comments,
   lists of more classes than there are rules, and @scopes and long parent lists over
   many elements, whose rules must hold of the last one as of the first. */
#include <stdio.h>
#include <string.h>
#include <vector.pl>
#include <amb.pl>

amb_interface(dom);
amb_interface(html);
amb_interface(net);
amb_interface(css);
amb_interface(layout);
amb_interface(a11y);
#include "../../src/paint/paint.h"

static void repeat(vector<char> *out, const char *s, int n) { for (int i = 0; i < n; i++) append_range(out, s, strlen(s)); }

static size_t depth_of(const dom_document *d) {
    size_t deepest = 0;
    for (uint32_t x = 1; x < d->node_len; x++) {
        if (!d->node[x].live) continue;
        size_t k = 0;
        for (uint32_t p = d->node[x].parent; p; p = d->node[p].parent) k++;
        if (k > deepest) deepest = k;
    }
    return deepest;
}

static void run(const char *what, const vector<char> *src) {
    dom_document d;
    html_parser p;
    css_style st;
    layout_tree lt;
    a11y_tree ax;
    dom_init(&d, 1);
    html_init(&p, 1);
    css_init(&st, 1);
    layout_init(&lt, 1);
    a11y_init(&ax, 1);
    html_parse(&p, &d, data(*src), len(*src));
    css_cascade(&st, &d, 0);
    layout_run(&lt, &d, &st, 0, 800, 600);
    a11y_build(&ax, &d, &st);
    amb_canvas c = {0};
    amb_paint(&lt, 0, &c);
    /* the paragraph's colour: red only where a selector really matched */
    const char *color = "?";
    for (uint32_t e = 1; e < st.estyle_len; e++) {
        if (!names_is(&d, d.node[st.estyle[e].node.index].name, "p", 1)) continue;
        uint32_t c0 = st.estyle[e].first;                    /* the paragraph's values: its style's */
        for (uint32_t k = c0; k < st.cval_len && st.cval[k].style == st.cval[c0].style; k++)
            if (st.cval[k].prop == CSS_PROP_COLOR) color = st.cval[k].color == 0xff0000ffu ? "red" : "not red";
    }
    printf("%s: %zu bytes, %zu nodes, depth %zu, %zu boxes, the paragraph %s; invariants: %d broken\n", what, len(*src), node_count(d),
           depth_of(&d), box_count(lt), color, dom_check_invariants(&d, stdout) + layout_check_invariants(&lt, stdout));
}

/* a sheet over a body, cascaded alone: how many of the paragraphs are red, and whether the cascade holds much text */
static void style(const char *what, const vector<char> *sheet, const vector<char> *body) {
    dom_document d;
    html_parser p;
    css_style st;
    vector<char> src;
    dom_init(&d, 1);
    html_init(&p, 1);
    css_init(&st, 1);
    append_range(src, "<!DOCTYPE html><style>", 22);
    append_range(src, data(*sheet), len(*sheet));
    append_range(src, "</style>", 8);
    append_range(src, data(*body), len(*body));
    html_parse(&p, &d, data(src), len(src));
    css_cascade(&st, &d, 0);
    int all = 0, red = 0;
    for (uint32_t e = 1; e < st.estyle_len; e++) {
        if (!names_is(&d, d.node[st.estyle[e].node.index].name, "p", 1)) continue;
        uint32_t c0 = st.estyle[e].first;
        all++;
        for (uint32_t k = c0; k < st.cval_len && st.cval[k].style == st.cval[c0].style; k++)
            if (st.cval[k].prop == CSS_PROP_COLOR && st.cval[k].color == 0xff0000ffu) red++;
    }
    printf("%s: %zu bytes, %d of %d paragraphs red, %s; invariants: %d broken\n", what, len(src), red, all,
           st.text_len >> 20 ? "1 MB of text or more" : "less than 1 MB of text", css_check_invariants(&st, stdout));
}
/* k classes (.PREFIX0, .PREFIX1, ...), a comma between each */
static void classes(vector<char> *out, const char *prefix, int k) {
    char b[32];
    for (int i = 0; i < k; i++) {
        snprintf(b, sizeof b, "%s.%s%d", i ? ", " : "", prefix, i);
        append_range(out, b, strlen(b));
    }
}
#define PUT(out, s) append_range(out, s, strlen(s))

/* nested rules, @scopes and lists */
static void sheets(void) {
    vector<char> one, a, b, c, e, f, g, many, wide;
    PUT(one, "<p class=z>x</p>");
    PUT(a, "[data-x=\"");
    repeat(&a, "A", 20000);
    PUT(a, "\"] { ");
    repeat(&a, "&", 5000);
    PUT(a, " { color: blue } } .z { color: red }");
    style("5,000 &s in one compound, of a parent of 20,000 bytes", &a, &one);
    PUT(b, "[data-x=\"");
    repeat(&b, "A", 20000);
    PUT(b, "\"] { :is(&");
    repeat(&b, ", &", 4999);
    PUT(b, ") { color: blue } } .z { color: red }");
    style("5,000 &s in one argument", &b, &one);
    PUT(c, ".z");
    repeat(&c, "/**/.a", 40000);
    PUT(c, " { color: blue } .z { color: red }");
    style("40,000 comments in one compound", &c, &one);
    for (int r = 0; r < 10; r++) {
        char t[8];
        snprintf(t, sizeof t, "c%d_", r);
        PUT(e, ":is(");
        classes(&e, t, 250);
        PUT(e, ") { color: blue }\n");
    }
    PUT(e, ".z { color: red }");
    style("ten lists of 250 classes", &e, &one);
    PUT(f, "@scope (.a) { @scope (.b) { @scope (.c) { @scope (.d) { .x { color: red } } } } }");
    PUT(many, "<div class=a><div class=b><div class=c><div class=d>");
    repeat(&many, "<div>", 20);
    repeat(&many, "<p class=x>x", 400);
    style("four @scopes in one another over 400 elements 24 deep", &f, &many);
    classes(&g, "i", 60);
    PUT(g, " { ");
    classes(&g, "j", 10);
    PUT(g, " { .x { color: red } } }");
    PUT(wide, "<div class=i59><div class=j9>");
    repeat(&wide, "<div>", 24);
    repeat(&wide, "<p class=x>x", 400);
    style("a list of 10 in a list of 60 over 400 elements 26 deep", &g, &wide);
}

int main(void) {
    vector<char> a, b, c, e;
    repeat(&a, "<div>", 3000);
    append_range(a, "<p>deep</p>", 11);
    repeat(&a, "</div>", 3000);
    run("3000 nested divs", &a);
    append_range(b, "<style>", 7);
    repeat(&b, ":is(", 5000);
    append_range(b, "p", 1);
    repeat(&b, ")", 5000);
    append_range(b, " { color: red }</style><p>x</p>", 31);
    run(":is() nested 5000 deep", &b);
    append_range(c, "<style>", 7);
    repeat(&c, "div ", 30);
    append_range(c, "p { color: red }</style>", 24);
    repeat(&c, "<div>", 400);
    append_range(c, "<p>x</p>", 8);
    run("30 descendant combinators over 400 divs", &c);
    append_range(e, "<style>:not(:not(:not(:not(p)))) { color: red } li:nth-child(2n+1) ~ li:nth-child(odd) ~ li { color: blue }</style><p>x</p><ul>", 124);
    repeat(&e, "<li>i</li>", 512);
    append_range(e, "</ul>", 5);
    run(":not() four deep, and nth-child over 512 siblings", &e);
    sheets();
    return 0;
}
