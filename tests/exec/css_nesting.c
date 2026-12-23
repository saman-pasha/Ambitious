/* tests/exec/css_nesting.c -- nested rules (CSS Nesting 1, PLAN.md 12bd) read two ways and matched three ways, over sheets
   no one would write. Each round makes a sheet from a grammar of nested style rules, grouping rules, @scope, declarations
   among them and stray punctuation, and holds the cascade (src/css/css.c, src/css/nesting.c) to three others of its own:

     with what is found kept every rule's matches made as those of a rule that asks too much are (src/css/match.c), from
                             the first on, must give every element and pseudo-element the values the sheet gives

     as the CSSOM reads it   the sheet's rules read by the CSS Object Model's parser (src/css/cssom.c, held to Chromium's
                             text by tests/integ/script-cssom.sh) and written out again must give every element and
                             pseudo-element the values the sheet's own text gives
     written out flat        each nested rule written as a rule of its own, its & as :is() of its parent's selectors, its
                             declarations in their place, must give them too (sheets with no @scope, whose roots an & is
                             not written out to). Not so where an & brings a :has() into another, which written out is
                             dropped and its specificity with it, in Chromium too: some 3 sheets of 1,000, none of these

   in a page's own sheet and in a shadow tree's (:host, ::slotted() and ::part() among its selectors), and checks the CSS
   module's invariants after each cascade. Deterministic (a fixed seed), and run under valgrind by the exec gate. By hand:
   ROUNDS SEED as arguments, each sheet that differs printed with what the two gave. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <vector.pl>
#include <amb.pl>
#include "../../src/css/cssom.h"

amb_interface(dom);
amb_interface(html);
amb_interface(net);
amb_interface(css);

static uint64_t rng_state = 0x9E3779B97F4A7C15ull;
static uint32_t rnd(uint32_t n) {
    rng_state ^= rng_state << 13;
    rng_state ^= rng_state >> 7;
    rng_state ^= rng_state << 17;
    return n ? (uint32_t)((rng_state >> 11) % n) : 0;
}
static void put(vector<char> *o, const char *s) { append_range(o, s, strlen(s)); }

/* ---- a sheet from the grammar ---- */

static const char *const simples[] = { "&", "&", "&", ".a", ".b", ".c", ".a", ".b", "p", "div", "*", "span", "#x", "[data-k]", ":first-child",
    ":not(.c)", ":not(&)", ":is(&, .b)", ":is(.b, .c)", ":where(.a &)", ":has(> .b)", ":has(&)", ":not(.a, &)", ":is(.a > &, p)", ":scope",
    ":nth-child(2n+1)", ":nth-child(1 of .b)", ":has(+ &)", ":where(&)", ":is(:not(&))" };
static const char *const shadows[] = { ":host", ":host(.a)", ":host(.c)", "::slotted(.b)", "::slotted(*)", "::part(p)", ":is(:host, .a)", ":not(:host)",
    ":host-context(.b)", ":where(:host(.a))" };
static const char *const junk[] = { "&div", ">", "..a", ":foo", "|| .b", ".b,", ", .b", "> ", ":not(> .b)", "::before::after", "(", ".b >", "1", "a b;" };
static const char *const combs[] = { " ", " ", " > ", " + ", " ~ ", " " };

/* a compound: one to three simple selectors, a type or & first when it has one */
static void compound(vector<char> *o, int shadow) {
    if (shadow && rnd(4) == 0) { put(o, shadows[rnd(sizeof shadows / sizeof shadows[0])]); return; }
    put(o, simples[rnd(sizeof simples / sizeof simples[0])]);
    while (rnd(4) == 0) {
        const char *s = simples[rnd(sizeof simples / sizeof simples[0])];
        if ((*s >= 'a' && *s <= 'z') || *s == '*') continue;
        put(o, s);
    }
}

