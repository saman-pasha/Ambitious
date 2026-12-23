/* src/script/idl.c -- the interfaces' runtime: the table of src/script/idl_table.c served to the engine (src/js/js.h's
   js_host_*). idl.h says how a member is added and how it works; this file has, in order: names and private keys; the
   prototypes, the interface objects and the window's own members made, their functions unmade (JV_LAZY_TAG); a member
   read, written and called, with Web IDL's checks (the receiver, the arguments' number) in Chromium's words;
   constructors; the values the units keep on their objects; pairs walked; and the objects with indexed or named
   properties, each kind's asked of its unit.

   The wrapper of each write and call: a user's click whose point is yet to be found has the document copied before its
   first change (script_click_keep); while a MutationObserver observes, a custom element is defined or a shadow tree is
   there, the changes before the call and its own are made records and reactions (script_after_call). */
#include <stdio.h>
#include <string.h>
#include <vector.pl>
#include <amb.pl>
amb_interface(dom);
amb_interface(net);
amb_interface(script);
#include "../js/js.h"
#include "host.h"
#include "script.h"
#include "idl.h"

/* ---- names and keys ---- */

/* the state made, before the page's global is (js_host_global_proto) */
static void idl_start(js_vm *vm) {
    struct js_host *h = vm->host;
    if (len(h->idl_protos)) return;
    resize(h->idl_protos, (size_t)IDL_N, 0u);
    resize(h->idl_ctors, (size_t)IDL_N, 0u);
    resize(h->idl_names, (size_t)IDL_NNAMES, 0u);
    /* a private symbol for each value a unit may keep, in the order of the areas' cases */
    h->idl_keys = JS_SYM_KEY | (uint32_t)len(vm->syms);
    js_sym y = { 0, JS_SYM_PRIVATE };
    resize(vm->syms, len(vm->syms) + IDL_NKEYS, y);
}

uint32_t idl_atom(js_vm *vm, uint32_t name) {
    uint32_t a = vm->host->idl_names[name];
    if (a) return a;
    const char *s = IDL_NAMES + IDL_NAME_AT[name];
    if (strcmp(s, "@@toPrimitive") == 0) a = JS_SYM_KEY | JSYM_TO_PRIMITIVE;
    else a = js_atom_ascii(vm, s);
    vm->host->idl_names[name] = a;
    return a;
}
static const char *idl_text(uint32_t name) { return IDL_NAMES + IDL_NAME_AT[name]; }

/* the private key of a unit's value: its area's block, its case in it */
static uint32_t idl_key(js_vm *vm, uint32_t area, uint32_t m) { return vm->host->idl_keys + IDL_AREA_AT[area] + m; }
static uint32_t idl_field_key(js_vm *vm, uint32_t f) { return idl_key(vm, f >> 16, f & 65535u); }
uint32_t idl_handler_key(js_vm *vm, uint32_t type) {
    struct js_host *h = vm->host;
    /* the last asked: a dispatch asks once a node of its path, the page's events few types */
    if (h->idl_type == type) return h->idl_type_key;
    if (!len(h->idl_types)) for (uint32_t k = 0; k <= IDL_NHANDLERS; k++) push(h->idl_types, k ? idl_atom(vm, IDL_HANDLERS[k]) : 0);
    uint32_t key = 0;
    for (uint32_t k = 1; k <= IDL_NHANDLERS && !key; k++) if (h->idl_types[k] == type) key = h->idl_keys + IDL_HANDLER_AT + k;
    h->idl_type = type;
    h->idl_type_key = key;
    return key;
}

/* o's value under a private key: JV_HOLE for none */
static jv idl_slot(js_vm *vm, uint32_t o, uint32_t key) {
    uint32_t e = js_shape_find(vm, vm->objs[o].shape, key);
    return e ? vm->slots[vm->objs[o].slots + vm->shapes[e].slot] : JV_HOLE;
}
void idl_set_field(js_vm *vm, uint32_t o, uint32_t field, jv v) { js_define(vm, o, idl_field_key(vm, field), v, JS_SHAPE_HIDDEN); }
jv idl_field(js_vm *vm, uint32_t o, uint32_t field) { return idl_slot(vm, o, idl_field_key(vm, field)); }
void idl_set_same(js_vm *vm, uint32_t o, uint32_t area, uint32_t m, jv v) { js_define(vm, o, idl_key(vm, area, m), v, JS_SHAPE_HIDDEN); }
jv idl_same(js_vm *vm, uint32_t o, uint32_t area, uint32_t m) {
    uint32_t key = idl_key(vm, area, m);
    jv v = idl_slot(vm, o, key);
    if (v != JV_HOLE) return v;
    v = idl_area_get(vm, area, m, o);
    if (!vm->throwing) js_define(vm, o, key, v, JS_SHAPE_HIDDEN);
    return v;
}

jv idl_frozen(js_vm *vm, uint32_t arr) {
    vm->objs[arr].flags = (uint16_t)((vm->objs[arr].flags & ~(uint32_t)JO_EXTENSIBLE) | JO_FROZEN | JO_SEALED | JO_LENGTH_RO);
    return jv_obj(arr);
}

/* ---- functions, prototypes, interface objects ---- */

