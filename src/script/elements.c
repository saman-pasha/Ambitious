/* src/script/elements.c -- the HTML elements' own members, each interface's (src/script/idl/elements.pl), but for those
   that only reflect an attribute (src/script/reflect.c): what an element shows of itself (tabIndex, hidden, translate,
   its offsets, its text), its live collections, the values and the checkedness of a form's controls, and a form's
   controls as the form's own properties, by their index and by their id or name, before its other ones. */
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <vector.pl>
#include <amb.pl>
amb_interface(dom);
amb_interface(net);
amb_interface(script);
#include "../js/js.h"
#include "host.h"
#include "script.h"
#include "idl.h"
#include "idl/nodes.h"
#include "idl/elements.h"
#include "../dom/dom.h"
#include "../net/url.h"
#include "../html/forms.h"

int sh_utf8(js_vm *vm, jv v, vector<char> *out);
void sh_text_of(const dom_document *d, uint32_t x, vector<char> *out);
int script_field_raw(js_vm *vm, uint32_t x, vector<char> *out);
void form_sanitize(const dom_document *d, uint32_t x, const char *raw, size_t n, vector<char> *out);
void form_options(const dom_document *d, uint32_t s, vector<uint32_t> *opts, vector<uint8_t> *how);

/* ---- what an element shows ---- */

/* an element's tab index: its attribute's integer, else 0 for what the keyboard reaches by itself, as Chromium has it */
static int se_tab_index(const dom_document *d, uint32_t x) {
    uint32_t at = sh_attr_z(d, x, "tabindex");
    if (at) {
        vector<char> t;
        append_range(t, text_ptr(d, d->attr[at].value), d->attr[at].value.len);
        push(t, 0);
        size_t i = 0;
        while (sh_ws(t[i])) i++;
        size_t j = t[i] == '-' || t[i] == '+' ? i + 1 : i;
        if (t[j] >= '0' && t[j] <= '9') return atoi(data(t) + i);
    }
    static const char *const kb[] = { "a", "area", "button", "input", "select", "textarea", "object", "iframe", "frame", "audio", "video" };
    if (d->node[x].ns == DOM_NAMESPACE_SVG) return names_is(d, d->node[x].name, "a", 1) ? 0 : -1;
    for (size_t i = 0; i < sizeof kb / sizeof kb[0]; i++) if (sh_named(d, x, kb[i])) return 0;
    /* a details' first summary */
    if (sh_named(d, x, "summary") && sh_named(d, d->node[x].parent, "details")) {
        uint32_t y = d->node[x].prev_sibling;
        while (y && !sh_named(d, y, "summary")) y = d->node[y].prev_sibling;
        return y ? -1 : 0;
    }
    return -1;
}
/* whether x's text is to be translated: the nearest translate attribute that says */
static int se_translate(const dom_document *d, uint32_t x) {
    for (; sh_is_elem(d, x); x = d->node[x].parent) {
        uint32_t at = sh_attr_z(d, x, "translate");
        if (!at) continue;
        amb_span v = d->attr[at].value;
        if (!v.len || (v.len == 3 && sh_ci_eq(text_ptr(d, v), "yes", 3))) return 1;
        if (v.len == 2 && sh_ci_eq(text_ptr(d, v), "no", 2)) return 0;
    }
    return 1;
}
static jv se_hidden(js_vm *vm, const dom_document *d, uint32_t x) {
    uint32_t at = sh_attr_z(d, x, "hidden");
    if (at && d->attr[at].value.len == 11 && sh_ci_eq(text_ptr(d, d->attr[at].value), "until-found", 11)) return sh_cstr(vm, "until-found");
    return jv_bool(at != 0);
}
/* given null, undefined, a boolean, a number, or a string of anything else: until-found, or hidden unless it is empty */
static void se_set_hidden(js_vm *vm, uint32_t x, jv v) {
    if (jv_is_nullish(v) || jv_is_num(v) || v == JV_TRUE || v == JV_FALSE) { sh_set_flag(vm, x, "hidden", v); return; }
    vector<char> t;
    if (!sh_utf8(vm, v, &t)) return;
    if (len(t) == 11 && sh_ci_eq(data(t), "until-found", 11)) sh_set_attr_v(vm, x, "hidden", sh_cstr(vm, "until-found"));
    else sh_set_flag(vm, x, "hidden", jv_bool(len(t) != 0));
}
/* a URL attribute resolved against the page's URL: the page's itself when it is absent or empty (a form's action, a
   base's href) */
