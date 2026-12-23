/* src/script/idl.h -- the Web's interfaces as a page's scripts see them (PLAN.md Phase 12at): the table of them
   (src/script/idl/AREA.pl, from names alone) and the runtime that serves it (src/script/idl.c). Include it after
   src/script/script.h, src/js/js.h and src/script/host.h.

   TO ADD A MEMBER to an interface: one line in a facts file, one case in a unit's C.
     1. src/script/idl/AREA.pl, the interface's list:   interface('Node', [..., compareDocumentPosition]).
        Its kind, whether it can be set, its length, its place among the others, its flags are Chromium's
        (tests/chromium.idl): the generator refuses a name Chromium's interface has not. (make idl: the tables
        written again; make does it when a facts file changed)
     2. the area's unit, the case Interface_member: in script_AREA_get(vm, m, o) an attribute's value, in
        script_AREA_set(vm, m, o, v) a new value, in script_AREA_call(vm, m, o, args, argc) a method.
        o is an object of the interface (or one below it) and argc no less than the method's length: both are checked
        before the unit is asked, in Chromium's words. The value returned (JV_HOLE when it threw).
   An interface may be given in several areas: a package adds its members in a facts file and a unit of its own
   (area(NAME). first; script_NAME_get ... in its unit; the unit in the Makefile's UNITS), and touches no other's.
   A member several interfaces share is a mixin's: mixin('ChildNode', [remove]), then 'ChildNode' in each one's list;
   its case is ChildNode_remove.
   What a member's line can say more (tools/gen-idl.pl's head says all of it):
     NAME = same              its value is made once an object and kept (el.dataset)
     NAME = forwards(ATTR)    an object, whose ATTR a value written to NAME is written to (el.style: its cssText);
                              forwards(ATTR, same) the object kept as well
     NAME = field(TYPE)       no C: the object holds it (idl_set_field(vm, o, Interface_NAME, v)); field(TYPE, DEFAULT),
                              the value until it is given (field(any) null, field(any, undefined))
     NAME = reflect(TYPE)     no C: a content attribute read and written (src/script/reflect.c)
     NAME = case(CASE)        another member's case
     handlers                 every on* attribute (no C: src/script/idl.c keeps the function, script.c calls it)
     constructor              new Interface(...): the case Interface_new in script_AREA_new(vm, m, iface, args, argc,
                              newt): make the object with idl_new(vm, iface, kind); newt's prototype is given to it
                              after, so that a class may extend the interface
     static(NAME)             a function of the interface object: the case Interface_static_NAME, called with o 0
   AN EVENT needs no C at all when it is only what its dictionary gives: interface('ProgressEvent', [constructor =
     case('Event_new'), lengthComputable = field(boolean), loaded = field(double), total = field(double)]). Its fields are
     the dictionary's members (read in Web IDL's order, converted to their types, refused in Chromium's words); the host's
     own is made with sh_event_of(vm, IDL_ProgressEvent, type, flags) and idl_set_field. kept(TYPE) for a field: the
     dictionary gives it as well, but the unit's C answers it (idl_field(vm, o, IDL_KEPT(AREA_x, Interface_NAME)));
     given(NAME, TYPE): only the dictionary has it; list(TYPE): a FrozenArray; slot(TYPE): no dictionary gives it. An
     event that is more than its fields has its own constructor, which begins with script_event_new (src/script/events.c).
   TO ADD AN INTERFACE: interface('Range', [...]) in a facts file; its objects are made with idl_new(vm, IDL_Range, 0).
     Its interface object, its prototype, its constants, its tag, its place on the window follow.
   TO ADD A NATIVE that is no member (a promise's step, a listener of the host's): natives([name]) in the facts file,
     idl_native(vm, NATIVE_name, 0) makes the function, script_AREA_native(vm, id, callee, thisv, args, argc) answers.
   A VALUE KEPT on an object that no script may see: hidden([name]) and idl_set_field(vm, o, KEPT_name, v).
   AN ERROR in Chromium's words: idl_throw(vm, "parameter 1 is not of type 'Node'.") names the member that runs
     ("Failed to execute 'appendChild' on 'Node': parameter ..."); idl_throw_dom(vm, "SyntaxError", "...") the same as
     a DOMException. A value that js_to_string or js_to_number refuses is worded so without more. idl_reading(vm, "mode",
     "RequestInit") for a dictionary's member; idl_enum for an attribute whose value is one of some words.
   PROPERTIES BY INDEX OR NAME (a list's items, a form's controls): properties('HTMLCollection', last) in the facts file
     (first: before the object's other properties, as [LegacyOverrideBuiltIns] has them), and in the unit
     script_AREA_own(vm, o, key, i, v, flags)   1 when o has one: by index (i its number; key may be 0), or by name (i
                                                IDL_NAME, key its atom); *flags a property's (js.h): 0,
                                                JS_SHAPE_READONLY (a list's item), JS_SHAPE_HIDDEN (not enumerated)
     script_AREA_names(vm, o, enumerable, arr)  their names, pushed onto arr, indexes first
     script_AREA_put(vm, o, key, i, v, handled) one written: *handled 1 when it is the unit's to say (1 done, 2 refused:
                                                a list's index), else 1 returned and the property made as any object's
     script_AREA_delete(vm, o, key, i)          1 deleted (or an index beyond the last), 0 refused, -1 none there
     A list that stays as it is made needs no C: interface('FileList', [length = case('NodeList_length'), item =
     case('NodeList_item'), iterator]). properties('FileList', last, nodes).  and sh_fixed_list(vm, IDL_FileList, array).
   PAIRS WALKED (what an iterable, a maplike or a setlike has: entries, keys, values, forEach, Symbol.iterator): the item
     pairs, or pairs(values) for a setlike, in the interface's list, and one function in the unit
     script_AREA_pair(vm, o, i, k, v)           o's i-th pair as it is now, 0 when it has no more
   THEN: make, and sh tests/integ/idl.sh write. It writes what a page sees anew (tests/ambitious.idl) with the counts,
     and names each member that is not as Chromium's. node tools/bench/ask.js Interface... asks each of its members, in
     Chromium and here, what it says to a wrong receiver and to wrong arguments and what becomes of 17 values written to
     it, and prints what differs. In a merge the generated files stay one side's (.gitattributes): make writes them from
     both sides' facts; add them, and run the gate's write again.

   HOW IT WORKS. An interface's prototype is an ordinary object, made when its first instance or its interface object
   is asked for, with all its members in its shape from the start, in Chromium's order and with its flags; what is not
   made is the functions: a member's slot holds its row's number (JV_LAZY_TAG, src/js/js.h), and the engine reads and
   writes an attribute, or makes a method's function, through the row. So the engine's own rules give Web IDL's: an
   object's own property first, then a class's members, then the interfaces', whatever a script defines, deletes or
   patches; and a page that looks at none of it pays for no function. The global object's own members (its attributes,
   its methods, the interface objects) are kept the same way. */