static uint32_t idl_shape_flags(uint32_t f) {
    return ((f & IDL_F_ENUMERABLE) ? 0 : JS_SHAPE_HIDDEN) | ((f & IDL_F_CONFIGURABLE) ? 0 : JS_SHAPE_FIXED) |
           ((f & IDL_F_ATTRIBUTE) ? JS_SHAPE_ACCESSOR : (f & IDL_F_WRITABLE) ? 0 : JS_SHAPE_READONLY);
}
/* a member's function: a method, an attribute's getter or setter ("get x", "set x") */
static uint32_t idl_function(js_vm *vm, uint32_t row, uint32_t kind) {
    uint32_t name = idl_atom(vm, IDL_ROWS[row].name), n = IDL_ROWS[row].len;
    if (js_key_is_sym(name)) name = js_str_ascii(vm, "[Symbol.toPrimitive]");
    if (kind != JHT_CALL) {
        name = js_atom(vm, js_str_concat(vm, js_str_ascii(vm, kind == JHT_GET ? "get " : "set "), name));
        n = kind == JHT_SET;
    }
    return js_native_new(vm, js_table_id(row, kind), name, n);
}
/* a function of Array.prototype's, as it is */
static jv idl_engine(js_vm *vm, uint32_t row) {
    jv v = JV_UNDEF;
    uint32_t f = 0;
    js_get_own(vm, vm->array_proto, idl_atom(vm, IDL_ROWS[row].arg1), &v, &f);
    return v;
}
/* a member as its object's slot first holds it: a constant, the engine's function, else its row, unmade */
static jv idl_unmade(js_vm *vm, uint32_t row) {
    if (IDL_ROWS[row].how == IDL_BY_CONSTANT) return jv_num((double)IDL_ROWS[row].arg1);
    if (IDL_ROWS[row].how == IDL_BY_ENGINE) return idl_engine(vm, row);
    return jv_lazy(row);
}
static void idl_push_rows(js_vm *vm, vector<js_prop> *ps, uint32_t first, uint32_t n) {
    for (uint32_t r = first; r < first + n; r++) {
        js_prop p = { idl_atom(vm, IDL_ROWS[r].name), idl_shape_flags(IDL_ROWS[r].flags), idl_unmade(vm, r) };
        push(*ps, p);
    }
}
static uint32_t idl_window_names(js_vm *vm);
/* the names a with statement does not see (Element's, Document's): an object without a prototype */
static jv idl_unscopables(js_vm *vm, const char *names) {
    uint32_t o = js_obj_new(vm, JK_PLAIN, 0);
    while (*names) {
        char w[64];
        size_t n = 0;
        while (*names && *names != ',') { if (n + 1 < sizeof w) w[n++] = *names; names++; }
        while (*names == ',') names++;
        w[n] = 0;
        js_define(vm, o, js_atom_ascii(vm, w), JV_TRUE, 0);
    }
    return jv_obj(o);
}

uint32_t idl_proto(js_vm *vm, uint32_t i) {
    struct js_host *h = vm->host;
    if (h->idl_protos[i]) return h->idl_protos[i];
    idl_iface f = IDL_IFACES[i];
    uint32_t up = i == IDL_Window ? idl_window_names(vm) : f.parent ? idl_proto(vm, f.parent) : (f.flags & 2) ? vm->error_proto : vm->object_proto;
    uint32_t p = js_obj_new(vm, JK_PLAIN, up);
    h->idl_protos[i] = p;
    vector<js_prop> ps;
    idl_push_rows(vm, &ps, f.first, f.n);
    js_prop c = { A_CONSTRUCTOR, JS_SHAPE_HIDDEN, jv_lazy(0x80000000u | i) };
    push(ps, c);
    if (f.tag) {
        js_prop t = { JS_SYM_KEY | JSYM_TO_STRING_TAG, JS_SHAPE_HIDDEN | JS_SHAPE_READONLY, jv_str(idl_atom(vm, f.tag)) };
        push(ps, t);
    }
    if (f.unscopables) {
        js_prop u = { JS_SYM_KEY | JSYM_UNSCOPABLES, JS_SHAPE_HIDDEN | JS_SHAPE_READONLY, idl_unscopables(vm, idl_text(f.unscopables)) };
        push(ps, u);
    }
    if (f.iterator) {
        /* the same function as the member's it is */
        js_prop s = { JS_KEY_ITERATOR, JS_SHAPE_HIDDEN, JV_UNDEF };
        uint32_t fl;
        if (f.iterator == 65535) js_get_own(vm, vm->array_proto, js_atom_ascii(vm, "values"), &s.v, &fl);
        else {
            s.v = jv_obj(idl_function(vm, f.iterator, JHT_CALL));
            for (size_t q = 0; q < len(ps); q++) if (ps[q].v == jv_lazy(f.iterator)) ps[q].v = s.v;
        }
        push(ps, s);
    }
    js_define_all(vm, p, data(ps), (uint32_t)len(ps));
    return p;
}

uint32_t idl_ctor(js_vm *vm, uint32_t i) {
    struct js_host *h = vm->host;
    if (h->idl_ctors[i]) return h->idl_ctors[i];
    idl_iface f = IDL_IFACES[i];
    uint32_t c;
    vector<js_prop> ps;
    if (f.flags & 1) {
        /* a namespace: an object of functions */
        c = js_obj_new(vm, JK_PLAIN, vm->object_proto);
        h->idl_ctors[i] = c;
        idl_push_rows(vm, &ps, f.sfirst, f.sn);
        js_prop t = { JS_SYM_KEY | JSYM_TO_STRING_TAG, JS_SHAPE_HIDDEN | JS_SHAPE_READONLY, jv_str(idl_atom(vm, f.name)) };
        push(ps, t);
    } else {
        uint32_t up = f.parent ? idl_ctor(vm, f.parent) : 0;
        c = js_native_new(vm, js_table_id(i, JHT_NEW), idl_atom(vm, f.name), f.ctor_len);
        h->idl_ctors[i] = c;
        if (up) js_set_proto(vm, c, up);
        js_prop p = { A_PROTOTYPE, JS_SHAPE_PROTO, jv_obj(idl_proto(vm, i)) };
        push(ps, p);
        idl_push_rows(vm, &ps, f.sfirst, f.sn);
    }
    js_define_all(vm, c, data(ps), (uint32_t)len(ps));
    return c;
}

/* Image, Audio, Option: a constructor beside its interface's, their prototype one */
static uint32_t idl_named_ctor(js_vm *vm, uint32_t row) {
    uint32_t c = js_native_new(vm, js_table_id(row, JHT_NAMED), idl_atom(vm, IDL_ROWS[row].name), IDL_ROWS[row].len);
    js_define(vm, c, A_PROTOTYPE, jv_obj(idl_proto(vm, IDL_ROWS[row].arg1)), JS_SHAPE_PROTO);
    return c;
}

/* an accessor's pair of functions; an instance's own (isTrusted, document.location) one for them all */
static jv idl_accessor(js_vm *vm, uint32_t row) {
    struct js_host *h = vm->host;
    for (size_t k = 0; k < len(h->idl_pairs); k++) {
        uint32_t a = h->idl_pairs[k];
        if (vm->objs[a].b == row) return jv_obj(a);
    }
    uint32_t g = idl_function(vm, row, JHT_GET), s = (IDL_ROWS[row].flags & (IDL_F_SETTABLE | IDL_F_REPLACEABLE)) ? idl_function(vm, row, JHT_SET) : 0;
    uint32_t acc = js_obj_new(vm, JK_ACCESSOR, 0);
    vm->objs[acc].x = jv_obj(g);
    vm->objs[acc].a = s;
    if (IDL_ROWS[row].flags & IDL_F_OWN) {
        vm->objs[acc].b = row;
        push(h->idl_pairs, acc);
    }
    return jv_obj(acc);
}

