/* src/script/caret.c -- what is selected: the part of a text field's text that its caret or its selection takes (HTML
   4.10.20), which a script reads and sets and a user's keys move and replace; and the document's selection (Selection API
   3), which is always none here: no user of this engine selects the text of a page, and a script has no ranges yet.

   A FIELD'S is kept on its wrapper: where it begins and ends in the field's text, in UTF-16 units, and whether its caret is
   at its beginning (backward). It is at the text's beginning until something moves it, at the end of a text a script gave,
   after what a user typed. A field with one is a textarea or an input whose value is a line of text; a script sees that of
   text, search, tel, url and password alone: another's is null, and setting it an InvalidStateError.

   WHAT IS TOLD. A selection that changed is told by a selectionchange event at the field, one a script or a user's keys
   made of some characters by a select event too: in a task after the change, once however often it changed. */
#include <stdio.h>
#include <string.h>
#include <vector.pl>
#include <amb.pl>
#include "../js/js.h"
amb_interface(dom);
amb_interface(net);
amb_interface(script);
#include "../dom/dom.h"
#include "../html/forms.h"
#include "host.h"
#include "script.h"
#include "idl.h"
#include "idl/caret.h"
#include "idl/nodes.h"

int sh_utf8(js_vm *vm, jv v, vector<char> *out);

/* the events a change waits for */
#define SC_CHANGE 1u
#define SC_SELECT 2u
/* a selection: from .. to, back when the caret is at its beginning */
typedef struct sc_range { uint32_t from, to, back; } sc_range;

/* ---- a field's text and its caret ---- */

/* x has a caret; told: one a script sees */
static int sc_field(const dom_document *d, uint32_t x, int told) {
    if (sh_named(d, x, "textarea")) return 1;
    if (!sh_named(d, x, "input")) return 0;
    int t = form_input_type(d, x);
    return t == FORM_TEXT || t == FORM_SEARCH || t == FORM_TEL || t == FORM_URL || t == FORM_PASSWORD || (!told && (t == FORM_EMAIL || t == FORM_NUMBER));
}
int script_caret_has(const dom_document *d, uint32_t x) { return sc_field(d, x, 0); }
/* the text a user edits there, a string: the field's value; a number's as it was typed, which may be no number */
static uint32_t sc_text(js_vm *vm, uint32_t x) {
    jv w = sh_wrap(vm, x), v = JV_HOLE;
    if (sh_named(vm->host->d, x, "input") && form_input_type(vm->host->d, x) == FORM_NUMBER) v = idl_field(vm, jv_idx(w), KEPT_value);
    if (!jv_is_str(v)) v = script_field_value(vm, x);
    return jv_is_str(v) ? jv_idx(v) : A_EMPTY;
}
static uint32_t sc_kept(js_vm *vm, uint32_t w, uint32_t field) {
    jv v = idl_field(vm, w, field);
    return v == JV_HOLE ? 0 : (uint32_t)jv_dbl(v);
}
/* x's selection, within the n units of its text */
static sc_range sc_get(js_vm *vm, uint32_t x, uint32_t n) {
    uint32_t w = jv_idx(sh_wrap(vm, x));
    sc_range r = { sc_kept(vm, w, KEPT_caret_from), sc_kept(vm, w, KEPT_caret_to), idl_field(vm, w, KEPT_caret_back) == JV_TRUE };
    if (r.from > n) r.from = n;
    if (r.to > n) r.to = n;
    return r;
}
/* ... given, and told by the events of say when it is another (was: what it was) */
static void sc_put(js_vm *vm, uint32_t x, sc_range was, sc_range r, uint32_t say) {
    uint32_t w = jv_idx(sh_wrap(vm, x));
    if (r.from > r.to) r.from = r.to;
    idl_set_field(vm, w, KEPT_caret_from, jv_num(r.from));
    idl_set_field(vm, w, KEPT_caret_to, jv_num(r.to));
    idl_set_field(vm, w, KEPT_caret_back, jv_bool(r.back != 0));
    if ((was.from == r.from && was.to == r.to && was.back == r.back) || !vm->host->d->node[x].live || !sh_connected(vm->host->d, x)) return;
    uint32_t due = sc_kept(vm, w, KEPT_caret_due);
    if (!due) sh_task_obj(vm, 0, SH_TASK_CARET, w);
    idl_set_field(vm, w, KEPT_caret_due, jv_num(due | say));
}
/* the events of a selection that changed */
void script_caret_task(js_vm *vm, uint32_t w) {
    uint32_t x = sh_node(vm, jv_obj(w), 0), due = sc_kept(vm, w, KEPT_caret_due);
    if (vm->throwing) { vm->throwing = 0; vm->exception = JV_UNDEF; }
    idl_set_field(vm, w, KEPT_caret_due, jv_num(0));
    if (!x) return;
    if (due & SC_CHANGE) sh_fire(vm, x, "selectionchange", EV_BUBBLES);
    if ((due & SC_SELECT) && vm->host->d->node[x].live) sh_fire(vm, x, "select", EV_BUBBLES);
}
/* x's text now s: its own value, as typed or set (elements.c's) */
static void sc_set_text(js_vm *vm, uint32_t x, uint32_t s) { idl_set_field(vm, jv_idx(sh_wrap(vm, x)), KEPT_value, jv_str(s)); }