static jv se_url(js_vm *vm, const dom_document *d, uint32_t x, const char *name) {
    uint32_t at = sh_attr_z(d, x, name);
    char base[8400], out[8400];
    vector<char> v;
    if (at) append_range(v, text_ptr(d, d->attr[at].value), d->attr[at].value.len);
    push(v, 0);
    sh_page_url(vm, base, sizeof base);
    if (!v[0]) return sh_cstr(vm, base);
    if (net_url_resolve_enc(base, data(v), vm->host->charset - 1, out, sizeof out)) return sh_cstr(vm, out);
    return sh_cstr(vm, data(v));
}

/* ---- the controls' values ---- */

/* a field's value as typed or set, apart from its default (the attribute, the content); an input's as HTML's value
   sanitization leaves it (src/html/forms.c), a check box's or radio button's on without its attribute */
static jv se_value(js_vm *vm, const dom_document *d, uint32_t x) {
    vector<char> raw, v;
    int area = sh_named(d, x, "textarea");
    if (!script_field_raw(vm, x, &raw)) {
        if (area) sh_text_of(d, x, &raw);
        else {
            int ty = form_input_type(d, x);
            uint32_t va = sh_attr_z(d, x, "value");
            if ((ty == FORM_CHECKBOX || ty == FORM_RADIO) && !va) return sh_cstr(vm, "on");
            if (va && d->attr[va].value.len) append_range(raw, text_ptr(d, d->attr[va].value), d->attr[va].value.len);
        }
    }
    if (area) return sh_str(vm, data(raw), len(raw));
    form_sanitize(d, x, data(raw), len(raw), &v);
    return sh_str(vm, data(v), len(v));
}
/* the field's own value, not its default: the attribute is left as it was; the last change a script's, not the user's
   edit (which constraint validation's too long and too short wait for) */
static void se_set_value(js_vm *vm, uint32_t o, jv v) {
    uint32_t s = v == JV_NULL ? A_EMPTY : jv_is_str(v) ? jv_idx(v) : js_to_string(vm, v);
    if (!s) return;
    idl_set_field(vm, o, KEPT_value, jv_str(s));
    if (idl_field(vm, o, KEPT_edited) != JV_HOLE) idl_set_field(vm, o, KEPT_edited, JV_FALSE);
    script_told_value(vm, vm->objs[o].a);
}
/* an option's value: its attribute, else its text, white space at its ends off and each run of it one space */
static void se_option_text(const dom_document *d, uint32_t x, vector<char> *out) {
    clear(*out);
    uint32_t at = sh_attr_z(d, x, "value");
    if (at) { append_range(*out, text_ptr(d, d->attr[at].value), d->attr[at].value.len); return; }
    vector<char> t;
    sh_text_of(d, x, &t);
    int gap = 0;
    for (size_t i = 0; i < len(t); i++) {
        if (sh_ws(t[i])) { gap = 1; continue; }
        if (gap && len(*out)) push(*out, ' ');
        gap = 0;
        push(*out, t[i]);
    }
}
static jv se_option_value(js_vm *vm, const dom_document *d, uint32_t x) {
    vector<char> v;
    se_option_text(d, x, &v);
    return sh_str(vm, data(v), len(v));
}
/* a select's value: its first selected option's, "" for none */
static jv se_select_value(js_vm *vm, const dom_document *d, uint32_t x) {
    vector<uint32_t> opts;
    vector<uint8_t> how;
    form_options(d, x, &opts, &how);
    for (size_t i = 0; i < len(opts); i++) if (how[i]) return se_option_value(vm, d, opts[i]);
    return jv_str(A_EMPTY);
}
/* ... given one: the first option of that value selected, the others not */
static void se_set_select(js_vm *vm, uint32_t x, jv v) {
    const dom_document *d = vm->host->d;
    vector<char> want, have;
    if (!sh_utf8(vm, v, &want)) return;
    vector<uint32_t> opts;
    vector<uint8_t> how;
    form_options(d, x, &opts, &how);
    int found = 0;
    for (size_t i = 0; i < len(opts); i++) {
        se_option_text(d, opts[i], &have);
        int is = !found && len(have) == len(want) && memcmp(data(have), data(want), len(have)) == 0;
        if (is) found = 1;
        if (is != (sh_attr_z(d, opts[i], "selected") != 0)) sh_set_flag(vm, opts[i], "selected", jv_bool(is));
    }
}
/* a script element's own text, its child text nodes' */
static jv se_script_text(js_vm *vm, const dom_document *d, uint32_t x) {
    vector<char> t;
    for (uint32_t c = d->node[x].first_child; c; c = d->node[c].next_sibling)
        if (d->node[c].kind == DOM_NODE_KIND_TEXT) append_range(t, text_ptr(d, d->node[c].data), d->node[c].data.len);
    return sh_str(vm, data(t), len(t));
}