jv js_host_make(js_vm *vm, uint32_t o, uint32_t e) {
    uint32_t slot = vm->shapes[e].slot, row = jv_idx(vm->slots[vm->objs[o].slots + slot]);
    jv v;
    if (row & 0x80000000u) v = jv_obj(idl_ctor(vm, row & 0x7FFFFFFFu));
    else if (IDL_ROWS[row].how == IDL_BY_INTERFACE) v = jv_obj(idl_ctor(vm, IDL_ROWS[row].arg1));
    else if (IDL_ROWS[row].how == IDL_BY_NAMED) v = jv_obj(idl_named_ctor(vm, row));
    else if (IDL_ROWS[row].flags & IDL_F_ATTRIBUTE) v = idl_accessor(vm, row);
    else v = jv_obj(idl_function(vm, row, JHT_CALL));
    vm->slots[vm->objs[o].slots + slot] = v;
    return v;
}

/* ---- the window ---- */

/* the object of the window's named properties (its frames, the elements with an id: WindowProperties), between
   Window.prototype and EventTarget.prototype */
static uint32_t idl_window_names(js_vm *vm) {
    uint32_t o = js_obj_new(vm, JK_HOST, idl_proto(vm, IDL_EventTarget));
    vm->objs[o].c = HK_WINDOW_NAMES;
    vm->objs[o].flags |= JO_EXOTIC;
    js_define(vm, o, JS_SYM_KEY | JSYM_TO_STRING_TAG, jv_str(js_str_ascii(vm, "WindowProperties")), JS_SHAPE_HIDDEN | JS_SHAPE_READONLY);
    return o;
}
uint32_t js_host_global_proto(js_vm *vm) {
    idl_start(vm);
    return idl_proto(vm, IDL_Window);
}
/* the window's members put on the global: the interfaces first, then its attributes and methods */
void idl_window(js_vm *vm) {
    uint32_t first = IDL_IFACES[IDL_Window].ofirst, n = IDL_IFACES[IDL_Window].on;
    vector<js_prop> ps;
    idl_push_rows(vm, &ps, first, n);
    js_define_all(vm, vm->global, data(ps), (uint32_t)len(ps));
}

/* ---- objects ---- */

uint32_t idl_new(js_vm *vm, uint32_t iface, uint32_t kind) {
    uint32_t o = js_obj_new(vm, JK_HOST, idl_proto(vm, iface));
    vm->objs[o].c = kind | iface << 8;
    uint32_t pr = IDL_IFACES[iface].properties;
    if (pr) vm->objs[o].flags |= (pr & 256) ? JO_EXOTIC | JO_NAMES_FIRST : JO_EXOTIC;
    uint32_t n = IDL_IFACES[iface].on;
    for (uint32_t r = IDL_IFACES[iface].ofirst; n > 0; n--, r++)
        js_define(vm, o, idl_atom(vm, IDL_ROWS[r].name), idl_unmade(vm, r), idl_shape_flags(IDL_ROWS[r].flags));
    return o;
}
/* an object's interface: the window's is the global's; 0 for a script's own object */
static uint32_t idl_brand(js_vm *vm, uint32_t o) {
    if (vm->objs[o].kind == JK_HOST) return idl_iface_of(vm->objs[o].c);
    return o == vm->global ? IDL_Window : 0;
}
uint32_t idl_is(js_vm *vm, jv v, uint32_t iface) {
    if (!jv_is_obj(v)) return 0;
    uint32_t b = idl_brand(vm, jv_idx(v));
    return b >= iface && b <= IDL_IFACES[iface].last ? jv_idx(v) : 0;
}

/* ---- errors ---- */

/* idl_now while an object's unit takes a property by its name; while a dictionary of a unit's own is read (idl_reading) */
#define IDL_PUTS 0xFFFFFFFFu
#define IDL_READING 0xFFFFFFFEu
/* ... and while a member of a constructor's dictionary is converted: this for a row's kind, the constructor in idl_outer */
#define IDL_READS 7u

/* what the member that runs is, as Chromium's messages begin: "Failed to execute 'x' on 'Y': " */
static void idl_where(js_vm *vm, char *out, size_t cap) {
    struct js_host *h = vm->host;
    uint32_t id = h->idl_now, k = id & 7, r = (id & ~JS_HOST_TABLE) >> 3;
    out[0] = 0;
    if (!id) return;
    if (id == IDL_READING || (id != IDL_PUTS && k == IDL_READS)) {
        /* the member that reads the dictionary (itself no dictionary's), then what it reads of it */
        h->idl_now = (h->idl_outer & 7) <= JHT_NAMED ? h->idl_outer : 0;
        idl_where(vm, out, cap);
        h->idl_now = id;
        size_t n = strlen(out);
        if (id == IDL_READING) snprintf(out + n, cap - n, "Failed to read the '%s' property from '%s': ", h->idl_member, h->idl_dictionary);
        else snprintf(out + n, cap - n, "Failed to read the '%s' property from '%sInit': ", idl_text(IDL_ROWS[r].name), idl_text(IDL_IFACES[IDL_ROWS[r].iface].name));
        return;
    }
    if (id == IDL_PUTS) {
        /* a property by its name written on an object of its unit's (js_host_put) */
        vector<char> t;
        js_str_to_utf8(vm, h->idl_put_key, &t);
        snprintf(out, cap, "Failed to set a named property '%.*s' on '%s': ", (int)len(t) < 80 ? (int)len(t) : 80, data(t), idl_text(IDL_IFACES[h->idl_put_iface].name));
        return;
    }
    if (k == JHT_NEW) { snprintf(out, cap, "Failed to construct '%s': ", idl_text(IDL_IFACES[r].name)); return; }
    const char *m = idl_text(IDL_ROWS[r].name), *i = idl_text(IDL_IFACES[IDL_ROWS[r].iface].name);
    if (k == JHT_NAMED) snprintf(out, cap, "Failed to construct '%s': ", m);
    else if (k == JHT_GET) snprintf(out, cap, "Failed to read the '%s' property from '%s': ", m, i);
    else if (k == JHT_SET) snprintf(out, cap, "Failed to set the '%s' property on '%s': ", m, i);
    else snprintf(out, cap, "Failed to execute '%s' on '%s': ", m, i);
}
void idl_reading(js_vm *vm, const char *member, const char *dictionary) {
    struct js_host *h = vm->host;
    if (h->idl_now != IDL_READING) h->idl_outer = h->idl_now;
    h->idl_now = member ? IDL_READING : h->idl_outer;
    if (!member) return;
    snprintf(h->idl_member, sizeof h->idl_member, "%s", member);
    snprintf(h->idl_dictionary, sizeof h->idl_dictionary, "%s", dictionary);
}
/* the member that runs converts a value itself when no frame came after its own call: V8's words then follow its own, as
   Chromium's bindings put them (a script's toString() that throws the same is left as it is) */