/* a script gave x another value, or its form its default: the caret at its end */
void script_caret_given(js_vm *vm, uint32_t x) {
    uint32_t n = vm->strs[sc_text(vm, x)].len;
    sc_range was = sc_get(vm, x, 0xFFFFFFFFu), r = { n, n, 0 };
    sc_put(vm, x, was, r, SC_CHANGE);
}

/* ---- the user's keys ---- */

/* how many units of x's text are not selected */
uint32_t script_caret_rest(js_vm *vm, uint32_t x) {
    uint32_t n = vm->strs[sc_text(vm, x)].len;
    sc_range r = sc_get(vm, x, n);
    return n - (r.to - r.from);
}
/* the units from .. to of x's text s given way to those of put, the caret after them */
static void sc_edit(js_vm *vm, uint32_t x, uint32_t s, sc_range was, uint32_t from, uint32_t to, uint32_t put) {
    uint32_t n = vm->strs[s].len, head = js_str_sub(vm, s, 0, from), tail = js_str_sub(vm, s, to, n), m = from + vm->strs[put].len;
    sc_range r = { m, m, 0 };
    sc_set_text(vm, x, js_str_concat(vm, js_str_concat(vm, head, put), tail));
    sc_put(vm, x, was, r, SC_CHANGE);
}
/* the n bytes of t typed in x: in the place of what is selected */
void script_caret_type(js_vm *vm, uint32_t x, const char *t, size_t n) {
    uint32_t s = sc_text(vm, x);
    sc_range r = sc_get(vm, x, vm->strs[s].len);
    sc_edit(vm, x, s, r, r.from, r.to, js_str_utf8(vm, t, n));
}
/* the place of the character before the unit i of s (way -1), or after the one there (1): a surrogate pair is one */
static uint32_t sc_step(js_vm *vm, uint32_t s, uint32_t i, int way) {
    uint32_t n = vm->strs[s].len;
    if (way < 0) {
        if (!i) return 0;
        i--;
        return i && (js_str_at(vm, s, i) & 0xFC00) == 0xDC00 && (js_str_at(vm, s, i - 1) & 0xFC00) == 0xD800 ? i - 1 : i;
    }
    if (i >= n) return n;
    i++;
    return i < n && (js_str_at(vm, s, i) & 0xFC00) == 0xDC00 && (js_str_at(vm, s, i - 1) & 0xFC00) == 0xD800 ? i + 1 : i;
}
/* Backspace (way -1) or Delete (1) in x: what is selected gone, or the character on that side of the caret; 0: there was none */
int script_caret_delete(js_vm *vm, uint32_t x, int way) {
    uint32_t s = sc_text(vm, x);
    sc_range r = sc_get(vm, x, vm->strs[s].len);
    uint32_t from = r.from, to = r.to;
    if (from == to && way < 0) from = sc_step(vm, s, from, -1);
    else if (from == to) to = sc_step(vm, s, to, 1);
    if (from == to) return 0;
    sc_edit(vm, x, s, r, from, to, A_EMPTY);
    return 1;
}
/* the caret of x moved by a key (an arrow to the side, Home, End), what was selected left, or with Shift taken along: 0 for
   another key */
