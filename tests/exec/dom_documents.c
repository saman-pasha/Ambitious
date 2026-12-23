/* tests/exec/dom_documents.c -- further documents beside the page's (DOM 4.5.1's
   createHTMLDocument, a parser's, the one templates' contents belong to): each a
   tree of its own, whose nodes name it; an insertion into another document's
   tree takes the child with all in it, its shadow trees and its templates'
   contents along, and logs that; a document destroyed, and what a script made of
   it and kept elsewhere the page's again. The facts the snapshot gives of them.
   Prints a line a check; tests/exec/dom_documents.expect is what it must print. */
#include <stdio.h>
#include <string.h>
#include <vector.pl>
#include <amb.pl>

amb_interface(dom);

static int failures = 0;

static void check(const char *what, int ok) {
    printf("%s %s\n", ok ? "ok  " : "FAIL", what);
    if (!ok) failures++;
}
static void status_is(const char *what, dom_status got, dom_status want) {
    if (got == want) printf("ok   %s: %s\n", what, dom_status_name(got));
    else { printf("FAIL %s: %s, wanted %s\n", what, dom_status_name(got), dom_status_name(want)); failures++; }
}
/* the last change logged is op of target, with other */
static void logged(const char *what, const dom_document *d, dom_op op, uint32_t target, uint32_t other) {
    dom_mutation m = d->mutation[d->mutation_len - 1];
    check(what, m.op == op && m.target == target && m.other == other);
}

#define S(lit) lit, sizeof(lit) - 1

/* the snapshot's lines of the facts of documents */
static void document_facts(const dom_document *d) {
    own FILE *f = tmpfile();
    if (!f) return;
    defer(f) { fclose(f); }
    dom_export(d, f);
    rewind(f);
    char line[512];
    while (fgets(line, sizeof line, f))
        if (strncmp(line, "dom_belongs(", 12) == 0 || strncmp(line, "dom_mode(", 9) == 0 || strstr(line, ",document).")) fputs(line, stdout);
}

