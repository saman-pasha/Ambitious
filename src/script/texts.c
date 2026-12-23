/* src/script/texts.c -- innerText and outerText (HTML 3.2.7), which HTML's elements alone have. Read, both are the
   element's text as it is rendered (src/layout/text.c, over the view: src/script/view.c). Written, a text of one line is
   one text node; one of several, a text node for each line and a br for each line end (a CR, an LF, or the two); innerText's
   the element's children, outerText's in the element's place, joined to the text beside it. */
#include <string.h>
#include <vector.pl>
#include <amb.pl>
#include "../js/js.h"
amb_interface(dom);
amb_interface(net);
amb_interface(script);
#include "../dom/dom.h"
#include "host.h"
#include "script.h"
#include "idl.h"
#include "idl/texts.h"

int sh_utf8(js_vm *vm, jv v, vector<char> *out);
void script_view_text(struct js_host *h, uint32_t x, vector<char> *out);

/* s[0, n)'s nodes inserted into the element p before before (0: at the end); a text node for the empty text too when
   empty is asked for */
static void st_put(dom_document *d, uint32_t p, uint32_t before, const char *s, size_t n, int empty) {
    size_t i = 0;
    while (i < n || empty) {
        size_t b = i;
        while (i < n && s[i] != '\n' && s[i] != '\r') i++;
        int br = i < n;
        for (int k = 0; k < 2; k++) {
            if (k == 0 && i == b && !empty) continue;
            if (k == 1 && !br) continue;
            dom_node_h y = k ? dom_create_element(d, "br", 2) : dom_create_text(d, s + b, i - b);
            if (before) dom_insert_before(d, node_handle(d, p), y, node_handle(d, before));
            else dom_append_child(d, node_handle(d, p), y);
        }
        empty = 0;
        if (br) i += s[i] == '\r' && i + 1 < n && s[i + 1] == '\n' ? 2 : 1;
    }
}
/* the text node x and the text node after it made one (Chromium's MergeWithNextTextNode) */
static void st_merge(dom_document *d, uint32_t x) {
    uint32_t y = x ? d->node[x].next_sibling : 0;
    if (!y || d->node[x].kind != DOM_NODE_KIND_TEXT || d->node[y].kind != DOM_NODE_KIND_TEXT) return;
    vector<char> t;
    append_range(t, text_ptr(d, d->node[x].data), d->node[x].data.len);
    append_range(t, text_ptr(d, d->node[y].data), d->node[y].data.len);
    dom_set_data(d, node_handle(d, x), data(t), len(t));
    dom_remove_child(d, node_handle(d, d->node[y].parent), node_handle(d, y));
}

/* ---- the members (src/script/idl/texts.pl) ---- */

jv script_texts_get(js_vm *vm, uint32_t m, uint32_t o) {
    (void)m;
    uint32_t x = sh_node(vm, jv_obj(o), 1);
    vector<char> t;
    if (!x) return JV_HOLE;
    script_view_text(vm->host, x, &t);
    return sh_str(vm, len(t) ? data(t) : "", len(t));
}
void script_texts_set(js_vm *vm, uint32_t m, uint32_t o, jv v) {
    dom_document *d = vm->host->d;
    uint32_t x = sh_node(vm, jv_obj(o), 1);
    vector<char> t;
    if (!x) return;
    if (jv_is_sym(v)) { idl_throw(vm, "Cannot convert a Symbol value to a string"); return; }
    if (v != JV_NULL && !sh_utf8(vm, v, &t)) return;
    const char *s = len(t) ? data(t) : "";
    if (m == HTMLElement_innerText) {
        while (d->node[x].first_child)
            if (dom_remove_child(d, node_handle(d, x), node_handle(d, d->node[x].first_child)) != DOM_OK) break;
        st_put(d, x, 0, s, len(t), 0);
        sh_script_changed(vm, x);
        return;
    }
    uint32_t p = d->node[x].parent;
    if (!p) {
        idl_throw_dom(vm, "NoModificationAllowedError", "The element has no parent.");
        return;
    }
    uint32_t prev = d->node[x].prev_sibling, next = d->node[x].next_sibling;
    if (dom_remove_child(d, node_handle(d, p), node_handle(d, x)) != DOM_OK) return;
    st_put(d, p, next, s, len(t), len(t) == 0);
    if (next) st_merge(d, d->node[next].prev_sibling);
    st_merge(d, prev);
}
