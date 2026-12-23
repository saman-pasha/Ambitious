/* src/script/idl_init.c -- a constructor's dictionary (Web IDL 3.2.17): its members read in Chromium's order, converted to
   their types and kept as the new object's fields (idl.h). What a member's type is, and what it is until it is given, is
   its row's (arg1, arg2), written by tools/gen-idl.pl from the facts; the refusals are Chromium's words. */
#include <math.h>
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

/* a type's number (the generator's idl_type_no): one of these, 16 and more an interface of the table; with a name's number
   below them, an interface no area has yet (IT_OTHER), an enumeration, "Type;value;value" (IT_ENUM), interfaces, "A or B"
   (IT_UNION); a list of a type (IT_LIST); an object of an interface made of a dictionary (IT_MADE) */
enum { IT_ANY = 1, IT_BOOLEAN, IT_STRING, IT_NULLABLE, IT_DOUBLE, IT_LONG, IT_ULONG, IT_SHORT, IT_USHORT, IT_FLOAT, IT_ULONGLONG,
       IT_OBJECT, IT_PROMISE, IT_IFACE = 16 };
#define IT_OTHER 0x4000u
#define IT_ENUM 0x8000u
#define IT_LIST 0x10000u
#define IT_MADE 0x20000u
#define IT_UNION 0x40000u
/* what a member is until it is given (the generator's idl_default): null, a value the dictionary must give */
#define ID_NULL 1u
#define ID_REQUIRED 6u

static const char *ini_text(uint32_t name) { return IDL_NAMES + IDL_NAME_AT[name]; }

/* "Failed to read the 'x' property from 'YInit': " what, after the words of the constructor that runs; where: the same of
   the dictionary this one is a member of; row 0: no dictionary's member, an argument */
static jv ini_refuse(js_vm *vm, uint32_t row, const char *where, const char *what) {
    char m[600];
    if (!row) return idl_throw(vm, what);
    snprintf(m, sizeof m, "%sFailed to read the '%s' property from '%sInit': %s", where, ini_text(IDL_ROWS[row].name),
             ini_text(IDL_IFACES[IDL_ROWS[row].iface].name), what);
    return idl_throw(vm, m);
}
/* whether an interface's dictionary has a member that must be given */
static int ini_requires(uint32_t iface) {
    for (uint32_t i = iface; i; i = IDL_IFACES[i].parent)
        for (uint32_t k = 0; k < IDL_IFACES[i].ninit; k++)
            if ((IDL_ROWS[IDL_INITS[IDL_IFACES[i].init + k]].arg1 & 255) == ID_REQUIRED) return 1;
    return 0;
}
static int ini_is(js_vm *vm, uint32_t iface, jv init, const char *where) {
    if (jv_is_obj(init) || (jv_is_nullish(init) && !ini_requires(iface))) return 1;
    char m[600];
    snprintf(m, sizeof m, "%sThe provided value is not of type '%sInit'.", where, ini_text(IDL_IFACES[iface].name));
    idl_throw(vm, m);
    return 0;
}
int idl_is_init(js_vm *vm, uint32_t iface, jv init) { return ini_is(vm, iface, init, ""); }

/* ---- a value as its member's type ---- */