int script_caret_move(js_vm *vm, uint32_t x, const char *key, int shift) {
    int way = strcmp(key, "ArrowLeft") == 0 || strcmp(key, "Home") == 0 ? -1 : strcmp(key, "ArrowRight") == 0 || strcmp(key, "End") == 0 ? 1 : 0;
    if (!way) return 0;
    uint32_t s = sc_text(vm, x), n = vm->strs[s].len;
    sc_range was = sc_get(vm, x, n), r = was;
    uint32_t still = was.back ? was.to : was.from, at = was.back ? was.from : was.to;
    if (key[0] == 'A') {
        /* an arrow from a selection goes to its end on that side */
        if (!shift && was.from != was.to) at = way < 0 ? was.from : was.to;
        else at = sc_step(vm, s, at, way);
    } else if (way < 0) while (at && js_str_at(vm, s, at - 1) != '\n') at--;
    else while (at < n && js_str_at(vm, s, at) != '\n') at++;
    if (!shift) still = at;
    r.from = at < still ? at : still;
    r.to = at < still ? still : at;
    r.back = at < still;
    sc_put(vm, x, was, r, shift ? SC_CHANGE | SC_SELECT : SC_CHANGE);
    return 1;
}
/* all of x's text selected (Control+A, Tab's coming to an input), or its caret at the end (a press in it) */
void script_caret_all(js_vm *vm, uint32_t x) {
    uint32_t n = vm->strs[sc_text(vm, x)].len;
    sc_range was = sc_get(vm, x, n), r = { 0, n, 0 };
    sc_put(vm, x, was, r, SC_CHANGE | SC_SELECT);
}
void script_caret_end(js_vm *vm, uint32_t x) {
    uint32_t n = vm->strs[sc_text(vm, x)].len;
    sc_range was = sc_get(vm, x, n), r = { n, n, 0 };
    sc_put(vm, x, was, r, SC_CHANGE);
}

/* ---- the document's ---- */

static jv sc_selection(js_vm *vm) {
    uint32_t w = jv_idx(sh_wrap(vm, 1));
    jv s = idl_field(vm, w, KEPT_selection);
    if (jv_is_obj(s)) return s;
    s = jv_obj(idl_new(vm, IDL_Selection, 0));
    idl_set_field(vm, w, KEPT_selection, s);
    return s;
}
static jv sc_selection_call(js_vm *vm, uint32_t m, uint32_t args, uint32_t argc) {
    char what[80];
    switch (m) {
    case Document_getSelection: return sc_selection(vm);
    case Selection_toString: return jv_str(A_EMPTY);
    case Selection_containsNode:
        if (!sh_node(vm, js_arg(vm, args, argc, 0), 0)) return vm->throwing ? JV_HOLE : idl_throw(vm, "parameter 1 is not of type 'Node'.");
        return JV_FALSE;
    case Selection_collapseToEnd: case Selection_collapseToStart: return idl_throw_dom(vm, "InvalidStateError", "there is no selection.");
    case Selection_getRangeAt: {
        uint32_t i = (uint32_t)js_to_int32(js_to_number(vm, js_arg(vm, args, argc, 0)));
        if (vm->throwing) return JV_HOLE;
        snprintf(what, sizeof what, "%u is not a valid index.", i);
        return idl_throw_dom(vm, "IndexSizeError", what);
    }
    default: return JV_UNDEF;
    }
}

/* ---- the members (src/script/idl/caret.pl) ---- */

/* x's type has no selection a script sets: the error, 0 */
static int sc_told(js_vm *vm, uint32_t x) {
    const dom_document *d = vm->host->d;
    if (sc_field(d, x, 1)) return 1;
    vector<char> t;
    append_range(t, "The input element's type ('", 27);
    uint32_t a = sh_attr_z(d, x, "type");
    if (a && d->attr[a].value.len) {
        const char *s = text_ptr(d, d->attr[a].value);
        for (uint32_t i = 0; i < d->attr[a].value.len; i++) push(t, s[i] >= 'A' && s[i] <= 'Z' ? (char)(s[i] + 32) : s[i]);
    }
    append_range(t, "') does not support selection.", 31);
    idl_throw_dom(vm, "InvalidStateError", data(t));
    return 0;
}
jv script_caret_get(js_vm *vm, uint32_t m, uint32_t o) {
    uint32_t x = sh_node(vm, jv_obj(o), 1);
    if (!x) return JV_HOLE;
    if (!sc_field(vm->host->d, x, 1)) return JV_NULL;
    sc_range r = sc_get(vm, x, vm->strs[sc_text(vm, x)].len);
    return m == TextField_selectionStart ? jv_num(r.from) : m == TextField_selectionEnd ? jv_num(r.to) : sh_cstr(vm, r.back ? "backward" : "forward");
}
/* a place (unsigned long; null 0) and a direction a script gives: 0 when a conversion threw */
static int sc_place(js_vm *vm, jv v, uint32_t *out) {
    *out = v == JV_NULL ? 0 : (uint32_t)js_to_int32(js_to_number(vm, v));
    return !vm->throwing;
}
static int sc_way(js_vm *vm, jv v, uint32_t *back) {
    vector<char> t;
    *back = 0;
    if (v == JV_NULL || v == JV_UNDEF) return 1;
    if (!sh_utf8(vm, v, &t)) return 0;
    *back = len(t) == 8 && memcmp(data(t), "backward", 8) == 0;
    return 1;
}
/* the selection from .. to, in this direction, within x's text */
static void sc_select(js_vm *vm, uint32_t x, uint32_t from, uint32_t to, uint32_t back) {
    uint32_t n = vm->strs[sc_text(vm, x)].len;
    sc_range was = sc_get(vm, x, n), r = { from < n ? from : n, to < n ? to : n, back };
    sc_put(vm, x, was, r, SC_CHANGE | SC_SELECT);
}
void script_caret_set(js_vm *vm, uint32_t m, uint32_t o, jv v) {
    uint32_t x = sh_node(vm, jv_obj(o), 1), to = 0;
    if (!x || (m == TextField_selectionDirection ? !sc_way(vm, v, &to) : !sc_place(vm, v, &to)) || !sc_told(vm, x)) return;
    sc_range r = sc_get(vm, x, vm->strs[sc_text(vm, x)].len);
    if (m == TextField_selectionStart) sc_select(vm, x, to, r.to > to ? r.to : to, r.back);
    else if (m == TextField_selectionEnd) sc_select(vm, x, r.from, to, r.back);
    else sc_select(vm, x, r.from, r.to, to);
}
/* setRangeText(replacement, from, to, mode) (HTML 4.10.20): the caret kept where it stands in the rest of the text, or as
   the mode says */