int js_host_unconverted(js_vm *vm, const char *what) {
    struct js_host *h = vm->host;
    if (!h->idl_now || h->idl_frames != vm->nframes) return 0;
    idl_throw(vm, what);
    return 1;
}
jv idl_throw(js_vm *vm, const char *what) {
    char w[300];
    idl_where(vm, w, sizeof w);
    vector<char> t;
    append_range(t, w, strlen(w));
    append_range(t, what, strlen(what));
    return js_throw(vm, jv_obj(js_error_new(vm, vm->type_error_proto, js_str_utf8(vm, data(t), len(t)))));
}
jv idl_throw_dom(js_vm *vm, const char *name, const char *what) {
    char w[300];
    idl_where(vm, w, sizeof w);
    vector<char> t;
    append_range(t, w, strlen(w));
    append_range(t, what, strlen(what));
    push(t, 0);
    return sh_dom_error(vm, name, data(t));
}
/* a receiver of another interface: the bare words, but where they reject a promise; nothing where Web IDL is lenient */
static jv idl_illegal(js_vm *vm, uint32_t row) {
    if (IDL_ROWS[row].flags & IDL_F_LENIENT) return JV_UNDEF;
    return (IDL_ROWS[row].flags & IDL_F_PROMISE) ? idl_throw(vm, "Illegal invocation") : js_throw_msg(vm, vm->type_error_proto, "Illegal invocation");
}
static jv idl_few(js_vm *vm, uint32_t need, uint32_t got) {
    char m[80];
    snprintf(m, sizeof m, "%u argument%s required, but only %u present.", (unsigned)need, need == 1 ? "" : "s", (unsigned)got);
    return idl_throw(vm, m);
}
/* a member that returns a promise throws nothing: what it threw rejects the promise */
static jv idl_rejected(js_vm *vm) {
    jv e = vm->exception;
    vm->throwing = 0;
    vm->exception = JV_UNDEF;
    uint32_t p = js_promise_new(vm);
    js_promise_settle(vm, p, 1, e);
    return jv_obj(p);
}

/* ---- a constructor's dictionary ---- */

int idl_is_init(js_vm *vm, uint32_t iface, jv init) {
    if (jv_is_nullish(init) || jv_is_obj(init)) return 1;
    char m[160];
    snprintf(m, sizeof m, "The provided value is not of type '%sInit'.", idl_text(IDL_IFACES[iface].name));
    idl_throw(vm, m);
    return 0;
}
/* a value as its field's type, a dictionary's member or one written to an attribute (the generator's numbers: 1 any,
   2 boolean, 3 string, 4 a string or null, 5 double, 6 long, 7 unsigned long, 8 short, 9 unsigned short, 10 float,
   11 unrestricted double, 16 and more an interface) */
static jv idl_convert(js_vm *vm, uint32_t row, jv v) {
    uint32_t t = IDL_ROWS[row].arg1 >> 8;
    if (t <= 1) return v;
    if (t == 2) return jv_bool(js_truthy(vm, v));
    if (t == 3 || t == 4) {
        if (t == 4 && jv_is_nullish(v)) return JV_NULL;
        uint32_t s = js_to_string(vm, v);
        return s ? jv_str(s) : JV_HOLE;
    }
    if (t >= 16) {
        if (idl_is(vm, v, t - 16) || (v == JV_NULL && (IDL_ROWS[row].arg1 & 255) == 1)) return v;
        char m[120];
        snprintf(m, sizeof m, "Failed to convert value to '%s'.", idl_text(IDL_IFACES[t - 16].name));
        return idl_throw(vm, m);
    }
    double d = js_to_number(vm, v);
    if (vm->throwing) return JV_HOLE;
    if (t == 11) return jv_num(d);
    if (t == 5 || t == 10) {
        if (d != d || d - d != 0) return idl_throw(vm, t == 5 ? "The provided double value is non-finite." : "The provided float value is non-finite.");
        return jv_num(t == 5 ? d : (double)(float)d);
    }
    int32_t n = js_to_int32(d);
    return jv_num(t == 6 ? (double)n : t == 7 ? (double)(uint32_t)n : t == 8 ? (double)(int16_t)n : (double)(uint16_t)n);
}
int idl_init(js_vm *vm, uint32_t o, jv init) {
    struct js_host *h = vm->host;
    uint32_t chain[16], n = 0, was = h->idl_now, outer = h->idl_outer;
    h->idl_outer = was;
    /* Event's own members are its flags (sh_event_init) */
    for (uint32_t i = idl_iface_of(vm->objs[o].c); i && i != IDL_Event && n < 16; i = IDL_IFACES[i].parent) chain[n++] = i;
    while (n > 0) {
        uint32_t i = chain[--n];
        for (uint32_t k = 0; k < IDL_IFACES[i].ninit; k++) {
            uint32_t row = IDL_INITS[IDL_IFACES[i].init + k];
            jv v = jv_is_obj(init) ? js_get(vm, init, idl_atom(vm, IDL_ROWS[row].name)) : JV_UNDEF;
            if (vm->throwing) { h->idl_outer = outer; return 0; }
            if (v == JV_UNDEF && (IDL_ROWS[row].arg1 & 255) != 6) continue;
            h->idl_now = js_table_id(row, IDL_READS);
            v = v == JV_UNDEF ? idl_throw(vm, "Required member is undefined.") : idl_convert(vm, row, v);
            h->idl_now = was;
            if (vm->throwing) { h->idl_outer = outer; return 0; }
            js_define(vm, o, idl_key(vm, IDL_ROWS[row].area, IDL_ROWS[row].m), v, JS_SHAPE_HIDDEN);
        }
    }
    h->idl_outer = outer;
    return 1;
}
/* an enumeration's value: its place among its names; a text of no name is passed over, with the console's warning */
int idl_enum(js_vm *vm, jv v, const char *const *names, uint32_t n, const char *type) {
    uint32_t s = js_to_string(vm, v);
    vector<char> t, m;
    if (vm->throwing) return -1;
    js_str_to_utf8(vm, s, &t);
    for (uint32_t i = 0; i < n; i++) if (strlen(names[i]) == len(t) && memcmp(names[i], data(t), len(t)) == 0) return (int)i;
    append_range(m, "The provided value '", 20);
    append_range(m, data(t), len(t));
    append_range(m, "' is not a valid enum value of type ", 36);
    append_range(m, type, strlen(type));
    push(m, '.');
    js_console(vm, 2, js_str_utf8(vm, data(m), len(m)));
    return -1;
}