/* ---- the members ---- */

int script_cssom_sheet_disabled(js_vm *vm, uint32_t x, int set);

jv script_elements_get(js_vm *vm, uint32_t m, uint32_t o) {
    uint32_t x = sh_node(vm, jv_obj(o), 1);
    if (!x) return JV_HOLE;
    const dom_document *d = vm->host->d;
    switch (m) {
    case HTMLOrForeign_dataset: return sh_host_obj(vm, IDL_DOMStringMap, HK_DATASET, x);
    case HTMLOrForeign_style: return script_cssom_inline_style(vm, x);
    case HTMLOrForeign_tabIndex: return jv_num(se_tab_index(d, x));
    case HTMLElement_translate: return jv_bool(se_translate(d, x));
    case HTMLElement_hidden: return se_hidden(vm, d, x);
    case HTMLElement_offsetParent: return sh_wrap(vm, sh_offset_parent(vm, x));
    case HTMLElement_offsetLeft: return jv_num(sh_offset(vm, x, 0));
    case HTMLElement_offsetTop: return jv_num(sh_offset(vm, x, 1));
    case HTMLElement_offsetWidth: return jv_num(sh_offset(vm, x, 2));
    case HTMLElement_offsetHeight: return jv_num(sh_offset(vm, x, 3));
    case HTMLElement_innerText: return sh_text_get(vm, x);
    case HTMLBaseElement_href: return se_url(vm, d, x, "href");
    case HTMLFormElement_action: return se_url(vm, d, x, "action");
    case HTMLDataListElement_options: case HTMLSelectElement_options: return sh_collection(vm, x, LC_OPTIONS);
    case HTMLFieldSetElement_elements: case HTMLFormElement_elements: return sh_collection(vm, x, LC_FORM_ELEMENTS);
    case HTMLTableElement_rows: case HTMLTableSectionElement_rows: return sh_collection(vm, x, LC_ROWS);
    case HTMLTableElement_tBodies: return sh_collection(vm, x, LC_TBODIES);
    case HTMLTableRowElement_cells: return sh_collection(vm, x, LC_CELLS);
    case HTMLFormElement_length: return jv_num(sh_list_length(vm, jv_idx(idl_same(vm, o, AREA_elements, HTMLFormElement_elements))));
    case HTMLFieldSetElement_type: return sh_cstr(vm, "fieldset");
    case HTMLOutputElement_type: return sh_cstr(vm, "output");
    case HTMLTextAreaElement_type: return sh_cstr(vm, "textarea");
    case HTMLSelectElement_type: return sh_cstr(vm, sh_attr_z(d, x, "multiple") ? "select-multiple" : "select-one");
    case HTMLInputElement_checked: return jv_bool(form_checked(d, x));
    case HTMLInputElement_indeterminate: return jv_bool((d->node[x].state & DOM_STATE_INDETERMINATE) != 0);
    case HTMLInputElement_value: return se_value(vm, d, x);
    case HTMLOptionElement_value: return se_option_value(vm, d, x);
    case HTMLSelectElement_value: return se_select_value(vm, d, x);
    case HTMLOutputElement_value: return sh_text_get(vm, x);
    case HTMLScriptElement_async: return jv_bool(sh_attr_z(d, x, "async") != 0);
    case HTMLScriptElement_src: return sh_attr_z(d, x, "src") ? se_url(vm, d, x, "src") : jv_str(A_EMPTY);
    case HTMLScriptElement_text: case HTMLScriptElement_textContent: case HTMLScriptElement_innerText: return se_script_text(vm, d, x);
    case HTMLStyleElement_disabled: return jv_bool(script_cssom_sheet_disabled(vm, x, -1));
    default: return JV_UNDEF;
    }
}