static jv sc_set_range(js_vm *vm, uint32_t x, uint32_t args, uint32_t argc) {
    static const char *const modes[] = { "select", "start", "end", "preserve" };
    uint32_t put = js_to_string(vm, js_arg(vm, args, argc, 0)), from = 0, to = 0, mode = 3;
    if (!put) return JV_HOLE;
    if (argc == 2) return idl_throw(vm, "Overload resolution failed.");
    if (argc > 2 && (!sc_place(vm, js_arg(vm, args, argc, 1), &from) || !sc_place(vm, js_arg(vm, args, argc, 2), &to))) return JV_HOLE;
    if (argc > 3 && js_arg(vm, args, argc, 3) != JV_UNDEF) {
        vector<char> t;
        if (!sh_utf8(vm, js_arg(vm, args, argc, 3), &t)) return JV_HOLE;
        for (mode = 0; mode < 4; mode++) if (strlen(modes[mode]) == len(t) && memcmp(modes[mode], data(t), len(t)) == 0) break;
        if (mode == 4) {
            vector<char> e;
            append_range(e, "The provided value '", 20);
            append_range(e, data(t), len(t));
            append_range(e, "' is not a valid enum value of type SelectionMode.", 51);
            return idl_throw(vm, data(e));
        }
    }
    if (!sc_told(vm, x)) return JV_HOLE;
    uint32_t s = sc_text(vm, x), n = vm->strs[s].len;
    sc_range was = sc_get(vm, x, n), r = was;
    if (argc < 3) { from = was.from; to = was.to; }
    if (from > to) {
        char e[160];
        snprintf(e, sizeof e, "The provided start value (%u) is larger than the provided end value (%u).", from, to);
        return idl_throw_dom(vm, "IndexSizeError", e);
    }
    if (from > n) from = n;
    if (to > n) to = n;
    /* the new end by the units given, before their lines' ends are made this field's (as HTML has it, and Chromium) */
    uint32_t end = from + vm->strs[put].len, more = end - to;
    sc_edit(vm, x, s, was, from, to, script_field_lines(vm, x, put));
    r.back = 0;
    if (mode < 3) { r.from = mode == 2 ? end : from; r.to = mode == 1 ? from : end; }
    else {
        r.from = was.from > to ? was.from + more : was.from > from ? from : was.from;
        r.to = was.to > to ? was.to + more : was.to > from ? end : was.to;
    }
    sc_put(vm, x, was, r, SC_CHANGE | SC_SELECT);
    return JV_UNDEF;
}
jv script_caret_call(js_vm *vm, uint32_t m, uint32_t o, uint32_t args, uint32_t argc) {
    if (m != TextField_select && m != TextField_setRangeText && m != TextField_setSelectionRange) return sc_selection_call(vm, m, args, argc);
    uint32_t x = sh_node(vm, jv_obj(o), 1), from, to, back;
    if (!x) return JV_HOLE;
    if (m == TextField_setRangeText) return sc_set_range(vm, x, args, argc);
    if (m == TextField_select) {
        if (sc_field(vm->host->d, x, 0)) sc_select(vm, x, 0, 0xFFFFFFFFu, 0);
        script_focus(vm, x);
        return vm->throwing ? JV_HOLE : JV_UNDEF;
    }
    if (!sc_place(vm, js_arg(vm, args, argc, 0), &from) || !sc_place(vm, js_arg(vm, args, argc, 1), &to) || !sc_way(vm, js_arg(vm, args, argc, 2), &back)) return JV_HOLE;
    if (!sc_told(vm, x)) return JV_HOLE;
    sc_select(vm, x, from, to, back);
    return JV_UNDEF;
}
