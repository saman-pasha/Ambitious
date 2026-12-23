/* src/script/loads.c -- load and error at the elements whose parts came with the page: a style sheet's link and a style
   element, told before the next of the parser's scripts, which waits for them in Chromium; an image and an image button,
   told once the document is parsed, before its own load. Each is told once, in the document's order (Chromium's network
   tells the images as they come). What a script asks for later is told by nothing yet but a script element's own. */
#include <string.h>
#include <vector.pl>
#include <amb.pl>
amb_interface(dom);
amb_interface(net);
amb_interface(script);
#include "../js/js.h"
#include "../html/forms.h"
#include "host.h"
#include "script.h"
#include "idl.h"

/* the resource element x asked for of a kind, the last (an image's changed source is a second one): 0 for none */
static uint32_t lo_resource(const struct js_host *h, uint32_t x, net_kind kind) {
    const net_loader *l = h->nt;
    for (uint32_t r = l->resource_len; r-- > 1;)
        if (l->resource[r].live && l->resource[r].kind == kind && l->resource[r].elem.index == x) return r;
    return 0;
}
/* whether the element's part came and is of its kind: a sheet, an image of a size (or one drawn, whose size is its own) */
static int lo_came(const struct js_host *h, uint32_t x, net_kind kind) {
    const net_loader *l = h->nt;
    uint32_t r = lo_resource(h, x, kind);
    if (!r || l->resource[r].outcome != NET_OUTCOME_OK) return 0;
    if (kind != NET_KIND_IMAGE || l->resource[r].width) return 1;
    amb_span t = l->resource[r].type;
    return t.len >= 9 && memcmp(text_ptr(l, t), "image/svg", 9) == 0;
}
static void lo_tell(js_vm *vm, uint32_t x, int came) {
    uint32_t ph = vm->host->phase;
    vm->host->phase = SCRIPT_PHASE_EVENT;
    sh_fire(vm, x, came ? "load" : "error", 0);
    vm->host->phase = ph;
    vm->throwing = 0;
}
void script_sheets_loaded(js_vm *vm, uint32_t upto) {
    struct js_host *h = vm->host;
    const dom_document *d = h->d;
    uint32_t end = upto && upto < h->ha_end ? upto : h->ha_end;
    if (h->lo_sheet >= end) return;
    int heard = script_heard(vm, "load") || script_heard(vm, "error");
    for (; h->lo_sheet < end && vm->throwing != 2; h->lo_sheet++) {
        uint32_t x = h->lo_sheet;
        if (!heard || !sh_is_elem(d, x) || !sh_connected(d, x)) continue;
        if (sh_named(d, x, "style")) lo_tell(vm, x, 1);
        else if (sh_named(d, x, "link") && lo_resource(h, x, NET_KIND_STYLESHEET)) lo_tell(vm, x, lo_came(h, x, NET_KIND_STYLESHEET));
    }
}
void script_images_loaded(js_vm *vm) {
    struct js_host *h = vm->host;
    const dom_document *d = h->d;
    if (!script_heard(vm, "load") && !script_heard(vm, "error")) return;
    /* (those there now: a handler may put in others) */
    vector<uint32_t> xs;
    for (uint32_t x = sh_next_in(d, 1, 1); x && x < h->ha_end; x = sh_next_in(d, x, 1)) {
        if (sh_named(d, x, "img") ? !sh_attr_z(d, x, "src") && !sh_attr_z(d, x, "srcset") : !sh_named(d, x, "input") || form_input_type(d, x) != FORM_IMAGE || !sh_attr_z(d, x, "src")) continue;
        push(xs, x);
    }
    for (size_t i = 0; i < len(xs) && vm->throwing != 2; i++) {
        uint32_t x = xs[i];
        if (d->node[x].live) lo_tell(vm, x, lo_came(h, x, NET_KIND_IMAGE));
    }
}