void script_elements_set(js_vm *vm, uint32_t m, uint32_t o, jv v) {
    uint32_t x = sh_node(vm, jv_obj(o), 1);
    if (!x) return;
    dom_document *d = vm->host->d;
    switch (m) {
    case HTMLOrForeign_tabIndex: {
        double n = js_to_number(vm, v);
        if (!vm->throwing) sh_set_attr_v(vm, x, "tabindex", jv_num(js_to_int32(n)));
        return;
    }
    case HTMLElement_translate: sh_set_attr_v(vm, x, "translate", sh_cstr(vm, js_truthy(vm, v) ? "yes" : "no")); return;
    case HTMLElement_hidden: se_set_hidden(vm, x, v); return;
    case HTMLElement_innerText: sh_text_put(vm, x, v, 0); return;
    case HTMLBaseElement_href: sh_set_attr_v(vm, x, "href", v); return;
    case HTMLFormElement_action: sh_set_attr_v(vm, x, "action", v); return;
    /* the checkedness and its dirty flag, the attribute left as it was */
    case HTMLInputElement_checked: form_set_checked(d, x, js_truthy(vm, v)); return;
    case HTMLInputElement_indeterminate:
        dom_set_state(d, node_handle(d, x), (uint8_t)((d->node[x].state & ~DOM_STATE_INDETERMINATE) | (js_truthy(vm, v) ? DOM_STATE_INDETERMINATE : 0)));
        return;
    case HTMLInputElement_value: se_set_value(vm, o, v); return;
    case HTMLOptionElement_value: sh_set_attr_v(vm, x, "value", v); return;
    case HTMLSelectElement_value: se_set_select(vm, x, v); return;
    case HTMLOutputElement_value: case HTMLScriptElement_text: {
        uint32_t s = js_to_string(vm, v);
        if (s) sh_text_put(vm, x, jv_str(s), m == HTMLScriptElement_text);
        return;
    }
    case HTMLScriptElement_async: sh_set_flag(vm, x, "async", v); return;
    case HTMLScriptElement_src: if (sh_set_attr_v(vm, x, "src", v)) sh_script_changed(vm, x); return;
    case HTMLScriptElement_textContent: case HTMLScriptElement_innerText:
        sh_text_put(vm, x, v == JV_UNDEF && m == HTMLScriptElement_textContent ? JV_NULL : v, 1);
        return;
    case HTMLStyleElement_disabled: script_cssom_sheet_disabled(vm, x, js_truthy(vm, v) ? 1 : 0); return;
    default: return;
    }
}

jv script_elements_call(js_vm *vm, uint32_t m, uint32_t o, uint32_t args, uint32_t argc) {
    (void)args; (void)argc;
    uint32_t x = sh_node(vm, jv_obj(o), 1);
    if (!x) return JV_HOLE;
    if (m == HTMLOrForeign_focus) script_focus(vm, x);
    else if (m == HTMLOrForeign_blur) script_blur(vm, x);
    else if (m == HTMLElement_click) sh_click_at(vm, x, 0);
    return vm->throwing ? JV_HOLE : JV_UNDEF;
}

/* ---- a form's properties: its controls by index, and by id or name, before its others (HTML 4.10.3) ---- */

static uint32_t se_controls(js_vm *vm, uint32_t o) { return jv_idx(idl_same(vm, o, AREA_elements, HTMLFormElement_elements)); }

int script_elements_own(js_vm *vm, uint32_t o, uint32_t key, uint32_t i, jv *v, uint32_t *flags) {
    uint32_t x = sh_node(vm, jv_obj(o), 0);
    if (!x) return 0;
    if (i != IDL_NAME) {
        uint32_t c = sh_list_item(vm, se_controls(vm, o), i);
        if (!c) return 0;
        *v = sh_wrap(vm, c);
        *flags = JS_SHAPE_READONLY;
        return 1;
    }
    int handled = 0;
    jv r = script_form_named(vm, x, key, &handled);
    if (!handled) return 0;
    *v = r;
    *flags = JS_SHAPE_READONLY | JS_SHAPE_HIDDEN;
    return 1;
}
void script_elements_names(js_vm *vm, uint32_t o, int enumerable, uint32_t arr) {
    (void)enumerable;
    uint32_t n = sh_list_length(vm, se_controls(vm, o));
    for (uint32_t i = 0; i < n; i++) js_array_push(vm, arr, jv_str(js_num_to_str(vm, (double)i)));
}
int script_elements_put(js_vm *vm, uint32_t o, uint32_t key, uint32_t i, jv v, int *handled) {
    (void)v;
    jv cur;
    uint32_t f;
    if (i == IDL_NAME && !script_elements_own(vm, o, key, i, &cur, &f)) return 1;
    *handled = 1;
    return 2;
}
int script_elements_delete(js_vm *vm, uint32_t o, uint32_t key, uint32_t i) {
    jv cur;
    uint32_t f;
    if (!script_elements_own(vm, o, key, i, &cur, &f)) return i == IDL_NAME ? -1 : 1;
    return i == IDL_NAME;
}