/* ---- an attribute read and written ---- */

/* a receiver from another frame's realm (the membrane's proxy, src/script/frames.c): asked there, by the name */
static int idl_foreign(js_vm *vm, jv v) {
    return jv_is_obj(v) && vm->objs[jv_idx(v)].kind == JK_PROXY && vm->host->mhandler && vm->objs[jv_idx(v)].b == vm->host->mhandler;
}
/* the receiver when it is of the member's interface, else 0; none (a plain call's) is the window */
static uint32_t idl_this(js_vm *vm, uint32_t iface, jv v) {
    uint32_t o = jv_is_obj(v) ? jv_idx(v) : v == JV_UNDEF || v == JV_NULL || v == JV_HOLE ? vm->global : 0;
    if (!o) return 0;
    uint32_t b = idl_brand(vm, o);
    return b >= iface && b <= IDL_IFACES[iface].last ? o : 0;
}
static jv idl_default(js_vm *vm, uint32_t row) {
    uint32_t k = IDL_ROWS[row].arg1 & 255, a = IDL_ROWS[row].arg2;
    return k == 0 ? JV_UNDEF : k == 1 || k == 6 ? JV_NULL : k == 2 ? JV_FALSE : k == 3 ? JV_TRUE : k == 4 ? jv_num((double)a) : jv_str(idl_atom(vm, a));
}
/* the object that keeps a handler attribute's function: the body's onload, onresize ... are the window's */
static uint32_t idl_handler_of(js_vm *vm, uint32_t row, uint32_t o) {
    uint32_t i = IDL_ROWS[row].iface;
    return i == IDL_HTMLBodyElement || i == IDL_HTMLFrameSetElement ? vm->global : o;
}
static jv idl_read(js_vm *vm, uint32_t row, uint32_t o) {
    uint32_t how = IDL_ROWS[row].how, area = IDL_ROWS[row].area, m = IDL_ROWS[row].m;
    if (how == IDL_BY_CASE) {
        return (IDL_ROWS[row].flags & IDL_F_SAME) ? idl_same(vm, o, area, m) : idl_area_get(vm, area, m, o);
    }
    if (how == IDL_BY_FIELD) {
        jv v = idl_slot(vm, o, idl_key(vm, area, m));
        return v != JV_HOLE ? v : idl_default(vm, row);
    }
    if (how == IDL_BY_HANDLER) return script_handler_get(vm, idl_handler_of(vm, row, o), idl_atom(vm, IDL_ROWS[row].arg1), vm->host->idl_keys + IDL_HANDLER_AT + m);
    return script_reflect_get(vm, row, o);
}
jv js_host_read(js_vm *vm, uint32_t row, jv recv) {
    uint32_t o = idl_this(vm, IDL_ROWS[row].iface, recv);
    if (!o && idl_foreign(vm, recv)) return js_get(vm, recv, idl_atom(vm, IDL_ROWS[row].name));
    struct js_host *h = vm->host;
    uint32_t was = h->idl_now;
    h->idl_now = js_table_id(row, JHT_GET);
    jv v = o ? idl_read(vm, row, o) : idl_illegal(vm, row);
    if (vm->throwing && (IDL_ROWS[row].flags & IDL_F_PROMISE)) v = idl_rejected(vm);
    h->idl_now = was;
    return vm->throwing ? JV_HOLE : v;
}
uint32_t js_host_field(js_vm *vm, uint32_t row) {
    if (IDL_ROWS[row].how == IDL_BY_FIELD || (IDL_ROWS[row].how == IDL_BY_CASE && (IDL_ROWS[row].flags & IDL_F_SAME)))
        return idl_key(vm, IDL_ROWS[row].area, IDL_ROWS[row].m);
    return 0;
}

/* before a member changes the page, and after: 1 when the change is watched */
static int idl_before(js_vm *vm) {
    struct js_host *h = vm->host;
    if (h->pt_armed) script_click_keep(vm);
    if (!h->mreg_live && !len(h->cdefs) && !h->sl_on) return 0;
    if (h->mreg_live) script_observe_flush(vm);
    return 1;
}
int js_host_write(js_vm *vm, uint32_t row, jv recv, jv v) {
    uint32_t f = IDL_ROWS[row].flags, how = IDL_ROWS[row].how;
    if (!(f & (IDL_F_SETTABLE | IDL_F_REPLACEABLE))) return 2;
    uint32_t o = idl_this(vm, IDL_ROWS[row].iface, recv);
    if (!o && idl_foreign(vm, recv)) return js_set(vm, recv, idl_atom(vm, IDL_ROWS[row].name), v);
    if (!o) { idl_illegal(vm, row); return !vm->throwing; }
    if (f & IDL_F_REPLACEABLE) { js_redefine(vm, o, idl_atom(vm, IDL_ROWS[row].name), v, 0); return 1; }
    struct js_host *h = vm->host;
    uint32_t was = h->idl_now, frames = h->idl_frames;
    h->idl_now = js_table_id(row, JHT_SET);
    h->idl_frames = vm->nframes;
    if (f & IDL_F_FORWARDS) {
        /* [PutForwards]: the object it gives is asked for as a script would, the value written to its attribute */
        jv q = js_get(vm, jv_obj(o), idl_atom(vm, IDL_ROWS[row].name));
        if (!vm->throwing && !jv_is_obj(q)) idl_throw(vm, "The attribute value is not an object");
        if (!vm->throwing) js_set(vm, q, idl_atom(vm, IDL_ROWS[row].arg1), v);
        h->idl_now = was;
        h->idl_frames = frames;
        return !vm->throwing;
    }
    int watched = idl_before(vm);
    if (how == IDL_BY_CASE) idl_area_set(vm, IDL_ROWS[row].area, IDL_ROWS[row].m, o, v);
    else if (how == IDL_BY_FIELD) {
        jv t = idl_convert(vm, row, v);
        if (!vm->throwing) js_define(vm, o, idl_key(vm, IDL_ROWS[row].area, IDL_ROWS[row].m), t, JS_SHAPE_HIDDEN);
    } else if (how == IDL_BY_HANDLER)
        script_handler_set(vm, idl_handler_of(vm, row, o), idl_atom(vm, IDL_ROWS[row].arg1), h->idl_keys + IDL_HANDLER_AT + IDL_ROWS[row].m, jv_is_obj(v) ? v : JV_NULL);
    else script_reflect_set(vm, row, o, v);
    if (watched) script_after_call(vm);
    h->idl_now = was;
    h->idl_frames = frames;
    return !vm->throwing;
}