static void selector(vector<char> *o, int shadow, int nested) {
    if (rnd(24) == 0) { put(o, junk[rnd(sizeof junk / sizeof junk[0])]); return; }
    if (nested && rnd(6) == 0) put(o, combs[2 + rnd(3)]);
    compound(o, shadow);
    for (uint32_t k = rnd(3); k; k--) {
        put(o, combs[rnd(sizeof combs / sizeof combs[0])]);
        compound(o, shadow);
    }
    if (rnd(10) == 0) put(o, rnd(2) ? "::before" : "::after");
}

static void selectors(vector<char> *o, int shadow, int nested) {
    selector(o, shadow, nested);
    while (rnd(4) == 0) { put(o, ", "); selector(o, shadow, nested); }
}

static int decl_no;
/* a declaration, of a value no other has, so that the value an element has names the declaration it is of */
static void declaration(vector<char> *o) {
    char b[80];
    int v = ++decl_no;
    const char *imp = rnd(8) ? "" : " !important";
    switch (rnd(5)) {
    case 0: snprintf(b, sizeof b, "order: %d%s; ", v, imp); break;
    case 1: snprintf(b, sizeof b, "flex-grow: %d%s; ", v, imp); break;
    case 2: snprintf(b, sizeof b, "top: %dpx%s; ", v, imp); break;
    case 3: snprintf(b, sizeof b, "color: rgb(%d, %d, 7)%s; ", v & 255, v >> 8, imp); break;
    default: snprintf(b, sizeof b, "order: %d%s; content: \"%d\"; ", v, imp, v); break;
    }
    put(o, b);
}

/* a block's items: declarations, rules nested in it, grouping rules, what is neither */
static void items(vector<char> *o, int depth, int shadow, int scopes, int style) {
    for (uint32_t k = 1 + rnd(4); k; k--) {
        uint32_t w = rnd(24);
        if (w < 9 && style) declaration(o);
        else if (w < 16) {
            if (depth > 4) continue;
            selectors(o, shadow, style);
            put(o, " { ");
            items(o, depth + 1, shadow, scopes, 1);
            if (rnd(60)) put(o, "} ");
        } else if (w < 22) {
            if (depth > 4) continue;
            uint32_t g = rnd(9);
            if (g < 2) put(o, "@media (min-width: 1px)");
            else if (g == 2) put(o, "@media (max-width: 1px)");
            else if (g == 3) put(o, "@supports (color: red)");
            else if (g == 4) put(o, "@layer one");
            else if (g == 5) put(o, "@layer two.three");
            else if (g == 6) put(o, "@layer");
            else if (g == 7 && scopes) {
                put(o, "@scope");
                if (rnd(5)) { put(o, " ("); selectors(o, 0, 0); put(o, ")"); }
                if (rnd(3) == 0) { put(o, " to ("); selectors(o, 0, 0); put(o, ")"); }
            } else put(o, rnd(2) ? "@starting-style" : "@nothing here");
            put(o, " { ");
            items(o, depth + 1, shadow, scopes, style);
            put(o, "} ");
        } else if (w == 22) {
            static const char *const bits[] = { "; ", "/* c */ ", "@layer two, one; ", "order: ; ", "--v: { a: b }; ", "@nothing; ", "x { ", "color red; ", "& ; " };
            put(o, bits[rnd(sizeof bits / sizeof bits[0])]);
        } else if (rnd(6) == 0) put(o, "} ");
    }
}

/* ---- the sheet written out flat ---- */

/* t with each & in it as :is() of the selectors l (as :where(:scope) when there are none) */
static void amps(const vector<char> *t, const vector<char> *l, vector<char> *o) {
    for (size_t i = 0; i < len(*t); i++) {
        if (at(*t, i) != '&') { push(o, at(*t, i)); continue; }
        if (!len(*l)) { put(o, ":where(:scope)"); continue; }
        put(o, ":is(");
        append_range(o, data(*l), len(*l));
        put(o, ")");
    }
}