#ifndef AMB_SCRIPT_IDL_H
#define AMB_SCRIPT_IDL_H
#include "idl/interfaces.h"

/* ---- the table (src/script/idl_table.c, generated) ---- */
/* a member: its name's number, its interface, its flags (IDL_F_*), its length, who answers it (IDL_BY_*), the unit's
   area and case, and what else its answer needs */
typedef struct idl_row { uint32_t name; uint16_t iface, flags; uint8_t len, how, area; uint16_t m; uint32_t arg1, arg2; } idl_row;
/* an interface: its name, the one above it and the last below it; its members' rows (its prototype's, its instances' own,
   its interface object's: the first and how many); its constructor's length, area and case; its tag, its unscopables;
   its iterator (a row, or 65535 Array.prototype.values); its flags (1 a namespace, 2 below Error, 4 constructed in
   Chromium, 8 by HTML's constructor of elements); the area that answers its objects' properties by index and name (256
   more: first); its fields that a dictionary gives (IDL_INITS: the first and how many) */
typedef struct idl_iface {
    uint32_t name, parent, last, first, n, ofirst, on, sfirst, sn, ctor_len, ctor_area, ctor_m, tag, unscopables, iterator, flags, properties, init, ninit;
} idl_iface;
typedef struct idl_tag { uint32_t name, iface; } idl_tag;
enum { IDL_F_ENUMERABLE = 1, IDL_F_CONFIGURABLE = 2, IDL_F_WRITABLE = 4, IDL_F_ATTRIBUTE = 8, IDL_F_SETTABLE = 16, IDL_F_METHOD = 32,
       IDL_F_CONSTANT = 64, IDL_F_REPLACEABLE = 128, IDL_F_PROMISE = 256, IDL_F_SAME = 512, IDL_F_OWN = 1024, IDL_F_STATIC = 2048,
       IDL_F_LENIENT = 4096, IDL_F_FORWARDS = 8192 };