/* the interface of a name, 0 for none in the table */
static uint32_t ini_iface(const char *s, size_t n) {
    for (uint32_t i = 1; i < IDL_N; i++) {
        const char *q = ini_text(IDL_IFACES[i].name);
        if (strlen(q) == n && memcmp(q, s, n) == 0) return i;
    }
    return 0;
}
/* v is an object of the interface of a name: of the language's own (ArrayBuffer, Uint8Array), or one the table has */
static int ini_named(js_vm *vm, jv v, const char *s, size_t n) {
    if (!jv_is_obj(v)) return 0;
    uint32_t o = jv_idx(v), k = vm->objs[o].kind;
    if (k == JK_ARRAYBUFFER || k == JK_TYPEDARRAY) {
        uint32_t p = k == JK_ARRAYBUFFER ? vm->arraybuffer_proto : vm->ta_protos[JTA_UINT8];
        return n == (k == JK_ARRAYBUFFER ? 11u : 10u) && memcmp(s, k == JK_ARRAYBUFFER ? "ArrayBuffer" : "Uint8Array", n) == 0 && vm->objs[o].proto == p;
    }
    uint32_t i = ini_iface(s, n);
    return i && idl_is(vm, v, i);
}
static jv ini_number(js_vm *vm, uint32_t row, uint32_t t, jv v, const char *where) {
    if (jv_is_sym(v)) return ini_refuse(vm, row, where, "Cannot convert a Symbol value to a number");
    if (jv_is_big(v)) return ini_refuse(vm, row, where, "Cannot convert a BigInt value to a number");
    double d = js_to_number(vm, v);
    if (vm->throwing) return JV_HOLE;
    int finite = d - d == 0;
    if (t == IT_DOUBLE) return finite ? jv_num(d) : ini_refuse(vm, row, where, "The provided double value is non-finite.");
    if (t == IT_FLOAT) {
        float f = (float)d;
        return finite && f - f == 0 ? jv_num((double)f) : ini_refuse(vm, row, where, "The provided float value is non-finite.");
    }
    if (t == IT_ULONGLONG) {
        if (!finite) return jv_num(0);
        d = fmod(trunc(d), 18446744073709551616.0);
        uint64_t u = (uint64_t)fabs(d);
        return jv_num((double)(d < 0 ? 0 - u : u));
    }
    int32_t n = js_to_int32(d);
    return jv_num(t == IT_LONG ? (double)n : t == IT_ULONG ? (double)(uint32_t)n : t == IT_SHORT ? (double)(int16_t)n : (double)(uint16_t)n);
}
static jv ini_enum(js_vm *vm, uint32_t row, const char *of, uint32_t s, const char *where) {
    vector<char> t;
    js_str_to_utf8(vm, s, &t);
    const char *q = strchr(of, ';');
    size_t type = q ? (size_t)(q - of) : strlen(of);
    while (q) {
        const char *e = strchr(q + 1, ';');
        size_t n = e ? (size_t)(e - q - 1) : strlen(q + 1);
        if (n == len(t) && memcmp(q + 1, data(t), n) == 0) return jv_str(s);
        q = e;
    }
    char m[400];
    int n = len(t) < 200 ? (int)len(t) : 200;
    snprintf(m, sizeof m, "The provided value '%.*s' is not a valid enum value of type %.*s.", n, data(t), (int)type, of);
    return ini_refuse(vm, row, where, m);
}
static jv ini_union(js_vm *vm, uint32_t row, const char *of, jv v, const char *where) {
    for (const char *q = of; q;) {
        const char *e = strstr(q, " or ");
        if (ini_named(vm, v, q, e ? (size_t)(e - q) : strlen(q))) return v;
        q = e ? e + 4 : 0;
    }
    char m[300];
    snprintf(m, sizeof m, "The provided value is not of type '(%s)'.", of);
    return ini_refuse(vm, row, where, m);
}
static jv ini_not(js_vm *vm, uint32_t row, const char *type, const char *where) {
    char m[160];
    snprintf(m, sizeof m, "Failed to convert value to '%s'.", type);
    return ini_refuse(vm, row, where, m);
}
static int ini_read(js_vm *vm, uint32_t o, jv init, const char *where);
/* an object made of a dictionary (a motion's acceleration) */
static jv ini_made(js_vm *vm, uint32_t row, uint32_t iface, jv v, const char *where) {
    char w[600];
    snprintf(w, sizeof w, "%sFailed to read the '%s' property from '%sInit': ", where, ini_text(IDL_ROWS[row].name), ini_text(IDL_IFACES[IDL_ROWS[row].iface].name));
    if (!ini_is(vm, iface, v, w)) return JV_HOLE;
    uint32_t o = idl_new(vm, iface, 0);
    return ini_read(vm, o, v, w) ? jv_obj(o) : JV_HOLE;
}
static jv ini_one(js_vm *vm, uint32_t row, uint32_t t, jv v, const char *where) {
    if (t & IT_UNION) return ini_union(vm, row, ini_text(t & 0xFFFFu), v, where);
    if (t & IT_MADE) return ini_made(vm, row, t & 0xFFFFu, v, where);
    if (t & IT_ENUM || t == IT_STRING || t == IT_NULLABLE) {
        if (t == IT_NULLABLE && jv_is_nullish(v)) return JV_NULL;
        if (jv_is_sym(v)) return ini_refuse(vm, row, where, "Cannot convert a Symbol value to a string");
        uint32_t s = js_to_string(vm, v);
        if (!s) return JV_HOLE;
        return (t & IT_ENUM) ? ini_enum(vm, row, ini_text(t & 0x7FFFu), s, where) : jv_str(s);
    }
    if (t & IT_OTHER) return ini_named(vm, v, ini_text(t & 0x3FFFu), strlen(ini_text(t & 0x3FFFu))) ? v : ini_not(vm, row, ini_text(t & 0x3FFFu), where);
    if (t >= IT_IFACE) return idl_is(vm, v, t - IT_IFACE) || idl_foreign(vm, v) ? v : ini_not(vm, row, ini_text(IDL_IFACES[t - IT_IFACE].name), where);
    if (t == IT_BOOLEAN) return jv_bool(js_truthy(vm, v));
    if (t == IT_OBJECT) return jv_is_obj(v) ? v : ini_not(vm, row, "object", where);
    if (t == IT_PROMISE) {
        if (jv_is_obj(v) && vm->objs[jv_idx(v)].kind == JK_PROMISE) return v;
        uint32_t p = js_promise_new(vm);
        js_promise_resolve_with(vm, p, v);
        return jv_obj(p);
    }
    return t <= IT_ANY ? v : ini_number(vm, row, t, v, where);
}
/* a list: its items converted (row 0: objects of the interface where names), in a new array; frozen, as an attribute gives
   it */
