/* src/script/exception.c -- DOMException and QuotaExceededError (Web IDL 2.8.1, 4.3) as Chromium's bindings make them:
   error objects of the engine's (JK_ERROR: the console's line and an uncaught one's take them for what they are) with an interface of the table in their c slot, as a host object has it. Their name and message are the interface's
   attributes; their own properties are none, but the stack of one the browser made (sh_dom_error: a refusal of a member, a
   signal's reason), as V8 gives it. */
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
#include "idl/exceptions.h"

/* the names that have a code, by it (Web IDL 2.8.1) */
static const char *const ex_names[26] = {
    "", "IndexSizeError", "", "HierarchyRequestError", "WrongDocumentError", "InvalidCharacterError", "", "NoModificationAllowedError",
    "NotFoundError", "NotSupportedError", "InUseAttributeError", "InvalidStateError", "SyntaxError", "InvalidModificationError",
    "NamespaceError", "InvalidAccessError", "", "TypeMismatchError", "SecurityError", "NetworkError", "AbortError", "URLMismatchError",
    "QuotaExceededError", "TimeoutError", "InvalidNodeTypeError", "DataCloneError" };

static uint32_t ex_new(js_vm *vm, uint32_t iface, jv name, jv message) {
    uint32_t o = js_obj_new(vm, JK_ERROR, idl_proto(vm, iface));
    vm->objs[o].c = iface << 8;
    vm->objs[o].a = jv_idx(message);      /* the message its stack begins with (js_error_make) */
    vm->objs[o].x = JV_UNDEF;
    idl_set_field(vm, o, KEPT_ex_name, name);
    idl_set_field(vm, o, KEPT_ex_message, message);
    return o;
}
<<<<<<< HEAD
/* one of the browser's: a QuotaExceededError is an interface of its own */
uint32_t script_dom_exception(js_vm *vm, const char *name, const char *msg, size_t mn) {
=======
/* one of the browser's, with the calls running and the accessor every error reads them by (js_error_make): a
   QuotaExceededError is an interface of its own */
uint32_t script_dom_exception(js_vm *vm, const char *name, const char *msg) {
>>>>>>> main
    uint32_t iface = strcmp(name, "QuotaExceededError") == 0 ? IDL_QuotaExceededError : IDL_DOMException;
    jv n = sh_cstr(vm, name), m = jv_str(js_str_utf8(vm, msg, mn));
    uint32_t o = ex_new(vm, iface, n, m);
    if (vm->stack_acc) {
        js_define(vm, o, A_STACK, jv_obj(vm->stack_acc), JS_SHAPE_HIDDEN | JS_SHAPE_ACCESSOR);
        js_stack_capture(vm, o, JV_UNDEF);
    }
    return o;
}
jv sh_dom_error(js_vm *vm, const char *name, const char *msg) {
    if (vm->throwing) return JV_HOLE;
    return js_throw(vm, jv_obj(script_dom_exception(vm, name, msg, strlen(msg))));
}
/* another realm's exception e, as one of this realm's */
jv script_exception_copy(js_vm *vm, js_vm *from, uint32_t e) {
    vector<char> n, m;
    jv nv = idl_field(from, e, KEPT_ex_name), mv = idl_field(from, e, KEPT_ex_message);
    if (jv_is_str(nv)) js_str_to_utf8(from, jv_idx(nv), &n);
    if (jv_is_str(mv)) js_str_to_utf8(from, jv_idx(mv), &m);
    push(n, 0);
    return jv_obj(script_dom_exception(vm, data(n), len(m) ? data(m) : "", len(m)));
}

/* ---- the members (src/script/idl/exceptions.pl) ---- */

jv script_exceptions_get(js_vm *vm, uint32_t m, uint32_t o) {
    jv name = idl_field(vm, o, KEPT_ex_name);
    if (m == DOMException_name) return name;
    if (m == DOMException_message) return idl_field(vm, o, KEPT_ex_message);
    vector<char> n;
    if (jv_is_str(name)) js_str_to_utf8(vm, jv_idx(name), &n);
    for (int k = 1; k < 26; k++) if (ex_names[k][0] && strlen(ex_names[k]) == len(n) && memcmp(ex_names[k], data(n), len(n)) == 0) return jv_num(k);
    return jv_num(0);
}

/* a QuotaExceededError's options: its quota and what was asked for, each a finite double; 0 when one is refused */
static int ex_options(js_vm *vm, uint32_t o, jv opt) {
    static const uint32_t fields[] = { QuotaExceededError_quota, QuotaExceededError_requested };
    static const char *const names[] = { "quota", "requested" };
    if (jv_is_nullish(opt)) return 1;
    if (!jv_is_obj(opt)) { idl_throw(vm, "The provided value is not of type 'QuotaExceededErrorOptions'."); return 0; }
    for (int k = 0; k < 2; k++) {
        jv v = js_get(vm, opt, js_atom_ascii(vm, names[k]));
        if (vm->throwing) return 0;
        if (v == JV_UNDEF) continue;
        double d = js_to_number(vm, v);
        if (vm->throwing) return 0;
        if (d - d != 0) {
            idl_throw(vm, k ? "Failed to read the 'requested' property from 'QuotaExceededErrorOptions': The provided double value is non-finite."
                            : "Failed to read the 'quota' property from 'QuotaExceededErrorOptions': The provided double value is non-finite.");
            return 0;
        }
        idl_set_field(vm, o, fields[k], jv_num(d));
    }
    return 1;
}
jv script_exceptions_new(js_vm *vm, uint32_t m, uint32_t iface, uint32_t args, uint32_t argc, jv newt) {
    (void)newt;
    jv a0 = js_arg(vm, args, argc, 0), a1 = js_arg(vm, args, argc, 1), name = JV_UNDEF;
    uint32_t msg = a0 == JV_UNDEF ? A_EMPTY : sh_to_string(vm, a0);
    if (!msg) return JV_HOLE;
    if (m == QuotaExceededError_new) name = sh_cstr(vm, "QuotaExceededError");
    else if (a1 == JV_UNDEF) name = sh_cstr(vm, "Error");
    else {
        uint32_t n = sh_to_string(vm, a1);
        if (!n) return JV_HOLE;
        name = jv_str(n);
    }
    uint32_t o = ex_new(vm, iface, name, jv_str(msg));
    if (m == QuotaExceededError_new && !ex_options(vm, o, a1)) return JV_HOLE;
    return jv_obj(o);
}