enum { IDL_BY_CASE, IDL_BY_FIELD, IDL_BY_REFLECT, IDL_BY_ENGINE, IDL_BY_HANDLER, IDL_BY_CONSTANT, IDL_BY_INTERFACE, IDL_BY_NAMED,
       IDL_BY_PAIRS };
extern const idl_row IDL_ROWS[];
extern const uint32_t IDL_NROWS;
extern const uint16_t IDL_INITS[];
extern const idl_iface IDL_IFACES[];
extern const idl_tag IDL_HTML_TAGS[];
extern const uint32_t IDL_HTML_TAGS_N;
extern const idl_tag IDL_SVG_TAGS[];
extern const uint32_t IDL_SVG_TAGS_N;
extern const char IDL_NAMES[];
extern const uint32_t IDL_NAME_AT[];
extern const uint32_t IDL_NNAMES;
extern const uint32_t IDL_AREA_AT[];
extern const uint32_t IDL_HANDLER_AT, IDL_NKEYS;
extern const uint32_t IDL_HANDLERS[];
extern const uint32_t IDL_NHANDLERS;
/* the units by their areas' numbers */
jv idl_area_get(js_vm *vm, uint32_t area, uint32_t m, uint32_t o);
void idl_area_set(js_vm *vm, uint32_t area, uint32_t m, uint32_t o, jv v);
jv idl_area_call(js_vm *vm, uint32_t area, uint32_t m, uint32_t o, uint32_t args, uint32_t argc);
jv idl_area_new(js_vm *vm, uint32_t area, uint32_t m, uint32_t iface, uint32_t args, uint32_t argc, jv newt);
jv idl_area_native(js_vm *vm, uint32_t area, uint32_t id, jv callee, jv thisv, uint32_t args, uint32_t argc);
int idl_area_own(js_vm *vm, uint32_t area, uint32_t o, uint32_t key, uint32_t i, jv *v, uint32_t *flags);
void idl_area_names(js_vm *vm, uint32_t area, uint32_t o, int enumerable, uint32_t arr);
int idl_area_put(js_vm *vm, uint32_t area, uint32_t o, uint32_t key, uint32_t i, jv v, int *handled);
int idl_area_delete(js_vm *vm, uint32_t area, uint32_t o, uint32_t key, uint32_t i);
int idl_area_pair(js_vm *vm, uint32_t area, uint32_t o, uint32_t i, jv *k, jv *v);