/* ---- pairs walked (Web IDL's iterable, maplike and setlike) ---- */

/* the native next of an iterator over pairs: its interface's number in the function's x */
#define IDL_NEXT (IDL_NATIVES | 1u)
/* what an iterator gives (a row's m); forEach makes none */
enum { WALK_PAIRS, WALK_KEYS, WALK_VALUES, WALK_EACH };

/* the prototype of an interface's iterators: next, a tag, above it the language's %IteratorPrototype% */
static uint32_t idl_walk_proto(js_vm *vm, uint32_t iface) {
    struct js_host *h = vm->host;
    for (size_t i = 0; i + 1 < len(h->idl_walks); i += 2) if (h->idl_walks[i] == iface) return h->idl_walks[i + 1];
    uint32_t p = js_obj_new(vm, JK_PLAIN, vm->iterator_proto);
    push(h->idl_walks, iface);
    push(h->idl_walks, p);
    char t[80];
    snprintf(t, sizeof t, "%s Iterator", idl_text(IDL_IFACES[iface].name));
    uint32_t name = js_atom_ascii(vm, "next"), f = js_native_new(vm, IDL_NEXT, name, 0);
    vm->objs[f].x = jv_num((double)iface);
    js_define(vm, p, name, jv_obj(f), 0);
    js_define(vm, p, JS_SYM_KEY | JSYM_TO_STRING_TAG, jv_str(js_str_ascii(vm, t)), JS_SHAPE_HIDDEN | JS_SHAPE_READONLY);
    return p;
}
/* entries(), keys(), values(): an iterator, its object in its x, its place in its b, and in its a what it gives, the unit
   and the interface; forEach(f, this): f(value, key, o) each. A pair is asked of the unit by its place as it is come to,
   so that what the list becomes meanwhile is seen */
static jv idl_walk(js_vm *vm, uint32_t row, uint32_t o, uint32_t args, uint32_t argc) {
    uint32_t what = IDL_ROWS[row].m, area = IDL_ROWS[row].area, iface = IDL_ROWS[row].iface;
    if (what != WALK_EACH) {
        uint32_t w = js_obj_new(vm, JK_HOST, idl_walk_proto(vm, iface));
        vm->objs[w].a = what | area << 2 | iface << 10;
        vm->objs[w].b = 0;
        vm->objs[w].c = HK_WALK;
        vm->objs[w].x = jv_obj(o);
        return jv_obj(w);
    }
    jv f = js_arg(vm, args, argc, 0), self = js_arg(vm, args, argc, 1), k = JV_UNDEF, v = JV_UNDEF;
    if (!js_is_callable(vm, f)) return idl_throw(vm, "parameter 1 is not of type 'Function'.");
    for (uint32_t i = 0; idl_area_pair(vm, area, o, i, &k, &v); i++) {
        jv as[3] = { v, k, jv_obj(o) };
        js_call(vm, f, self, as, 3);
        if (vm->throwing) return JV_HOLE;
    }
    return vm->throwing ? JV_HOLE : JV_UNDEF;
}
static jv idl_next(js_vm *vm, jv callee, jv thisv) {
    uint32_t w = jv_is_obj(thisv) ? jv_idx(thisv) : 0, iface = (uint32_t)jv_dbl(vm->objs[jv_idx(callee)].x);
    if (!w || vm->objs[w].kind != JK_HOST || vm->objs[w].c != HK_WALK || vm->objs[w].a >> 10 != iface) return js_throw_msg(vm, vm->type_error_proto, "Illegal invocation");
    uint32_t a = vm->objs[w].a, i = vm->objs[w].b, what = a & 3;
    jv k = JV_UNDEF, v = JV_UNDEF, r = JV_UNDEF;
    int more = idl_area_pair(vm, (a >> 2) & 255, jv_idx(vm->objs[w].x), i, &k, &v);
    if (vm->throwing) return JV_HOLE;
    if (more) vm->objs[w].b = i + 1;
    if (more && what == WALK_PAIRS) {
        uint32_t p = js_array_new(vm, 0);
        js_array_push(vm, p, k);
        js_array_push(vm, p, v);
        r = jv_obj(p);
    } else if (more) r = what == WALK_KEYS ? k : v;
    uint32_t s = js_obj_new(vm, JK_PLAIN, vm->object_proto);
    js_define(vm, s, A_DONE, jv_bool(!more), 0);
    js_define(vm, s, A_VALUE, r, 0);
    return jv_obj(s);
}

/* ---- a function of the table called ---- */