/* the rules of a list (a sheet's when rule is 0), in the style rule whose selectors, written out, are l (none: empty) */
static void flat(const css_om *m, uint32_t sheet, uint32_t rule, const vector<char> *l, vector<char> *o) {
    for (uint32_t i = 0; i < css_om_count(m, sheet, rule); i++) {
        uint32_t r = css_om_at(m, sheet, rule, i);
        css_om_rule x = at(m->rules, r);
        vector<char> t, sel, dt;
        css_om_dl dl;
        memset(&dl, 0, sizeof dl);
        if (x.block) {
            css_om_block_load(m, x.block, &dl);
            css_om_decls_text(&dl, CSS_OM_B_STYLE, &dt);
        }
        if (x.kind == CSS_OM_STYLE) {
            css_om_span(m, x.aoff, x.alen, &t);
            amps(&t, l, &sel);
            append_range(o, data(sel), len(sel));
            put(o, " { ");
            append_range(o, data(dt), len(dt));
            put(o, " }\n");
            flat(m, sheet, r, &sel, o);
        } else if (x.kind == CSS_OM_NESTED_DECLARATIONS) {
            append_range(o, data(*l), len(*l));
            put(o, " { ");
            append_range(o, data(dt), len(dt));
            put(o, " }\n");
        } else {
            /* a grouping rule: its cssText up to its block, its rules in the same context; a statement as it is */
            css_om_rule_text(m, r, &t);
            size_t e = 0;
            while (e < len(t) && at(t, e) != '{') e++;
            append_range(o, data(t), e);
            if (e == len(t)) { put(o, "\n"); continue; }
            put(o, "{\n");
            flat(m, sheet, r, l, o);
            put(o, "}\n");
        }
    }
}

/* ---- the values a sheet gives ---- */

static const char body[] = "<body class=a><div class='a b' id=x><p class=b>1</p><p class='b c'>2</p><div class=c data-k><span class='a c'>3</span>"
    "<p class=a>4</p></div></div><div class=b><div class=a><p class=c>5</p><b class=b>6</b></div></div>";
static const char tree[] = "<div class='a b' id=x part=p><p class=b>1</p><p class='b c'>2</p><div class=c data-k><span class='a c' part='p q'>3</span></div></div>"
    "<div class=b><slot></slot></div></template><i class=b>4</i><i class='a c'>5</i></x-h>";

/* every element's and pseudo-element's values of the properties the sheets declare, written into o; the broken invariants */
static int values(const vector<char> *sheet, int shadow, vector<char> *o) {
    vector<char> src;
    put(&src, "<!DOCTYPE html>");
    put(&src, shadow ? "<div class=b><x-h class='a c'><template shadowrootmode=open><style>\n" : "<style>\n");
    append_range(src, data(*sheet), len(*sheet));
    put(&src, "</style>");
    put(&src, shadow ? tree : body);
    dom_document d;
    html_parser p;
    css_style st;
    dom_init(&d, 1);
    html_init(&p, 1);
    css_init(&st, 1);
    html_parse(&p, &d, data(src), len(src));
    css_cascade(&st, &d, 0);
    static const css_prop props[5] = { CSS_PROP_ORDER, CSS_PROP_FLEX_GROW, CSS_PROP_TOP, CSS_PROP_COLOR, CSS_PROP_CONTENT };
    for (int ps = 0; ps < 2; ps++) {
        uint32_t n = ps ? (uint32_t)st.pstyle_len : (uint32_t)st.estyle_len;
        for (uint32_t e = 1; e < n; e++) {
            uint32_t c0 = ps ? st.pstyle[e].first : st.estyle[e].first, nx = ps ? st.pstyle[e].node.index : st.estyle[e].node.index;
            char b[64];
            snprintf(b, sizeof b, "%u.%d", nx, ps ? (int)st.pstyle[e].pseudo : 0);
            put(o, b);
            for (uint32_t c = c0; c0 && c < st.cval_len && st.cval[c].style == st.cval[c0].style; c++)
                for (int k = 0; k < 5; k++)
                    if (st.cval[c].prop == props[k]) {
                        amb_span t = st.cval[c].text;
                        put(o, " ");
                        append_range(o, text_ptr(&st, t), t.len);
                    }
            put(o, "\n");
        }
    }
    return css_check_invariants(&st, stdout);
}