/* ---- the runtime (src/script/idl.c), for the units ---- */
/* a property's key that is no index (script_AREA_own) */
#define IDL_NAME 0xFFFFFFFFu
/* the units' natives' numbers: this, the area's times 4,096, the native's */
#define IDL_NATIVES 0x20000000u
/* a host object's c slot: its kind (HK_*) in the low byte, its interface above it: idl_kind, idl_iface_of (host.h) */
/* an object of an interface made, of a kind (0: none), its instances' own attributes on it */
uint32_t idl_new(js_vm *vm, uint32_t iface, uint32_t kind);
/* an interface's prototype and its interface object, made at their first use */
uint32_t idl_proto(js_vm *vm, uint32_t iface);
uint32_t idl_ctor(js_vm *vm, uint32_t iface);
/* v's object when it is of the interface or of one below it, else 0 (nothing thrown) */
uint32_t idl_is(js_vm *vm, jv v, uint32_t iface);
/* a value kept on o under a name of the facts (a field's, a hidden one's); read: JV_HOLE when it has none */
void idl_set_field(js_vm *vm, uint32_t o, uint32_t field, jv v);
jv idl_field(js_vm *vm, uint32_t o, uint32_t field);
/* the field of a case (a member given by kept(TYPE)) */
#define IDL_KEPT(area, m) ((area) << 16 | (m))
/* a constructor's dictionary: refused unless it is an object, null or undefined (0, thrown); its members given to o's
   fields, its interfaces' from the top one down (0 when it threw) */
int idl_is_init(js_vm *vm, uint32_t iface, jv init);
int idl_init(js_vm *vm, uint32_t o, jv init);
/* a value as the type a row's field has, JV_HOLE when it threw (src/script/idl_init.c, as the two above): one a dictionary gives, or
   one written to the attribute */
jv idl_convert(js_vm *vm, uint32_t row, jv v);
/* idl_now's kind while a constructor's dictionary's member is converted (its row above it), the constructor in idl_outer */
#define IDL_READS 7u
/* a sequence argument: a frozen array of its items, each an object of the interface of that name; JV_HOLE, thrown, when it
   is none (src/script/idl_init.c, as the two above) */
jv idl_sequence(js_vm *vm, jv v, const char *of);
/* v is an object of another frame's realm, seen through the membrane (src/script/frames.c) */
int idl_foreign(js_vm *vm, jv v);
/* a member whose line says same: its value on o, made when it is not yet; given */
jv idl_same(js_vm *vm, uint32_t o, uint32_t area, uint32_t m);
void idl_set_same(js_vm *vm, uint32_t o, uint32_t area, uint32_t m, jv v);
/* an enumeration's value given to an attribute: its place among its names, or -1: thrown, or a text of no name, which leaves
   the attribute as it is (Chromium's warning on the console: type is the enumeration's) */
int idl_enum(js_vm *vm, jv v, const char *const *names, uint32_t n, const char *type);
/* an array an attribute gives, frozen as Web IDL's FrozenArray is */
jv idl_frozen(js_vm *vm, uint32_t arr);
/* a native of the facts' natives([...]): its function, x its data */
uint32_t idl_native(js_vm *vm, uint32_t id, jv x);
/* a TypeError in the words of the member that runs ("Failed to execute 'x' on 'Y': " what); the same as a DOMException;
   JV_HOLE */
jv idl_throw(js_vm *vm, const char *what);
jv idl_throw_of(js_vm *vm, uint32_t proto, const char *what);      /* an error of another kind than TypeError */
void idl_where(js_vm *vm, char *out, size_t cap);                  /* those words' beginning, "" when no member runs */
jv idl_throw_dom(js_vm *vm, const char *name, const char *what);
/* the member of a dictionary of the unit's own that is read and converted from now on, for the words of its errors ("Failed to
   ...: Failed to read the 'mode' property from 'RequestInit': "); 0, 0 when they are all read */
void idl_reading(js_vm *vm, const char *member, const char *dictionary);
/* an atom of the table's names, by its number */
uint32_t idl_atom(js_vm *vm, uint32_t name);
/* the interface of an element's name: HTML's, SVG's */
uint32_t idl_tag_iface(const idl_tag *t, uint32_t n, const char *s, size_t len);
/* the window's own members put on the global object, once the units are set up */
void idl_window(js_vm *vm);

/* ---- reflection (src/script/reflect.c): the content attribute a row names, by its type ---- */
jv script_reflect_get(js_vm *vm, uint32_t row, uint32_t o);
void script_reflect_set(js_vm *vm, uint32_t row, uint32_t o, jv v);

#endif