static jv idl_method(js_vm *vm, uint32_t row, jv thisv, uint32_t args, uint32_t argc) {
    uint32_t f = IDL_ROWS[row].flags, o = (f & IDL_F_STATIC) ? 0 : idl_this(vm, IDL_ROWS[row].iface, thisv);
    int foreign = !o && !(f & IDL_F_STATIC);
    if (foreign && !idl_foreign(vm, thisv)) return idl_illegal(vm, row);
    if (!foreign && argc < IDL_ROWS[row].len) return idl_few(vm, IDL_ROWS[row].len, argc);
    if (!foreign && IDL_ROWS[row].how == IDL_BY_PAIRS) return idl_walk(vm, row, o, args, argc);
    if (!foreign) return idl_area_call(vm, IDL_ROWS[row].area, IDL_ROWS[row].m, o, args, argc);
    /* another realm's object: its own method of the name */
    vm->host->idl_now = 0;
    jv fn = js_get(vm, thisv, idl_atom(vm, IDL_ROWS[row].name));
    if (vm->throwing) return JV_HOLE;
    vector<jv> as;
    for (uint32_t i = 0; i < argc; i++) push(as, js_arg(vm, args, argc, i));
    return js_call(vm, fn, thisv, data(as), argc);
}
/* what a constructor made, of new.target's prototype: a class that extends the interface, or that Reflect.construct names */
static jv idl_made(js_vm *vm, jv v, jv callee, jv newt) {
    if (vm->throwing || !jv_is_obj(v) || newt == callee || !jv_is_obj(newt)) return v;
    jv p = js_get(vm, newt, A_PROTOTYPE);
    if (vm->throwing) return JV_HOLE;
    uint32_t to = jv_is_obj(p) ? jv_idx(p) : vm->object_proto;
    if (vm->objs[jv_idx(v)].proto != to) js_set_proto(vm, jv_idx(v), to);
    return v;
}
/* new of an interface object (newt: new.target), or a call of it: what has no constructor in Chromium says so either way */
static jv idl_construct(js_vm *vm, uint32_t i, jv callee, uint32_t args, uint32_t argc, jv newt) {
    idl_iface f = IDL_IFACES[i];
    if (newt == JV_UNDEF && !(f.flags & (4 | 8))) return js_throw_msg(vm, vm->type_error_proto, "Illegal constructor");
    if (newt == JV_UNDEF) return idl_throw(vm, "Please use the 'new' operator, this DOM object constructor cannot be called as a function.");
    if (!f.ctor_m) return idl_throw(vm, "Illegal constructor");
    if (argc < f.ctor_len) return idl_few(vm, f.ctor_len, argc);
    jv v = idl_area_new(vm, f.ctor_area, f.ctor_m, i, args, argc, newt);
    return (f.flags & 8) ? v : idl_made(vm, v, callee, newt);      /* HTML's constructor of elements gives its own */
}
static jv idl_call(js_vm *vm, uint32_t id, jv callee, jv thisv, uint32_t args, uint32_t argc, jv newt) {
    uint32_t n = (id & ~JS_HOST_TABLE) >> 3, k = id & 7;
    if (k == JHT_GET) return js_host_read(vm, n, thisv);
    if (k == JHT_SET) { js_host_write(vm, n, thisv, js_arg(vm, args, argc, 0)); return vm->throwing ? JV_HOLE : JV_UNDEF; }
    struct js_host *h = vm->host;
    uint32_t was = h->idl_now, frames = h->idl_frames;
    h->idl_now = id;
    h->idl_frames = vm->nframes;
    int watched = idl_before(vm);
    jv v;
    if (k == JHT_CALL) v = idl_method(vm, n, thisv, args, argc);
    else if (k == JHT_NEW) v = idl_construct(vm, n, callee, args, argc, newt);
    else if (newt == JV_UNDEF) v = idl_throw(vm, "Please use the 'new' operator, this DOM object constructor cannot be called as a function.");
    else v = idl_made(vm, idl_area_new(vm, IDL_ROWS[n].area, IDL_ROWS[n].m, IDL_ROWS[n].arg1, args, argc, newt), callee, newt);
    if (watched) script_after_call(vm);
    if (vm->throwing && k == JHT_CALL && (IDL_ROWS[n].flags & IDL_F_PROMISE)) v = idl_rejected(vm);
    h->idl_now = was;
    h->idl_frames = frames;
    return vm->throwing ? JV_HOLE : v;
}
uint32_t idl_native(js_vm *vm, uint32_t id, jv x) {
    uint32_t f = js_native_new(vm, id, A_EMPTY, 0);
    vm->objs[f].x = x;
    return f;
}
jv js_host_call(js_vm *vm, uint32_t id, jv callee, jv thisv, uint32_t args, uint32_t argc, jv newt, int *handled) {
    *handled = 1;
    if (id & JS_HOST_TABLE) return idl_call(vm, id, callee, thisv, args, argc, newt);
    if (id == IDL_NEXT) return idl_next(vm, callee, thisv);
    struct js_host *h = vm->host;
    if (!h || !(id & IDL_NATIVES)) { *handled = 0; return JV_UNDEF; }
    /* a unit's native: its area's number above its twelve bits */
    uint32_t was = h->idl_now;
    h->idl_now = 0;
    int watched = idl_before(vm);
    jv v = idl_area_native(vm, (id & ~IDL_NATIVES) >> 12, id, callee, thisv, args, argc);
    if (watched) script_after_call(vm);
    h->idl_now = was;
    return v;
}

jv idl_handler(js_vm *vm, uint32_t o, uint32_t key) { return idl_slot(vm, o, key); }
int idl_window_handler(const char *name, size_t n) {
    idl_iface f = IDL_IFACES[IDL_HTMLBodyElement];
    for (uint32_t r = f.first; r < f.first + f.n; r++) {
        const char *s = idl_text(IDL_ROWS[r].name);
        if (IDL_ROWS[r].how == IDL_BY_HANDLER && strlen(s) == n && memcmp(s, name, n) == 0) return 1;
    }
    return 0;
}

/* ---- objects with properties by index or name (the facts' properties) ---- */