int main(void) {
    dom_document d;
    dom_init(&d, 1);
    dom_node_h root = dom_root(&d);
    dom_node_h page = dom_create_element(&d, S("div"));
    dom_append_child(&d, root, page);

    /* made */
    uint64_t rev = dom_revision(&d);
    dom_node_h a = dom_create_document(&d, DOM_DOCUMENT_MODE_NO_QUIRKS, S("text/html"), S("about:blank"));
    check("a document made", node_live(d, a) && d.node[a.index].kind == DOM_NODE_KIND_DOCUMENT && dom_revision(&d) == rev + 1);
    logged("is logged", &d, DOM_OP_CREATE_DOCUMENT, a.index, 0);
    check("it is its own document's, and an HTML one", d.node[a.index].doc == a.index && d.node[a.index].ns == DOM_NAMESPACE_HTML);
    dom_node_h x = dom_create_document(&d, DOM_DOCUMENT_MODE_NO_QUIRKS, S("image/svg+xml"), S("https://example.org/"));
    check("one of another content type is an XML one", d.node[x.index].ns == DOM_NAMESPACE_OTHER);
    check("the page's nodes name no document", !d.node[1].doc && !d.node[page.index].doc);
    status_is("a document into the page", dom_append_child(&d, page, a), DOM_WRONG_KIND);
    status_is("the document's mode", dom_set_document_mode(&d, a, DOM_DOCUMENT_MODE_QUIRKS), DOM_OK);
    rev = dom_revision(&d);
    status_is("the same again", dom_set_document_mode(&d, a, DOM_DOCUMENT_MODE_QUIRKS), DOM_OK);
    check("is no change", dom_revision(&d) == rev && d.node[1].mode == DOM_DOCUMENT_MODE_NO_QUIRKS);
    status_is("an element's mode", dom_set_document_mode(&d, page, DOM_DOCUMENT_MODE_QUIRKS), DOM_WRONG_KIND);

    /* a subtree taken from the page: with its shadow tree and its template's contents */
    dom_node_h p = dom_create_element(&d, S("p"));
    dom_node_h host = dom_create_element(&d, S("section"));
    dom_node_h in = dom_attach_shadow(&d, host, DOM_SHADOW_MODE_OPEN, DOM_SLOT_ASSIGNMENT_NAMED, 0, 0, 0, 0);
    dom_node_h deep = dom_create_text(&d, S("deep"));
    dom_append_child(&d, in, deep);
    dom_node_h tpl = dom_create_element(&d, S("template"));
    dom_node_h held = dom_create_text(&d, S("held"));
    dom_append_child(&d, node_handle(d, d.node[tpl.index].content), held);
    dom_append_child(&d, p, host);
    dom_append_child(&d, host, tpl);
    dom_append_child(&d, page, p);
    status_is("a p of the page into a document, while the page has it", dom_append_child(&d, a, p), DOM_HAS_PARENT);
    dom_remove_child(&d, page, p);
    rev = dom_revision(&d);
    status_is("detached", dom_append_child(&d, a, p), DOM_OK);
    check("two changes: it is the document's, and in it", dom_revision(&d) == rev + 2 && d.mutation[d.mutation_len - 2].op == DOM_OP_ADOPT &&
          d.mutation[d.mutation_len - 2].target == p.index && d.mutation[d.mutation_len - 2].other == 0);
    check("with all in it", d.node[p.index].doc == a.index && d.node[host.index].doc == a.index && d.node[tpl.index].doc == a.index);
    check("its shadow tree", d.node[in.index].doc == a.index && d.node[deep.index].doc == a.index);
    check("and its template's contents", d.node[d.node[tpl.index].content].doc == a.index && d.node[held.index].doc == a.index);
    rev = dom_revision(&d);
    dom_node_h q = dom_create_element(&d, S("q"));
    status_is("a q given to the document alone", dom_adopt(&d, a, q), DOM_OK);
    logged("is logged", &d, DOM_OP_ADOPT, q.index, 0);
    status_is("and into it", dom_insert_before(&d, a, q, p), DOM_OK);
    check("is no other change", dom_revision(&d) == rev + 3);
    status_is("a node in a tree adopted", dom_adopt(&d, x, q), DOM_HAS_PARENT);
    status_is("a document adopted", dom_adopt(&d, a, x), DOM_WRONG_KIND);
    status_is("a shadow root alone", dom_adopt(&d, root, in), DOM_WRONG_KIND);
    status_is("by an element", dom_adopt(&d, q, held), DOM_WRONG_KIND);

    /* the document templates' contents belong to: made at the first ask */
    dom_node_h c = dom_contents_document(&d, a);
    check("another document, the same at each ask", c.index && c.index != a.index && dom_contents_document(&d, a).index == c.index);
    check("its own is itself", dom_contents_document(&d, c).index == c.index);
    check("what the document's templates held is its", d.node[d.node[tpl.index].content].doc == c.index && d.node[held.index].doc == c.index && d.node[tpl.index].doc == a.index);
    dom_node_h pc = dom_contents_document(&d, root);
    check("the page has one of its own", pc.index != c.index && d.node[pc.index].doc == pc.index);
    dom_node_h pt = dom_create_element(&d, S("template"));
    check("a template made then has its contents there", d.node[d.node[pt.index].content].doc == pc.index && !d.node[pt.index].doc);
    dom_remove_child(&d, a, p);
    status_is("the p back into the page", dom_append_child(&d, page, p), DOM_OK);
    check("the page's, its template's contents of the page's", !d.node[p.index].doc && !d.node[deep.index].doc && d.node[held.index].doc == pc.index);
    dom_node_h xc = dom_contents_document(&d, x);
    check("an XML document's is an XML one", d.node[xc.index].ns == DOM_NAMESPACE_OTHER);
    status_is("the contents' document of a text", dom_contents_document(&d, held).index ? DOM_OK : DOM_WRONG_KIND, DOM_WRONG_KIND);
    check("the invariants hold", dom_check_invariants(&d, stdout) == 0);
    printf("-- the facts of documents\n");
    document_facts(&d);

    /* destroyed: with what is in it and the document of its templates' contents */
    dom_node_h kept = dom_create_element(&d, S("b"));
    dom_node_h kid = dom_create_text(&d, S("kid"));
    dom_append_child(&d, kept, kid);
    dom_adopt(&d, a, kept);
    dom_node_h kc = dom_create_text(&d, S("kc"));
    dom_adopt(&d, c, kc);
    check("two nodes of the document's, in no tree", d.node[kept.index].doc == a.index && d.node[kid.index].doc == a.index && d.node[kc.index].doc == c.index);
    status_is("the page's document destroyed", dom_destroy(&d, root), DOM_WRONG_KIND);
    status_is("the document destroyed", dom_destroy(&d, a), DOM_OK);
    check("with the q in it, and the document of its templates' contents", !node_live(d, a) && !node_live(d, q) && !node_live(d, c));
    check("the nodes elsewhere are the page's", node_live(d, kept) && !d.node[kept.index].doc && !d.node[kid.index].doc && node_live(d, kc) && !d.node[kc.index].doc);
    status_is("the document of the XML one's templates' contents alone", dom_destroy(&d, xc), DOM_OK);
    check("another is made at the next ask", d.node[x.index].content == 0 && dom_contents_document(&d, x).index != 0);
    status_is("a stale document's mode", dom_set_document_mode(&d, a, DOM_DOCUMENT_MODE_QUIRKS), DOM_STALE_HANDLE);
    check("the invariants hold", dom_check_invariants(&d, stdout) == 0);

    printf("%s: %d failure(s)\n", failures ? "RED" : "GREEN", failures);
    return failures ? 1 : 0;
}