/* the first line in which a and b differ, printed */
static void differ(const vector<char> *a, const vector<char> *b) {
    size_t i = 0, l = 0;
    while (i < len(*a) && i < len(*b) && at(*a, i) == at(*b, i)) { if (at(*a, i) == '\n') l = i + 1; i++; }
    size_t e = l, f = l;
    while (e < len(*a) && at(*a, e) != '\n') e++;
    while (f < len(*b) && at(*b, f) != '\n') f++;
    printf("   its own text: %.*s\n   the other:    %.*s\n", (int)(e - l), data(*a) + l, (int)(f - l), data(*b) + l);
}

int main(int argc, char **argv) {
    int rounds = argc > 1 ? atoi(argv[1]) : 160;
    if (argc > 2) for (int k = atoi(argv[2]); k > 0; k--) rnd(2);
    if (argc > 2) rng_state += (uint64_t)atoi(argv[2]) * 0x2545F4914F6CDD1Dull;
    int read = 0, wrote = 0, flats = 0, broken = 0, kept = 0;
    size_t bytes = 0, rules = 0;
    for (int r = 0; r < rounds; r++) {
        vector<char> t, om, fl, none, va, vb, vc, vd;
        int shadow = r % 3 == 2, scopes = r % 2;
        decl_no = 0;
        items(&t, 0, shadow, scopes, 0);
        bytes += len(t);
        css_om m;
        memset(&m, 0, sizeof m);
        uint32_t s = css_om_sheet_new(&m, CSS_OM_O_STYLE);
        css_om_read(&m, s, data(t), len(t), 0);
        rules += len(m.rules);
        css_om_sheet_text(&m, s, &om);
        broken += values(&t, shadow, &va) != 0;
        css_set_light(0);
        broken += values(&t, shadow, &vd) != 0;
        css_set_light(-1);
        int same = len(va) == len(vd) && memcmp(data(va), data(vd), len(va)) == 0;
        kept += !same;
        if (!same) {
            printf("round %d%s: with what is found kept, otherwise\n%.*s\n", r, shadow ? " (a shadow tree's)" : "", (int)len(t), data(t));
            differ(&va, &vd);
        }
        broken += values(&om, shadow, &vb) != 0;
        same = len(va) == len(vb) && memcmp(data(va), data(vb), len(va)) == 0;
        read += !same;
        if (!same) {
            printf("round %d%s: as the CSSOM reads it, otherwise\n%.*s\n-- read as:\n%.*s\n", r, shadow ? " (a shadow tree's)" : "", (int)len(t), data(t),
                   (int)len(om), data(om));
            differ(&va, &vb);
        }
        if (scopes) continue;
        flats++;
        flat(&m, s, 0, &none, &fl);
        broken += values(&fl, shadow, &vc) != 0;
        same = len(va) == len(vc) && memcmp(data(va), data(vc), len(va)) == 0;
        wrote += !same;
        if (!same) {
            printf("round %d%s: written out flat, otherwise\n%.*s\n-- flat:\n%.*s\n", r, shadow ? " (a shadow tree's)" : "", (int)len(om), data(om),
                   (int)len(fl), data(fl));
            differ(&va, &vc);
        }
    }
    printf("%d sheets, %zu bytes, %zu rules: %d otherwise with what is found kept; %d read otherwise by the CSSOM; %d written out flat, %d otherwise; "
           "%d with a broken invariant\n", rounds, bytes, rules, kept, read, flats, wrote, broken);
    return kept || read || wrote || broken ? 1 : 0;
}