static uint32_t idl_index(js_vm *vm, uint32_t key) {
    uint32_t i = 0;
    return js_atom_index(vm, key, &i) ? i : IDL_NAME;
}
/* the unit that answers o's: its area, 256 more when they come first */
static uint32_t idl_properties(js_vm *vm, uint32_t o) {
    uint32_t c = vm->objs[o].c;
    return IDL_IFACES[idl_kind(c) == HK_WINDOW_NAMES ? IDL_Window : idl_iface_of(c)].properties;
}
/* a name of o's that another property hides: its own, or its prototypes' */
static int idl_hidden(js_vm *vm, uint32_t o, uint32_t key) {
    uint32_t f = 0;
    int live = 0;
    if (js_shape_entry(vm, o, key, &f, &live) && live) return 1;
    return vm->objs[o].proto && js_has(vm, vm->objs[o].proto, key);
}
int js_host_own(js_vm *vm, uint32_t o, uint32_t key, jv *v, uint32_t *flags) {
    if (js_key_is_sym(key)) return 0;
    uint32_t i = idl_index(vm, key), p = idl_properties(vm, o);
    if (i == IDL_NAME && !(p & 256) && idl_hidden(vm, o, key)) return 0;
    return idl_area_own(vm, p & 255, o, key, i, v, flags);
}
int js_host_put(js_vm *vm, uint32_t o, uint32_t key, jv v, int *handled) {
    *handled = 0;
    if (js_key_is_sym(key)) return 1;
    uint32_t i = idl_index(vm, key), p = idl_properties(vm, o);
    if (i == IDL_NAME && !(p & 256) && idl_hidden(vm, o, key)) return 1;
    struct js_host *h = vm->host;
    uint32_t was = h->idl_now, frames = h->idl_frames, wk = h->idl_put_key, wi = h->idl_put_iface;
    h->idl_now = IDL_PUTS;
    h->idl_frames = vm->nframes;
    h->idl_put_key = key;
    h->idl_put_iface = idl_iface_of(vm->objs[o].c);
    int watched = idl_before(vm);
    int r = idl_area_put(vm, p & 255, o, key, i, v, handled);
    if (watched) script_after_call(vm);
    h->idl_now = was;
    h->idl_frames = frames;
    h->idl_put_key = wk;
    h->idl_put_iface = wi;
    return vm->throwing ? 0 : r;
}
int js_host_delete(js_vm *vm, uint32_t o, uint32_t key) {
    if (js_key_is_sym(key)) return -1;
    uint32_t i = idl_index(vm, key), p = idl_properties(vm, o);
    if (i == IDL_NAME && !(p & 256) && idl_hidden(vm, o, key)) return -1;
    int watched = idl_before(vm);
    int r = idl_area_delete(vm, p & 255, o, key, i);
    if (watched) script_after_call(vm);
    return r;
}
/* a list's item by a number (the engine asks it of one whose properties come last: key 0) */
int js_host_item(js_vm *vm, uint32_t o, uint32_t i, jv *v) {
    uint32_t f = 0;
    return idl_area_own(vm, idl_properties(vm, o) & 255, o, 0, i, v, &f);
}
/* the unit asked once for the indexes, which come first; its names, kept, come after the object's own */
void js_host_names(js_vm *vm, uint32_t o, int enumerable_only, int named, uint32_t arr) {
    struct js_host *h = vm->host;
    uint32_t p = idl_properties(vm, o), f = 0;
    if (named) {
        for (size_t i = 0; i < len(h->idl_left); i++) {
            uint32_t a = h->idl_left[i];
            int live = 0;
            if (!js_shape_entry(vm, o, a, &f, &live) || !live) js_array_push(vm, arr, jv_str(a));
        }
        clear(h->idl_left);
        return;
    }
    uint32_t all = js_array_new(vm, 0), i = 0, n = 0;
    clear(h->idl_left);
    idl_area_names(vm, p & 255, o, enumerable_only, all);
    /* the indexed ones, from 0 on, first, where the interface has them (Array.prototype.values is its iterator then);
       the names, also one that reads as a number (a Storage's), in their order at the end */
    int indexed = IDL_IFACES[idl_iface_of(vm->objs[o].c)].iterator == 65535;
    for (uint32_t k = 0; k < vm->objs[all].b; k++) {
        jv s = js_array_get(vm, all, k);
        uint32_t a = js_atom(vm, jv_idx(s));
        if (indexed && n == k && js_atom_index(vm, a, &i) && i == k) { js_array_push(vm, arr, s); n++; }
        else push(h->idl_left, a);
    }
}
/* one of an object's indexed or named properties that the unit refused, in strict code: Chromium's words */
int js_host_refused(js_vm *vm, uint32_t o, uint32_t key, int del) {
    jv v;
    uint32_t f, i = js_key_is_sym(key) ? IDL_NAME : idl_index(vm, key);
    if (js_key_is_sym(key) || (i == IDL_NAME && !js_host_own(vm, o, key, &v, &f))) return 0;
    char m[400];
    const char *of = idl_text(IDL_IFACES[idl_iface_of(vm->objs[o].c)].name);
    vector<char> t;
    js_str_to_utf8(vm, key, &t);
    int n = (int)len(t) < 160 ? (int)len(t) : 160;
    if (i != IDL_NAME && del) snprintf(m, sizeof m, "Failed to delete an indexed property [%u] from '%s': Index property deleter is not supported.", (unsigned)i, of);
    else if (i != IDL_NAME) snprintf(m, sizeof m, "Failed to set an indexed property [%u] on '%s': Indexed property setter is not supported.", (unsigned)i, of);
    else if (del) snprintf(m, sizeof m, "Failed to delete a named property '%.*s' from '%s': Named property deleter is not supported.", n, data(t), of);
    else snprintf(m, sizeof m, "Failed to set a named property '%.*s' on '%s': Named property setter is not supported.", n, data(t), of);
    js_throw(vm, jv_obj(js_error_new(vm, vm->type_error_proto, js_str_utf8(vm, m, strlen(m)))));
    return 1;
}
/* Chromium's objects with such properties, and its window, take no freezing, no sealing */
int js_host_prevent(js_vm *vm, uint32_t o, int how) {
    if (!(vm->objs[o].flags & JO_EXOTIC) && o != vm->global) return 1;
    js_throw_msg(vm, vm->type_error_proto, how == 1 ? "Cannot freeze" : how == 2 ? "Cannot seal" : "Cannot prevent extensions");
    return 0;
}

/* ---- the elements' interfaces ---- */

uint32_t idl_tag_iface(const idl_tag *t, uint32_t n, const char *s, size_t sn) {
    uint32_t a = 0, b = n;
    while (a < b) {
        uint32_t m = (a + b) / 2;
        const char *q = IDL_NAMES + IDL_NAME_AT[t[m].name];
        size_t qn = strlen(q);
        int c = memcmp(q, s, qn < sn ? qn : sn);
        if (c == 0 && qn == sn) return t[m].iface;
        if (c < 0 || (c == 0 && qn < sn)) a = m + 1;
        else b = m;
    }
    return 0;
}