static jv ini_list(js_vm *vm, uint32_t row, uint32_t t, jv v, const char *where) {
    if (!jv_is_obj(v)) return ini_refuse(vm, row, where, "The provided value cannot be converted to a sequence.");
    jv f = js_get(vm, v, JS_KEY_ITERATOR), x;
    if (vm->throwing) return JV_HOLE;
    if (jv_is_nullish(f)) return ini_refuse(vm, row, where, "The object must have a callable @@iterator property.");
    if (!js_is_callable(vm, f)) return ini_refuse(vm, row, where, "@@iterator must be a callable.");
    uint32_t a = js_array_new(vm, 0);
    jv it = js_call(vm, f, v, 0, 0);
    if (vm->throwing) return JV_HOLE;
    if (!jv_is_obj(it)) return ini_refuse(vm, row, where, "Iterator object must be an object.");
    uint32_t i = jv_idx(it), k = vm->objs[i].kind;
    if (k != JK_ITER) {
        jv next = k == JK_GENERATOR ? JV_UNDEF : js_get(vm, it, A_NEXT);
        if (vm->throwing) return JV_HOLE;
        i = js_iter_new(vm, i, k == JK_GENERATOR ? JI_GEN : JI_PROTOCOL);
        if (k != JK_GENERATOR) vm->objs[i].x = next;
        it = jv_obj(i);
    }
    while (js_iter_step(vm, jv_idx(it), &x)) {
        if (row) x = ini_one(vm, row, t, x, where);
        else if (!ini_named(vm, x, where, strlen(where))) return ini_not(vm, 0, where, "");
        if (vm->throwing) return JV_HOLE;
        js_array_push(vm, a, x);
    }
    return vm->throwing ? JV_HOLE : idl_frozen(vm, a);
}

jv idl_sequence(js_vm *vm, jv v, const char *of) { return ini_list(vm, 0, 0, v, of); }

/* ---- the dictionary ---- */

/* the members of o's interfaces, from the top one down, each one's in the table's order (Event's own are its flags:
   src/script/events.c); null for one whose type takes it */
static int ini_read(js_vm *vm, uint32_t o, jv init, const char *where) {
    uint32_t chain[16], n = 0;
    for (uint32_t i = idl_iface_of(vm->objs[o].c); i && i != IDL_Event && n < 16; i = IDL_IFACES[i].parent) chain[n++] = i;
    while (n > 0) {
        uint32_t i = chain[--n];
        for (uint32_t k = 0; k < IDL_IFACES[i].ninit; k++) {
            uint32_t row = IDL_INITS[IDL_IFACES[i].init + k], kind = IDL_ROWS[row].arg1 & 255, t = IDL_ROWS[row].arg1 >> 8;
            jv v = jv_is_obj(init) ? js_get(vm, init, idl_atom(vm, IDL_ROWS[row].name)) : JV_UNDEF;
            if (vm->throwing) return 0;
            if (v == JV_UNDEF) {
                if (kind != ID_REQUIRED) continue;
                ini_refuse(vm, row, where, "Required member is undefined.");
                return 0;
            }
            if (v != JV_NULL || kind != ID_NULL || (t & IT_MADE)) v = (t & IT_LIST) ? ini_list(vm, row, t & ~IT_LIST, v, where) : ini_one(vm, row, t, v, where);
            if (vm->throwing) return 0;
            idl_set_field(vm, o, IDL_KEPT(IDL_ROWS[row].area, IDL_ROWS[row].m), v);
        }
    }
    return 1;
}
int idl_init(js_vm *vm, uint32_t o, jv init) { return ini_read(vm, o, init, ""); }
