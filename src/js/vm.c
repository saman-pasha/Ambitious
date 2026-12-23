/* src/js/vm.c -- the engine's heart: strings and atoms, shapes and objects, properties
   (an array's and an arguments object's elements among them, each with its attributes),
   conversions, errors in V8's words, and the interpreter (src/js/js.h says what each is).

   What it does not do is docs/limitations.md's JavaScript row: among it, a sloppy
   function's arguments object is not mapped to its parameters, and an assignment to a
   let or const before its declaration is no ReferenceError. */
#include <stdlib.h>
#include <math.h>
#include <sys/resource.h>
#include "js.h"

/* js_run's helpers for what is rare, not static on purpose: a static function called from one place the compiler puts into its
   caller, and there each instruction of the interpreter pays for the registers it takes (10% with these two) */
uint32_t js_stand_in(js_vm *vm, uint32_t at, uint32_t argc, jv *newt);
void js_def_field(js_vm *vm, uint32_t atom, uint32_t ic);
void js_copy_rest(js_vm *vm);

jv js_arg(js_vm *vm, uint32_t args, uint32_t argc, uint32_t i) {
    if (i >= argc) return JV_UNDEF;
    jv v = vm->stack[args + i];
    return v;
}

/* ---- strings ---- */

/* a string's record: a freed one's taken first (src/js/gc.c) */
static uint32_t js_str_push(js_vm *vm, js_str s) {
    vm->gc_allocs++;
    if (vm->str_free) {
        uint32_t i = vm->str_free;
        vm->str_free = vm->strs[i].left;
        vm->strs[i] = s;
        return i;
    }
    push(vm->strs, s);
    return (uint32_t)(len(vm->strs) - 1);
}

uint32_t js_str_new(js_vm *vm, const uint16_t *u, size_t n) {
    js_str s;
    memset(&s, 0, sizeof s);
    s.off = (uint32_t)len(vm->units);
    s.len = (uint32_t)n;
    append_range(vm->units, u, n);
    return js_str_push(vm, s);
}

/* UTF-8 into UTF-16; a malformed sequence is U+FFFD */
uint32_t js_str_utf8(js_vm *vm, const char *p, size_t n) {
    js_str s;
    memset(&s, 0, sizeof s);
    s.off = (uint32_t)len(vm->units);
    size_t i = 0;
    while (i < n) {
        uint32_t c = (uint8_t)p[i], cp = 0xFFFD;
        size_t k = 1;
        if (c < 0x80) cp = c;
        else if (c >= 0xC2 && c <= 0xDF && i + 1 < n && ((uint8_t)p[i + 1] & 0xC0) == 0x80) { cp = (c & 0x1F) << 6 | ((uint8_t)p[i + 1] & 0x3F); k = 2; }
        else if (c >= 0xE0 && c <= 0xEF && i + 2 < n && ((uint8_t)p[i + 1] & 0xC0) == 0x80 && ((uint8_t)p[i + 2] & 0xC0) == 0x80) {
            cp = (c & 0x0F) << 12 | ((uint8_t)p[i + 1] & 0x3F) << 6 | ((uint8_t)p[i + 2] & 0x3F);
            k = 3;
            if (cp < 0x800) cp = 0xFFFD;
        } else if (c >= 0xF0 && c <= 0xF4 && i + 3 < n && ((uint8_t)p[i + 1] & 0xC0) == 0x80 && ((uint8_t)p[i + 2] & 0xC0) == 0x80 &&
                   ((uint8_t)p[i + 3] & 0xC0) == 0x80) {
            cp = (c & 0x07) << 18 | ((uint8_t)p[i + 1] & 0x3F) << 12 | ((uint8_t)p[i + 2] & 0x3F) << 6 | ((uint8_t)p[i + 3] & 0x3F);
            k = 4;
            if (cp < 0x10000 || cp > 0x10FFFF) cp = 0xFFFD;
        }
        if (cp >= 0x10000) {
            push(vm->units, (uint16_t)(0xD800 + ((cp - 0x10000) >> 10)));
            push(vm->units, (uint16_t)(0xDC00 + ((cp - 0x10000) & 0x3FF)));
        } else push(vm->units, (uint16_t)cp);
        i += k;
    }
    s.len = (uint32_t)(len(vm->units) - s.off);
    return js_str_push(vm, s);
}

uint32_t js_str_ascii(js_vm *vm, const char *p) { return js_str_utf8(vm, p, strlen(p)); }

/* a rope's text written out, its leaves in order (no recursion: a loop's += makes deep ropes): the units grown once to
   its length, each leaf copied in through their borrow */
void js_str_flatten(js_vm *vm, uint32_t s) {
    if (!vm->strs[s].rope) return;
    uint32_t off = (uint32_t)len(vm->units), at = off;
    resize(vm->units, (size_t)off + vm->strs[s].len, 0);
    vector<uint32_t> st;
    push(st, s);
    while (len(st)) {
        uint32_t x = back(st);
        pop(st);
        if (vm->strs[x].rope) {
            push(st, vm->strs[x].right);
            push(st, vm->strs[x].left);
            continue;
        }
        uint32_t o = vm->strs[x].off, n = vm->strs[x].len;
        uint16_t *u = data(vm->units);
        for (uint32_t i = 0; i < n; i++) u[at + i] = u[o + i];
        at += n;
    }
    vm->strs[s].off = off;
    vm->strs[s].rope = 0;
    vm->strs[s].left = 0;
    vm->strs[s].right = 0;
}

/* the units from..to of a rope written out from its leaves, the rope left as it is (a short piece of a long string a
   loop's += makes: V8 copies the whole for each, at a byte a char) */
static uint32_t js_str_rope_piece(js_vm *vm, uint32_t s, uint32_t from, uint32_t to) {
    size_t at = len(vm->units);
    resize(vm->units, at + (to - from), 0);
    /* the leaves in order, each subtree wholly before from or after to passed over by its length */
    vector<uint32_t> st;
    vector<uint32_t> base;
    push(st, s);
    push(base, 0);
    uint32_t w = 0;
    while (len(st) && w < to - from) {
        uint32_t x = back(st), b = back(base);
        pop(st);
        pop(base);
        uint32_t n = vm->strs[x].len;
        if (b + n <= from || b >= to) continue;
        if (vm->strs[x].rope) {
            uint32_t l = vm->strs[x].left;
            push(st, vm->strs[x].right);
            push(base, b + vm->strs[l].len);
            push(st, l);
            push(base, b);
            continue;
        }
        uint32_t a0 = from > b ? from - b : 0, a1 = to - b < n ? to - b : n, o = vm->strs[x].off;
        uint16_t *u = data(vm->units);
        for (uint32_t i = a0; i < a1; i++) u[at + w++] = u[o + i];
    }
    js_str r;
    memset(&r, 0, sizeof r);
    r.off = (uint32_t)at;
    r.len = to - from;
    return js_str_push(vm, r);
}

uint32_t js_str_concat(js_vm *vm, uint32_t a, uint32_t b) {
    uint32_t la = vm->strs[a].len, lb = vm->strs[b].len;
    if (la == 0) return b;
    if (lb == 0) return a;
    js_str r;
    memset(&r, 0, sizeof r);
    r.len = la + lb;
    if (la + lb <= 24) {
        /* a short one copied flat: the units grown once, then written through their borrow */
        js_str_flatten(vm, a);
        js_str_flatten(vm, b);
        uint32_t oa = vm->strs[a].off, ob = vm->strs[b].off;
        size_t at = len(vm->units);
        resize(vm->units, at + la + lb, 0);
        uint16_t *u = data(vm->units);
        for (uint32_t i = 0; i < la; i++) u[at + i] = u[oa + i];
        for (uint32_t i = 0; i < lb; i++) u[at + la + i] = u[ob + i];
        r.off = (uint32_t)at;
        return js_str_push(vm, r);
    }
    r.rope = 1;
    r.left = a;
    r.right = b;
    return js_str_push(vm, r);
}

uint32_t js_str_sub(js_vm *vm, uint32_t s, uint32_t from, uint32_t to) {
    if (from >= to) return A_EMPTY;
    if (vm->strs[s].rope) {
        /* a piece of a rope: within one side, that side's (down to a leaf); a short one across them, written out from
           the leaves; else the rope written out first */
        uint32_t x = s;
        while (vm->strs[x].rope) {
            uint32_t l = vm->strs[x].left, ll = vm->strs[l].len;
            if (to <= ll) x = l;
            else if (from >= ll) { from -= ll; to -= ll; x = vm->strs[x].right; }
            else break;
        }
        if (vm->strs[x].rope && to - from <= 256) return js_str_rope_piece(vm, x, from, to);
        s = x;
    }
    js_str_flatten(vm, s);
    if (from == 0 && to == vm->strs[s].len) return s;
    js_str r;
    memset(&r, 0, sizeof r);
    r.off = vm->strs[s].off + from;
    r.len = to - from;
    return js_str_push(vm, r);
}

uint16_t js_str_at(js_vm *vm, uint32_t s, uint32_t i) {
    js_str_flatten(vm, s);
    return vm->units[vm->strs[s].off + i];
}

uint32_t js_str_hash(js_vm *vm, uint32_t s) {
    if (vm->strs[s].hash) return vm->strs[s].hash;
    js_str_flatten(vm, s);
    uint32_t h = 2166136261u, o = vm->strs[s].off, n = vm->strs[s].len;
    for (uint32_t i = 0; i < n; i++) { h ^= vm->units[o + i]; h *= 16777619u; }
    h |= 1;
    vm->strs[s].hash = h;
    return h;
}

int js_str_eq(js_vm *vm, uint32_t a, uint32_t b) {
    if (a == b) return 1;
    uint32_t n = vm->strs[a].len;
    if (n != vm->strs[b].len) return 0;
    if (vm->strs[a].atom && vm->strs[a].atom == vm->strs[b].atom) return 1;
    if (vm->strs[a].hash && vm->strs[b].hash && vm->strs[a].hash != vm->strs[b].hash) return 0;
    js_str_flatten(vm, a);
    js_str_flatten(vm, b);
    uint32_t oa = vm->strs[a].off, ob = vm->strs[b].off;
    for (uint32_t i = 0; i < n; i++) if (vm->units[oa + i] != vm->units[ob + i]) return 0;
    return 1;
}

int js_str_cmp(js_vm *vm, uint32_t a, uint32_t b) {
    js_str_flatten(vm, a);
    js_str_flatten(vm, b);
    uint32_t na = vm->strs[a].len, nb = vm->strs[b].len, oa = vm->strs[a].off, ob = vm->strs[b].off;
    uint32_t n = na < nb ? na : nb;
    for (uint32_t i = 0; i < n; i++) {
        uint16_t x = vm->units[oa + i], y = vm->units[ob + i];
        if (x != y) return x < y ? -1 : 1;
    }
    return na < nb ? -1 : na > nb ? 1 : 0;
}

void js_str_to_utf8(js_vm *vm, uint32_t s, vector<char> *out) {
    js_str_flatten(vm, s);
    uint32_t o = vm->strs[s].off, n = vm->strs[s].len;
    for (uint32_t i = 0; i < n; i++) {
        uint32_t c = vm->units[o + i];
        if (c >= 0xD800 && c <= 0xDBFF && i + 1 < n && vm->units[o + i + 1] >= 0xDC00 && vm->units[o + i + 1] <= 0xDFFF) {
            c = 0x10000 + ((c - 0xD800) << 10) + (vm->units[o + i + 1] - 0xDC00u);
            i++;
        } else if (c >= 0xD800 && c <= 0xDFFF) c = 0xFFFD;
        if (c < 0x80) push(out, (char)c);
        else if (c < 0x800) { push(out, (char)(0xC0 | c >> 6)); push(out, (char)(0x80 | (c & 0x3F))); }
        else if (c < 0x10000) {
            push(out, (char)(0xE0 | c >> 12));
            push(out, (char)(0x80 | (c >> 6 & 0x3F)));
            push(out, (char)(0x80 | (c & 0x3F)));
        } else {
            push(out, (char)(0xF0 | c >> 18));
            push(out, (char)(0x80 | (c >> 12 & 0x3F)));
            push(out, (char)(0x80 | (c >> 6 & 0x3F)));
            push(out, (char)(0x80 | (c & 0x3F)));
        }
    }
}

/* ---- atoms: interned strings, a name's identity ---- */

static void js_atoms_grow(js_vm *vm) {
    size_t cap = len(vm->atom_slots) * 2;
    vector<uint32_t> old;
    append_range(old, data(vm->atom_slots), len(vm->atom_slots));
    clear(vm->atom_slots);
    resize(vm->atom_slots, cap);
    for (size_t i = 0; i < len(old); i++) {
        uint32_t s = at(old, i);
        if (!s) continue;
        size_t mask = cap - 1;
        for (size_t j = vm->strs[s].hash & mask;; j = (j + 1) & mask)
            if (!at(vm->atom_slots, j)) { vm->atom_slots[j] = s; break; }
    }
}

uint32_t js_atom(js_vm *vm, uint32_t s) {
    if (vm->strs[s].atom) return vm->strs[s].atom;
    uint32_t h = js_str_hash(vm, s);
    size_t mask = len(vm->atom_slots) - 1;
    for (size_t i = h & mask;; i = (i + 1) & mask) {
        uint32_t t = at(vm->atom_slots, i);
        if (!t) {
            vm->atom_slots[i] = s;
            vm->strs[s].atom = s;
            vm->natoms++;
            if (vm->natoms * 2 > len(vm->atom_slots)) js_atoms_grow(vm);
            return s;
        }
        if (vm->strs[t].hash == h && js_str_eq(vm, t, s)) {
            vm->strs[s].atom = t;
            return t;
        }
    }
}

/* the atom of a UTF-8 text: an ASCII one looked for by its characters, a string made only where there is no atom yet */
uint32_t js_atom_utf8(js_vm *vm, const char *p, size_t n) {
    uint32_t h = 2166136261u, hi = 0;
    for (size_t i = 0; i < n; i++) { h ^= (uint8_t)p[i]; h *= 16777619u; hi |= (uint8_t)p[i]; }
    if (hi < 0x80) {
        h |= 1;
        size_t mask = len(vm->atom_slots) - 1;
        for (size_t i = h & mask;; i = (i + 1) & mask) {
            uint32_t t = at(vm->atom_slots, i);
            if (!t) break;
            if (vm->strs[t].hash != h || vm->strs[t].len != n) continue;
            uint32_t o = vm->strs[t].off;
            size_t k = 0;
            while (k < n && vm->units[o + k] == (uint8_t)p[k]) k++;
            if (k == n) return t;
        }
    }
    return js_atom(vm, js_str_utf8(vm, p, n));
}
uint32_t js_atom_ascii(js_vm *vm, const char *p) { return js_atom_utf8(vm, p, strlen(p)); }

int js_atom_index(js_vm *vm, uint32_t atom, uint32_t *index) {
    if (js_key_is_sym(atom)) return 0;
    uint32_t n = vm->strs[atom].len;
    if (n == 0 || n > 10) return 0;
    js_str_flatten(vm, atom);
    uint32_t o = vm->strs[atom].off;
    uint16_t c0 = vm->units[o];
    if (c0 < '0' || c0 > '9' || (c0 == '0' && n > 1)) return 0;
    uint64_t v = 0;
    for (uint32_t i = 0; i < n; i++) {
        uint16_t c = vm->units[o + i];
        if (c < '0' || c > '9') return 0;
        v = v * 10 + (c - '0');
    }
    if (v >= 4294967295ull) return 0;
    *index = (uint32_t)v;
    return 1;
}

/* ---- shapes ---- */

/* same: the newest entry of s's key in its parent's chain (0: none) */
static uint32_t js_shape_push(js_vm *vm, js_shape s, uint32_t same) {
    push(vm->shapes, s);
    push(vm->shape_tid, 0);
    push(vm->shape_same, same);
    return (uint32_t)(len(vm->shapes) - 1);
}

static uint32_t js_hash3(uint32_t a, uint32_t b, uint32_t c) {
    uint32_t h = a * 0x9E3779B1u ^ b * 0x85EBCA77u ^ c * 0xC2B2AE3Du;
    h ^= h >> 15;
    h *= 0x2C1B3C6Du;
    h ^= h >> 12;
    return h;
}

static void js_table_grow(js_vm *vm, vector<uint32_t> *tab, int roots) {
    size_t cap = len(*tab) * 2;
    vector<uint32_t> old;
    append_range(old, data(*tab), len(*tab));
    clear(*tab);
    resize(*tab, cap);
    size_t mask = cap - 1;
    for (size_t i = 0; i < len(old); i++) {
        uint32_t t = at(old, i);
        if (!t) continue;
        js_shape sh = vm->shapes[t];
        uint32_t h = roots ? js_hash3(sh.proto, 0, 7) : js_hash3(sh.parent, sh.atom, sh.flags);
        for (size_t j = h & mask;; j = (j + 1) & mask)
            if (!at(*tab, j)) { (*tab)[j] = t; break; }
    }
}

/* the shape objects of a prototype start from */
static uint32_t js_shape_of_slow(js_vm *vm, uint32_t proto);
uint32_t js_shape_of(js_vm *vm, uint32_t proto) {
    if (vm->root_valid && vm->root_proto == proto) return vm->root_shape;
    uint32_t r = js_shape_of_slow(vm, proto);
    vm->root_proto = proto;
    vm->root_shape = r;
    vm->root_valid = 1;
    return r;
}

static uint32_t js_shape_of_slow(js_vm *vm, uint32_t proto) {
    uint32_t h = js_hash3(proto, 0, 7);
    size_t mask = len(vm->roots) - 1;
    for (size_t i = h & mask;; i = (i + 1) & mask) {
        uint32_t t = at(vm->roots, i);
        if (!t) {
            js_shape s = { 0, 0, 0, 0, proto, 0 };
            uint32_t id = js_shape_push(vm, s, 0);
            vm->roots[i] = id;
            vm->nroots++;
            if (vm->nroots * 2 > len(vm->roots)) js_table_grow(vm, &vm->roots, 1);
            return id;
        }
        if (vm->shapes[t].proto == proto && vm->shapes[t].parent == 0 && vm->shapes[t].atom == 0) return t;
    }
}

/* whether o is a prototype: a root was made for the objects of it */
int js_is_prototype(js_vm *vm, uint32_t o) {
    size_t mask = len(vm->roots) - 1;
    for (size_t i = js_hash3(o, 0, 7) & mask;; i = (i + 1) & mask) {
        uint32_t t = at(vm->roots, i);
        if (!t) return 0;
        if (vm->shapes[t].proto == o && vm->shapes[t].parent == 0 && vm->shapes[t].atom == 0) return 1;
    }
}

/* the shape that adds atom to sh */
static uint32_t js_shape_add(js_vm *vm, uint32_t sh, uint32_t atom, uint32_t flags) {
    uint32_t h = js_hash3(sh, atom, flags);
    size_t mask = len(vm->trans) - 1;
    for (size_t i = h & mask;; i = (i + 1) & mask) {
        uint32_t t = at(vm->trans, i);
        if (!t) {
            if (atom == (JS_SYM_KEY | JSYM_HAS_INSTANCE)) vm->has_instance = 1;
            uint32_t same = js_shape_find(vm, sh, atom);
            js_shape s = { sh, atom, vm->shapes[sh].count, vm->shapes[sh].count + 1, vm->shapes[sh].proto, flags };
            uint32_t id = js_shape_push(vm, s, same);
            vm->trans[i] = id;
            vm->ntrans++;
            if (vm->ntrans * 2 > len(vm->trans)) js_table_grow(vm, &vm->trans, 0);
            return id;
        }
        js_shape e = vm->shapes[t];
        if (e.parent == sh && e.atom == atom && e.flags == flags) return t;
    }
}

/* ---- the large shapes' indexes ----
   A shape of more keys than JS_TAB_MIN is looked in through a table of its chain's keys, each to its newest entry (an
   object used as a map, a JSON object of thousands of keys, a script's thousands of globals: each lookup one probe,
   not a walk of the chain). A table moves down the chain as its object grows (an ancestor's, at most JS_TAB_REACH
   shapes up, taken by the shape looked in, the keys between put in) and up as its last keys are deleted (each key put
   back to its earlier entry, or taken out); a collection drops every table, made again where one is looked in, so
   that none outlives the objects that used it */
#define JS_TAB_MIN 32
#define JS_TAB_REACH 16

static uint32_t js_tab_hash(uint32_t t, uint32_t atom) { return js_hash3(t, atom, 11); }
/* table t's pair for atom: its place in stab, or the free place it would go */
static size_t js_tab_slot(js_vm *vm, uint32_t t, uint32_t atom) {
    size_t m = len(vm->stab) - 1;
    for (size_t i = js_tab_hash(t, atom) & m;; i = (i + 1) & m) {
        js_skey k = vm->stab[i];
        if (!k.tid || (k.tid == t && k.atom == atom)) return i;
    }
}
static void js_tab_room(js_vm *vm) {
    if ((size_t)(vm->nstab + 1) * 2 <= len(vm->stab)) return;
    size_t cap = len(vm->stab) ? len(vm->stab) * 2 : 1024;
    vector<js_skey> old;
    for (size_t i = 0; i < len(vm->stab); i++) if (vm->stab[i].tid) push(old, vm->stab[i]);
    clear(vm->stab);
    js_skey z = { 0, 0, 0 };
    for (size_t i = 0; i < cap; i++) push(vm->stab, z);
    for (size_t i = 0; i < len(old); i++) {
        js_skey k = old[i];
        size_t j = js_tab_slot(vm, k.tid, k.atom);
        vm->stab[j] = k;
    }
}
/* table t's entry of atom set to e (keep: an entry there stays) */
static void js_tab_put(js_vm *vm, uint32_t t, uint32_t atom, uint32_t e, int keep) {
    js_tab_room(vm);
    size_t i = js_tab_slot(vm, t, atom);
    if (vm->stab[i].tid) {
        if (!keep) vm->stab[i].entry = e;
        return;
    }
    js_skey k = { t, atom, e };
    vm->stab[i] = k;
    vm->nstab++;
}
/* atom taken out of table t: the pairs after it moved back where their probes reach (linear probing's deletion) */
static void js_tab_del(js_vm *vm, uint32_t t, uint32_t atom) {
    if (!len(vm->stab)) return;
    size_t m = len(vm->stab) - 1, i = js_tab_slot(vm, t, atom);
    if (!vm->stab[i].tid) return;
    js_skey z = { 0, 0, 0 };
    vm->stab[i] = z;
    vm->nstab--;
    for (size_t j = (i + 1) & m; vm->stab[j].tid; j = (j + 1) & m) {
        js_skey k = vm->stab[j];
        size_t h = js_tab_hash(k.tid, k.atom) & m;
        int stays = i <= j ? (i < h && h <= j) : (i < h || h <= j);
        if (stays) continue;
        vm->stab[i] = k;
        vm->stab[j] = z;
        i = j;
    }
}
/* sh's table: its own; an ancestor's a few shapes up, moved down to it (the keys between put in, the oldest first, so
   that the newest of a key wins); else a new one of its chain's keys (the newest first, kept) */
static uint32_t js_tab_of(js_vm *vm, uint32_t sh) {
    uint32_t t = vm->shape_tid[sh];
    if (t) return t;
    uint32_t path[JS_TAB_REACH];
    uint32_t n = 0, a = sh;
    while (n < JS_TAB_REACH && a && vm->shapes[a].count > JS_TAB_MIN && !vm->shape_tid[a]) {
        path[n++] = a;
        a = vm->shapes[a].parent;
    }
    if (a && vm->shape_tid[a] && n) {
        t = vm->shape_tid[a];
        vm->shape_tid[a] = 0;
        vm->shape_tid[sh] = t;
        push(vm->tab_shapes, sh);
        for (uint32_t k = n; k > 0; k--) {
            uint32_t x = path[k - 1];
            js_tab_put(vm, t, vm->shapes[x].atom, x, 0);
        }
        return t;
    }
    t = ++vm->ntabs;
    vm->shape_tid[sh] = t;
    push(vm->tab_shapes, sh);
    for (uint32_t x = sh; x && vm->shapes[x].count; x = vm->shapes[x].parent) js_tab_put(vm, t, vm->shapes[x].atom, x, 1);
    return t;
}
void js_shapes_untable(js_vm *vm) {
    for (size_t i = 0; i < len(vm->tab_shapes); i++) {
        uint32_t x = vm->tab_shapes[i];
        vm->shape_tid[x] = 0;
    }
    clear(vm->tab_shapes);
    clear(vm->stab);
    vm->nstab = 0;
    vm->ntabs = 0;
}

/* the where of sh that holds atom, or 0: through a cache of the lookups made */
uint32_t js_shape_find(js_vm *vm, uint32_t sh, uint32_t atom) {
    if (vm->shapes[sh].count == 0) return 0;
    size_t k = (js_hash3(sh, atom, 1) & 4095) * 3;
    if (vm->lookup[k] == sh && vm->lookup[k + 1] == atom) return vm->lookup[k + 2];
    uint32_t found = 0;
    if (vm->shapes[sh].count > JS_TAB_MIN) {
        uint32_t t = js_tab_of(vm, sh);
        size_t i = js_tab_slot(vm, t, atom);
        if (vm->stab[i].tid) found = vm->stab[i].entry;
    } else
        for (uint32_t x = sh; x && vm->shapes[x].count; x = vm->shapes[x].parent)
            if (vm->shapes[x].atom == atom) { found = x; break; }
    vm->lookup[k] = sh;
    vm->lookup[k + 1] = atom;
    vm->lookup[k + 2] = found;
    return found;
}

/* ---- the heap ---- */

static int js_heap_full(js_vm *vm) {
    return (uint64_t)len(vm->slots) * 8 + (uint64_t)len(vm->units) * 2 + (uint64_t)len(vm->objs) * sizeof(js_obj) > vm->heap_cap;
}

/* n slots at the heap's end, holes */
static uint32_t js_slots_alloc(js_vm *vm, uint32_t n) {
    uint32_t off = (uint32_t)len(vm->slots);
    resize(vm->slots, (size_t)off + n, JV_HOLE);
    return off;
}

uint32_t js_obj_new(js_vm *vm, uint32_t kind, uint32_t proto) {
    js_obj o;
    memset(&o, 0, sizeof o);
    o.kind = (uint16_t)kind;
    o.flags = JO_EXTENSIBLE;
    o.proto = proto;
    o.shape = js_shape_of(vm, proto);
    vm->gc_allocs++;
    if (vm->obj_free) {
        /* a record the collector freed */
        uint32_t i = vm->obj_free;
        vm->obj_free = vm->objs[i].a;
        vm->objs[i] = o;
        return i;
    }
    push(vm->objs, o);
    return (uint32_t)(len(vm->objs) - 1);
}

/* room for slot i of o's named properties */
static void js_obj_room(js_vm *vm, uint32_t o, uint32_t i) {
    uint32_t cap = vm->objs[o].cap;
    if (i < cap) return;
    uint32_t nc = cap ? cap * 2 : 4;
    while (nc <= i) nc *= 2;
    uint32_t off = js_slots_alloc(vm, nc), old = vm->objs[o].slots;
    for (uint32_t k = 0; k < cap; k++) vm->slots[off + k] = vm->slots[old + k];
    vm->objs[o].slots = off;
    vm->objs[o].cap = nc;
}

int js_get_own(js_vm *vm, uint32_t o, uint32_t atom, jv *v, uint32_t *flags) {
    if (vm->objs[o].kind == JK_PROXY) return js_proxy_get_own(vm, o, atom, v, flags);
    if (vm->objs[o].kind == JK_TYPEDARRAY) {
        uint32_t i;
        if (js_atom_index(vm, atom, &i)) {
            if (i >= vm->objs[o].b) return 0;
            *v = js_ta_get(vm, o, i);
            *flags = 0;
            return 1;
        }
    }
    if ((vm->objs[o].flags & JO_EXOTIC) && js_host_own(vm, o, atom, v, flags)) return 1;
    uint32_t e = js_shape_find(vm, vm->objs[o].shape, atom);
    if (!e) return 0;
    jv x = vm->slots[vm->objs[o].slots + vm->shapes[e].slot];
    if (x == JV_HOLE) return 0;
    if (jv_is_lazy(x)) x = js_host_make(vm, o, e);
    *v = x;
    *flags = vm->shapes[e].flags;
    return 1;
}

int js_shape_entry(js_vm *vm, uint32_t o, uint32_t key, uint32_t *flags, int *live) {
    uint32_t e = js_shape_find(vm, vm->objs[o].shape, key);
    if (!e) return 0;
    *flags = vm->shapes[e].flags;
    *live = vm->slots[vm->objs[o].slots + vm->shapes[e].slot] != JV_HOLE;
    return 1;
}

void js_touch(js_vm *vm) {
    if (!vm->ic_host) return;
    js_ic z = { 0, 0, 0, 0 };
    for (size_t i = 0; i < len(vm->ics); i++) vm->ics[i] = z;
    vm->ic_host = 0;
}

/* a key o does not have, added */
static void js_add(js_vm *vm, uint32_t o, uint32_t atom, jv v, uint32_t flags) {
    uint32_t ns = js_shape_add(vm, vm->objs[o].shape, atom, flags), slot = vm->shapes[ns].slot;
    js_obj_room(vm, o, slot);
    vm->objs[o].shape = ns;
    vm->slots[vm->objs[o].slots + slot] = v;
}
void js_define(js_vm *vm, uint32_t o, uint32_t atom, jv v, uint32_t flags) {
    uint32_t sh = vm->objs[o].shape;
    uint32_t e = js_shape_find(vm, sh, atom);
    /* a key deleted (its slot a hole) is a new one: added at the end, where the order of keys has it */
    if (e && vm->slots[vm->objs[o].slots + vm->shapes[e].slot] == JV_HOLE) e = 0;
    /* an accessor made a value, or a value an accessor: the shape made again (the slot's reader goes by its flags) */
    if (e && ((vm->shapes[e].flags ^ flags) & JS_SHAPE_ACCESSOR)) { js_redefine(vm, o, atom, v, flags); return; }
    /* a watched prototype: a new key on it, or another accessor (the global's new names shadow nothing cached) */
    if ((vm->objs[o].flags & JO_WATCHED) && (e ? (flags & JS_SHAPE_ACCESSOR) != 0 : o != vm->global)) js_touch(vm);
    if (e && vm->shapes[e].flags == flags) { vm->slots[vm->objs[o].slots + vm->shapes[e].slot] = v; return; }
    if (e) {
        /* the same key with other flags: the slot kept, the shape's where left as it was (rare) */
        vm->slots[vm->objs[o].slots + vm->shapes[e].slot] = v;
        return;
    }
    js_add(vm, o, atom, v, flags);
}

/* the property's flags and value (an accessor pair when the flags say so), the others' places kept: the shape is made
   again, the keys in their order. A member of the host's not yet made is made first, but for an accessor: only on a
   shape of its object's own may a slot hold one that is read as it is */
void js_redefine(js_vm *vm, uint32_t o, uint32_t key, jv nv, uint32_t nf) {
    if (vm->objs[o].flags & JO_WATCHED) js_touch(vm);
    vector<uint32_t> es;
    for (uint32_t x = vm->objs[o].shape; x && vm->shapes[x].count; x = vm->shapes[x].parent) push(es, x);
    vector<uint32_t> keys, flags;
    vector<jv> vals;
    int there = 0;
    for (size_t q = len(es); q > 0; q--) {
        uint32_t e = es[q - 1];
        jv v = vm->slots[vm->objs[o].slots + vm->shapes[e].slot];
        if (v == JV_HOLE) continue;
        uint32_t k = vm->shapes[e].atom, f = vm->shapes[e].flags;
        if (k == key) { v = nv; f = nf; there = 1; }
        else if (jv_is_lazy(v) && !(f & JS_SHAPE_ACCESSOR)) v = js_host_make(vm, o, e);
        push(keys, k);
        push(flags, f);
        push(vals, v);
    }
    if (!there) { push(keys, key); push(flags, nf); push(vals, nv); }
    vm->objs[o].shape = js_shape_of(vm, vm->objs[o].proto);
    vm->objs[o].cap = 0;
    for (size_t i = 0; i < len(keys); i++) js_define(vm, o, keys[i], vals[i], flags[i]);
}

void js_define_all(js_vm *vm, uint32_t o, const js_prop *p, uint32_t n) {
    uint32_t sh = vm->objs[o].shape, first = vm->shapes[sh].count, proto = vm->shapes[sh].proto;
    if (!n) return;
    js_obj_room(vm, o, first + n - 1);
    uint32_t base = vm->objs[o].slots + first;
    for (uint32_t i = 0; i < n; i++) {
        js_shape s = { sh, p[i].key, first + i, first + i + 1, proto, p[i].flags };
        uint32_t same = first ? js_shape_find(vm, vm->objs[o].shape, p[i].key) : 0;
        sh = js_shape_push(vm, s, same);
        vm->slots[base + i] = p[i].v;
    }
    vm->objs[o].shape = sh;
}

/* a native getter's or setter's name as V8 gives it ("get size", "get [Symbol.toStringTag]"),
   when it was made with its key's own name (or none, under a symbol) */
static void js_accessor_name(js_vm *vm, jv fn, uint32_t key, int setter) {
    if (!jv_is_obj(fn) || vm->objs[jv_idx(fn)].kind != JK_NATIVE) return;
    uint32_t f = jv_idx(fn), nm = vm->objs[f].c;
    uint32_t t = key;
    if (js_key_is_sym(key)) {
        if (nm && nm != A_EMPTY) return;
        uint32_t d = vm->syms[key & ~JS_SYM_KEY].desc;
        t = js_str_concat(vm, js_str_ascii(vm, "["), js_str_concat(vm, d ? d : A_EMPTY, js_str_ascii(vm, "]")));
    } else if (nm != key) return;
    vm->objs[f].c = js_atom(vm, js_str_concat(vm, js_str_ascii(vm, setter ? "set " : "get "), t));
}

void js_define_accessor(js_vm *vm, uint32_t o, uint32_t atom, jv getter, jv setter, uint32_t flags) {
    jv cur;
    uint32_t cf;
    uint32_t acc;
    js_accessor_name(vm, getter, atom, 0);
    js_accessor_name(vm, setter, atom, 1);
    if (js_get_own(vm, o, atom, &cur, &cf) && (cf & JS_SHAPE_ACCESSOR)) {
        acc = jv_idx(cur);
        if (vm->objs[o].flags & JO_WATCHED) js_touch(vm);
        if (acc == vm->stack_acc) {
            /* the one every error's stack is: this object's made its own */
            uint32_t mine = js_obj_new(vm, JK_ACCESSOR, 0);
            vm->objs[mine].x = vm->objs[acc].x;
            vm->objs[mine].a = vm->objs[acc].a;
            js_define(vm, o, atom, jv_obj(mine), cf);
            acc = mine;
        }
    } else {
        acc = js_obj_new(vm, JK_ACCESSOR, 0);
        vm->objs[acc].x = JV_UNDEF;
        vm->objs[acc].a = 0;
        js_define(vm, o, atom, jv_obj(acc), flags | JS_SHAPE_ACCESSOR);
    }
    if (getter != JV_HOLE) vm->objs[acc].x = getter;
    if (setter != JV_HOLE) vm->objs[acc].a = jv_is_obj(setter) ? jv_idx(setter) : 0;
}

/* ---- an array's (and an arguments object's) elements ----
   An element is dense, its value in the slots the object's dense array holds (an
   arguments object's own array, in a), its attributes the default ones (writable,
   enumerable, configurable) but as the object's being frozen or sealed makes them; or,
   given attributes of its own (Object.defineProperty's, an accessor), kept in the
   object's shape under its index as any property is, the dense slot a hole, and the
   object marked JO_ELEMPROPS. An element is never both. An array's length is past every
   element of either kind. */

/* an index's atom */
static uint32_t js_index_atom(js_vm *vm, uint32_t i) { return js_atom(vm, js_num_to_str(vm, (double)i)); }
/* the array that holds an object's dense elements: an array its own, an arguments object's */
static uint32_t js_elem_store(js_vm *vm, uint32_t o) { return vm->objs[o].kind == JK_ARGUMENTS ? vm->objs[o].a : o; }

/* a mapped arguments object (ECMA-262 10.4.4, a sloppy function's of plain parameters): c its map, an array of each
   mapped element's cell in the function's environment (x), undefined where it is not mapped (any more). Its element
   is then that cell: read, written; deleted, or defined as an accessor or not writable, it is mapped no longer */
uint32_t js_args_cell(js_vm *vm, uint32_t o, uint32_t i) {
    if (vm->objs[o].kind != JK_ARGUMENTS) return 0;
    uint32_t map = vm->objs[o].c;
    if (!map || i >= vm->objs[map].b) return 0;
    jv c = vm->slots[vm->objs[map].a + i];
    if (!jv_is_num(c) || !jv_is_obj(vm->objs[o].x)) return 0;
    return vm->objs[jv_idx(vm->objs[o].x)].slots + (uint32_t)jv_dbl(c) + 1;
}
void js_args_unmap(js_vm *vm, uint32_t o, uint32_t i) {
    uint32_t cell = js_args_cell(vm, o, i);
    if (!cell) return;
    uint32_t st = vm->objs[o].a;
    if (i < vm->objs[st].b && vm->slots[vm->objs[st].a + i] != JV_HOLE) vm->slots[vm->objs[st].a + i] = vm->slots[cell - 1];
    vm->slots[vm->objs[vm->objs[o].c].a + i] = JV_UNDEF;
}
void js_args_unmap_all(js_vm *vm, uint32_t o) {
    uint32_t map = vm->objs[o].kind == JK_ARGUMENTS ? vm->objs[o].c : 0;
    for (uint32_t i = 0; map && i < vm->objs[map].b; i++) js_args_unmap(vm, o, i);
}
/* element i kept in o's shape, with attributes of its own: its shape entry, 0 for none */
static uint32_t js_elem_entry(js_vm *vm, uint32_t o, uint32_t i, uint32_t atom) {
    if (!(vm->objs[o].flags & JO_ELEMPROPS)) return 0;
    uint32_t e = js_shape_find(vm, vm->objs[o].shape, atom ? atom : js_index_atom(vm, i));
    if (!e || vm->slots[vm->objs[o].slots + vm->shapes[e].slot] == JV_HOLE) return 0;
    return e;
}
/* a refusal and why (vm->refused): 2 */
static int js_refuse(js_vm *vm, uint32_t why, uint32_t key) {
    vm->refused = why;
    vm->refused_key = key;
    return 2;
}

/* element i deleted ([[Delete]]): 1, or 0 when it stays (not configurable: its own
   attribute, or the object sealed or frozen) */
static int js_elem_delete(js_vm *vm, uint32_t o, uint32_t i, uint32_t atom) {
    uint32_t st = js_elem_store(vm, o), fl = vm->objs[o].flags;
    if (i < vm->objs[st].b && vm->slots[vm->objs[st].a + i] != JV_HOLE) {
        if (fl & (JO_SEALED | JO_FROZEN)) return 0;
        js_args_unmap(vm, o, i);
        vm->slots[vm->objs[st].a + i] = JV_HOLE;
        return 1;
    }
    uint32_t e = js_elem_entry(vm, o, i, atom);
    if (e) {
        if ((vm->shapes[e].flags & JS_SHAPE_FIXED) || (fl & (JO_SEALED | JO_FROZEN))) return 0;
        vm->slots[vm->objs[o].slots + vm->shapes[e].slot] = JV_HOLE;
    }
    return 1;
}

/* the deleted keys at the end of o's shape dropped: o back on the shape before them, so that a key added again
   takes the same transition and slot (an add and a delete of one key, repeated, grow nothing) */
static void js_shape_trim(js_vm *vm, uint32_t o) {
    uint32_t sh = vm->objs[o].shape, from = sh;
    while (vm->shapes[sh].count && vm->slots[vm->objs[o].slots + vm->shapes[sh].slot] == JV_HOLE) sh = vm->shapes[sh].parent;
    vm->objs[o].shape = sh;
    /* its table moved up with it: each key dropped put back to its earlier entry, or taken out */
    uint32_t t = vm->shape_tid[from];
    if (!t || sh == from || vm->shapes[sh].count <= JS_TAB_MIN || vm->shape_tid[sh]) return;
    for (uint32_t x = from; x != sh; x = vm->shapes[x].parent) {
        uint32_t same = vm->shape_same[x];
        if (same) js_tab_put(vm, t, vm->shapes[x].atom, same, 0);
        else js_tab_del(vm, t, vm->shapes[x].atom);
    }
    vm->shape_tid[from] = 0;
    vm->shape_tid[sh] = t;
    push(vm->tab_shapes, sh);
}

/* a string's (a String object's) own key: its length, or an index in it -- neither written nor deleted */
static int js_str_own(js_vm *vm, jv v, uint32_t atom) {
    uint32_t i;
    if (jv_is_obj(v) && vm->objs[jv_idx(v)].kind == JK_STRING) v = vm->objs[jv_idx(v)].x;
    return jv_is_str(v) && (atom == A_LENGTH || (js_atom_index(vm, atom, &i) && i < vm->strs[jv_idx(v)].len));
}

int js_delete(js_vm *vm, uint32_t o, uint32_t atom) {
    if (vm->objs[o].kind == JK_PROXY) return js_proxy_delete(vm, o, atom);
    uint32_t k = vm->objs[o].kind, i;
    if ((k == JK_ARRAY || k == JK_ARGUMENTS) && js_atom_index(vm, atom, &i)) return js_elem_delete(vm, o, i, atom);
    if (k == JK_ARRAY && atom == A_LENGTH) return 0;
    if (k == JK_STRING && js_str_own(vm, jv_obj(o), atom)) return 0;
    if (vm->objs[o].flags & JO_EXOTIC) {
        int hr = js_host_delete(vm, o, atom);
        if (hr >= 0) return hr;
    }
    int fnk = (k == JK_CLOSURE || k == JK_NATIVE || k == JK_BOUND) && (atom == A_LENGTH || atom == A_NAME);
    uint32_t e = js_shape_find(vm, vm->objs[o].shape, atom);
    if (e && vm->slots[vm->objs[o].slots + vm->shapes[e].slot] != JV_HOLE) {
        /* a property not configurable (defineProperty's, a sealed or frozen object's) stays */
        if ((vm->shapes[e].flags & JS_SHAPE_FIXED) || (vm->objs[o].flags & (JO_SEALED | JO_FROZEN))) return 0;
        if (vm->objs[o].flags & JO_WATCHED) js_touch(vm);
        vm->slots[vm->objs[o].slots + vm->shapes[e].slot] = JV_HOLE;
        js_shape_trim(vm, o);
        /* a function's length or name gone: not the engine's again */
        if (fnk) vm->objs[o].flags |= atom == A_LENGTH ? JO_FN_NOLENGTH : JO_FN_NONAME;
        return 1;
    }
    if ((k == JK_CLOSURE || k == JK_NATIVE) && js_fn_virtual(vm, o, atom)) {
        /* the engine's own: arguments, caller and a prototype not configurable; length and name as a sealed or
           frozen function's stay */
        if (!fnk || (vm->objs[o].flags & (JO_SEALED | JO_FROZEN))) return 0;
        vm->objs[o].flags |= atom == A_LENGTH ? JO_FN_NOLENGTH : JO_FN_NONAME;
    }
    return 1;
}

/* ---- arrays: dense elements in the slot heap ---- */

uint32_t js_array_new(js_vm *vm, uint32_t n) {
    uint32_t a = js_obj_new(vm, JK_ARRAY, vm->array_proto);
    uint32_t cap = n < 4 ? 4 : n;
    vm->objs[a].a = js_slots_alloc(vm, cap);
    vm->objs[a].b = n;
    vm->objs[a].c = cap;
    return a;
}

static void js_array_room(js_vm *vm, uint32_t a, uint32_t n) {
    uint32_t cap = vm->objs[a].c;
    if (n <= cap) return;
    uint32_t nc = cap ? cap * 2 : 4;
    while (nc < n) nc *= 2;
    uint32_t off = js_slots_alloc(vm, nc), old = vm->objs[a].a, used = vm->objs[a].b;
    uint64_t *slots = data(vm->slots);
    for (uint32_t k = 0; k < used; k++) slots[off + k] = slots[old + k];
    vm->objs[a].a = off;
    vm->objs[a].c = nc;
}

void js_array_push(js_vm *vm, uint32_t a, jv v) {
    uint32_t n = vm->objs[a].b;
    if (n == vm->objs[a].c) js_array_room(vm, a, n + 1);
    js_obj *objs = data(vm->objs);
    uint64_t *slots = data(vm->slots);
    slots[objs[a].a + n] = v;
    objs[a].b = n + 1;
}

jv js_array_get(js_vm *vm, uint32_t a, uint32_t i) {
    if (i >= vm->objs[a].b) return JV_UNDEF;
    jv v = vm->slots[vm->objs[a].a + i];
    return v == JV_HOLE ? JV_UNDEF : v;
}

void js_array_set(js_vm *vm, uint32_t a, uint32_t i, jv v) {
    uint32_t n = vm->objs[a].b;
    if (i >= n) {
        js_array_room(vm, a, i + 1);
        for (uint32_t k = n; k < i; k++) vm->slots[vm->objs[a].a + k] = JV_HOLE;
        vm->objs[a].b = i + 1;
    }
    vm->slots[vm->objs[a].a + i] = v;
}

void js_array_set_length(js_vm *vm, uint32_t a, uint32_t n) {
    uint32_t cur = vm->objs[a].b;
    if (n > cur) {
        js_array_room(vm, a, n);
        for (uint32_t k = cur; k < n; k++) vm->slots[vm->objs[a].a + k] = JV_HOLE;
    }
    vm->objs[a].b = n;
}

int js_array_set_length_checked(js_vm *vm, uint32_t a, double d) {
    if (d != d || d < 0 || d != trunc(d) || d > 4294967295.0) { js_throw_msg(vm, vm->range_error_proto, "Invalid array length"); return 0; }
    uint32_t n = (uint32_t)d, fl = vm->objs[a].flags, cur = vm->objs[a].b;
    if (fl & (JO_FROZEN | JO_LENGTH_RO)) return js_refuse(vm, JSR_LENGTH, A_LENGTH);
    if (n < cur && (fl & (JO_SEALED | JO_ELEMPROPS))) {
        /* the elements past it deleted from the end, a non-configurable one stopping it */
        for (uint32_t i = cur; i-- > n;) {
            if (!js_elem_delete(vm, a, i, 0)) {
                js_array_set_length(vm, a, i + 1);
                return js_refuse(vm, JSR_DELETE, js_index_atom(vm, i));
            }
        }
    }
    js_array_set_length(vm, a, n);
    return 1;
}

/* ---- errors ---- */

jv js_throw(js_vm *vm, jv v) {
    vm->exception = v;
    vm->throwing = 1;
    return JV_HOLE;
}

uint32_t js_error_make(js_vm *vm, uint32_t proto, uint32_t msg, jv upto) {
    uint32_t e = js_obj_new(vm, JK_ERROR, proto);
    vm->objs[e].a = msg;
    vm->objs[e].b = proto;      /* its constructor's, whatever prototype it is given (js_constructor_name) */
    vm->objs[e].x = JV_UNDEF;
    if (vm->stack_acc) js_define(vm, e, A_STACK, jv_obj(vm->stack_acc), JS_SHAPE_HIDDEN | JS_SHAPE_ACCESSOR);
    if (msg) js_define(vm, e, A_MESSAGE, jv_str(msg), JS_SHAPE_HIDDEN);
    if (vm->stack_acc) js_stack_capture(vm, e, upto);
    return e;
}
uint32_t js_error_new(js_vm *vm, uint32_t proto, uint32_t msg) { return js_error_make(vm, proto, msg, JV_UNDEF); }

jv js_throw_msg(js_vm *vm, uint32_t proto, const char *msg) {
    if (vm->throwing) return JV_HOLE;
    return js_throw(vm, jv_obj(js_error_new(vm, proto, js_str_ascii(vm, msg))));
}

/* "<name> <what>": a TypeError naming the value that was not what it had to be */
jv js_type_error(js_vm *vm, const char *what, uint32_t name_str) {
    if (vm->throwing) return JV_HOLE;
    uint32_t w = js_str_ascii(vm, what);
    uint32_t m = name_str ? js_str_concat(vm, js_str_concat(vm, name_str, js_str_ascii(vm, " ")), w) : w;
    return js_throw(vm, jv_obj(js_error_new(vm, vm->type_error_proto, m)));
}

void js_error_text(js_vm *vm, jv e, vector<char> *out) {
    int was = vm->throwing;
    jv saved = vm->exception;
    vm->throwing = 0;
    if (jv_is_obj(e) && vm->objs[jv_idx(e)].kind == JK_ERROR) {
        jv nm = js_get(vm, e, A_NAME), msg = js_get(vm, e, A_MESSAGE);
        if (!vm->throwing && jv_is_str(nm)) js_str_to_utf8(vm, jv_idx(nm), out);
        else append_range(out, "Error", 5);
        if (!vm->throwing && jv_is_str(msg) && vm->strs[jv_idx(msg)].len) {
            append_range(out, ": ", 2);
            js_str_to_utf8(vm, jv_idx(msg), out);
        }
    } else {
        uint32_t s = js_to_string(vm, e);
        if (s && !vm->throwing) js_str_to_utf8(vm, s, out);
        else append_range(out, "(an exception)", 14);
    }
    vm->throwing = was;
    vm->exception = saved;
}

/* ---- the TypeErrors that name an expression or a value, in V8's words ----
   V8 names the expression an error is about by printing it again from its syntax (its
   call printer: f.reset, obj.a[0], this.x, (intermediate value).m); where it cannot, by
   the value (its default: "number 5", "object"). The compiler records where each such
   expression stands (vm->sites, src/js/compile.c), and js_site_text prints one again. */

static void js_put(vector<char> *m, const char *s) { append_range(*m, s, strlen(s)); }

static jv js_throw_chars(js_vm *vm, uint32_t proto, vector<char> *m) {
    if (vm->throwing) return JV_HOLE;
    uint32_t s = js_str_utf8(vm, data(*m), len(*m));
    return js_throw(vm, jv_obj(js_error_new(vm, proto, s)));
}

void js_value_name(js_vm *vm, jv v, vector<char> *out) {
    js_str_to_utf8(vm, js_typeof(vm, v), out);
    if (jv_is_str(v)) {
        uint32_t s = jv_idx(v), n = vm->strs[s].len;
        js_put(out, " \"");
        js_str_to_utf8(vm, n > 100 ? js_str_sub(vm, s, 0, 100) : s, out);
        if (n > 100) js_put(out, "<...>");
        push(*out, '"');
    } else if (v == JV_NULL) js_put(out, " null");
    else if (v == JV_TRUE) js_put(out, " true");
    else if (v == JV_FALSE) js_put(out, " false");
    else if (jv_is_num(v)) {
        char b[64];
        js_num_format(jv_dbl(v), b, sizeof b);
        push(*out, ' ');
        js_put(out, b);
    }
}

jv js_not_function(js_vm *vm, jv v) {
    if (vm->throwing) return JV_HOLE;
    vector<char> m;
    js_value_name(vm, v, &m);
    js_put(&m, " is not a function");
    return js_throw_chars(vm, vm->type_error_proto, &m);
}

jv js_not_constructor(js_vm *vm, jv v) {
    if (vm->throwing) return JV_HOLE;
    vector<char> m;
    js_value_text(vm, v, &m);
    js_put(&m, " is not a constructor");
    return js_throw_chars(vm, vm->type_error_proto, &m);
}

uint32_t js_func_source(js_vm *vm, uint32_t o) {
    uint32_t k = vm->objs[o].kind;
    if (k == JK_CLOSURE) {
        js_func f = vm->funcs[vm->objs[o].a];
        if (f.src_len && (size_t)f.src_off + f.src_len <= len(vm->src)) {
            vector<char> t;
            append_range(t, data(vm->src) + f.src_off, f.src_len);
            return js_str_utf8(vm, data(t), len(t));
        }
    }
    if (k == JK_NATIVE) {
        uint32_t name = vm->objs[o].c;
        return js_str_concat(vm, js_str_ascii(vm, "function "), js_str_concat(vm, name ? name : A_EMPTY, js_str_ascii(vm, "() { [native code] }")));
    }
    if (k == JK_CLOSURE || k == JK_BOUND || (k == JK_PROXY && vm->objs[o].c)) return js_str_ascii(vm, "function () { [native code] }");
    return 0;
}

jv js_data_prop(js_vm *vm, uint32_t o, uint32_t key) {
    for (uint32_t x = o, d = 0; x && d < JS_PROTO_MAX; x = vm->objs[x].proto, d++) {
        if (vm->objs[x].kind == JK_PROXY) return JV_UNDEF;
        uint32_t e = js_shape_find(vm, vm->objs[x].shape, key);
        if (!e) continue;
        jv v = vm->slots[vm->objs[x].slots + vm->shapes[e].slot];
        if (v == JV_HOLE) continue;
        if (vm->shapes[e].flags & JS_SHAPE_ACCESSOR) return JV_UNDEF;
        return jv_is_lazy(v) ? js_host_make(vm, x, e) : v;
    }
    return JV_UNDEF;
}

void js_value_text(js_vm *vm, jv v, vector<char> *out) {
    if (!jv_is_obj(v)) {
        int was = vm->throwing;
        uint32_t s = jv_is_sym(v) ? js_sym_text(vm, jv_idx(v)) : js_to_string(vm, v);
        vm->throwing = was;
        if (s) js_str_to_utf8(vm, s, out);
        return;
    }
    uint32_t o = jv_idx(v), k = vm->objs[o].kind;
    /* a proxy is its target's text (through every proxy; a revoked one's is null's) */
    for (int d = 0; k == JK_PROXY && d < JS_PROTO_MAX; d++) {
        if (!vm->objs[o].a) { js_put(out, "null"); return; }
        o = vm->objs[o].a;
        k = vm->objs[o].kind;
    }
    uint32_t fs = js_func_source(vm, o);
    if (fs) { js_str_to_utf8(vm, fs, out); return; }
    if (k == JK_ERROR) {
        if (vm->objs[o].c >> 8) return; /* a DOMException's (it has an interface there) name and message are getters: V8 writes nothing for one */
        jv nm = js_data_prop(vm, o, A_NAME), msg = js_data_prop(vm, o, A_MESSAGE);
        if (jv_is_str(nm)) js_str_to_utf8(vm, jv_idx(nm), out);
        else js_put(out, "Error");
        if (jv_is_str(msg) && vm->strs[jv_idx(msg)].len) { js_put(out, ": "); js_str_to_utf8(vm, jv_idx(msg), out); }
        return;
    }
    /* Object.prototype.toString its toString: #<its constructor's name> */
    jv ots = JV_UNDEF;
    uint32_t of = 0;
    js_get_own(vm, vm->object_proto, A_TOSTRING, &ots, &of);
    if (k != JK_PROXY && js_data_prop(vm, o, A_TOSTRING) == ots) {
        jv c = js_data_prop(vm, o, A_CONSTRUCTOR);
        uint32_t cn = 0;
        if (jv_is_obj(c) && vm->objs[jv_idx(c)].kind == JK_CLOSURE) cn = vm->funcs[vm->objs[jv_idx(c)].a].name;
        else if (jv_is_obj(c) && vm->objs[jv_idx(c)].kind == JK_NATIVE) cn = vm->objs[jv_idx(c)].c;
        if (cn && vm->strs[cn].len) { js_put(out, "#<"); js_str_to_utf8(vm, cn, out); push(*out, '>'); return; }
    }
    /* else [object its tag], or its kind's class */
    jv tag = k == JK_PROXY ? JV_UNDEF : js_data_prop(vm, o, JS_SYM_KEY | JSYM_TO_STRING_TAG);
    js_put(out, "[object ");
    static const char *const ta_names[JTA_N] = { "Int8Array", "Uint8Array", "Uint8ClampedArray", "Int16Array", "Uint16Array",
        "Int32Array", "Uint32Array", "Float32Array", "Float64Array", "BigInt64Array", "BigUint64Array" };
    int weak = (vm->objs[o].flags & JO_WEAK) != 0;
    if (jv_is_str(tag)) js_str_to_utf8(vm, jv_idx(tag), out);
    else if (k == JK_TYPEDARRAY) js_put(out, ta_names[(((uint32_t)vm->objs[o].flags >> JO_TA_SHIFT) & 15u) % JTA_N]);
    else js_put(out, k == JK_ARRAY ? "Array" : k == JK_DATE ? "Date" : k == JK_REGEXP ? "RegExp" : k == JK_ARGUMENTS ? "Arguments" :
                     k == JK_BOOLEAN ? "Boolean" : k == JK_NUMBER ? "Number" : k == JK_STRING ? "String" :
                     k == JK_MAP ? (weak ? "WeakMap" : "Map") : k == JK_SET ? (weak ? "WeakSet" : "Set") : k == JK_ARRAYBUFFER ? "ArrayBuffer" :
                     k == JK_ERROR ? "Error" : "Object");
    push(*out, ']');
}

/* an iterator's next gave no object: "Iterator result 5 is not an object" */
static jv js_result_error(js_vm *vm, jv r) {
    if (vm->throwing) return JV_HOLE;
    vector<char> m;
    js_put(&m, "Iterator result ");
    js_value_text(vm, r, &m);
    js_put(&m, " is not an object");
    return js_throw_chars(vm, vm->type_error_proto, &m);
}

/* the site of the instruction at pc, found among vm->sites (in pc order): 1 when there is one */
static int js_site_at(js_vm *vm, uint32_t pc, js_site *out) {
    size_t lo = 0, hi = len(vm->sites);
    while (lo < hi) {
        size_t mid = lo + (hi - lo) / 2;
        if (vm->sites[mid].pc < pc) lo = mid + 1;
        else hi = mid;
    }
    if (lo >= len(vm->sites) || vm->sites[lo].pc != pc) return 0;
    *out = vm->sites[lo];
    return 1;
}

/* the name a site gives its expression: V8's own for the bindings it makes (".for",
   ".catch"), its text printed again, else the value's default name */
static void js_site_name(js_vm *vm, js_site s, int have, jv v, vector<char> *out) {
    if (have && (s.kind & JSS_DOTFOR)) { js_put(out, ".for"); return; }
    if (have && (s.kind & JSS_DOTCATCH)) { js_put(out, ".catch"); return; }
    if (have && (s.kind & JSS_DEFAULTED)) { js_put(out, "(intermediate value)(intermediate value)(intermediate value)"); return; }
    if (have && !(s.kind & JSS_PLAIN) && js_site_text(vm, s, out)) return;
    js_value_name(vm, v, out);
}
/* the expression an error of the code at pc (0: a native's) is about, as V8's call printer writes it, v by itself when
   it finds none there; and what the printer took the error for: a call's, an iteration's, an async one's */
enum { JSH_CALL = 1, JSH_ITER = 2, JSH_ASYNC = 4 };
static int js_hinted(js_vm *vm, uint32_t pc, jv v, vector<char> *m) {
    js_site s = { 0, 0, 0, 0 };
    int hint = 0;
    size_t n0 = len(*m);
    if (pc && js_site_at(vm, pc, &s) && !(s.kind & JSS_PLAIN)) {
        if (s.kind & JSS_ITERATED) hint = (s.kind & JSS_AWAITED) ? JSH_ASYNC : JSH_ITER;
        if (s.kind & JSS_DOTFOR) { hint = JSH_ITER; js_put(m, ".for"); }
        else if (s.kind & JSS_INTERMEDIATE) {
            js_put(m, "yield* ");
            for (uint32_t i = 0; i <= s.kind >> JSS_FOLLOW; i++) js_put(m, "(intermediate value)");
        } else if (js_site_text(vm, s, m) == 2) hint |= JSH_CALL;
    }
    if (len(*m) == n0) js_value_name(vm, v, m);
    return hint;
}
/* the error's words by that hint: plain, when it is no iteration's */
static void js_put_hint(int hint, const char *plain, vector<char> *m) {
    if (!(hint & (JSH_ITER | JSH_ASYNC))) { js_put(m, plain); return; }
    if (hint & JSH_CALL) js_put(m, " is not a function or its return value");
    if (hint & JSH_ASYNC) js_put(m, " is not async iterable");
    else js_put(m, " is not iterable");
}

/* a call's (or new's) callee that is no function: "f.reset is not a function" */
static jv js_call_error(js_vm *vm, uint32_t pc, jv callee, int construct) {
    if (vm->throwing) return JV_HOLE;
    js_site cs = { 0, 0, 0, 0 };
    if (pc && js_site_at(vm, pc, &cs) && (cs.kind & JSS_APPLIED))
        return construct ? js_value_error(vm, "", callee, " is not a constructor") : js_not_applied(vm, "apply", callee);
    vector<char> m;
    int hint = js_hinted(vm, pc, callee, &m);
    if (construct) js_put(&m, " is not a constructor");
    else js_put_hint(hint, " is not a function", &m);
    return js_throw_chars(vm, vm->type_error_proto, &m);
}

jv js_not_applied(js_vm *vm, const char *which, jv v) {
    if (vm->throwing) return JV_HOLE;
    vector<char> m;
    js_put(&m, "Function.prototype.");
    js_put(&m, which);
    js_put(&m, " was called on ");
    js_value_text(vm, v, &m);
    js_put(&m, v == JV_NULL ? ", which is null" : jv_is_obj(v) ? ", which is an object" : v == JV_UNDEF && vm->host ? ", which is " : ", which is a ");
    if (v != JV_NULL && !jv_is_obj(v)) js_str_to_utf8(vm, js_typeof(vm, v), &m);
    js_put(&m, " and not a function");
    return js_throw_chars(vm, vm->type_error_proto, &m);
}

jv js_caller_not_function(js_vm *vm, jv v) {
    if (vm->throwing) return JV_HOLE;
    size_t nc = len(vm->ncalls);
    int by_script = !nc || (vm->ncalls[nc - 1].frames & ~JS_PC_NATIVE) != vm->nframes;      /* (else a native's callback: no call of a script's names it) */
    if (vm->nframes && by_script) {
        /* the script's frame, its pc past the call that reached the native */
        uint32_t pc = vm->frames[vm->nframes - 1].pc & ~JS_PC_NATIVE, at = 0;
        if (pc >= 3 && (vm->code[pc - 3] == OP_CALL || vm->code[pc - 3] == OP_CALL0)) at = pc - 3;
        else if (pc >= 1 && vm->code[pc - 1] == OP_CALL_ARR) at = pc - 1;
        js_site s = { 0, 0, 0, 0 };
        if (at && js_site_at(vm, at, &s) && (s.kind & JSS_KIND) == JSS_CALL) return js_call_error(vm, at, v, 0);
    }
    return js_not_function(vm, v);
}

/* a class's constructor called without new: V8 names the class, or says it has none */
static jv js_class_call_error(js_vm *vm, uint32_t c) {
    if (vm->throwing) return JV_HOLE;
    uint32_t name = vm->objs[c].kind == JK_CLOSURE ? vm->funcs[vm->objs[c].a].name : 0;
    vector<char> m;
    if (name && vm->strs[name].len) {
        js_put(&m, "Class constructor ");
        js_str_to_utf8(vm, name, &m);
        js_put(&m, " cannot be invoked without 'new'");
    } else js_put(&m, "Class constructors cannot be invoked without 'new'");
    return js_throw_chars(vm, vm->type_error_proto, &m);
}

/* key in v, v no object: "Cannot use 'in' operator to search for 'x' in 5" */
static jv js_in_error(js_vm *vm, jv key, jv v) {
    if (vm->throwing) return JV_HOLE;
    vector<char> m;
    js_put(&m, "Cannot use 'in' operator to search for '");
    js_value_text(vm, key, &m);
    js_put(&m, "' in ");
    js_value_text(vm, v, &m);
    return js_throw_chars(vm, vm->type_error_proto, &m);
}

/* class extends a value that is no constructor (proto 0), or whose prototype is neither an
   object nor null (proto 1, v that prototype) */
static jv js_extends_error(js_vm *vm, jv v, int proto) {
    if (vm->throwing) return JV_HOLE;
    vector<char> m;
    js_put(&m, proto ? "Class extends value does not have valid prototype property " : "Class extends value ");
    js_value_text(vm, v, &m);
    if (!proto) js_put(&m, " is not a constructor or null");
    return js_throw_chars(vm, vm->type_error_proto, &m);
}

/* super(...) whose parent is no constructor: "Super constructor null of A is not a constructor" */
static jv js_ctx_get(js_vm *vm, uint32_t fi, uint32_t what);
enum { JCX_THIS, JCX_NEWT, JCX_FN };
static jv js_super_error(js_vm *vm, uint32_t func, jv parent) {
    if (vm->throwing) return JV_HOLE;
    uint32_t name = vm->funcs[func].name;
    vector<char> m;
    js_put(&m, "Super constructor ");
    /* V8 names a function by its name (none: null), any other value by its text */
    uint32_t pk = jv_is_obj(parent) ? vm->objs[jv_idx(parent)].kind : JK_FREE;
    if (pk == JK_CLOSURE || pk == JK_NATIVE || pk == JK_BOUND) {
        uint32_t pn = pk == JK_CLOSURE ? vm->funcs[vm->objs[jv_idx(parent)].a].name : pk == JK_NATIVE ? vm->objs[jv_idx(parent)].c : 0;
        if (pn && vm->strs[pn].len) js_str_to_utf8(vm, pn, &m);
        else js_put(&m, "null");
    } else js_value_text(vm, parent, &m);
    js_put(&m, " of ");
    if (name && vm->strs[name].len) js_str_to_utf8(vm, name, &m);
    else js_put(&m, "anonymous class");
    js_put(&m, " is not a constructor");
    return js_throw_chars(vm, vm->type_error_proto, &m);
}

/* the interpreter's call instruction op that cannot be made, its frame fi's pc past its
   operands: super(...)'s error, else the call's or new's at the instruction's site. Its
   arguments few, so that js_run's hot paths keep their registers */
static void js_call_fail(js_vm *vm, uint32_t op, uint32_t fi, jv callee) {
    uint32_t pc = vm->frames[fi].pc & ~JS_PC_NATIVE;
    if (op == OP_SUPER_CALL || op == OP_SUPER_CALL_ARR) {
        uint32_t me = jv_idx(js_ctx_get(vm, fi, JCX_FN));
        js_super_error(vm, vm->objs[me].a, callee);
        return;
    }
    js_call_error(vm, op == OP_CALL_ARR || op == OP_NEW_ARR ? pc - 1 : pc - 3, callee, op == OP_NEW || op == OP_NEW_ARR);
}

static jv js_destructure_error(js_vm *vm, js_site s, jv v, uint32_t key);
/* a value its site iterates that is not iterable (pc 0: a native's): V8's words for each
   way to iterate one */
static jv js_not_iterable(js_vm *vm, jv v, uint32_t pc) {
    if (vm->throwing) return JV_HOLE;
    js_site s = { 0, 0, 0, 0 };
    int have = pc && js_site_at(vm, pc, &s);
    uint32_t k = have ? s.kind & JSS_KIND : 0xFFu;
    vector<char> m;
    if (k == JSS_SPREAD_CALL) {
        if (!jv_is_nullish(v)) {
            js_put(&m, "Spread syntax requires ...iterable[Symbol.iterator] to be a function");
            return js_throw_chars(vm, vm->type_error_proto, &m);
        }
        js_site_name(vm, s, have, v, &m);
        js_put(&m, v == JV_NULL ? " is not iterable (cannot read property null)" : " is not iterable (cannot read property undefined)");
        return js_throw_chars(vm, vm->type_error_proto, &m);
    }
    if (k == JSS_DESTRUCT_ARR && (s.kind & JSS_NOSYM)) {
        /* an array pattern that is a property's value in a pattern V8 names: undefined and null as a property's read */
        if (jv_is_nullish(v)) return js_destructure_error(vm, s, v, JS_KEY_ITERATOR);
        js_site_name(vm, s, have, v, &m);
        js_put(&m, " is not iterable (cannot read property Symbol(Symbol.iterator))");
        return js_throw_chars(vm, vm->type_error_proto, &m);
    }
    int hint = js_hinted(vm, pc, v, &m);
    js_put_hint(hint, " is not iterable (cannot read property Symbol(Symbol.iterator))", &m);
    return js_throw_chars(vm, vm->type_error_proto, &m);
}

/* an object pattern's value undefined or null, its first key (0: none): "Cannot
   destructure property 'a' of 'obj.u' as it is undefined." */
static jv js_destructure_error(js_vm *vm, js_site s, jv v, uint32_t key) {
    if (vm->throwing) return JV_HOLE;
    vector<char> name, m;
    js_site_name(vm, s, 1, v, &name);
    js_put(&m, "Cannot destructure ");
    if (key) {
        js_put(&m, "property '");
        js_str_to_utf8(vm, js_key_name(vm, key), &m);
        js_put(&m, "' of ");
    }
    push(m, '\'');
    append_range(m, data(name), len(name));
    js_put(&m, v == JV_NULL ? "' as it is null." : "' as it is undefined.");
    return js_throw_chars(vm, vm->type_error_proto, &m);
}

/* the interpreter's own: a nullish value read at an object pattern's first key (the read
   at site_pc) or checked for one (key 0), thrown in V8's words: 1; 0 when the instruction
   is no pattern's (kept out of js_run, whose registers its hot paths want) */
static int js_destructure_at(js_vm *vm, uint32_t site_pc, jv v, uint32_t key) {
    js_site s = { 0, 0, 0, 0 };
    if (!js_site_at(vm, site_pc, &s) || (s.kind & JSS_KIND) != JSS_DESTRUCT_OBJ) return 0;
    js_destructure_error(vm, s, v, key);
    return 1;
}

/* ---- conversions ---- */

int js_truthy(js_vm *vm, jv v) {
    if (jv_is_num(v)) { double d = jv_dbl(v); return d == d && d != 0; }
    if (jv_is_str(v)) return vm->strs[jv_idx(v)].len > 0;
    if (jv_is_big(v)) return !js_big_is_zero(vm, v);
    if (jv_is_obj(v) || jv_is_sym(v)) return 1;
    return v == JV_TRUE;
}

/* ---- symbols ---- */

uint32_t js_sym_new(js_vm *vm, uint32_t desc) {
    js_sym y = { desc, 0 };
    push(vm->syms, y);
    return (uint32_t)(len(vm->syms) - 1);
}
uint32_t js_sym_text(js_vm *vm, uint32_t sym) {
    uint32_t d = vm->syms[sym].desc;
    uint32_t t = js_str_concat(vm, js_str_ascii(vm, "Symbol("), d ? d : A_EMPTY);
    return js_str_concat(vm, t, js_str_ascii(vm, ")"));
}
uint32_t js_key_name(js_vm *vm, uint32_t key) {
    if (js_key_is_sym(key)) return js_sym_text(vm, key & ~JS_SYM_KEY);
    return key;
}
uint32_t js_prop_key(js_vm *vm, jv v, int *ok) {
    *ok = 1;
    if (jv_is_sym(v)) return JS_SYM_KEY | jv_idx(v);
    if (jv_is_obj(v)) {
        jv p = js_to_primitive(vm, v, 1);
        if (vm->throwing) { *ok = 0; return 0; }
        if (jv_is_sym(p)) return JS_SYM_KEY | jv_idx(p);
        v = p;
    }
    uint32_t s = js_to_string(vm, v);
    if (!s) { *ok = 0; return 0; }
    return js_atom(vm, s);
}

int32_t js_to_int32(double d) {
    if (d != d || d == INFINITY || d == -INFINITY) return 0;
    if (d >= -2147483648.0 && d <= 2147483647.0) return (int32_t)d;
    double m = fmod(trunc(d), 4294967296.0);
    if (m < 0) m += 4294967296.0;
    return (int32_t)(uint32_t)m;
}

static int js_is_ws(uint32_t c) {
    return c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == 0x0B || c == 0x0C || c == 0xA0 || c == 0xFEFF || c == 0x2028 ||
           c == 0x2029 || (c >= 0x2000 && c <= 0x200A) || c == 0x3000 || c == 0x1680 || c == 0x202F || c == 0x205F;
}

/* StringToNumber: white space trimmed; decimal, Infinity, or 0x / 0o / 0b; else NaN */
double js_str_to_num(js_vm *vm, uint32_t s) {
    js_str_flatten(vm, s);
    uint32_t o = vm->strs[s].off, n = vm->strs[s].len, i = 0;
    while (i < n && js_is_ws(vm->units[o + i])) i++;
    while (n > i && js_is_ws(vm->units[o + n - 1])) n--;
    if (i == n) return 0;
    char buf[400];
    uint32_t k = 0;
    for (uint32_t j = i; j < n; j++) {
        uint16_t c = vm->units[o + j];
        if (c > 127 || k + 1 >= sizeof buf) return NAN;
        buf[k++] = (char)c;
    }
    buf[k] = 0;
    if (k > 2 && buf[0] == '0' && (buf[1] == 'x' || buf[1] == 'X' || buf[1] == 'o' || buf[1] == 'O' || buf[1] == 'b' || buf[1] == 'B')) {
        int base = buf[1] == 'x' || buf[1] == 'X' ? 16 : buf[1] == 'o' || buf[1] == 'O' ? 8 : 2;
        double v = 0;
        for (uint32_t j = 2; j < k; j++) {
            char c = buf[j];
            int d = c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : 99;
            if (d >= base) return NAN;
            v = v * base + d;
        }
        return v;
    }
    const char *p = buf;
    int neg = 0;
    if (*p == '+' || *p == '-') { neg = *p == '-'; p++; }
    if (strcmp(p, "Infinity") == 0) return neg ? -INFINITY : INFINITY;
    /* only what a numeric literal allows: digits, one point, an exponent */
    int digits = 0, point = 0, expo = 0;
    for (const char *q = p; *q; q++) {
        if (*q >= '0' && *q <= '9') digits = 1;
        else if (*q == '.' && !point && !expo) point = 1;
        else if ((*q == 'e' || *q == 'E') && digits && !expo) { expo = 1; if (q[1] == '+' || q[1] == '-') q++; if (!(q[1] >= '0' && q[1] <= '9')) return NAN; }
        else return NAN;
    }
    if (!digits) return NAN;
    double v = strtod(p, 0);
    return neg ? -v : v;
}

/* Number::toString: the shortest digits that read back as the same number */
void js_num_format(double d, char *buf, size_t cap) {
    if (d != d) { snprintf(buf, cap, "NaN"); return; }
    if (d == 0) { snprintf(buf, cap, "0"); return; }
    if (d == INFINITY) { snprintf(buf, cap, "Infinity"); return; }
    if (d == -INFINITY) { snprintf(buf, cap, "-Infinity"); return; }
    if (d == trunc(d) && fabs(d) < 1e21) {
        if (fabs(d) < 9007199254740992.0) { snprintf(buf, cap, "%lld", (long long)d); return; }
    }
    char tmp[40];
    int prec = 1;
    for (; prec <= 17; prec++) {
        snprintf(tmp, sizeof tmp, "%.*e", prec - 1, d);
        if (strtod(tmp, 0) == d) break;
    }
    /* tmp: [-]D.DDDDe[+-]XX: its digits and its exponent */
    char digs[24];
    int nd = 0, neg = 0, i = 0;
    if (tmp[0] == '-') { neg = 1; i = 1; }
    for (; tmp[i] && tmp[i] != 'e'; i++) if (tmp[i] >= '0' && tmp[i] <= '9') digs[nd++] = tmp[i];
    int e10 = atoi(tmp + i + 1);
    while (nd > 1 && digs[nd - 1] == '0') nd--;
    int n = e10 + 1;              /* the decimal point's place, after n digits */
    size_t k = 0;
    char out[64];
    if (neg) out[k++] = '-';
    if (nd <= n && n <= 21) {
        for (int j = 0; j < nd; j++) out[k++] = digs[j];
        for (int j = nd; j < n; j++) out[k++] = '0';
    } else if (0 < n && n <= 21) {
        for (int j = 0; j < n; j++) out[k++] = digs[j];
        out[k++] = '.';
        for (int j = n; j < nd; j++) out[k++] = digs[j];
    } else if (-6 < n && n <= 0) {
        out[k++] = '0';
        out[k++] = '.';
        for (int j = 0; j < -n; j++) out[k++] = '0';
        for (int j = 0; j < nd; j++) out[k++] = digs[j];
    } else {
        out[k++] = digs[0];
        if (nd > 1) {
            out[k++] = '.';
            for (int j = 1; j < nd; j++) out[k++] = digs[j];
        }
        out[k++] = 'e';
        out[k++] = n - 1 < 0 ? '-' : '+';
        int ex = n - 1 < 0 ? -(n - 1) : n - 1;
        char eb[8];
        int en = snprintf(eb, sizeof eb, "%d", ex);
        for (int j = 0; j < en; j++) out[k++] = eb[j];
    }
    out[k] = 0;
    snprintf(buf, cap, "%s", out);
}

uint32_t js_num_to_str(js_vm *vm, double d) {
    if (d >= 0 && d < 10 && d == trunc(d)) return vm->digit_strs[(int)d];
    /* an integer's digits written here (snprintf's are slower), the small ones' strings kept */
    if (d == trunc(d) && fabs(d) < 9007199254740992.0 && !(d == 0 && signbit(d))) {
        if (d >= 0 && d < 1024) {
            uint32_t k = (uint32_t)d;
            if (vm->int_strs[k]) return vm->int_strs[k];
        }
        char buf[24];
        uint32_t at = sizeof buf;
        int64_t v = (int64_t)d;
        uint64_t u = v < 0 ? (uint64_t)(-v) : (uint64_t)v;
        buf[--at] = 0;
        do { buf[--at] = (char)('0' + u % 10); u /= 10; } while (u);
        if (v < 0) buf[--at] = '-';
        uint32_t s = js_str_utf8(vm, buf + at, sizeof buf - 1 - at);
        if (d >= 0 && d < 1024) vm->int_strs[(uint32_t)d] = s;
        return s;
    }
    char buf[64];
    js_num_format(d, buf, sizeof buf);
    return js_str_ascii(vm, buf);
}

/* a value no conversion takes: a TypeError, in the words of the page's member where one converts its argument */
static jv js_unconverted(js_vm *vm, const char *what) {
    return vm->host && js_host_unconverted(vm, what) ? JV_HOLE : js_throw_msg(vm, vm->type_error_proto, what);
}

jv js_to_primitive(js_vm *vm, jv v, int hint_string) {
    if (!jv_is_obj(v)) return v;
    /* the object's Symbol.toPrimitive, given the hint (a Date's: "default" read as "string") */
    {
        jv ex = js_get(vm, v, JS_SYM_KEY | JSYM_TO_PRIMITIVE);
        if (vm->throwing) return JV_HOLE;
        if (!jv_is_nullish(ex)) {
            if (!js_is_callable(vm, ex)) return js_throw_msg(vm, vm->type_error_proto, "Symbol.toPrimitive is not a function");
            jv hint[1] = { jv_str(hint_string > 0 ? A_STRING : hint_string == 0 ? A_NUMBER : A_DEFAULT) };
            jv r = js_call(vm, ex, v, hint, 1);
            if (vm->throwing) return JV_HOLE;
            if (jv_is_obj(r)) return js_unconverted(vm, "Cannot convert object to primitive value");
            return r;
        }
    }
    return js_ordinary_to_primitive(vm, v, hint_string > 0);
}

/* OrdinaryToPrimitive (ECMA-262 7.1.1.1): toString then valueOf (string_first), or the other way */
jv js_ordinary_to_primitive(js_vm *vm, jv v, int string_first) {
    uint32_t first = string_first ? A_TOSTRING : A_VALUEOF, second = string_first ? A_VALUEOF : A_TOSTRING;
    for (int pass = 0; pass < 2; pass++) {
        jv f = js_get(vm, v, pass ? second : first);
        if (vm->throwing) return JV_HOLE;
        if (js_is_callable(vm, f)) {
            jv r = js_call(vm, f, v, 0, 0);
            if (vm->throwing) return JV_HOLE;
            if (!jv_is_obj(r)) return r;
        }
    }
    return js_unconverted(vm, "Cannot convert object to primitive value");
}

double js_to_number(js_vm *vm, jv v) {
    if (jv_is_num(v)) return jv_dbl(v);
    if (v == JV_UNDEF || v == JV_HOLE) return NAN;
    if (v == JV_NULL || v == JV_FALSE) return 0;
    if (v == JV_TRUE) return 1;
    if (jv_is_str(v)) return js_str_to_num(vm, jv_idx(v));
    if (jv_is_sym(v)) { js_unconverted(vm, "Cannot convert a Symbol value to a number"); return NAN; }
    if (jv_is_big(v)) { js_unconverted(vm, "Cannot convert a BigInt value to a number"); return NAN; }
    jv p = js_to_primitive(vm, v, 0);
    if (vm->throwing) return NAN;
    return js_to_number(vm, p);
}

uint32_t js_to_string(js_vm *vm, jv v) {
    if (jv_is_str(v)) return jv_idx(v);
    if (jv_is_num(v)) return js_num_to_str(vm, jv_dbl(v));
    if (v == JV_UNDEF || v == JV_HOLE) return A_UNDEFINED;
    if (v == JV_NULL) return A_NULL;
    if (v == JV_TRUE) return A_TRUE;
    if (v == JV_FALSE) return A_FALSE;
    if (jv_is_sym(v)) { js_unconverted(vm, "Cannot convert a Symbol value to a string"); return 0; }
    if (jv_is_big(v)) return js_big_to_string(vm, v, 10);
    jv p = js_to_primitive(vm, v, 1);
    if (vm->throwing) return 0;
    return js_to_string(vm, p);
}

jv js_to_object(js_vm *vm, jv v) {
    if (jv_is_obj(v)) return v;
    if (jv_is_nullish(v) || v == JV_HOLE) return js_throw_msg(vm, vm->type_error_proto, "Cannot convert undefined or null to object");
    uint32_t kind = jv_is_num(v) ? JK_NUMBER : jv_is_str(v) ? JK_STRING : jv_is_sym(v) ? JK_SYMBOL : jv_is_big(v) ? JK_BIGINT : JK_BOOLEAN;
    uint32_t proto = kind == JK_NUMBER ? vm->number_proto : kind == JK_STRING ? vm->string_proto : kind == JK_SYMBOL ? vm->symbol_proto :
                     kind == JK_BIGINT ? vm->bigint_proto : vm->boolean_proto;
    uint32_t o = js_obj_new(vm, kind, proto);
    vm->objs[o].x = v;
    return jv_obj(o);
}

int js_is_callable(js_vm *vm, jv v) {
    if (!jv_is_obj(v)) return 0;
    uint32_t k = vm->objs[jv_idx(v)].kind;
    return k == JK_CLOSURE || k == JK_NATIVE || k == JK_BOUND || (k == JK_PROXY && vm->objs[jv_idx(v)].c);
}

int js_is_constructor(js_vm *vm, jv v) {
    for (int d = 0; d < JS_PROTO_MAX && jv_is_obj(v); d++) {
        uint32_t o = jv_idx(v), k = vm->objs[o].kind;
        if (k == JK_CLOSURE) return !(vm->funcs[vm->objs[o].a].flags & (JF_ARROW | JF_METHOD | JF_GENERATOR | JF_ASYNC));
        /* a native constructor has a prototype of its own (the natives' methods none), Proxy aside */
        if (k == JK_NATIVE) return vm->objs[o].a == vm->proxy_first + JPX_PROXY || js_shape_find(vm, vm->objs[o].shape, A_PROTOTYPE) != 0;
        if (k == JK_BOUND) { v = jv_obj(vm->objs[o].a); continue; }
        if (k == JK_PROXY && vm->objs[o].c) {
            /* a script's: known since it was made (2 a constructor, 4 none), however long its chain; the host's: its target */
            if (vm->objs[o].c & 6) return (vm->objs[o].c & 2) != 0;
            v = jv_obj(vm->objs[o].a);
            continue;
        }
        return 0;
    }
    return 0;
}

uint32_t js_typeof(js_vm *vm, jv v) {
    if (jv_is_num(v)) return A_NUMBER;
    if (jv_is_str(v)) return A_STRING;
    if (v == JV_TRUE || v == JV_FALSE) return A_BOOLEAN;
    if (v == JV_UNDEF || v == JV_HOLE) return A_UNDEFINED;
    if (v == JV_NULL) return A_OBJECT;
    if (jv_is_sym(v)) return A_SYMBOL;
    if (jv_is_big(v)) return A_BIGINT;
    return js_is_callable(vm, v) ? A_FUNCTION : A_OBJECT;
}

int js_strict_eq(js_vm *vm, jv a, jv b) {
    if (jv_is_num(a) && jv_is_num(b)) return jv_dbl(a) == jv_dbl(b);
    if (jv_is_str(a) && jv_is_str(b)) return js_str_eq(vm, jv_idx(a), jv_idx(b));
    if (jv_is_big(a) && jv_is_big(b)) return js_big_eq(vm, a, b);
    return a == b;
}

int js_same_value_zero(js_vm *vm, jv a, jv b) {
    if (jv_is_num(a) && jv_is_num(b)) {
        double x = jv_dbl(a), y = jv_dbl(b);
        return x == y || (x != x && y != y);
    }
    return js_strict_eq(vm, a, b);
}

int js_loose_eq(js_vm *vm, jv a, jv b) {
    for (int guard = 0; guard < 4; guard++) {
        if ((jv_is_num(a) && jv_is_num(b)) || (jv_is_str(a) && jv_is_str(b)) || (jv_is_obj(a) && jv_is_obj(b))) return js_strict_eq(vm, a, b);
        if (jv_is_sym(a) && jv_is_sym(b)) return a == b;
        if (jv_is_nullish(a) || jv_is_nullish(b)) return jv_is_nullish(a) && jv_is_nullish(b);
        /* a BigInt against a BigInt, a number (by value), a string (its digits, else unequal) */
        if (jv_is_big(a) && jv_is_big(b)) return js_big_eq(vm, a, b);
        if (jv_is_big(a) && jv_is_num(b)) return js_big_cmp_num(vm, a, jv_dbl(b)) == 0;
        if (jv_is_num(a) && jv_is_big(b)) return js_big_cmp_num(vm, b, jv_dbl(a)) == 0;
        if (jv_is_big(a) && jv_is_str(b)) { jv x = js_big_parse(vm, jv_idx(b), 0); return x != JV_HOLE && js_big_eq(vm, a, x); }
        if (jv_is_str(a) && jv_is_big(b)) { jv x = js_big_parse(vm, jv_idx(a), 0); return x != JV_HOLE && js_big_eq(vm, x, b); }
        if (jv_is_bool(a)) { a = jv_num(a == JV_TRUE ? 1 : 0); continue; }
        if (jv_is_bool(b)) { b = jv_num(b == JV_TRUE ? 1 : 0); continue; }
        if (jv_is_num(a) && jv_is_str(b)) return jv_dbl(a) == js_str_to_num(vm, jv_idx(b));
        if (jv_is_str(a) && jv_is_num(b)) return js_str_to_num(vm, jv_idx(a)) == jv_dbl(b);
        if (jv_is_obj(a)) { a = js_to_primitive(vm, a, -1); if (vm->throwing) return 0; continue; }
        if (jv_is_obj(b)) { b = js_to_primitive(vm, b, -1); if (vm->throwing) return 0; continue; }
        return 0;
    }
    return 0;
}

/* ---- property access ---- */

/* ---- a function's own properties as the engine keeps them ----
   A closure's and a native's length and name, a sloppy function's arguments and caller and a constructor's prototype
   (not yet made) are its own without its shape holding them, as V8's are accessors of the engine's: read (and the
   prototype made, in the shape, at its first reading) as asked. Length and name are read-only and configurable (a
   definition puts one in the shape, a deletion marks it gone: JO_FN_NOLENGTH, JO_FN_NONAME); arguments and caller
   neither writable nor configurable, never in the shape; the prototype writable, not configurable. A bound function
   has its length and name in its shape from its making. */

/* a function V8 gives arguments and caller of its own: a sloppy function that is neither an arrow, a method, a
   class's constructor, a generator nor async */
static int js_fn_sloppy(uint32_t ff) { return !(ff & (JF_STRICT | JF_ARROW | JF_METHOD | JF_CLASS_CTOR | JF_GENERATOR | JF_ASYNC | JF_GETTER | JF_TOPLEVEL)); }
/* a function with a prototype of its own: a constructor (a class's is made with its own) or a generator */
static int js_fn_constructs(uint32_t ff) { return (ff & JF_GENERATOR) || !(ff & (JF_ARROW | JF_METHOD | JF_ASYNC)); }
static int js_shape_live(js_vm *vm, uint32_t o, uint32_t atom) {
    uint32_t e = js_shape_find(vm, vm->objs[o].shape, atom);
    return e && vm->slots[vm->objs[o].slots + vm->shapes[e].slot] != JV_HOLE;
}

int js_fn_virtual(js_vm *vm, uint32_t o, uint32_t atom) {
    if (atom != A_LENGTH && atom != A_NAME && atom != A_PROTOTYPE && atom != A_ARGUMENTS && atom != A_CALLER) return 0;
    uint32_t k = vm->objs[o].kind;
    if (k != JK_CLOSURE && k != JK_NATIVE) return 0;
    uint32_t ff = k == JK_CLOSURE ? vm->funcs[vm->objs[o].a].flags : 0;
    if (atom == A_ARGUMENTS || atom == A_CALLER) return k == JK_CLOSURE && !vm->host && js_fn_sloppy(ff);    /* (a page's: js_fn_restricted) */
    if (js_shape_live(vm, o, atom)) return 0;
    if (atom == A_LENGTH) return !(vm->objs[o].flags & JO_FN_NOLENGTH);
    if (atom == A_NAME) return !(vm->objs[o].flags & JO_FN_NONAME);
    return k == JK_CLOSURE && js_fn_constructs(ff);
}

/* a sloppy function's arguments or caller (V8's FunctionArgumentsGetter, FunctionCallerGetter): of its newest call
   running, a new arguments object of what it was given, and the function that called it -- the scripts' code passed
   over, none when that one is strict; null when it is not running */
static jv js_fn_frame_prop(js_vm *vm, uint32_t o, uint32_t atom) {
    for (uint32_t fi = vm->nframes; fi-- > 0;) {
        if (vm->frames[fi].callee != o || vm->frames[fi].gen) continue;
        if (atom == A_ARGUMENTS) {
            js_frame fr = vm->frames[fi];
            uint32_t arr = js_array_new(vm, 0), n = fr.argc;
            if (fr.args) for (uint32_t i = 0; i < vm->objs[fr.args].b; i++) js_array_push(vm, arr, js_array_get(vm, fr.args, i));
            else {
                /* its parameters' slots (their values now: a parameter kept in an environment has its slot's first
                   value, as V8's context-allocated ones), then what it was given past them, kept above its slots */
                uint32_t np = vm->funcs[fr.func].nparams, ns = vm->funcs[fr.func].nslots, top = ns > np ? ns : np;
                for (uint32_t i = 0; i < n; i++) js_array_push(vm, arr, vm->stack[fr.base + (i < np ? i : top + i - np)]);
            }
            uint32_t a = js_obj_new(vm, JK_ARGUMENTS, vm->object_proto);
            vm->objs[a].a = arr;
            js_define(vm, a, A_LENGTH, jv_num(vm->objs[arr].b), JS_SHAPE_HIDDEN);
            js_define(vm, a, JS_KEY_ITERATOR, jv_obj(vm->array_values), JS_SHAPE_HIDDEN);
            js_define(vm, a, A_CALLEE, jv_obj(o), JS_SHAPE_HIDDEN);
            return jv_obj(a);
        }
        for (uint32_t ci = fi; ci-- > 0;) {
            uint32_t cf = vm->frames[ci].callee, ff = vm->funcs[vm->frames[ci].func].flags;
            if ((ff & JF_TOPLEVEL) || !cf || vm->objs[cf].kind != JK_CLOSURE) continue;
            return (ff & JF_STRICT) ? JV_NULL : jv_obj(cf);
        }
        return JV_NULL;
    }
    return JV_NULL;
}

jv js_fn_restricted(js_vm *vm, jv f, uint32_t atom) {
    if (!jv_is_obj(f) || vm->objs[jv_idx(f)].kind != JK_CLOSURE || !js_fn_sloppy(vm->funcs[vm->objs[jv_idx(f)].a].flags)) return JV_HOLE;
    return js_fn_frame_prop(vm, jv_idx(f), atom);
}

int js_fn_lazy(js_vm *vm, uint32_t o, uint32_t atom, jv *out) {
    if (!js_fn_virtual(vm, o, atom)) return 0;
    uint32_t k = vm->objs[o].kind;
    if (k == JK_CLOSURE) {
        js_func f = vm->funcs[vm->objs[o].a];
        if (atom == A_ARGUMENTS || atom == A_CALLER) { *out = js_fn_frame_prop(vm, o, atom); return 1; }
        if (atom == A_PROTOTYPE) {
            uint32_t p;
            if (f.flags & JF_GENERATOR) p = js_obj_new(vm, JK_PLAIN, (f.flags & JF_ASYNC) ? vm->async_generator_proto : vm->generator_proto);
            else {
                p = js_obj_new(vm, JK_PLAIN, vm->object_proto);
                js_define(vm, p, A_CONSTRUCTOR, jv_obj(o), JS_SHAPE_HIDDEN);
            }
            js_define(vm, o, A_PROTOTYPE, jv_obj(p), JS_SHAPE_HIDDEN | JS_SHAPE_FIXED);
            *out = jv_obj(p);
            return 1;
        }
        if (atom == A_LENGTH) { *out = jv_num(f.arity); return 1; }
        *out = jv_str((f.flags & JF_ANONYM) ? js_atom_ascii(vm, "anonymous") : f.name ? f.name : A_EMPTY);
        return 1;
    }
    if (atom == A_LENGTH) { *out = jv_num(vm->objs[o].b); return 1; }
    *out = jv_str(vm->objs[o].c ? vm->objs[o].c : A_EMPTY);
    return 1;
}
static int js_func_lazy(js_vm *vm, uint32_t o, uint32_t atom, jv *out) { return js_fn_lazy(vm, o, atom, out); }

/* the row of the host's table that answers an accessor (a member not yet made, or one whose getter (put: setter) is
   still the table's own): 0 for none */
static uint32_t js_acc_row(js_vm *vm, jv acc, int put) {
    if (jv_is_lazy(acc)) return jv_idx(acc);
    jv g = put ? (vm->objs[jv_idx(acc)].a ? jv_obj(vm->objs[jv_idx(acc)].a) : JV_UNDEF) : vm->objs[jv_idx(acc)].x;
    if (!jv_is_obj(g) || vm->objs[jv_idx(g)].kind != JK_NATIVE) return 0;
    uint32_t id = vm->objs[jv_idx(g)].a;
    if (!(id & JS_HOST_TABLE) || (id & 7) != (put ? JHT_SET : JHT_GET)) return 0;
    return (id & ~JS_HOST_TABLE) >> 3;
}

static jv js_call_getter(js_vm *vm, jv acc, jv receiver) {
    uint32_t row = js_acc_row(vm, acc, 0);
    if (row) return js_host_read(vm, row, receiver);
    jv g = vm->objs[jv_idx(acc)].x;
    if (!js_is_callable(vm, g)) return JV_UNDEF;
    return js_call(vm, g, receiver, 0, 0);
}

/* o's property atom, from o up its prototypes, with receiver as a getter's this; holder
   and where say where a plain data property was found (for the caches), or an accessor of the
   host's table (where its row, with JS_WHERE_ROW) */
#define JS_WHERE_ROW 0x80000000u
static jv js_obj_get(js_vm *vm, uint32_t o, uint32_t atom, jv receiver, uint32_t *holder, uint32_t *where) {
    uint32_t x = o;
    for (int depth = 0; x && depth < JS_PROTO_MAX; depth++) {
        uint32_t k = vm->objs[x].kind;
        /* a proxy, here or up the prototypes: its get, never cached (holder left unset) */
        if (k == JK_PROXY) return js_proxy_get(vm, x, atom, receiver);
        if (k == JK_TYPEDARRAY) {
            uint32_t i;
            if (js_atom_index(vm, atom, &i)) return i < vm->objs[x].b ? js_ta_get(vm, x, i) : JV_UNDEF;
        }
        if (k == JK_ARRAY) {
            if (atom == A_LENGTH) return jv_num(vm->objs[x].b);
            uint32_t i;
            if (js_atom_index(vm, atom, &i)) {
                if (i < vm->objs[x].b && vm->slots[vm->objs[x].a + i] != JV_HOLE) return vm->slots[vm->objs[x].a + i];
            }
        } else if (k == JK_STRING || k == JK_ARGUMENTS) {
            if (k == JK_STRING) {
                uint32_t s = jv_idx(vm->objs[x].x);
                if (atom == A_LENGTH) return jv_num(vm->strs[s].len);
                uint32_t i;
                if (js_atom_index(vm, atom, &i) && i < vm->strs[s].len) return jv_str(js_str_sub(vm, s, i, i + 1));
            } else {
                /* an arguments object's dense element (its length an ordinary property) */
                uint32_t arr = vm->objs[x].a;
                uint32_t i;
                if (js_atom_index(vm, atom, &i) && i < vm->objs[arr].b && vm->slots[vm->objs[arr].a + i] != JV_HOLE) {
                    uint32_t cell = js_args_cell(vm, x, i);
                    return cell ? vm->slots[cell - 1] : vm->slots[vm->objs[arr].a + i];
                }
            }
        } else if (vm->objs[x].flags & JO_EXOTIC) {
            jv v;
            uint32_t f;
            if (js_host_own(vm, x, atom, &v, &f)) return v;
            if (vm->throwing) return JV_HOLE;
        }
        uint32_t e = js_shape_find(vm, vm->objs[x].shape, atom);
        if (e) {
            jv v = vm->slots[vm->objs[x].slots + vm->shapes[e].slot];
            if (v != JV_HOLE) {
                if (vm->shapes[e].flags & JS_SHAPE_ACCESSOR) {
                    uint32_t row = js_acc_row(vm, v, 0);
                    if (!row) return js_call_getter(vm, v, receiver);
                    v = js_host_read(vm, row, receiver);
                    *holder = x;
                    *where = JS_WHERE_ROW | row;
                    return v;
                }
                if (jv_is_lazy(v)) v = js_host_make(vm, x, e);
                *holder = x;
                *where = e;
                return v;
            }
        }
        jv lz;
        if ((k == JK_CLOSURE || k == JK_NATIVE) && js_func_lazy(vm, x, atom, &lz)) return lz;
        x = vm->objs[x].proto;
    }
    return JV_UNDEF;
}

static uint32_t js_proto_of_primitive(js_vm *vm, jv v) {
    if (jv_is_num(v)) return vm->number_proto;
    if (jv_is_big(v)) return vm->bigint_proto;
    if (jv_is_str(v)) return vm->string_proto;
    if (jv_is_bool(v)) return vm->boolean_proto;
    if (jv_is_sym(v)) return vm->symbol_proto;
    return 0;
}

static jv js_get_from(js_vm *vm, jv objv, uint32_t atom, uint32_t *holder, uint32_t *where) {
    if (jv_is_obj(objv)) return js_obj_get(vm, jv_idx(objv), atom, objv, holder, where);
    if (jv_is_str(objv)) {
        uint32_t s = jv_idx(objv);
        if (atom == A_LENGTH) return jv_num(vm->strs[s].len);
        uint32_t i;
        if (js_atom_index(vm, atom, &i)) return i < vm->strs[s].len ? jv_str(js_str_sub(vm, s, i, i + 1)) : JV_UNDEF;
    }
    uint32_t p = js_proto_of_primitive(vm, objv);
    if (!p) {
        if (vm->throwing) return JV_HOLE;
        /* V8's: Symbol.iterator read from nothing is an iteration's error */
        if (atom == JS_KEY_ITERATOR) return js_not_iterable(vm, objv, 0);
        uint32_t m = js_str_concat(vm, js_str_ascii(vm, objv == JV_NULL ? "Cannot read properties of null (reading '" : "Cannot read properties of undefined (reading '"),
                                   js_str_concat(vm, js_key_name(vm, atom), js_str_ascii(vm, "')")));
        return js_throw(vm, jv_obj(js_error_new(vm, vm->type_error_proto, m)));
    }
    uint32_t h2 = 0, e2 = 0;
    return js_obj_get(vm, p, atom, objv, &h2, &e2);
}

jv js_get(js_vm *vm, jv obj, uint32_t atom) {
    uint32_t h = 0, e = 0;
    return js_get_from(vm, obj, atom, &h, &e);
}

/* the prototypes of o watched up to the holder h (0: every one), so that a cache may look past them: 0 when one of
   them answers for itself */
static int js_watch(js_vm *vm, uint32_t o, uint32_t h) {
    for (uint32_t p = vm->objs[o].proto, d = 0; p && d < JS_PROTO_MAX; p = vm->objs[p].proto, d++) {
        uint32_t k = vm->objs[p].kind;
        if ((k != JK_PLAIN && k != JK_HOST) || (vm->objs[p].flags & JO_NAMES_FIRST)) return 0;
        vm->objs[p].flags |= JO_WATCHED;
        if (p == h) return 1;
    }
    return !h;
}

/* a host object's property cached at ic (sh its shape before it was read): its own, or its prototypes', however far
   up (each then watched: js_touch), a value's slot or the row of the host's table that answers it, a field's its
   value's own slot. An accessor of the object's own only when it stays (not configurable, or the global's, watched) */
static void js_ic_fill(js_vm *vm, uint32_t ic, uint32_t o, uint32_t sh, uint32_t atom, uint32_t h, uint32_t e, int put) {
    uint32_t fl = vm->objs[o].flags, i;
    js_ic c = { sh, 0, 0, 0 };
    if (vm->objs[o].shape != sh || (fl & JO_NAMES_FIRST) || js_atom_index(vm, atom, &i)) return;
    uint32_t mine = js_shape_find(vm, sh, atom);
    if (h == o ? (e & JS_WHERE_ROW) && !((vm->shapes[mine].flags & JS_SHAPE_FIXED) || o == vm->global)
               : mine || !js_watch(vm, o, h)) return;
    if (e & JS_WHERE_ROW) {
        uint32_t row = e & ~JS_WHERE_ROW, key = put ? 0 : js_host_field(vm, row);
        uint32_t f = key ? js_shape_find(vm, sh, key) : 0;
        if (f) c.slot = vm->shapes[f].slot;
        else { c.holder = JS_IC_HOST; c.slot = row; }
        if (o == vm->global) vm->objs[o].flags |= JO_WATCHED;
    } else {
        if (h != o) { c.holder = h; c.hshape = vm->objs[h].shape; }
        c.slot = vm->shapes[e].slot;
    }
    vm->ics[ic] = c;
    vm->ic_host = 1;
}

/* a get, the cache at ic filled when a plain data property of the receiver or of its
   own prototype was found */
jv js_get_ic(js_vm *vm, jv obj, uint32_t atom, uint32_t ic) {
    uint32_t h = 0, e = 0;
    uint32_t sh0 = jv_is_obj(obj) ? vm->objs[jv_idx(obj)].shape : 0;
    jv v = js_get_from(vm, obj, atom, &h, &e);
    if (h && e && jv_is_obj(obj) && !vm->throwing) {
        uint32_t o = jv_idx(obj);
        uint32_t k = vm->objs[o].kind;
        if (k == JK_HOST || (e & JS_WHERE_ROW)) {
            if (k == JK_HOST || o == vm->global) js_ic_fill(vm, ic, o, sh0, atom, h, e, 0);
            return v;
        }
        /* an array's (a string's, an arguments') named property is in its shape like any
           object's: cached; its elements and length are not, and never reach here */
        uint32_t idx;
        int named = atom != A_LENGTH && !js_atom_index(vm, atom, &idx);
        if (named || (k != JK_ARRAY && k != JK_STRING && k != JK_ARGUMENTS)) {
            js_ic c;
            c.shape = vm->objs[o].shape;
            c.slot = vm->shapes[e].slot;
            if (h == o) { c.holder = 0; c.hshape = 0; vm->ics[ic] = c; }
            else if (h == vm->objs[o].proto && !(vm->objs[h].flags & JO_EXOTIC) && !js_shape_find(vm, c.shape, atom)) { c.holder = h; c.hshape = vm->objs[h].shape; vm->ics[ic] = c; }
        }
    }
    return v;
}

static int js_call_setter(js_vm *vm, jv acc, jv receiver, jv v) {
    uint32_t row = js_acc_row(vm, acc, 1);
    if (row) return js_host_write(vm, row, receiver, v);
    uint32_t s = vm->objs[jv_idx(acc)].a;
    if (!s) return 2;
    jv args[1] = { v };
    js_call(vm, jv_obj(s), receiver, args, 1);
    return !vm->throwing;
}

/* a [[Set]] o has no own property for, up its prototypes: a setter there called, a
   read-only property refusing (2), a proxy's own; -1 when none decides (the receiver's own
   property is then made). holder and where, when not 0, say which setter of the host's table it was */
static int js_proto_set(js_vm *vm, uint32_t o, uint32_t atom, jv v, jv objv, uint32_t *holder, uint32_t *where) {
    for (uint32_t p = vm->objs[o].proto, depth = 0; p && depth < JS_PROTO_MAX; p = vm->objs[p].proto, depth++) {
        if (vm->objs[p].kind == JK_PROXY) return js_proxy_set(vm, p, atom, v, objv);
        if (vm->objs[p].kind == JK_STRING && js_str_own(vm, jv_obj(p), atom)) return js_refuse(vm, JSR_READONLY, atom);
        if ((vm->objs[p].kind == JK_CLOSURE || vm->objs[p].kind == JK_NATIVE) && js_fn_virtual(vm, p, atom))
            return atom == A_PROTOTYPE && !(vm->objs[p].flags & JO_FROZEN) ? -1 : js_refuse(vm, JSR_READONLY, atom);
        uint32_t pe = js_shape_find(vm, vm->objs[p].shape, atom);
        if (!pe) continue;
        jv pv = vm->slots[vm->objs[p].slots + vm->shapes[pe].slot];
        if (pv == JV_HOLE) continue;                       /* deleted: not there */
        if (vm->shapes[pe].flags & JS_SHAPE_ACCESSOR) {
            uint32_t row = js_acc_row(vm, pv, 1);
            int r = js_call_setter(vm, pv, objv, v);
            if (row && holder) { *holder = p; *where = JS_WHERE_ROW | row; }
            return r == 2 ? js_refuse(vm, JSR_GETTER, atom) : r;
        }
        if ((vm->shapes[pe].flags & JS_SHAPE_READONLY) || (vm->objs[p].flags & JO_FROZEN)) return js_refuse(vm, JSR_READONLY, atom);
        return -1;                                         /* a data property: the receiver's own is made */
    }
    return -1;
}

/* element i of an array or an arguments object set, itself the receiver: its dense slot,
   its own attributes' element (a setter, a read-only one), a prototype's say, else a new
   element (refused on an object not extensible, past a read-only length): 1 set, 2
   refused (vm->refused says why), 0 thrown; -1 for an index too far past an array's end
   for its dense elements (a property of its shape) */
static int js_elem_set(js_vm *vm, uint32_t o, uint32_t i, uint32_t atom, jv v, jv objv) {
    uint32_t st = js_elem_store(vm, o), fl = vm->objs[o].flags;
    if (i < vm->objs[st].b && vm->slots[vm->objs[st].a + i] != JV_HOLE) {
        if (fl & JO_FROZEN) return js_refuse(vm, JSR_READONLY, atom);
        vm->slots[vm->objs[st].a + i] = v;
        uint32_t cell = js_args_cell(vm, o, i);
        if (cell) vm->slots[cell - 1] = v;
        return 1;
    }
    uint32_t e = js_elem_entry(vm, o, i, atom);
    if (e) {
        jv cur = vm->slots[vm->objs[o].slots + vm->shapes[e].slot];
        if (vm->shapes[e].flags & JS_SHAPE_ACCESSOR) {
            int r = js_call_setter(vm, cur, objv, v);
            return r == 2 ? js_refuse(vm, JSR_GETTER, atom) : r;
        }
        if ((vm->shapes[e].flags & JS_SHAPE_READONLY) || (fl & JO_FROZEN)) return js_refuse(vm, JSR_READONLY, atom);
        vm->slots[vm->objs[o].slots + vm->shapes[e].slot] = v;
        return 1;
    }
    int r = js_proto_set(vm, o, atom, v, objv, 0, 0);
    if (r >= 0) return r;
    if (!(fl & JO_EXTENSIBLE)) return js_refuse(vm, JSR_NOT_EXTENSIBLE, atom);
    if (vm->objs[o].kind == JK_ARRAY && i >= vm->objs[o].b && (fl & JO_LENGTH_RO)) return js_refuse(vm, JSR_LENGTH, A_LENGTH);
    if (i >= vm->objs[st].b + 1000000u) return -1;
    js_array_set(vm, st, i, v);
    return 1;
}

/* obj.atom = v; ic, when not 0, is filled for the next time. 1 set; 0 thrown; 2 refused
   (a primitive's property, a frozen object's, a read-only one, own or the nearest up the
   prototypes, a new one on an object not extensible, an accessor without a setter), which
   strict code throws for */
int js_set_ic(js_vm *vm, jv objv, uint32_t atom, jv v, uint32_t ic) {
    if (!jv_is_obj(objv)) {
        if (jv_is_nullish(objv) || objv == JV_HOLE) {
            uint32_t m = js_str_concat(vm, js_str_ascii(vm, objv == JV_NULL ? "Cannot set properties of null (setting '" : "Cannot set properties of undefined (setting '"),
                                       js_str_concat(vm, js_key_name(vm, atom), js_str_ascii(vm, "')")));
            js_throw(vm, jv_obj(js_error_new(vm, vm->type_error_proto, m)));
            return 0;
        }
        return 2;
    }
    uint32_t o = jv_idx(objv);
    uint32_t k = vm->objs[o].kind;
    vm->refused = JSR_NONE;
    if (k == JK_PROXY) return js_proxy_set(vm, o, atom, v, objv);
    if (k == JK_TYPEDARRAY) {
        uint32_t i;
        if (js_atom_index(vm, atom, &i)) return js_ta_set(vm, o, i, v);
    }
    if (k == JK_ARRAY || k == JK_ARGUMENTS) {
        uint32_t i;
        if (k == JK_ARRAY && atom == A_LENGTH) {
            /* not writable: refused before the value is read */
            if (vm->objs[o].flags & (JO_FROZEN | JO_LENGTH_RO)) return js_refuse(vm, JSR_LENGTH, A_LENGTH);
            double d = js_to_number(vm, v);
            if (vm->throwing) return 0;
            return js_array_set_length_checked(vm, o, d);
        }
        if (js_atom_index(vm, atom, &i)) {
            int r = js_elem_set(vm, o, i, atom, v, objv);
            if (r >= 0) return r;
        }
    } else if (vm->objs[o].flags & JO_EXOTIC) {
        int handled = 0;
        int ok = js_host_put(vm, o, atom, v, &handled);
        if (handled) return ok;
        ic = 0;
    } else if ((k == JK_CLOSURE || k == JK_NATIVE) && js_fn_virtual(vm, o, atom)) {
        /* a function's own the engine keeps: read-only but its prototype, which is made (into the shape) and written */
        if (atom != A_PROTOTYPE) return js_refuse(vm, JSR_READONLY, atom);
        jv pv;
        js_func_lazy(vm, o, atom, &pv);
    } else if (k == JK_STRING && js_str_own(vm, objv, atom)) return js_refuse(vm, JSR_READONLY, atom);
    uint32_t sh = vm->objs[o].shape;
    uint32_t e = js_shape_find(vm, sh, atom);
    if (e) {
        uint32_t slot = vm->shapes[e].slot;
        jv cur = vm->slots[vm->objs[o].slots + slot];
        if (vm->shapes[e].flags & JS_SHAPE_ACCESSOR) { if (cur != JV_HOLE) return js_call_setter(vm, cur, objv, v); }
        else if (((vm->shapes[e].flags & JS_SHAPE_READONLY) || (vm->objs[o].flags & JO_FROZEN)) && cur != JV_HOLE) return 2;
        else if (cur != JV_HOLE) {
            vm->slots[vm->objs[o].slots + slot] = v;
            if (ic) { js_ic c = { sh, 0, 0, slot }; vm->ics[ic] = c; }
            return 1;
        }
        /* deleted (its slot a hole): a new key, its prototypes' setters and read-only keys asked, added at the end */
    }
    uint32_t ph = 0, pw = 0;
    int pr = js_proto_set(vm, o, atom, v, objv, &ph, &pw);
    if (pr >= 0) {
        if (ic && pr == 1 && pw && k == JK_HOST) js_ic_fill(vm, ic, o, sh, atom, ph, pw, 1);
        return pr;
    }
    if (!(vm->objs[o].flags & JO_EXTENSIBLE)) return 2;
    if ((vm->objs[o].flags & JO_WATCHED) && o != vm->global) js_touch(vm);
    uint32_t ns = js_shape_add(vm, sh, atom, 0);
    uint32_t slot = vm->shapes[ns].slot;
    js_obj_room(vm, o, slot);
    vm->objs[o].shape = ns;
    vm->slots[vm->objs[o].slots + slot] = v;
    if (ic && (k != JK_HOST || js_watch(vm, o, 0))) {
        js_ic c = { sh, 0xFFFFFFFFu, ns, slot };
        vm->ics[ic] = c;
        if (k == JK_HOST) vm->ic_host = 1;
    }
    return 1;
}

int js_set(js_vm *vm, jv obj, uint32_t atom, jv v) { return js_set_ic(vm, obj, atom, v, 0); }

/* strict code's assignment the object refused: a TypeError naming the property */
void js_set_refused(js_vm *vm, jv obj, uint32_t key) {
    uint32_t name = js_key_name(vm, key), m;
    if (!jv_is_obj(obj)) {
        /* V8's words: the primitive's type and its text */
        const char *ty = jv_is_str(obj) ? "' on string '" : jv_is_num(obj) ? "' on number '" : jv_is_big(obj) ? "' on bigint '" :
                         jv_is_sym(obj) ? "' on symbol '" : "' on boolean '";
        uint32_t v = jv_is_sym(obj) ? js_sym_text(vm, jv_idx(obj)) : js_to_string(vm, obj), si = 0;
        if (vm->throwing) return;
        if (jv_is_str(obj) && (key == A_LENGTH || (js_atom_index(vm, key, &si) && si < vm->strs[jv_idx(obj)].len)))
            m = js_str_concat(vm, js_str_ascii(vm, "Cannot assign to read only property '"),
                              js_str_concat(vm, name, js_str_concat(vm, js_str_ascii(vm, "' of string '"), js_str_concat(vm, v, js_str_ascii(vm, "'")))));
        else m = js_str_concat(vm, js_str_ascii(vm, "Cannot create property '"),
                          js_str_concat(vm, name, js_str_concat(vm, js_str_ascii(vm, ty), js_str_concat(vm, v, js_str_ascii(vm, "'")))));
        js_throw(vm, jv_obj(js_error_new(vm, vm->type_error_proto, m)));
        return;
    }
    /* why: an array's write says (vm->refused); else the property read-only (own, up the
       prototypes, or the object frozen), only a getter's, or a new one on an object not
       extensible -- each in V8's words, the object as V8 writes it ([object Array], #<Object>) */
    uint32_t o = jv_idx(obj), why = vm->refused;
    if (!why && (vm->objs[o].flags & JO_EXOTIC) && js_host_refused(vm, o, key, 0)) return;
    if (why) { key = vm->refused_key; name = js_key_name(vm, key); }
    vm->refused = JSR_NONE;
    jv named = obj;
    if (!why) {
        /* the nearest holder of the key says: only a getter (the holder named, as V8 names it), read-only (its own
           attribute, or the holder frozen); a frozen or non-extensible object's new property else */
        why = JSR_NOT_EXTENSIBLE;
        for (uint32_t p = o, depth = 0; p && depth < JS_PROTO_MAX; p = vm->objs[p].proto, depth++) {
            uint32_t e = js_shape_find(vm, vm->objs[p].shape, key);
            if (!e || vm->slots[vm->objs[p].slots + vm->shapes[e].slot] == JV_HOLE) continue;
            if (vm->shapes[e].flags & JS_SHAPE_ACCESSOR) { why = JSR_GETTER; named = jv_obj(p); }
            else if ((vm->shapes[e].flags & JS_SHAPE_READONLY) || (vm->objs[p].flags & JO_FROZEN)) why = JSR_READONLY;
            break;
        }
    } else if (why == JSR_GETTER)
        for (uint32_t p = o, depth = 0; p && depth < JS_PROTO_MAX; p = vm->objs[p].proto, depth++) {
            uint32_t e = js_shape_find(vm, vm->objs[p].shape, key);
            if (!e || vm->slots[vm->objs[p].slots + vm->shapes[e].slot] == JV_HOLE) continue;
            if (vm->shapes[e].flags & JS_SHAPE_ACCESSOR) named = jv_obj(p);
            break;
        }
    vector<char> t;
    js_value_text(vm, named, &t);
    uint32_t of = js_str_utf8(vm, data(t), len(t));
    if (why == JSR_PROXY)
        m = js_str_concat(vm, js_str_ascii(vm, "'set' on proxy: trap returned falsish for property '"), js_str_concat(vm, name, js_str_ascii(vm, "'")));
    else if (why == JSR_READONLY || why == JSR_LENGTH)
        m = js_str_concat(vm, js_str_ascii(vm, "Cannot assign to read only property '"),
                          js_str_concat(vm, name, js_str_concat(vm, js_str_ascii(vm, js_is_callable(vm, obj) ? "' of function '" : "' of object '"),
                                                                js_str_concat(vm, of, js_str_ascii(vm, "'")))));
    else if (why == JSR_GETTER)
        m = js_str_concat(vm, js_str_ascii(vm, "Cannot set property "),
                          js_str_concat(vm, name, js_str_concat(vm, js_str_ascii(vm, " of "), js_str_concat(vm, of, js_str_ascii(vm, " which has only a getter")))));
    else if (why == JSR_DELETE)
        m = js_str_concat(vm, js_str_ascii(vm, "Cannot delete property '"), js_str_concat(vm, name, js_str_concat(vm, js_str_ascii(vm, "' of "), of)));
    else m = js_str_concat(vm, js_str_ascii(vm, "Cannot add property "), js_str_concat(vm, name, js_str_ascii(vm, ", object is not extensible")));
    js_throw(vm, jv_obj(js_error_new(vm, vm->type_error_proto, m)));
}

/* strict code's delete the object refused (a property not configurable): V8's TypeError */
static void js_delete_refused(js_vm *vm, jv obj, uint32_t key) {
    obj = js_to_object(vm, obj);
    if ((vm->objs[jv_idx(obj)].flags & JO_EXOTIC) && js_host_refused(vm, jv_idx(obj), key, 1)) return;
    uint32_t name = js_key_name(vm, key);
    vector<char> t;
    js_value_text(vm, obj, &t);
    uint32_t m = js_str_concat(vm, js_str_ascii(vm, "Cannot delete property '"),
                               js_str_concat(vm, name, js_str_concat(vm, js_str_ascii(vm, "' of "), js_str_utf8(vm, data(t), len(t)))));
    js_throw(vm, jv_obj(js_error_new(vm, vm->type_error_proto, m)));
}

int js_set_throw(js_vm *vm, jv obj, jv key, jv v) {
    int r = js_set_value(vm, obj, key, v);
    if (vm->throwing) return 0;
    if (r != 2) return 1;
    int ok = 1;
    uint32_t ka = js_prop_key(vm, key, &ok);
    if (!ok) return 0;
    js_set_refused(vm, obj, ka);
    return 0;
}

int js_delete_throw(js_vm *vm, jv obj, jv key) {
    int ok = 1;
    uint32_t ka = js_prop_key(vm, key, &ok);
    if (!ok) return 0;
    int r = jv_is_obj(obj) ? js_delete(vm, jv_idx(obj), ka) : !js_str_own(vm, obj, ka);
    if (vm->throwing) return 0;
    if (!r) { js_delete_refused(vm, obj, ka); return 0; }
    return 1;
}

/* a key's atom, or an array index */
static int js_key(js_vm *vm, jv key, uint32_t *atom, uint32_t *index) {
    if (jv_is_num(key)) {
        double d = jv_dbl(key);
        if (d >= 0 && d < 4294967295.0 && d == trunc(d)) { *index = (uint32_t)d; *atom = 0; return 2; }
    }
    if (jv_is_sym(key)) { *atom = JS_SYM_KEY | jv_idx(key); return 1; }
    int ok = 1;
    *atom = js_prop_key(vm, key, &ok);
    if (!ok) return 0;
    if (js_key_is_sym(*atom)) return 1;
    uint32_t i;
    if (js_atom_index(vm, *atom, &i)) { *index = i; return 3; }
    return 1;
}

/* undefined or null read (or written) by a key that is an object: refused before the key is converted, V8's error naming
   the key when that runs no code: a function by its source, an object whose toString is Object.prototype's or an error's */
static void js_null_key(js_vm *vm, jv obj, jv key, int set) {
    vector<char> m;
    js_put(&m, set ? "Cannot set properties of " : "Cannot read properties of ");
    js_put(&m, obj == JV_NULL ? "null" : "undefined");
    uint32_t k = jv_idx(key), kd = vm->objs[k].kind;
    jv ts = kd == JK_PROXY ? JV_UNDEF : js_data_prop(vm, k, A_TOSTRING);
    if (kd == JK_CLOSURE || kd == JK_NATIVE || kd == JK_BOUND ||
        (jv_is_obj(ts) && (ts == js_data_prop(vm, vm->object_proto, A_TOSTRING) || ts == js_data_prop(vm, vm->error_proto, A_TOSTRING)))) {
        js_put(&m, set ? " (setting '" : " (reading '");
        js_value_text(vm, key, &m);
        js_put(&m, "')");
    }
    js_throw_chars(vm, vm->type_error_proto, &m);
}

jv js_get_value(js_vm *vm, jv obj, jv key) {
    if (jv_is_nullish(obj) && jv_is_obj(key)) { js_null_key(vm, obj, key, 0); return JV_HOLE; }
    uint32_t atom = 0, index = 0;
    int kk = js_key(vm, key, &atom, &index);
    if (!kk) return JV_HOLE;
    if (kk >= 2) {
        if (jv_is_obj(obj)) {
            uint32_t o = jv_idx(obj);
            if (vm->objs[o].kind == JK_ARRAY && index < vm->objs[o].b) {
                jv v = vm->slots[vm->objs[o].a + index];
                if (v != JV_HOLE) return v;
            }
            /* an arguments object's */
            if (vm->objs[o].kind == JK_ARGUMENTS && index < vm->objs[vm->objs[o].a].b) {
                jv v = vm->slots[vm->objs[vm->objs[o].a].a + index];
                uint32_t cell = js_args_cell(vm, o, index);
                if (v != JV_HOLE) return cell ? vm->slots[cell - 1] : v;
            }
            /* a typed array's element, or nothing past its end (no prototype has its indexes) */
            if (vm->objs[o].kind == JK_TYPEDARRAY) return index < vm->objs[o].b ? js_ta_get(vm, o, index) : JV_UNDEF;
            /* a host's list's item */
            jv item;
            if ((vm->objs[o].flags & (JO_EXOTIC | JO_NAMES_FIRST)) == JO_EXOTIC && js_host_item(vm, o, index, &item)) return item;
        } else if (jv_is_str(obj)) {
            uint32_t s = jv_idx(obj);
            return index < vm->strs[s].len ? jv_str(js_str_sub(vm, s, index, index + 1)) : JV_UNDEF;
        }
        if (!atom) atom = js_atom(vm, js_num_to_str(vm, (double)index));
    }
    return js_get(vm, obj, atom);
}

int js_set_value(js_vm *vm, jv obj, jv key, jv v) {
    if (jv_is_nullish(obj) && jv_is_obj(key)) { js_null_key(vm, obj, key, 1); return 0; }
    uint32_t atom = 0, index = 0;
    int kk = js_key(vm, key, &atom, &index);
    if (!kk) return 0;
    if (kk >= 2 && jv_is_obj(obj)) {
        uint32_t o = jv_idx(obj);
        if (vm->objs[o].kind == JK_ARRAY && (vm->objs[o].flags & JO_ELEM_SLOW) == JO_EXTENSIBLE && index < vm->objs[o].b + 1000000u) {
            js_array_set(vm, o, index, v);
            return 1;
        }
        if (vm->objs[o].kind == JK_TYPEDARRAY) return js_ta_set(vm, o, index, v);
    }
    if (!atom) atom = js_atom(vm, js_num_to_str(vm, (double)index));
    return js_set(vm, obj, atom, v);
}

int js_has(js_vm *vm, uint32_t o, uint32_t atom) {
    for (uint32_t x = o, depth = 0; x && depth < JS_PROTO_MAX; x = vm->objs[x].proto, depth++) {
        uint32_t k = vm->objs[x].kind;
        if (k == JK_PROXY) return js_proxy_has(vm, x, atom);
        uint32_t i;
        if (k == JK_TYPEDARRAY && js_atom_index(vm, atom, &i)) return i < vm->objs[x].b;
        if (k == JK_ARRAY) {
            if (atom == A_LENGTH) return 1;
            if (js_atom_index(vm, atom, &i) && i < vm->objs[x].b && vm->slots[vm->objs[x].a + i] != JV_HOLE) return 1;
        }
        if (k == JK_ARGUMENTS) {
            uint32_t st = vm->objs[x].a;
            if (js_atom_index(vm, atom, &i) && i < vm->objs[st].b && vm->slots[vm->objs[st].a + i] != JV_HOLE) return 1;
        }
        if (k == JK_STRING && jv_is_str(vm->objs[x].x)) {
            /* a String's wrapper: its length and its indexes */
            if (atom == A_LENGTH) return 1;
            if (js_atom_index(vm, atom, &i) && i < vm->strs[jv_idx(vm->objs[x].x)].len) return 1;
        }
        jv v;
        uint32_t f;
        if ((vm->objs[x].flags & JO_EXOTIC) && js_host_own(vm, x, atom, &v, &f)) return 1;
        if (js_shape_live(vm, x, atom)) return 1;
        if ((k == JK_CLOSURE || k == JK_NATIVE) && js_fn_virtual(vm, x, atom)) return 1;
    }
    return 0;
}

/* the own enumerable (or every) string keys of o, as strings pushed onto arr: array
   indexes first, ascending, then the names in the order they were made */
/* ascending, by merging runs that double (a stable sort, n log n) */
static void js_sort_u64(vector<uint64_t> *v) {
    size_t n = len(*v);
    if (n < 2) return;
    vector<uint64_t> tmp;
    resize(tmp, n);
    for (size_t w = 1; w < n; w *= 2) {
        for (size_t lo = 0; lo < n; lo += 2 * w) {
            size_t mid = lo + w < n ? lo + w : n, hi = lo + 2 * w < n ? lo + 2 * w : n;
            size_t a = lo, b = mid, k = lo;
            while (a < mid && b < hi) { if ((*v)[b] < (*v)[a]) tmp[k++] = (*v)[b++]; else tmp[k++] = (*v)[a++]; }
            while (a < mid) tmp[k++] = (*v)[a++];
            while (b < hi) tmp[k++] = (*v)[b++];
        }
        for (size_t k = 0; k < n; k++) (*v)[k] = tmp[k];
    }
}

void js_own_keys(js_vm *vm, uint32_t o, int enumerable_only, uint32_t arr) {
    uint32_t k = vm->objs[o].kind;
    if (k == JK_PROXY) { js_proxy_own_keys(vm, o, 1, 0, enumerable_only, arr); return; }
    if (vm->objs[o].flags & JO_EXOTIC) js_host_names(vm, o, enumerable_only, 0, arr);
    /* the shape's entries, newest first: collected, then reversed. The integer keys come
       first, ascending (index << 32 | atom, sorted), then the names as they were added */
    vector<uint32_t> es;
    for (uint32_t x = vm->objs[o].shape; x && vm->shapes[x].count; x = vm->shapes[x].parent) push(es, x);
    vector<uint64_t> ix;
    for (size_t q = len(es); q > 0; q--) {
        uint32_t e = at(es, q - 1);
        if (vm->slots[vm->objs[o].slots + vm->shapes[e].slot] == JV_HOLE) continue;
        if (enumerable_only && (vm->shapes[e].flags & JS_SHAPE_HIDDEN)) continue;
        uint32_t i;
        if (js_atom_index(vm, vm->shapes[e].atom, &i)) push(ix, (uint64_t)i << 32 | vm->shapes[e].atom);
    }
    /* the exotic objects' own indices, before the shape's: an array's (an arguments
       object's) dense elements, merged in order with those its shape keeps */
    uint32_t n = 0, st = 0;
    if (k == JK_TYPEDARRAY) n = vm->objs[o].b;
    else if (k == JK_STRING) n = vm->strs[jv_idx(vm->objs[o].x)].len;
    else if (k == JK_ARRAY || k == JK_ARGUMENTS) { st = k == JK_ARGUMENTS ? vm->objs[o].a : o; n = vm->objs[st].b; }
    if (len(ix) && n) {
        for (uint32_t i = 0; i < n; i++) if (!st || vm->slots[vm->objs[st].a + i] != JV_HOLE) push(ix, (uint64_t)i << 32);
    } else
        for (uint32_t i = 0; i < n; i++) if (!st || vm->slots[vm->objs[st].a + i] != JV_HOLE) js_array_push(vm, arr, jv_str(js_num_to_str(vm, (double)i)));
    js_sort_u64(&ix);
    for (size_t q = 0; q < len(ix); q++) {
        uint32_t atom = (uint32_t)(at(ix, q) & 0xFFFFFFFFu);
        js_array_push(vm, arr, jv_str(atom ? atom : js_num_to_str(vm, (double)(uint32_t)(at(ix, q) >> 32))));
    }
    /* an array's or a String's length, not enumerable, the first of its names */
    if (!enumerable_only && (k == JK_ARRAY || k == JK_STRING)) js_array_push(vm, arr, jv_str(A_LENGTH));
    /* a function's length, name, a sloppy one's arguments and caller and its prototype, first and in that order (V8's),
       whether the engine keeps them or its shape does; one it was not made with (an arrow function's prototype), or a
       length or a name deleted and defined again, stands where its shape has it. first: those listed here */
    static const uint32_t fn_names[] = { A_LENGTH, A_NAME, A_ARGUMENTS, A_CALLER, A_PROTOTYPE };
    uint32_t first = 0;
    if (k == JK_CLOSURE || k == JK_NATIVE || k == JK_BOUND) {
        uint32_t ff = k == JK_CLOSURE ? vm->funcs[vm->objs[o].a].flags : 0;
        if (!(vm->objs[o].flags & JO_FN_NOLENGTH)) first = 1;
        if (!(vm->objs[o].flags & JO_FN_NONAME)) first |= 2;
        if (k == JK_CLOSURE && !vm->host && js_fn_sloppy(ff)) first |= 12;
        if (k == JK_CLOSURE ? js_fn_constructs(ff) : k == JK_NATIVE) first |= 16;
        for (uint32_t q = 0; q < 5; q++) {
            if (!(first >> q & 1)) continue;
            uint32_t a = fn_names[q], e = js_shape_find(vm, vm->objs[o].shape, a);
            if (e && vm->slots[vm->objs[o].slots + vm->shapes[e].slot] == JV_HOLE) e = 0;
            int shown = e && !(vm->shapes[e].flags & JS_SHAPE_HIDDEN);
            if (q == 4 && k == JK_NATIVE && shown) first &= 3;       /* (a script's: a constructor's own is not enumerable) */
            else if (enumerable_only ? shown : e || js_fn_virtual(vm, o, a)) js_array_push(vm, arr, jv_str(a));
        }
    }
    for (size_t q = len(es); q > 0; q--) {
        uint32_t e = at(es, q - 1);
        if (vm->slots[vm->objs[o].slots + vm->shapes[e].slot] == JV_HOLE) continue;
        if (enumerable_only && (vm->shapes[e].flags & JS_SHAPE_HIDDEN)) continue;
        uint32_t i, a = vm->shapes[e].atom, listed = 0;
        if (js_key_is_sym(a) || js_atom_index(vm, a, &i)) continue;
        for (uint32_t w = 0; first && w < 5; w++) if ((first >> w & 1) && a == fn_names[w]) listed = 1;
        if (!listed) js_array_push(vm, arr, jv_str(a));
    }
    if (vm->objs[o].flags & JO_EXOTIC) js_host_names(vm, o, enumerable_only, 1, arr);
}

void js_own_symbols(js_vm *vm, uint32_t o, uint32_t arr) {
    if (vm->objs[o].kind == JK_PROXY) { js_proxy_own_keys(vm, o, 0, 1, 0, arr); return; }
    vector<uint32_t> es;
    for (uint32_t x = vm->objs[o].shape; x && vm->shapes[x].count; x = vm->shapes[x].parent) push(es, x);
    for (size_t q = len(es); q > 0; q--) {
        uint32_t e = at(es, q - 1);
        if (vm->slots[vm->objs[o].slots + vm->shapes[e].slot] == JV_HOLE) continue;
        uint32_t k = vm->shapes[e].atom;
        if (js_key_is_sym(k) && vm->syms[k & ~JS_SYM_KEY].reg != JS_SYM_PRIVATE) js_array_push(vm, arr, jv_sym(k & ~JS_SYM_KEY));
    }
}

int js_instance_of(js_vm *vm, jv v, jv ctor) {
    if (!jv_is_obj(ctor)) { js_throw_msg(vm, vm->type_error_proto, "Right-hand side of 'instanceof' is not an object"); return 0; }
    /* the constructor's own test, Symbol.hasInstance, once any object was given one */
    if (vm->has_instance) {
        jv h = js_get(vm, ctor, JS_SYM_KEY | JSYM_HAS_INSTANCE);
        if (vm->throwing) return 0;
        if (!jv_is_nullish(h) && h != jv_obj(vm->has_instance_fn)) {
            if (!js_is_callable(vm, h)) { js_not_function(vm, h); return 0; }
            jv a1[1] = { v };
            jv r = js_call(vm, h, ctor, a1, 1);
            return !vm->throwing && js_truthy(vm, r);
        }
    }
    if (!js_is_callable(vm, ctor)) { js_throw_msg(vm, vm->type_error_proto, "Right-hand side of 'instanceof' is not callable"); return 0; }
    return js_ordinary_instance(vm, v, ctor, 0);
}
/* OrdinaryHasInstance, for a function; inner: called by Function.prototype[Symbol.hasInstance], whose frame V8's error
   shows (which instanceof's own calls for it) */
int js_ordinary_instance(js_vm *vm, jv v, jv ctor, int inner) {
    /* a bound function's its target's */
    if (vm->objs[jv_idx(ctor)].kind == JK_BOUND) return js_c_room(vm) ? js_instance_of(vm, v, jv_obj(vm->objs[jv_idx(ctor)].a)) : 0;
    if (!jv_is_obj(v)) return 0;
    /* its prototype, nearly always a value of its own */
    uint32_t ci = jv_idx(ctor), pe = vm->objs[ci].kind == JK_PROXY ? 0 : js_shape_find(vm, vm->objs[ci].shape, A_PROTOTYPE);
    jv p = pe && !(vm->shapes[pe].flags & JS_SHAPE_ACCESSOR) ? vm->slots[vm->objs[ci].slots + vm->shapes[pe].slot] : JV_HOLE;
    if (p == JV_HOLE || jv_is_lazy(p)) p = js_get(vm, ctor, A_PROTOTYPE);
    if (vm->throwing) return 0;
    if (!jv_is_obj(p) && !inner) {
        jv a1[1] = { v };
        js_call(vm, jv_obj(vm->has_instance_fn), ctor, a1, 1);
        return 0;
    }
    if (!jv_is_obj(p)) {
        vector<char> m;
        js_put(&m, "Function has non-object prototype '");
        js_value_text(vm, p, &m);
        js_put(&m, "' in instanceof check");
        js_throw_chars(vm, vm->type_error_proto, &m);
        return 0;
    }
    /* up the prototypes, a proxy's its getPrototypeOf's */
    uint32_t x = jv_idx(v);
    for (uint32_t depth = 0; depth < JS_PROTO_MAX; depth++) {
        if (vm->objs[x].kind == JK_PROXY) {
            jv pp = js_proxy_get_proto(vm, x);
            if (vm->throwing) return 0;
            x = jv_is_obj(pp) ? jv_idx(pp) : 0;
        } else x = vm->objs[x].proto;
        if (!x) return 0;
        if (x == jv_idx(p)) return 1;
    }
    return 0;
}

/* ---- private names (ECMA-262 7.3.31, PrivateGet, PrivateSet, PrivateFieldAdd, PrivateMethodOrAccessorAdd) ----
   An object's private elements are its own properties under a private name's symbol: found in its own shape alone
   (no prototype, no proxy's trap, no host's hook), written whether it is frozen or not, added whether it is
   extensible or not. kind is the compiler's: field 1, method 2, getter 4, setter 8, static 16 */
#define JPV_FIELD 1
#define JPV_METHOD 2
#define JPV_GET 4
#define JPV_SET 8
#define JPV_STATIC 16
static uint32_t js_priv_slot(js_vm *vm, jv ov, jv key, uint32_t *flags) {
    if (!jv_is_obj(ov) || !jv_is_sym(key)) return 0;
    uint32_t o = jv_idx(ov), e = js_shape_find(vm, vm->objs[o].shape, JS_SYM_KEY | jv_idx(key));
    if (!e) return 0;
    uint32_t s = vm->objs[o].slots + vm->shapes[e].slot;
    if (vm->slots[s] == JV_HOLE) return 0;
    *flags = vm->shapes[e].flags;
    return s + 1;
}
/* V8's words: a method's or an accessor's brand missing, a field's member */
static void js_priv_missing(js_vm *vm, uint32_t kind, uint32_t name, uint32_t cls, int write) {
    vector<char> m;
    if (kind & (JPV_METHOD | JPV_GET | JPV_SET)) {
        js_put(&m, (kind & JPV_STATIC) ? "Receiver must be class " : "Receiver must be an instance of class ");
        if (cls) js_str_to_utf8(vm, cls, &m);
        else js_put(&m, "anonymous");
    } else {
        js_put(&m, write ? "Cannot write private member " : "Cannot read private member ");
        js_str_to_utf8(vm, name, &m);
        js_put(&m, write ? " to an object whose class did not declare it" : " from an object whose class did not declare it");
    }
    js_throw_chars(vm, vm->type_error_proto, &m);
}
static void js_priv_error(js_vm *vm, const char *a, uint32_t name, const char *b) {
    vector<char> m;
    js_put(&m, a);
    js_str_to_utf8(vm, name, &m);
    js_put(&m, b);
    js_throw_chars(vm, vm->type_error_proto, &m);
}
static jv js_priv_get(js_vm *vm, jv ov, jv key, uint32_t kind, uint32_t name, uint32_t cls) {
    if (jv_is_nullish(ov)) { js_get(vm, ov, name); return JV_UNDEF; }
    uint32_t fl = 0, s = js_priv_slot(vm, ov, key, &fl);
    if (!s) { js_priv_missing(vm, kind, name, cls, 0); return JV_UNDEF; }
    jv v = vm->slots[s - 1];
    if (!(fl & JS_SHAPE_ACCESSOR)) return v;
    jv g = vm->objs[jv_idx(v)].x;
    if (!js_is_callable(vm, g)) { js_priv_error(vm, "'", name, "' was defined without a getter"); return JV_UNDEF; }
    return js_call(vm, g, ov, 0, 0);
}
static void js_priv_put(js_vm *vm, jv ov, jv key, jv v, uint32_t kind, uint32_t name, uint32_t cls) {
    uint32_t fl = 0, s = js_priv_slot(vm, ov, key, &fl);
    if (!s) { js_priv_missing(vm, kind, name, cls, 1); return; }
    jv cur = vm->slots[s - 1];
    if (fl & JS_SHAPE_ACCESSOR) {
        uint32_t st = vm->objs[jv_idx(cur)].a;
        if (!st) { js_priv_error(vm, "'", name, "' was defined without a setter"); return; }
        jv a1[1] = { v };
        js_call(vm, jv_obj(st), ov, a1, 1);
        return;
    }
    if (fl & JS_SHAPE_READONLY) { js_priv_error(vm, "Private method '", name, "' is not writable"); return; }
    vm->slots[s - 1] = v;
}
/* a field, a method or an accessor added: refused when the object has it (V8's words, a method's naming its class) */
static void js_priv_add(js_vm *vm, jv ov, jv key, jv v, jv g, jv st, uint32_t kind, uint32_t name, uint32_t cls) {
    uint32_t fl = 0;
    if (!jv_is_obj(ov)) { js_priv_missing(vm, kind, name, cls, 1); return; }
    if (js_priv_slot(vm, ov, key, &fl)) {
        if (kind & JPV_FIELD) { js_priv_error(vm, "Cannot initialize ", name, " twice on the same object"); return; }
        vector<char> m;
        js_put(&m, "Cannot initialize private methods of class ");
        if (cls) js_str_to_utf8(vm, cls, &m);
        else js_put(&m, "anonymous");
        js_put(&m, " twice on the same object");
        js_throw_chars(vm, vm->type_error_proto, &m);
        return;
    }
    uint32_t o = jv_idx(ov), k = JS_SYM_KEY | jv_idx(key);
    if (kind & (JPV_GET | JPV_SET)) js_define_accessor(vm, o, k, g, st, JS_SHAPE_HIDDEN | JS_SHAPE_FIXED);
    else js_define(vm, o, k, v, JS_SHAPE_HIDDEN | JS_SHAPE_FIXED | ((kind & JPV_METHOD) ? JS_SHAPE_READONLY : 0));
}

/* ---- functions ---- */

uint32_t js_closure_new(js_vm *vm, uint32_t func, uint32_t env, jv thisv) {
    /* (JF_GENERATOR, JF_ASYNC: its kind's prototype) */
    uint32_t c = js_obj_new(vm, JK_CLOSURE, vm->fn_protos[vm->funcs[func].flags >> 8 & 3]);
    vm->objs[c].a = func;
    vm->objs[c].b = env;
    vm->objs[c].x = thisv;
    if (!(vm->funcs[func].flags & (JF_ARGUMENTS | JF_HAS_REST | JF_CLASS_CTOR | JF_LEXCTX))) vm->objs[c].flags |= JO_FASTCALL;
    return c;
}

uint32_t js_native_new(js_vm *vm, uint32_t id, uint32_t name, uint32_t nargs) {
    uint32_t c = js_obj_new(vm, JK_NATIVE, vm->function_proto);
    vm->objs[c].a = id;
    vm->objs[c].b = nargs;
    vm->objs[c].c = name;
    vm->objs[c].x = JV_UNDEF;
    return c;
}

/* ---- operators' slow paths ---- */

static jv js_add_slow(js_vm *vm, jv a, jv b) {
    jv pa = js_to_primitive(vm, a, -1);
    if (vm->throwing) return JV_HOLE;
    jv pb = js_to_primitive(vm, b, -1);
    if (vm->throwing) return JV_HOLE;
    if (jv_is_str(pa) || jv_is_str(pb)) {
        uint32_t sa = js_to_string(vm, pa);
        if (!sa) return JV_HOLE;
        uint32_t sb = js_to_string(vm, pb);
        if (!sb) return JV_HOLE;
        return jv_str(js_str_concat(vm, sa, sb));
    }
    if (jv_is_big(pa) || jv_is_big(pb)) {
        if (jv_is_big(pa) && jv_is_big(pb)) return js_big_binop(vm, OP_ADD, pa, pb);
        return js_throw_msg(vm, vm->type_error_proto, "Cannot mix BigInt and other types, use explicit conversions");
    }
    double x = js_to_number(vm, pa), y = js_to_number(vm, pb);
    return jv_num(x + y);
}

/* a < b: 1, 0, or -1 for undefined (a NaN); right: b the operator's left operand, converted first (a > b, a <= b) */
static int js_less(js_vm *vm, jv a, jv b, int right) {
    if (jv_is_num(a) && jv_is_num(b)) {
        double x = jv_dbl(a), y = jv_dbl(b);
        if (x != x || y != y) return -1;
        return x < y;
    }
    jv pa = js_to_primitive(vm, right ? b : a, 0);
    if (vm->throwing) return 0;
    jv pb = js_to_primitive(vm, right ? a : b, 0);
    if (vm->throwing) return 0;
    if (right) { jv t = pa; pa = pb; pb = t; }
    if (jv_is_str(pa) && jv_is_str(pb)) return js_str_cmp(vm, jv_idx(pa), jv_idx(pb)) < 0;
    if (jv_is_big(pa) || jv_is_big(pb)) {
        /* a BigInt against a BigInt, a number, or a string's digits (none: undefined) */
        if (jv_is_str(pa)) { pa = js_big_parse(vm, jv_idx(pa), 0); if (pa == JV_HOLE) return -1; }
        if (jv_is_str(pb)) { pb = js_big_parse(vm, jv_idx(pb), 0); if (pb == JV_HOLE) return -1; }
        if (jv_is_big(pa) && jv_is_big(pb)) return js_big_cmp(vm, pa, pb) < 0;
        if (jv_is_big(pa)) {
            double y = js_to_number(vm, pb);
            if (vm->throwing) return 0;
            int c = js_big_cmp_num(vm, pa, y);
            return c == 2 ? -1 : c < 0;
        }
        double x = js_to_number(vm, pa);
        if (vm->throwing) return 0;
        int c = js_big_cmp_num(vm, pb, x);
        return c == 2 ? -1 : c > 0;
    }
    double x = js_to_number(vm, pa), y = js_to_number(vm, pb);
    if (x != x || y != y) return -1;
    return x < y;
}

static double js_mod(double a, double b) {
    if (a > -9007199254740992.0 && a < 9007199254740992.0 && b > -9007199254740992.0 && b < 9007199254740992.0) {
        int64_t ia = (int64_t)a, ib = (int64_t)b;
        if ((double)ia == a && (double)ib == b && ib != 0) {
            /* the sign the dividend's: -0 for a zero remainder of a negative (or -0) */
            int64_t r = ia >= -2147483647 && ia <= 2147483647 && ib >= -2147483647 && ib <= 2147483647
                      ? (int64_t)((int32_t)ia % (int32_t)ib) : ia % ib;
            if (r == 0 && signbit(a)) return -0.0;
            return (double)r;
        }
    }
    if (b != b || a != a || b == 0 || a == INFINITY || a == -INFINITY) return NAN;
    if (b == INFINITY || b == -INFINITY) return a;
    if (a == trunc(a) && b == trunc(b) && fabs(a) < 9007199254740992.0 && fabs(b) < 9007199254740992.0) {
        int64_t r = (int64_t)a % (int64_t)b;
        if (r == 0 && a < 0) return -0.0;
        return (double)r;
    }
    return fmod(a, b);
}

static double js_pow(double a, double b) {
    if (b != b) return NAN;
    if (b == 0) return 1;
    if ((a == 1 || a == -1) && (b == INFINITY || b == -INFINITY)) return NAN;
    return pow(a, b);
}

/* ---- iteration ---- */

uint32_t js_iter_new(js_vm *vm, uint32_t source, uint32_t mode) {
    uint32_t it = js_obj_new(vm, JK_ITER, 0);
    vm->objs[it].a = source;
    vm->objs[it].b = 0;
    vm->objs[it].c = mode;
    return it;
}

/* an iterable's iterator, a TypeError naming it as the site at pc says (0: a native's) */
static jv js_iter_of_at(js_vm *vm, jv v, uint32_t pc);
jv js_iter_of(js_vm *vm, jv v) { return js_iter_of_at(vm, v, 0); }
static jv js_iter_of_at(js_vm *vm, jv v, uint32_t pc) {
    if (jv_is_nullish(v)) return js_not_iterable(vm, v, pc);
    if (js_iter_plain(vm, v)) return js_iter_by_kind(vm, v);
    jv f = js_get(vm, v, JS_KEY_ITERATOR);
    if (vm->throwing) return JV_HOLE;
    if (js_is_callable(vm, f)) return js_iter_with(vm, v, f);
    /* an array-like host collection: by its length */
    if (jv_is_obj(v) && vm->objs[jv_idx(v)].kind == JK_HOST) {
        jv n = js_get(vm, v, A_LENGTH);
        if (vm->throwing) return JV_HOLE;
        if (jv_is_num(n)) return js_iter_by_kind(vm, v);
    }
    return js_not_iterable(vm, v, pc);
}
/* an array iterated by its kind, no script in the way (src/js/iterate.c's first way, and its iterators' next) */
#define WAY_STANDS(w) (slots[objs[vm->ways[w].proto].slots + vm->ways[w].slot] == vm->ways[w].fn)
#define PLAIN_ARRAY(v) (jv_is_obj(v) && objs[jv_idx(v)].kind == JK_ARRAY && objs[jv_idx(v)].proto == vm->ways[0].proto && \
                        !vm->shapes[objs[jv_idx(v)].shape].count && WAY_STANDS(0) && WAY_STANDS(5))

/* the iterator's next value into *out: 0 when it is done */
int js_iter_step(js_vm *vm, uint32_t it, jv *out) {
    uint32_t src = vm->objs[it].a, i = vm->objs[it].b, mode = vm->objs[it].c;
    if (mode == JI_HELPER) return js_helper_step(vm, it, out);
    if (mode == JI_GEN) {
        if (vm->objs[it].b) return 0;
        int done = 0;
        jv r = js_gen_send(vm, src, JV_UNDEF, 0, &done);
        if (vm->throwing || done) { vm->objs[it].b = 1; return 0; }
        *out = r;
        return 1;
    }
    if (mode == JI_PROTOCOL) {
        if (vm->objs[it].b) return 0;
        jv next = vm->objs[it].x;
        if (!js_is_callable(vm, next)) { js_not_function(vm, next); return 0; }
        /* a next that threw (or gave no object) leaves the iterator done: it is not closed */
        vm->objs[it].b = 1;
        jv r = js_call(vm, next, jv_obj(src), 0, 0);
        if (vm->throwing) return 0;
        if (!jv_is_obj(r)) { js_result_error(vm, r); return 0; }
        jv d = js_get(vm, r, A_DONE);
        if (vm->throwing || js_truthy(vm, d)) return 0;
        *out = js_get(vm, r, A_VALUE);
        if (vm->throwing) return 0;
        vm->objs[it].b = 0;
        return 1;
    }
    if (mode == JI_REGEXP) return js_re_iter_step(vm, it, out);
    if (mode == JI_KEYS) return js_forin_step(vm, it, out);
    if (mode == JI_ARRAY || mode == JI_ARRAY_KEYS || mode == JI_ARRAY_ENTRIES) {
        /* past the end once, done for good (the array may grow after) */
        if (i == 0xFFFFFFFFu) return 0;
        uint32_t n;
        if (vm->objs[src].kind == JK_ARRAY || vm->objs[src].kind == JK_TYPEDARRAY) n = vm->objs[src].b;
        else {
            jv lv = js_get(vm, jv_obj(src), A_LENGTH);
            if (vm->throwing) return 0;
            double d = js_to_number(vm, lv);
            if (vm->throwing) return 0;
            n = d != d || d <= 0 ? 0 : d >= 4294967295.0 ? 0xFFFFFFFEu : (uint32_t)d;
        }
        if (i >= n) { vm->objs[it].b = 0xFFFFFFFFu; return 0; }
        if (mode == JI_ARRAY_KEYS) { *out = jv_num((double)i); vm->objs[it].b = i + 1; return 1; }
        jv x;
        if (vm->objs[src].kind == JK_ARRAY) {
            /* a hole read as Get reads it: an element with attributes of its own, a getter's, a prototype's */
            x = vm->slots[vm->objs[src].a + i];
            if (x == JV_HOLE) {
                x = js_get_value(vm, jv_obj(src), jv_num((double)i));
                if (vm->throwing) return 0;
            }
        } else if (vm->objs[src].kind == JK_TYPEDARRAY) x = js_ta_get(vm, src, i);
        else {
            x = js_get_value(vm, jv_obj(src), jv_num((double)i));
            if (vm->throwing) return 0;
        }
        if (mode == JI_ARRAY_ENTRIES) {
            uint32_t pair = js_array_new(vm, 0);
            js_array_push(vm, pair, jv_num((double)i));
            js_array_push(vm, pair, x);
            x = jv_obj(pair);
        }
        *out = x;
        vm->objs[it].b = i + 1;
        return 1;
    }
    if (mode == JI_STRING) {
        if (i >= vm->strs[src].len) return 0;
        uint16_t c = js_str_at(vm, src, i);
        /* a surrogate pair is one code point; a lone surrogate, high or low, one of its own */
        uint32_t w = 1;
        if (c >= 0xD800 && c <= 0xDBFF && i + 1 < vm->strs[src].len) {
            uint16_t d = js_str_at(vm, src, i + 1);
            if (d >= 0xDC00 && d <= 0xDFFF) w = 2;
        }
        *out = jv_str(js_str_sub(vm, src, i, i + w));
        vm->objs[it].b = i + w;
        return 1;
    }
    /* a Map's or a Set's live entries: an array of keys and values, the dead holes; past the end, done for good */
    uint32_t arr = vm->objs[src].a, step = mode == JI_SET || mode == JI_SET_ENTRIES ? 1 : 2;
    while (i < vm->objs[arr].b && vm->slots[vm->objs[arr].a + i] == JV_HOLE) i += step;
    if (i >= vm->objs[arr].b) { vm->objs[it].b = 0xFFFFFFFFu; return 0; }
    jv k = vm->slots[vm->objs[arr].a + i];
    if (mode == JI_SET || mode == JI_MAP_KEYS) *out = k;
    else if (mode == JI_MAP_VALUES) *out = vm->slots[vm->objs[arr].a + i + 1];
    else {
        uint32_t pair = js_array_new(vm, 0);
        js_array_push(vm, pair, k);
        js_array_push(vm, pair, mode == JI_SET_ENTRIES ? k : vm->slots[vm->objs[arr].a + i + 1]);
        *out = jv_obj(pair);
    }
    vm->objs[it].b = i + step;
    return 1;
}

/* an array pattern's i-th value from what its slot of the stack holds: an array, read by index, or an iterator's record;
   past the end undefined, and the slot too, for good */
static jv js_pat_step(js_vm *vm, uint32_t slot, uint32_t i) {
    uint32_t o = jv_idx(vm->stack[slot]);
    jv x = JV_UNDEF;
    if (vm->objs[o].kind == JK_ARRAY) {
        if (i >= vm->objs[o].b) { vm->stack[slot] = JV_UNDEF; return JV_UNDEF; }
        x = vm->slots[vm->objs[o].a + i];
        return x != JV_HOLE ? x : js_get_value(vm, jv_obj(o), jv_num((double)i));
    }
    if (js_iter_step(vm, o, &x)) return x;
    if (!vm->throwing) vm->stack[slot] = JV_UNDEF;
    return JV_UNDEF;
}
/* ... its rest, from the i-th value on: an array */
static jv js_pat_rest(js_vm *vm, uint32_t slot, uint32_t i) {
    uint32_t arr = js_array_new(vm, 0);
    for (; jv_is_obj(vm->stack[slot]); i++) {
        jv x = js_pat_step(vm, slot, i);
        if (vm->throwing) return JV_UNDEF;
        if (jv_is_obj(vm->stack[slot])) js_array_push(vm, arr, x);
    }
    return jv_obj(arr);
}

/* the values of iterable v appended to array arr (a spread's, its site at pc, or Array.from's): a plain array's and a Set's
   copied, no iterator made */
void js_spread(js_vm *vm, uint32_t arr, jv v, uint32_t pc) {
    jv x;
    uint32_t kind = jv_is_obj(v) ? vm->objs[jv_idx(v)].kind : JK_PLAIN;
    if ((kind != JK_ARRAY && kind != JK_SET) || !js_iter_plain(vm, v)) {
        jv it = js_iter_of_at(vm, v, pc);
        while (!vm->throwing && js_iter_step(vm, jv_idx(it), &x)) js_array_push(vm, arr, x);
        return;
    }
    if (kind == JK_SET) {
        uint32_t held = vm->objs[jv_idx(v)].a, m = vm->objs[held].b, to = vm->objs[arr].b;
        js_array_room(vm, arr, to + m);
        uint64_t *ss = data(vm->slots);
        uint32_t from = vm->objs[held].a, at0 = vm->objs[arr].a;
        for (uint32_t i = 0; i < m; i++) if (ss[from + i] != JV_HOLE) ss[at0 + to++] = ss[from + i];
        vm->objs[arr].b = to;
        return;
    }
    uint32_t src = jv_idx(v), n = vm->objs[src].b, k = vm->objs[arr].b, i = 0;
    js_array_room(vm, arr, k + n);
    uint32_t from = vm->objs[src].a, to = vm->objs[arr].a + k;
    uint64_t *slots = data(vm->slots);
    for (; i < n && slots[from + i] != JV_HOLE; i++) slots[to + i] = slots[from + i];
    vm->objs[arr].b = k + i;
    for (; i < vm->objs[src].b && !vm->throwing; i++) {
        x = js_get_value(vm, v, jv_num(i));
        if (!vm->throwing) js_array_push(vm, arr, x);
    }
}

/* an iterator left before its end (a for-of's break, return or throw): a generator
   resumed to return, the protocol's return() called; an exception in flight kept */
void js_iter_close(js_vm *vm, uint32_t it) {
    if (!it || vm->objs[it].kind != JK_ITER) return;
    uint32_t mode = vm->objs[it].c, src = vm->objs[it].a;
    if (mode == JI_HELPER) {
        /* a helper closed through its own return (which closes what it reads) */
        int hw = vm->throwing;
        jv hs = vm->exception;
        vm->throwing = 0;
        jv rf = js_get(vm, jv_obj(it), A_RETURN);
        if (!vm->throwing && js_is_callable(vm, rf)) js_call(vm, rf, jv_obj(it), 0, 0);
        if (hw) { vm->throwing = hw; vm->exception = hs; }
        return;
    }
    if ((mode != JI_GEN && mode != JI_PROTOCOL) || vm->objs[it].b) return;
    vm->objs[it].b = 1;
    int was = vm->throwing;
    jv saved = vm->exception;
    vm->throwing = 0;
    if (mode == JI_GEN) {
        int done = 0;
        js_gen_send(vm, src, JV_UNDEF, 2, &done);
    } else {
        jv rf = js_get(vm, jv_obj(src), A_RETURN);
        if (!vm->throwing && js_is_callable(vm, rf)) {
            jv r = js_call(vm, rf, jv_obj(src), 0, 0);
            if (!vm->throwing && !jv_is_obj(r)) js_result_error(vm, r);
        } else if (!vm->throwing && !jv_is_nullish(rf)) js_not_function(vm, rf);
    }
    if (was) { vm->throwing = was; vm->exception = saved; }
}

jv js_iter_result(js_vm *vm, jv v, int done) {
    uint32_t r = js_obj_new(vm, JK_PLAIN, vm->object_proto);
    js_define(vm, r, A_VALUE, v, 0);
    js_define(vm, r, A_DONE, jv_bool(done), 0);
    return jv_obj(r);
}

/* a sync iterator sent next (mode 0), throw (1) or return (2), with arg when has_arg:
   its result's value and done; 1 when sent, 0 when it has no such method, -1 when it
   threw (a result that is not an object a TypeError) */
int js_iter_send(js_vm *vm, uint32_t it, int mode, jv arg, int has_arg, jv *value, int *done) {
    uint32_t src = vm->objs[it].a, im = vm->objs[it].c;
    *value = JV_UNDEF;
    *done = 1;
    if (im == JI_GEN) {
        int d = 0;
        jv r = js_gen_send(vm, src, arg, mode, &d);
        if (vm->throwing) { vm->objs[it].b = 1; return -1; }
        if (d) vm->objs[it].b = 1;
        *value = r;
        *done = d;
        return 1;
    }
    if (im == JI_PROTOCOL) {
        jv m = vm->objs[it].x;
        if (mode != 0) {
            m = js_get(vm, jv_obj(src), mode == 1 ? A_THROW : A_RETURN);
            if (vm->throwing) return -1;
            if (jv_is_nullish(m)) return 0;
        }
        if (!js_is_callable(vm, m)) { js_not_function(vm, m); return -1; }
        jv a1[1] = { arg };
        jv r = js_call(vm, m, jv_obj(src), a1, has_arg ? 1 : 0);
        if (vm->throwing) return -1;
        if (!jv_is_obj(r)) { js_result_error(vm, r); return -1; }
        jv d = js_get(vm, r, A_DONE);
        if (vm->throwing) return -1;
        *done = js_truthy(vm, d);
        *value = js_get(vm, r, A_VALUE);
        return vm->throwing ? -1 : 1;
    }
    /* a builtin iterator: next alone */
    if (mode != 0) return 0;
    jv v = JV_UNDEF;
    if (js_iter_step(vm, it, &v)) { *value = v; *done = 0; return 1; }
    return vm->throwing ? -1 : 1;
}

/* for await's and an async yield*'s iterator (GetIterator, async): a record of the
   value's Symbol.asyncIterator's iterator and its next, else of its sync iterator,
   seen as an async one */
static jv js_aiter_of_at(js_vm *vm, jv v, uint32_t pc);
jv js_aiter_of(js_vm *vm, jv v) { return js_aiter_of_at(vm, v, 0); }
static jv js_aiter_of_at(js_vm *vm, jv v, uint32_t pc) {
    /* V8's: nothing's Symbol.asyncIterator a property read from nothing; a method that is no function called all the
       same ("undefined is not a function", or the iteration's words) */
    jv f = js_get(vm, v, JS_KEY_ASYNC_ITERATOR);
    if (vm->throwing) return JV_HOLE;
    if (jv_is_nullish(f)) {
        jv sf = js_get(vm, v, JS_KEY_ITERATOR);
        if (vm->throwing) return JV_HOLE;
        if (!js_is_callable(vm, sf)) return js_call_error(vm, pc, sf, 0);
        jv it = js_iter_with(vm, v, sf);
        if (vm->throwing) return JV_HOLE;
        return jv_obj(js_iter_new(vm, jv_idx(it), JI_FROM_SYNC));
    }
    if (!js_is_callable(vm, f)) return js_call_error(vm, pc, f, 0);
    jv it = js_call(vm, f, v, 0, 0);
    if (vm->throwing) return JV_HOLE;
    if (!jv_is_obj(it)) return js_throw_msg(vm, vm->type_error_proto, "Result of the Symbol.asyncIterator method is not an object");
    jv next = js_get(vm, it, A_NEXT);
    if (vm->throwing) return JV_HOLE;
    uint32_t rec = js_iter_new(vm, jv_idx(it), JI_ASYNC);
    vm->objs[rec].x = next;
    return jv_obj(rec);
}

/* ---- generators and async runs ----
   A suspended frame lives in its object's array: [pc, env, callee, argc, func, flags,
   this, new.target, arguments, handlers' count, its call's this], then each try handler
   of the frame (pc, sp from the base, env), then its slots and operands from its base.
   What names an object (the environments, the callee, the arguments) is kept as that
   object, for the collector to follow: a block's environment may be held by its suspended
   frame alone. Resumed, it is a frame again at the top of the stack, above its call's this
   and its callee, entered from C (its return comes back to js_gen_resume), the value it was
   sent and how pushed for its GEN_RESUME. */

static jv js_gen_held(uint32_t o) { return o ? jv_obj(o) : JV_UNDEF; }

static void js_gen_save(js_vm *vm, uint32_t fi, uint32_t pc, uint32_t sp) {
    js_frame f = vm->frames[fi];
    uint32_t arr = vm->objs[f.gen].b, nh = vm->nhandlers - f.handlers, n = JS_GEN_HEAD + 3 * nh + (sp - f.base);
    if (!arr) { arr = js_array_new(vm, 0); vm->objs[f.gen].b = arr; }
    vm->objs[arr].b = 0;
    js_array_room(vm, arr, n);
    vm->objs[arr].b = n;
    uint32_t at = vm->objs[arr].a;
    const uint64_t *stack = data(vm->stack);
    const js_handler *hands = data(vm->handlers);
    uint64_t *slots = data(vm->slots);
    slots[at] = jv_num(pc);
    slots[at + 1] = js_gen_held(f.env);
    slots[at + 2] = js_gen_held(f.callee);
    slots[at + 3] = jv_num(f.argc);
    slots[at + 4] = jv_num(f.func);
    slots[at + 5] = jv_num(f.flags & ~(uint32_t)JFR_NATIVE_ENTRY);
    slots[at + 6] = f.thisv;
    slots[at + 7] = f.newt;
    slots[at + 8] = js_gen_held(f.args);
    slots[at + 9] = jv_num(nh);
    slots[at + 10] = f.base - f.sp0 == 2 ? stack[f.sp0] : JV_UNDEF;
    at += JS_GEN_HEAD;
    for (uint32_t h = f.handlers; h < f.handlers + nh; h++, at += 3) {
        slots[at] = jv_num(hands[h].pc);
        slots[at + 1] = jv_num(hands[h].sp - f.base);
        slots[at + 2] = js_gen_held(hands[h].env);
    }
    for (uint32_t i = f.base; i < sp; i++) slots[at++] = stack[i];
}

static uint32_t js_gen_num(js_vm *vm, uint32_t arr, uint32_t i) { return (uint32_t)jv_dbl(vm->slots[vm->objs[arr].a + i]); }
static uint32_t js_gen_obj(js_vm *vm, uint32_t arr, uint32_t i) {
    jv v = vm->slots[vm->objs[arr].a + i];
    return jv_is_obj(v) ? jv_idx(v) : 0;
}

/* room for more of the try blocks the calls are in */
static int js_handler_room(js_vm *vm, uint32_t more) {
    size_t n = len(vm->handlers), m = n;
    while (m < (size_t)vm->nhandlers + more) m *= 2;
    if (m > JS_HANDLERS_MAX) return 0;
    if (m > n) {
        js_handler h0;
        memset(&h0, 0, sizeof h0);
        resize(vm->handlers, m, h0);
    }
    return 1;
}

jv js_gen_resume(js_vm *vm, uint32_t g, jv value, int mode, int *done) {
    *done = 1;
    uint32_t st = vm->objs[g].a;
    if (st == JG_RUNNING) return js_throw_msg(vm, vm->type_error_proto, "Generator is already running");
    if (st == JG_DONE || (st == JG_START && mode != 0)) {
        vm->objs[g].a = JG_DONE;
        vm->objs[g].b = 0;
        if (mode == 1) return js_throw(vm, value);
        return mode == 2 ? value : JV_UNDEF;
    }
    if (!js_c_room(vm)) return JV_HOLE;
    uint32_t arr = vm->objs[g].b;
    uint32_t total = vm->objs[arr].b, nh = js_gen_num(vm, arr, 9);
    uint32_t nstack = total - JS_GEN_HEAD - 3 * nh;
    uint32_t sp0 = vm->sp, base = sp0 + 2, n = vm->nframes;
    if (!js_room(vm, base + nstack + 2 + JS_STACK_MARGIN, n + 2) || !js_handler_room(vm, nh))
        return js_throw_msg(vm, vm->range_error_proto, "Maximum call stack size exceeded");
    js_frame fr;
    memset(&fr, 0, sizeof fr);
    fr.pc = js_gen_num(vm, arr, 0);
    fr.env = js_gen_obj(vm, arr, 1);
    fr.callee = js_gen_obj(vm, arr, 2);
    fr.argc = js_gen_num(vm, arr, 3);
    fr.func = js_gen_num(vm, arr, 4);
    fr.flags = js_gen_num(vm, arr, 5) | JFR_NATIVE_ENTRY;
    fr.thisv = vm->slots[vm->objs[arr].a + 6];
    fr.newt = vm->slots[vm->objs[arr].a + 7];
    fr.args = js_gen_obj(vm, arr, 8);
    fr.base = base;
    fr.sp0 = sp0;
    fr.handlers = vm->nhandlers;
    fr.gen = g;
    for (uint32_t h = 0; h < nh; h++) {
        js_handler hd;
        hd.frame = n;
        hd.pc = js_gen_num(vm, arr, JS_GEN_HEAD + 3 * h);
        hd.sp = base + js_gen_num(vm, arr, JS_GEN_HEAD + 3 * h + 1);
        hd.env = js_gen_obj(vm, arr, JS_GEN_HEAD + 3 * h + 2);
        vm->handlers[vm->nhandlers++] = hd;
    }
    {
        uint64_t *stack = data(vm->stack);
        const uint64_t *slots = data(vm->slots);
        uint32_t from = vm->objs[arr].a + JS_GEN_HEAD + 3 * nh;
        stack[sp0] = slots[vm->objs[arr].a + JS_GEN_HEAD - 1];
        stack[sp0 + 1] = jv_obj(fr.callee);
        for (uint32_t i = 0; i < nstack; i++) stack[base + i] = slots[from + i];
        uint32_t sp = base + nstack;
        if (st == JG_YIELD || st == JG_AWAIT) { stack[sp] = value; stack[sp + 1] = jv_num(mode); sp += 2; }
        vm->sp = sp;
    }
    js_frame *frames = data(vm->frames);
    frames[n] = fr;
    vm->nframes = n + 1;
    vm->objs[g].a = JG_RUNNING;
    vm->depth++;
    jv r = js_run(vm, n);
    vm->depth--;
    if (vm->throwing) { vm->objs[g].a = JG_DONE; vm->objs[g].b = 0; return JV_HOLE; }
    *done = vm->objs[g].a == JG_DONE;
    return r;
}

jv js_gen_send(js_vm *vm, uint32_t g, jv value, int mode, int *done) {
    uint32_t sp0 = vm->sp;
    *done = 1;
    /* (its room for more is js_gen_resume's to ask for) */
    if (sp0 + 2 > len(vm->stack) && !js_room(vm, sp0 + 2, vm->nframes)) return js_throw_msg(vm, vm->range_error_proto, "Maximum call stack size exceeded");
    vm->stack[sp0] = jv_obj(g);
    vm->stack[sp0 + 1] = jv_obj(vm->gen_fns[mode]);
    vm->sp = sp0 + 2;
    js_ncall nc = { sp0, vm->nframes };
    push(vm->ncalls, nc);
    jv r = js_gen_resume(vm, g, value, mode, done);
    pop(vm->ncalls);
    vm->sp = sp0;
    return r;
}

/* yield*'s step: the inner iterator sent the value as next, throw or return; *fin when
   it finished (*ret: as a return), *out its value then, else the value to yield */
static void js_yield_star(js_vm *vm, jv it, jv recv, int mode, jv *out, int *fin, int *ret) {
    *fin = 0;
    *ret = 0;
    jv res = JV_UNDEF;
    if (jv_is_obj(it) && vm->objs[jv_idx(it)].kind == JK_GENERATOR) {
        int done = 0;
        jv r = js_gen_send(vm, jv_idx(it), recv, mode, &done);
        if (vm->throwing) return;
        *out = r;
        if (done) { *fin = 1; *ret = mode == 2; }
        return;
    }
    if (mode == 0) {
        jv nf = js_get(vm, it, A_NEXT);
        if (vm->throwing) return;
        jv a1[1] = { recv };
        res = js_call(vm, nf, it, a1, 1);
    } else {
        jv m = js_get(vm, it, mode == 1 ? A_THROW : A_RETURN);
        if (vm->throwing) return;
        if (jv_is_nullish(m)) {
            if (mode == 2) { *fin = 1; *ret = 1; *out = recv; return; }
            jv rf = js_get(vm, it, A_RETURN);
            if (!vm->throwing && js_is_callable(vm, rf)) js_call(vm, rf, it, 0, 0);
            if (!vm->throwing) js_throw_msg(vm, vm->type_error_proto, "The iterator does not provide a 'throw' method");
            return;
        }
        jv a1[1] = { recv };
        res = js_call(vm, m, it, a1, 1);
    }
    if (vm->throwing) return;
    if (!jv_is_obj(res)) { js_result_error(vm, res); return; }
    jv d = js_get(vm, res, A_DONE);
    if (vm->throwing) return;
    *out = js_get(vm, res, A_VALUE);
    if (vm->throwing) return;
    if (js_truthy(vm, d)) { *fin = 1; *ret = mode == 2; }
}

/* an iterable's iterator object (yield*'s): what Symbol.iterator gives; a generator itself */
static jv js_iterator_object(js_vm *vm, jv v, uint32_t pc) {
    if (jv_is_obj(v) && vm->objs[jv_idx(v)].kind == JK_GENERATOR && !vm->shapes[vm->objs[jv_idx(v)].shape].count) return v;
    if (jv_is_nullish(v)) return js_not_iterable(vm, v, pc);
    jv f = js_get(vm, v, JS_KEY_ITERATOR);
    if (vm->throwing) return JV_HOLE;
    if (!js_is_callable(vm, f)) return js_not_iterable(vm, v, pc);
    jv it = js_call(vm, f, v, 0, 0);
    if (vm->throwing) return JV_HOLE;
    if (!jv_is_obj(it)) return js_throw_msg(vm, vm->type_error_proto, "Result of the Symbol.iterator method is not an object");
    return it;
}

/* ---- calls ---- */

/* a constructor's prototype property: its own data property, else through js_get */
static jv js_ctor_proto(js_vm *vm, jv ctor) {
    if (jv_is_obj(ctor)) {
        uint32_t o = jv_idx(ctor);
        uint32_t e = js_shape_find(vm, vm->objs[o].shape, A_PROTOTYPE);
        if (e && !(vm->shapes[e].flags & JS_SHAPE_ACCESSOR)) {
            jv v = vm->slots[vm->objs[o].slots + vm->shapes[e].slot];
            if (v != JV_HOLE) return v;
        }
    }
    return js_get(vm, ctor, A_PROTOTYPE);
}

uint32_t js_new_proto(js_vm *vm, jv newt, jv callee, uint32_t own_proto) {
    if (newt == callee || !jv_is_obj(newt)) return own_proto;
    jv p = js_ctor_proto(vm, newt);
    return !vm->throwing && jv_is_obj(p) ? jv_idx(p) : own_proto;
}

/* room on the value stack for sp values and in the frames for n frames: each grows by
   doubling, up to its maximum (0 past it: the caller throws a RangeError). The
   interpreter's borrows are taken again after any call, so a growth moves nothing it
   holds. */
int js_room(js_vm *vm, uint32_t sp, uint32_t n) {
    if (sp > JS_STACK_MAX || n > JS_FRAMES_MAX) return 0;
    if (sp > len(vm->stack)) {
        size_t m = len(vm->stack) * 2;
        if (m < sp) m = sp;
        if (m > JS_STACK_MAX) m = JS_STACK_MAX;
        resize(vm->stack, m, JV_UNDEF);
    }
    if (n > len(vm->frames)) {
        size_t m = len(vm->frames) * 2;
        if (m < n) m = n;
        if (m > JS_FRAMES_MAX) m = JS_FRAMES_MAX;
        js_frame f0;
        memset(&f0, 0, sizeof f0);
        resize(vm->frames, m, f0);
    }
    return 1;
}

/* whether the C stack is down to the floor script may take it to (js_c_floor) */
#define C_LOW(vm) ((uint64_t)(uintptr_t)__builtin_frame_address(0) < (vm)->c_floor)
int js_c_low(js_vm *vm) { return C_LOW(vm); }
int js_c_room(js_vm *vm) {
    if (!C_LOW(vm)) return 1;
    js_throw_msg(vm, vm->range_error_proto, "Maximum call stack size exceeded");
    return 0;
}

/* a call refused, no room left for it: V8's RangeError, whose stack begins with the function called (its frame is there
   when V8 finds it too deep; node's not an arrow function's) */
static jv js_call_over(js_vm *vm, jv fn, jv thisv) {
    if (jv_is_obj(fn) && vm->objs[jv_idx(fn)].kind == JK_CLOSURE && (vm->host || !(vm->funcs[vm->objs[jv_idx(fn)].a].flags & JF_ARROW))) {
        vm->over_fn = jv_idx(fn);
        vm->over_this = thisv;
    }
    js_throw_msg(vm, vm->range_error_proto, "Maximum call stack size exceeded");
    vm->over_fn = 0;
    vm->over_this = JV_UNDEF;
    return JV_HOLE;
}

/* a frame for the closure c, its argc arguments the values below vm->sp */
static int js_enter(js_vm *vm, uint32_t c, jv thisv, uint32_t argc, jv newt, uint32_t flags, uint32_t sp0) {
    uint32_t func = vm->objs[c].a, n = vm->nframes;
    uint32_t ff = vm->funcs[func].flags, np = vm->funcs[func].nparams, ns = vm->funcs[func].nslots;
    uint32_t want = vm->sp + JS_STACK_MARGIN + ns;
    if ((want > len(vm->stack) || n + 2 > len(vm->frames)) && !js_room(vm, want, n + 2)) {
        js_call_over(vm, jv_obj(c), thisv);
        return 0;
    }
    if (ff & JF_LEXCTX) {
        newt = vm->objs[c].x;
        thisv = vm->slots[vm->objs[vm->objs[jv_idx(newt)].a].a + JCX_THIS];
    } else if (ff & JF_ARROW) thisv = vm->objs[c].x;
    else if (!(ff & JF_STRICT) && !(flags & JFR_CONSTRUCT) && !jv_is_obj(thisv)) {
        /* a sloppy function's this: undefined and null the global object, a primitive its wrapper */
        if (jv_is_nullish(thisv) || thisv == JV_HOLE) thisv = jv_obj(vm->global);
        else thisv = js_to_object(vm, thisv);
    }
    uint32_t base = vm->sp - argc, arr = 0;
    if (ff & (JF_ARGUMENTS | JF_HAS_REST)) {
        arr = js_array_new(vm, argc);
        for (uint32_t i = 0; i < argc; i++) vm->slots[vm->objs[arr].a + i] = vm->stack[base + i];
    }
    uint32_t env = vm->objs[c].b, code = vm->funcs[func].code, hands = vm->nhandlers;
    js_frame *frames = data(vm->frames);
    frames[n].func = func;
    frames[n].pc = code;
    frames[n].base = base;
    frames[n].env = env;
    frames[n].callee = c;
    frames[n].argc = argc;
    frames[n].sp0 = sp0;
    frames[n].flags = flags;
    frames[n].thisv = thisv;
    frames[n].newt = newt;
    frames[n].args = arr;
    frames[n].handlers = hands;
    frames[n].gen = 0;
    vm->nframes = n + 1;
    uint64_t *stack = data(vm->stack);
    uint32_t sp = base + (argc > np ? np : argc);
    if (argc > np && js_fn_sloppy(ff)) {
        /* a sloppy function's arguments past its parameters: kept above its slots for its f.arguments, as V8's frame
           keeps every argument (js_fn_frame_prop) */
        uint32_t k = argc - np;
        if (ns > np) for (uint32_t i = k; i-- > 0;) stack[base + ns + i] = stack[base + np + i];
        while (sp < base + ns) stack[sp++] = JV_UNDEF;
        sp += k;
    } else while (sp < base + ns) stack[sp++] = JV_UNDEF;
    vm->sp = sp;
    return 1;
}

/* the bound function at `at` on the stack, about to be called or constructed with the argc arguments after it: its target put
   in its place, the arguments bound to it before the call's own, a chain of them (a bind of a bind) at once, the
   innermost's first. Called (newt 0), the innermost's this goes below it; constructed, a new.target that is one of them
   becomes the target. The arguments there are then; ~0u: no room for them */
static uint32_t js_unbind(js_vm *vm, uint32_t at, uint32_t argc, jv *newt) {
    uint32_t b = jv_idx(vm->stack[at]), last = b;
    uint64_t more = 0;
    for (uint32_t t = b; vm->objs[t].kind == JK_BOUND; t = vm->objs[t].a) {
        more += vm->objs[t].c;
        if (newt && *newt == jv_obj(t)) *newt = jv_obj(vm->objs[t].a);
        last = t;
    }
    if (more > JS_STACK_MAX || !js_room(vm, at + 1 + argc + (uint32_t)more + JS_STACK_MARGIN, vm->nframes + 2)) return ~0u;
    const js_obj *objs = data(vm->objs);
    const uint64_t *slots = data(vm->slots);
    uint64_t *stack = data(vm->stack);
    uint32_t n = (uint32_t)more, put = at + 1 + n;
    if (n) for (uint32_t i = argc; i-- > 0;) stack[put + i] = stack[at + 1 + i];
    for (uint32_t t = b; objs[t].kind == JK_BOUND; t = objs[t].a) {
        put -= objs[t].c;
        for (uint32_t i = 0; i < objs[t].c; i++) stack[put + i] = slots[objs[t].b + i];
    }
    stack[at] = jv_obj(objs[last].a);
    if (!newt) stack[at - 1] = objs[last].x;
    vm->sp = at + 1 + n + argc;
    return n + argc;
}

/* Function.prototype.apply's list put on the stack from sp on: how many it has, ~0u when it threw */
static uint32_t js_apply_list(js_vm *vm, jv list, uint32_t sp) {
    if (jv_is_nullish(list)) return 0;
    if (!jv_is_obj(list)) { js_throw_msg(vm, vm->type_error_proto, "CreateListFromArrayLike called on non-object"); return ~0u; }
    uint32_t o = jv_idx(list), a = vm->objs[o].kind == JK_ARRAY ? o : 0;
    double d = a ? vm->objs[a].b : 0;
    if (!a) {
        jv lv = js_get(vm, list, A_LENGTH);
        if (vm->throwing) return ~0u;
        d = js_to_number(vm, lv);
        if (vm->throwing) return ~0u;
    }
    if (d > 134217727) { js_throw_msg(vm, vm->range_error_proto, "Invalid array length"); return ~0u; }
    uint32_t n = d >= 1 ? (d > JS_STACK_MAX ? JS_STACK_MAX : (uint32_t)d) : 0;
    if (!js_room(vm, sp + n + JS_STACK_MARGIN, vm->nframes + 2)) {
        js_throw_msg(vm, vm->range_error_proto, "Maximum call stack size exceeded");
        return ~0u;
    }
    for (uint32_t i = 0; i < n; i++) {
        jv v = a && i < vm->objs[a].b ? vm->slots[vm->objs[a].a + i] : JV_HOLE;
        if (v == JV_HOLE) v = js_get_value(vm, list, jv_num(i));
        if (vm->throwing) return ~0u;
        vm->stack[sp + i] = v;
        vm->sp = sp + i + 1;
    }
    return n;
}

/* what is called or constructed (newt) at `at` on the stack: a bound function, or Function.prototype.call or apply given
   a function: the one it stands for put in its place with its this and its arguments, how many it returns. ~0u when it
   is none of them (or refuses its call itself), or threw */
uint32_t js_stand_in(js_vm *vm, uint32_t at, uint32_t argc, jv *newt) {
    uint32_t o = jv_idx(vm->stack[at]);
    if (vm->objs[o].kind == JK_BOUND) {
        if (newt && !js_is_constructor(vm, jv_obj(o))) return ~0u;
        uint32_t n = js_unbind(vm, at, argc, newt);
        if (n == ~0u) js_call_over(vm, jv_obj(o), newt ? JV_UNDEF : vm->stack[at - 1]);
        return n;
    }
    if (newt || (o != vm->call_fns[0] && o != vm->call_fns[1]) || !js_is_callable(vm, vm->stack[at - 1])) return ~0u;
    jv a0 = argc ? vm->stack[at + 1] : JV_UNDEF;
    uint32_t n = argc ? argc - 1 : 0;
    if (o == vm->call_fns[1]) {
        n = js_apply_list(vm, argc > 1 ? vm->stack[at + 2] : JV_UNDEF, at + 1 + argc);
        if (n == ~0u) return ~0u;
        for (uint32_t i = 0; i < n; i++) vm->stack[at + 1 + i] = vm->stack[at + 1 + argc + i];
    } else for (uint32_t i = 0; i < n; i++) vm->stack[at + 1 + i] = vm->stack[at + 2 + i];
    vm->stack[at] = vm->stack[at - 1];
    vm->stack[at - 1] = a0;
    vm->sp = at + 1 + n;
    return n;
}

/* a class's heritage (ClassDefinitionEvaluation's): null, or a constructor whose prototype
   is an object or null. Its prototype object's parent and its constructor's parent into
   *proto and *ctor: 1; else 0, V8's TypeError thrown (the value as it reads without
   running it, a function by its source) */
static int js_class_heritage(js_vm *vm, jv parent, uint32_t *proto, uint32_t *ctor) {
    if (parent == JV_NULL) { *proto = 0; return 1; }
    if (!js_is_constructor(vm, parent)) { js_extends_error(vm, parent, 0); return 0; }
    jv pp = js_get(vm, parent, A_PROTOTYPE);
    if (vm->throwing) return 0;
    if (!jv_is_obj(pp) && pp != JV_NULL) { js_extends_error(vm, pp, 1); return 0; }
    *proto = jv_is_obj(pp) ? jv_idx(pp) : 0;
    *ctor = jv_idx(parent);
    return 1;
}

/* a function constructed by the interpreter's new or super() that is no constructor: the
   error of the instruction the top frame is at (its pc past the operands; the _ARR forms
   have none), V8's words naming its expression */
static jv js_new_fail(js_vm *vm, jv fn) {
    uint32_t fi = vm->nframes - 1, pc = vm->frames[fi].pc & ~JS_PC_NATIVE;
    vm->frames[fi].pc = pc;
    uint32_t b1 = pc >= 1 ? vm->code[pc - 1] : 0;
    uint32_t op = b1 == OP_NEW_ARR || b1 == OP_SUPER_CALL_ARR ? b1 : pc >= 3 ? vm->code[pc - 3] : OP_NEW;
    js_call_fail(vm, op, fi, fn);
    return JV_HOLE;
}

/* a pattern's rest, OP_COPY_REST's: a new object with what the stack's top has but the keys of the object below, in its place */
void js_copy_rest(js_vm *vm) {
    uint32_t sp = vm->sp, o = js_obj_new(vm, JK_PLAIN, vm->object_proto);
    jv src = vm->stack[sp - 1], keys = vm->stack[sp - 2], so = js_to_object(vm, src);
    if (!vm->throwing) js_copy_own(vm, o, jv_idx(so), 0, jv_idx(keys));
    vm->stack[sp - 2] = jv_obj(o);
}

/* a class's field defined (CreateDataPropertyOrThrow) on what the constructor made or gave back, or the class: its value on
   the stack's top, the object below that, or below its key (atom 0) */
void js_def_field(js_vm *vm, uint32_t atom, uint32_t ic) {
    uint32_t sp = vm->sp, key = atom;
    jv v = vm->stack[sp - 1], obj = vm->stack[sp - (atom ? 2 : 3)], k = atom ? jv_str(atom) : vm->stack[sp - 2];
    uint32_t o = jv_idx(obj), sh = vm->objs[o].shape, kind = vm->objs[o].kind, fl = vm->objs[o].flags;
    int ok = 1, simple = (kind == JK_PLAIN || kind == JK_ERROR) && (fl & (JO_EXTENSIBLE | JO_EXOTIC)) == JO_EXTENSIBLE;
    js_ic c = vm->ics[ic];
    /* the key added before to an object of this shape: the shape it gives is known */
    if (simple && c.shape && c.shape == sh && !(fl & JO_WATCHED)) {
        js_obj_room(vm, o, c.slot);
        vm->objs[o].shape = c.hshape;
        vm->slots[vm->objs[o].slots + c.slot] = v;
        return;
    }
    if (!atom) key = js_prop_key(vm, k, &ok);
    if (!ok) return;
    if (simple) {
        uint32_t e = js_shape_find(vm, sh, key);
        if (!e && !(fl & JO_WATCHED)) {
            js_add(vm, o, key, v, 0);
            js_ic n = { sh, 0, vm->objs[o].shape, vm->shapes[vm->objs[o].shape].slot };
            if (atom) vm->ics[ic] = n;
            return;
        }
        if (!e || !vm->shapes[e].flags || vm->slots[vm->objs[o].slots + vm->shapes[e].slot] == JV_HOLE) { js_define(vm, o, key, v, 0); return; }
    }
    if (key == A_PROTOTYPE && (fl & JO_CLASS_CTOR)) js_throw_msg(vm, vm->type_error_proto, "Classes may not have a static property named 'prototype'");
    else js_create_data_throw(vm, obj, k, v);
}

/* a call of a function that is not a closure: a native's, or a proxy's */
static jv js_call_other(js_vm *vm, jv fn, jv thisv, uint32_t args, uint32_t argc, jv newt) {
    uint32_t o = jv_idx(fn);
    /* constructed (newt given): a constructor only. js_construct has asked already; the
       interpreter's new and super() ask here, out of js_run's hot path */
    if (newt != JV_UNDEF && !js_is_constructor(vm, fn)) return js_new_fail(vm, fn);
    if (vm->objs[o].kind == JK_PROXY) return js_proxy_call(vm, o, thisv, args, argc, newt);
    if (vm->objs[o].kind == JK_NATIVE) {
        uint32_t id = vm->objs[o].a;
        if (id >= JS_HOST_NATIVES) {
            int handled = 0;
            jv r = js_host_call(vm, id, fn, thisv, args, argc, newt, &handled);
            if (handled) return r;
        }
        jv r = js_native_call(vm, id, fn, thisv, args, argc, newt);
        /* a class extending a native (super() reaching Error, Array, Map): the object the
           native made takes new.target's prototype */
        if (jv_is_obj(newt) && newt != fn && jv_is_obj(r) && !vm->throwing) {
            /* (an error another constructor made, a class's or Reflect.construct's; a collection has its prototype) */
            uint32_t k = vm->objs[jv_idx(r)].kind;
            if (k == JK_ERROR) vm->objs[jv_idx(r)].c |= 1;
            jv p = k == JK_MAP || k == JK_SET ? JV_UNDEF : js_ctor_proto(vm, newt);
            if (!vm->throwing && jv_is_obj(p) && vm->objs[jv_idx(r)].proto != jv_idx(p)) js_set_proto(vm, jv_idx(r), jv_idx(p));
        }
        return r;
    }
    return js_not_function(vm, fn);
}

jv js_call(js_vm *vm, jv fn, jv thisv, const jv *argv, uint32_t argc) {
    if (vm->throwing) return JV_HOLE;
    /* a native or the host calling back into script, nested: bounded before the C stack is */
    if (C_LOW(vm)) return js_call_over(vm, fn, thisv);
    uint32_t sp0 = vm->sp;
    if (jv_is_obj(fn) && (vm->objs[jv_idx(fn)].flags & JO_FASTCALL) && vm->nframes + 1 < len(vm->frames) &&
        (jv_is_obj(thisv) || jv_is_nullish(thisv) || (vm->funcs[vm->objs[jv_idx(fn)].a].flags & (JF_STRICT | JF_ARROW)))) {
        /* a closure the interpreter runs, the common case (a native's callback): its
           frame made here, read and written through borrows */
        uint32_t o = jv_idx(fn);
        const js_obj *objs = data(vm->objs);
        const js_func *funcs = data(vm->funcs);
        uint32_t func = objs[o].a;
        uint32_t ff = funcs[func].flags, np = funcs[func].nparams, ns = funcs[func].nslots;
        if (sp0 + argc + ns + JS_STACK_MARGIN < len(vm->stack)) {
            uint32_t env = objs[o].b, code = funcs[func].code, hands = vm->nhandlers, n = vm->nframes;
            jv tv = ff & JF_ARROW ? objs[o].x : !(ff & JF_STRICT) && !jv_is_obj(thisv) ? jv_obj(vm->global) : thisv;
            uint64_t *stack = data(vm->stack);
            stack[sp0] = thisv;
            stack[sp0 + 1] = fn;
            uint32_t base = sp0 + 2, given = argc > np ? np : argc, top = base + (ns > given ? ns : given);
            for (uint32_t i = 0; i < given; i++) stack[base + i] = argv[i];
            for (uint32_t i = given; i < ns; i++) stack[base + i] = JV_UNDEF;
            /* a sloppy function's arguments past its parameters: kept above its slots (js_enter's) */
            if (argc > np && js_fn_sloppy(ff)) for (uint32_t i = np; i < argc; i++) stack[top++] = argv[i];
            vm->sp = top;
            js_frame *frames = data(vm->frames);
            frames[n].func = func;
            frames[n].pc = code;
            frames[n].base = base;
            frames[n].env = env;
            frames[n].callee = o;
            frames[n].argc = argc;
            frames[n].sp0 = sp0;
            frames[n].flags = JFR_NATIVE_ENTRY;
            frames[n].thisv = tv;
            frames[n].newt = JV_UNDEF;
            frames[n].args = 0;
            frames[n].handlers = hands;
            frames[n].gen = 0;
            vm->nframes = n + 1;
            vm->depth++;
            jv r = js_run(vm, n);
            vm->depth--;
            vm->sp = sp0;
            return r;
        }
    }
    if (!js_is_callable(vm, fn)) return js_not_function(vm, fn);
    if (!js_room(vm, sp0 + argc + JS_STACK_MARGIN, vm->nframes + 2)) return js_call_over(vm, fn, thisv);
    {
        uint64_t *stack = data(vm->stack);
        stack[sp0] = thisv;
        stack[sp0 + 1] = fn;
        for (uint32_t i = 0; i < argc; i++) stack[sp0 + 2 + i] = argv[i];
        vm->sp = sp0 + 2 + argc;
    }
    if (vm->objs[jv_idx(fn)].kind == JK_BOUND) {
        argc = js_unbind(vm, sp0 + 1, argc, 0);
        if (argc == ~0u) { vm->sp = sp0; return js_call_over(vm, fn, thisv); }
        thisv = vm->stack[sp0];
        fn = vm->stack[sp0 + 1];
    }
    uint32_t o = jv_idx(fn);
    jv r;
    if (vm->objs[o].kind == JK_CLOSURE) {
        if (vm->objs[o].flags & JO_CLASS_CTOR) { vm->sp = sp0; return js_class_call_error(vm, o); }
        if (!js_enter(vm, o, thisv, argc, JV_UNDEF, JFR_NATIVE_ENTRY, sp0)) { vm->sp = sp0; return JV_HOLE; }
        vm->depth++;
        r = js_run(vm, vm->nframes - 1);
        vm->depth--;
    } else {
        js_ncall nc = { sp0, vm->nframes };
        push(vm->ncalls, nc);
        r = js_call_other(vm, fn, thisv, sp0 + 2, argc, JV_UNDEF);
        pop(vm->ncalls);
    }
    vm->sp = sp0;
    return r;
}

/* new fn(...): the object its prototype makes, unless the function returns one */
jv js_construct(js_vm *vm, jv fn, const jv *argv, uint32_t argc, jv newt) {
    if (vm->throwing) return JV_HOLE;
    if (C_LOW(vm)) return js_call_over(vm, fn, JV_UNDEF);
    if (!js_is_constructor(vm, fn)) return js_not_constructor(vm, fn);
    uint32_t sp0 = vm->sp;
    if (!js_room(vm, sp0 + argc + JS_STACK_MARGIN, vm->nframes + 2)) return js_call_over(vm, fn, JV_UNDEF);
    vm->stack[vm->sp++] = JV_UNDEF;
    vm->stack[vm->sp++] = fn;
    for (uint32_t i = 0; i < argc; i++) vm->stack[vm->sp++] = argv[i];
    if (vm->objs[jv_idx(fn)].kind == JK_BOUND) {
        argc = js_unbind(vm, sp0 + 1, argc, &newt);
        if (argc == ~0u) { vm->sp = sp0; return js_call_over(vm, fn, JV_UNDEF); }
        fn = vm->stack[sp0 + 1];
    }
    uint32_t o = jv_idx(fn);
    jv r;
    if (vm->objs[o].kind == JK_CLOSURE) {
        jv thisv = JV_HOLE;
        if (!(vm->objs[o].flags & JO_DERIVED)) {
            jv p = js_ctor_proto(vm, newt);
            if (vm->throwing) { vm->sp = sp0; return JV_HOLE; }
            uint32_t made = js_obj_new(vm, JK_PLAIN, jv_is_obj(p) ? jv_idx(p) : vm->object_proto);
            if (newt == fn) vm->objs[made].b = vm->objs[o].a + 1;
            thisv = jv_obj(made);
        }
        if (!js_enter(vm, o, thisv, argc, newt, JFR_NATIVE_ENTRY | JFR_CONSTRUCT, sp0)) { vm->sp = sp0; return JV_HOLE; }
        vm->depth++;
        r = js_run(vm, vm->nframes - 1);
        vm->depth--;
    } else {
        js_ncall nc = { sp0, vm->nframes | JS_PC_NATIVE };
        push(vm->ncalls, nc);
        r = js_call_other(vm, fn, JV_HOLE, sp0 + 2, argc, newt);
        pop(vm->ncalls);
    }
    vm->sp = sp0;
    return r;
}

/* ---- the interpreter ---- */

static uint32_t js_rd16(const uint8_t *c, uint32_t p) { uint16_t v; memcpy(&v, c + p, 2); return v; }
static uint32_t js_rd32(const uint8_t *c, uint32_t p) { uint32_t v; memcpy(&v, c + p, 4); return v; }
#define RD16(p) js_rd16(code, p)
#define RD32(p) js_rd32(code, p)
#define CALLABLE(v) (jv_is_obj(v) && (objs[jv_idx(v)].kind == JK_CLOSURE || objs[jv_idx(v)].kind == JK_NATIVE || objs[jv_idx(v)].kind == JK_BOUND || \
                     (objs[jv_idx(v)].kind == JK_PROXY && objs[jv_idx(v)].c)))
#define RELOAD() (code = data(vm->code), stack = data(vm->stack), objs = data(vm->objs), funcs = data(vm->funcs), frames = data(vm->frames), slots = data(vm->slots))
/* before a call of C that may throw, call or collect: the stack's top and the instruction left where it finds them */
#define SYNC() (vm->sp = sp, frames[fi].pc = pc)
/* whether frame FI is an arrow function's or an eval's that has its call's this, new.target and function with it */
#define HAS_CTX(FI) (jv_is_obj(frames[FI].newt) && objs[jv_idx(frames[FI].newt)].kind == JK_RECORD)
/* super() done in frame FI: R its this from here on */
#define SUPER_DONE(FI, R) { if (!HAS_CTX(FI) && frames[FI].thisv == JV_HOLE) frames[FI].thisv = R; else { js_super_done(vm, FI, R); RELOAD(); } }

static jv js_ref_error(js_vm *vm, uint32_t atom, const char *what) {
    uint32_t m = js_str_concat(vm, atom, js_str_ascii(vm, what));
    return js_throw(vm, jv_obj(js_error_new(vm, vm->reference_error_proto, m)));
}
/* a call where a target stands: V8's words for an assignment's, a prefix and a postfix operator's, a loop's */
static void js_lhs_error(js_vm *vm, uint32_t kind) {
    js_throw_msg(vm, vm->reference_error_proto, kind == 1 ? "Invalid left-hand side expression in prefix operation" :
                 kind == 2 ? "Invalid left-hand side expression in postfix operation" :
                 kind == 3 ? "Invalid left-hand side in for-loop" : "Invalid left-hand side in assignment");
}
/* fn, made under a computed key, named by it (prefix 1 "get ", 2 "set "), unless a class with a static name: a symbol
   by its description in brackets */
static void js_name_fn(js_vm *vm, jv key, uint32_t fn, uint32_t prefix) {
    if (js_shape_find(vm, vm->objs[fn].shape, A_NAME)) return;
    uint32_t t;
    if (jv_is_sym(key)) {
        t = vm->syms[jv_idx(key)].desc;
        t = t ? js_str_concat(vm, js_str_ascii(vm, "["), js_str_concat(vm, t, js_str_ascii(vm, "]"))) : A_EMPTY;
    } else t = js_to_string(vm, key);
    if (prefix) t = js_str_concat(vm, js_str_ascii(vm, prefix == 1 ? "get " : "set "), t);
    js_define(vm, fn, A_NAME, jv_str(t), JS_SHAPE_HIDDEN | JS_SHAPE_READONLY);
}

/* a let, const, class or import read before its declaration ran (its temporal dead zone) */
static jv js_tdz_error(js_vm *vm, uint32_t atom) {
    uint32_t m = js_str_concat(vm, js_str_ascii(vm, "Cannot access '"), js_str_concat(vm, atom, js_str_ascii(vm, "' before initialization")));
    return js_throw(vm, jv_obj(js_error_new(vm, vm->reference_error_proto, m)));
}
/* ... by x++, whose name is its site's text (the instruction's at pc) */
static void js_inc_dead(js_vm *vm, uint32_t pc) {
    js_site s = { 0, 0, 0, 0 };
    if (!js_site_at(vm, pc, &s)) return;
    vector<char> t;
    append_range(t, data(vm->src) + s.start, s.end - s.start);
    js_tdz_error(vm, js_atom(vm, js_str_utf8(vm, data(t), len(t))));
}

/* ---- a call an arrow function or a direct eval takes with it ----
   Its this (a hole until a derived constructor's super() made it), its new.target and its function, in an array a record
   holds, which the frame keeps where its new.target was. */
static uint32_t js_ctx_arr(js_vm *vm, jv newt) {
    return jv_is_obj(newt) && vm->objs[jv_idx(newt)].kind == JK_RECORD ? vm->objs[jv_idx(newt)].a : 0;
}
static jv js_ctx_of(js_vm *vm, uint32_t fi) {
    jv nt = vm->frames[fi].newt;
    if (js_ctx_arr(vm, nt)) return nt;
    uint32_t arr = js_array_new(vm, 0);
    js_array_push(vm, arr, vm->frames[fi].thisv);
    js_array_push(vm, arr, nt);
    js_array_push(vm, arr, jv_obj(vm->frames[fi].callee));
    uint32_t r = js_obj_new(vm, JK_RECORD, 0);
    vm->objs[r].a = arr;
    vm->frames[fi].newt = jv_obj(r);
    return jv_obj(r);
}
/* what frame fi's call has there: its own, or, in an arrow function or an eval, the call's it was made in */
static jv js_ctx_get(js_vm *vm, uint32_t fi, uint32_t what) {
    uint32_t arr = js_ctx_arr(vm, vm->frames[fi].newt);
    if (arr) return vm->slots[vm->objs[arr].a + what];
    return what == JCX_NEWT ? vm->frames[fi].newt : what == JCX_FN ? jv_obj(vm->frames[fi].callee) : vm->frames[fi].thisv;
}
/* this, read while frame fi has none yet: super() may have made it in an arrow function; else V8's ReferenceError */
static jv js_this_late(js_vm *vm, uint32_t fi) {
    jv t = js_ctx_get(vm, fi, JCX_THIS);
    if (t == JV_HOLE)
        return js_throw_msg(vm, vm->reference_error_proto, "Must call super constructor in derived class before accessing 'this' or returning from derived constructor");
    vm->frames[fi].thisv = t;
    return t;
}
/* super(...) done in frame fi, r what the parent made: this from here on, unless there was one (V8 asks only now) */
static void js_super_done(js_vm *vm, uint32_t fi, jv r) {
    if (js_ctx_get(vm, fi, JCX_THIS) != JV_HOLE) { js_throw_msg(vm, vm->reference_error_proto, "Super constructor may only be called once"); return; }
    uint32_t arr = js_ctx_arr(vm, vm->frames[fi].newt);
    if (arr) vm->slots[vm->objs[arr].a + JCX_THIS] = r;
    vm->frames[fi].thisv = r;
}

uint32_t js_env_new(js_vm *vm, uint32_t parent, uint32_t n) {
    uint32_t e = js_obj_new(vm, JK_ENV, 0);
    vm->objs[e].slots = js_slots_alloc(vm, n ? n : 1);
    vm->objs[e].cap = n;
    vm->objs[e].a = parent;
    vm->objs[e].b = n;
    return e;
}

/* the global name atom: the script's lexical bindings, then the global object */
static jv js_global_get(js_vm *vm, uint32_t atom, uint32_t ic, int *found) {
    jv v;
    uint32_t f;
    *found = 1;
    if (js_get_own(vm, vm->global_lex, atom, &v, &f)) {
        if (ic) {
            uint32_t e = js_shape_find(vm, vm->objs[vm->global_lex].shape, atom);
            js_ic c = { 0, vm->global_lex, vm->objs[vm->global_lex].shape, vm->shapes[e].slot };
            vm->ics[ic] = c;
        }
        return v;
    }
    uint32_t g = vm->global;
    if (js_has(vm, g, atom)) {
        uint32_t h = 0, e = 0;
        jv r = js_obj_get(vm, g, atom, jv_obj(g), &h, &e);
        if (ic && h == g && e && !vm->throwing) {
            uint32_t at = e;
            if (e & JS_WHERE_ROW) {
                /* an attribute whose value is a field: its value's own slot */
                uint32_t key = js_host_field(vm, e & ~JS_WHERE_ROW);
                at = key ? js_shape_find(vm, vm->objs[g].shape, key) : 0;
                if (at) { vm->objs[g].flags |= JO_WATCHED; vm->ic_host = 1; }
            }
            if (at) { js_ic c = { 0, g, vm->objs[g].shape, vm->shapes[at].slot }; vm->ics[ic] = c; }
        }
        return r;
    }
    *found = 0;
    return JV_UNDEF;
}

/* a script's var and function declared on the global object (ECMA-262 CreateGlobalVarBinding, CreateGlobalFunctionBinding;
   an eval's configurable, a script's not): a var's property there already stays as it is; a function's takes the place
   of a configurable one, sets the value of one that is not, and is refused by one that is read-only or an accessor. A
   let or const of the name of a property not configurable is refused too */
static int js_global_fixed(js_vm *vm, uint32_t atom) {
    uint32_t e = js_shape_find(vm, vm->objs[vm->global].shape, atom);
    return e && (vm->shapes[e].flags & JS_SHAPE_FIXED) && vm->slots[vm->objs[vm->global].slots + vm->shapes[e].slot] != JV_HOLE;
}
static void js_global_var(js_vm *vm, uint32_t atom, int eval) {
    if (!js_shape_live(vm, vm->global, atom)) js_define(vm, vm->global, atom, JV_UNDEF, eval ? 0 : JS_SHAPE_FIXED);
}
static void js_global_func(js_vm *vm, uint32_t atom, jv f, int eval) {
    uint32_t g = vm->global, flags = eval ? 0 : JS_SHAPE_FIXED;
    if (!js_shape_live(vm, g, atom)) { js_define(vm, g, atom, f, flags); return; }
    uint32_t have = vm->shapes[js_shape_find(vm, vm->objs[g].shape, atom)].flags;
    if ((have & JS_SHAPE_FIXED) && (have & (JS_SHAPE_ACCESSOR | JS_SHAPE_READONLY | JS_SHAPE_HIDDEN))) {
        uint32_t m = js_str_concat(vm, js_str_ascii(vm, "Identifier '"), js_str_concat(vm, atom, js_str_ascii(vm, "' has already been declared")));
        js_throw(vm, jv_obj(js_error_new(vm, vm->syntax_error_proto, m)));
    } else if ((have & JS_SHAPE_FIXED) || have == flags) js_define(vm, g, atom, f, have);
    else js_redefine(vm, g, atom, f, flags);
}

/* the operators' slow paths, shared by their instructions: the operands converted
   (valueOf and toString may run, and throw: NaN then, vm->throwing set) */
/* a - b, a * b, a / b, a % b, a ** b, a & b ... a >>> b for any operands: numbers, or
   BigInts both (one of each is a TypeError) */
static jv js_operand(js_vm *vm, jv v) {
    if (jv_is_num(v)) return v;
    jv p = js_to_primitive(vm, v, 0);
    if (vm->throwing || jv_is_num(p) || jv_is_big(p)) return p;
    return jv_num(js_to_number(vm, p));
}
static jv js_arith_slow(js_vm *vm, uint32_t op, jv a, jv b) {
    jv pa = js_operand(vm, a);
    if (vm->throwing) return JV_HOLE;
    jv pb = js_operand(vm, b);
    if (vm->throwing) return JV_HOLE;
    if (jv_is_big(pa) || jv_is_big(pb)) {
        if (jv_is_big(pa) && jv_is_big(pb)) return js_big_binop(vm, op, pa, pb);
        return js_throw_msg(vm, vm->type_error_proto, "Cannot mix BigInt and other types, use explicit conversions");
    }
    double x = jv_dbl(pa), y = jv_dbl(pb);
    if (op == OP_SUB) return jv_num(x - y);
    if (op == OP_MUL) return jv_num(x * y);
    if (op == OP_DIV) return jv_num(x / y);
    if (op == OP_MOD) return jv_num(js_mod(x, y));
    if (op == OP_POW) return jv_num(js_pow(x, y));
    int32_t ia = js_to_int32(x), ib = js_to_int32(y);
    if (op == OP_BAND) return jv_num((double)(ia & ib));
    if (op == OP_BOR) return jv_num((double)(ia | ib));
    if (op == OP_BXOR) return jv_num((double)(ia ^ ib));
    if (op == OP_SHL) return jv_num((double)(int32_t)((uint32_t)ia << (ib & 31)));
    if (op == OP_SAR) return jv_num((double)(ia >> (ib & 31)));
    return jv_num((double)((uint32_t)ia >> (ib & 31)));
}
/* a comparison by LT LE GT GE SEQ SNE EQ NE, any operands: its truth */
static int js_cmp_slow(js_vm *vm, uint32_t cmp, jv a, jv b) {
    if (cmp >= 4) {
        int r = cmp <= 5 ? js_strict_eq(vm, a, b) : js_loose_eq(vm, a, b);
        return cmp == 5 || cmp == 7 ? !r : r;
    }
    int l = cmp == 0 || cmp == 3 ? js_less(vm, a, b, 0) : js_less(vm, b, a, 1);
    return cmp == 0 || cmp == 2 ? l == 1 : l == 0;
}

/* the instructions written once each by these: x and y the operands' numbers. A fast
   path goes on to the next instruction (goto next); a slow one may throw, and leaves
   the switch for the exception's check (break). */
#define ARITH(OPC, EXPR) case OPC: { \
    jv b_ = stack[sp - 1], a_ = stack[sp - 2]; \
    if (jv_is_num(a_) && jv_is_num(b_)) { double x = jv_dbl(a_), y = jv_dbl(b_); stack[sp - 2] = jv_num(EXPR); sp--; goto next; } \
    SYNC(); \
    jv r_ = js_arith_slow(vm, OPC, a_, b_); RELOAD(); \
    if (vm->throwing) break; \
    sp--; \
    stack[sp - 1] = r_; \
    goto next; }
#define ARITH_I(OPC, BASE, EXPR) case OPC: { \
    jv a_ = stack[sp - 1]; \
    double y = (double)(int32_t)RD32(pc); \
    pc += 4; \
    if (jv_is_num(a_)) { double x = jv_dbl(a_); stack[sp - 1] = jv_num(EXPR); goto next; } \
    SYNC(); \
    jv r_ = js_arith_slow(vm, BASE, a_, jv_num(y)); RELOAD(); \
    if (vm->throwing) break; \
    stack[sp - 1] = r_; \
    goto next; }
#define REL(OPC, EXPR, CMPN) case OPC: { \
    jv b_ = stack[sp - 1], a_ = stack[sp - 2]; \
    int r_; \
    if (jv_is_num(a_) && jv_is_num(b_)) { double x = jv_dbl(a_), y = jv_dbl(b_); r_ = EXPR; } \
    else { SYNC(); r_ = js_cmp_slow(vm, CMPN, a_, b_); RELOAD(); if (vm->throwing) break; } \
    sp--; \
    stack[sp - 1] = jv_bool(r_); \
    goto next; }
/* the jump taken when the truth is WHEN; a backward one counts a step */
/* a loop's turn, a jump back: the step budget counted, and the collector asked once enough was made since its last,
   at the depth the host lets it run (js_gc_live) */
#define LOOP_TURN() \
    if (++vm->steps > vm->step_budget) { vm->throwing = 2; vm->exception = JV_UNDEF; break; } \
    if (vm->gc_allocs >= vm->gc_due && vm->depth == vm->gc_live_depth) { SYNC(); js_gc_live(vm); RELOAD(); }
#define JUMP_WHEN(R, WHEN) \
    if ((R) != (WHEN)) { pc += 4; goto next; } \
    int32_t off_ = (int32_t)RD32(pc); \
    pc = (uint32_t)((int32_t)pc + 4 + off_); \
    if (off_ < 0) { LOOP_TURN(); } \
    goto next;
#define JREL(OPC, EXPR, CMPN, WHEN) case OPC: { \
    jv b_ = stack[sp - 1], a_ = stack[sp - 2]; \
    sp -= 2; \
    int r_; \
    if (jv_is_num(a_) && jv_is_num(b_)) { double x = jv_dbl(a_), y = jv_dbl(b_); r_ = EXPR; } \
    else { SYNC(); r_ = js_cmp_slow(vm, CMPN, a_, b_); RELOAD(); if (vm->throwing) break; } \
    JUMP_WHEN(r_, WHEN) }
/* a local's: its comparison with an integer and the jump; its arithmetic with an
   integer or another local, the result pushed */
#define JREL_LI(OPC, EXPR, CMPN, WHEN) case OPC: { \
    jv a_ = stack[base + RD16(pc)]; \
    double y = (double)(int32_t)RD32(pc + 2); \
    pc += 6; \
    int r_; \
    if (jv_is_num(a_)) { double x = jv_dbl(a_); r_ = EXPR; } \
    else { SYNC(); r_ = js_cmp_slow(vm, CMPN, a_, jv_num(y)); RELOAD(); if (vm->throwing) break; } \
    JUMP_WHEN(r_, WHEN) }
#define ARITH_LI(OPC, BASE, EXPR) case OPC: { \
    jv a_ = stack[base + RD16(pc)]; \
    double y = (double)(int32_t)RD32(pc + 2); \
    pc += 6; \
    if (jv_is_num(a_)) { double x = jv_dbl(a_); stack[sp++] = jv_num(EXPR); goto next; } \
    SYNC(); \
    jv r_ = BASE == OP_ADD ? js_add_slow(vm, a_, jv_num(y)) : js_arith_slow(vm, BASE, a_, jv_num(y)); RELOAD(); \
    if (vm->throwing) break; \
    stack[sp++] = r_; \
    goto next; }
#define ARITH_LL(OPC, BASE, EXPR) case OPC: { \
    jv a_ = stack[base + RD16(pc)], b_ = stack[base + RD16(pc + 2)]; \
    pc += 4; \
    if (jv_is_num(a_) && jv_is_num(b_)) { double x = jv_dbl(a_), y = jv_dbl(b_); stack[sp++] = jv_num(EXPR); goto next; } \
    SYNC(); \
    jv r_ = BASE == OP_ADD ? js_add_slow(vm, a_, b_) : js_arith_slow(vm, BASE, a_, b_); RELOAD(); \
    if (vm->throwing) break; \
    stack[sp++] = r_; \
    goto next; }
#define JEQ_STRICT(OPC, WHEN) case OPC: { \
    jv b_ = stack[sp - 1], a_ = stack[sp - 2]; \
    sp -= 2; \
    int r_; \
    if (jv_is_num(a_) && jv_is_num(b_)) r_ = jv_dbl(a_) == jv_dbl(b_); \
    else if ((jv_is_str(a_) && jv_is_str(b_)) || (jv_is_big(a_) && jv_is_big(b_))) { r_ = js_strict_eq(vm, a_, b_); RELOAD(); } \
    else r_ = a_ == b_; \
    JUMP_WHEN(r_, WHEN) }
#define JEQ_LOOSE(OPC, WHEN) case OPC: { \
    jv b_ = stack[sp - 1], a_ = stack[sp - 2]; \
    sp -= 2; \
    int r_; \
    if (jv_is_num(a_) && jv_is_num(b_)) r_ = jv_dbl(a_) == jv_dbl(b_); \
    else { SYNC(); r_ = js_loose_eq(vm, a_, b_); RELOAD(); if (vm->throwing) break; } \
    JUMP_WHEN(r_, WHEN) }

/* a class's constructor that extends another returned what is neither an object nor undefined: V8's error, thrown once
   the constructor's frame is gone (its own handlers do not see it) */
static void js_derived_return(js_vm *vm, uint32_t fi) {
    vm->nhandlers = vm->frames[fi].handlers;
    vm->nframes = fi;
    js_throw_msg(vm, vm->type_error_proto, "Derived constructors may only return object or undefined");
    vm->nframes = fi + 1;
}

/* a function called with argc values of the stack as they are there, from the interpreter: its result */
static jv js_call_values(js_vm *vm, jv fn, uint32_t args, uint32_t argc) {
    vector<jv> av;
    for (uint32_t i = 0; i < argc; i++) push(av, vm->stack[args + i]);
    return js_call(vm, fn, JV_UNDEF, data(av), argc);
}

/* runs the frames from the top until the frame where returns: its result; or
   JV_HOLE when an exception passes it (vm->exception holds it) */
jv js_run(js_vm *vm, uint32_t entry_frame) {
    uint32_t fi = vm->nframes - 1;
    /* the code, the stack, the objects, the functions and the frames read through
       borrows, taken again after any call that may grow them (RELOAD): the safe part
       refuses a borrow used past such a call */
    const uint8_t *code = data(vm->code);
    uint64_t *stack = data(vm->stack);
    js_obj *objs = data(vm->objs);
    js_func *funcs = data(vm->funcs);
    js_frame *frames = data(vm->frames);
    uint64_t *slots = data(vm->slots);
    uint32_t pc = frames[fi].pc, base = frames[fi].base, sp = vm->sp;
    for (;;) {
    next:;
        uint8_t op = code[pc];
        pc++;
        switch (op) {
        case OP_UNDEF: stack[sp++] = JV_UNDEF; goto next;
        case OP_NULL: stack[sp++] = JV_NULL; goto next;
        case OP_TRUE: stack[sp++] = JV_TRUE; goto next;
        case OP_FALSE: stack[sp++] = JV_FALSE; goto next;
        case OP_HOLE: stack[sp++] = JV_HOLE; goto next;
        case OP_CONST: stack[sp++] = vm->consts[RD32(pc)]; pc += 4; goto next;
        case OP_INT: stack[sp++] = jv_num((double)(int32_t)RD32(pc)); pc += 4; goto next;
        case OP_STR: stack[sp++] = jv_str(RD32(pc)); pc += 4; goto next;
        case OP_DUP: stack[sp] = stack[sp - 1]; sp++; goto next;
        case OP_DUP2: stack[sp] = stack[sp - 2]; stack[sp + 1] = stack[sp - 1]; sp += 2; goto next;
        case OP_POP: sp--; goto next;
        case OP_SWAP: { jv t = stack[sp - 1]; stack[sp - 1] = stack[sp - 2]; stack[sp - 2] = t; goto next; }
        case OP_ROT3: { jv c = stack[sp - 1]; stack[sp - 1] = stack[sp - 2]; stack[sp - 2] = stack[sp - 3]; stack[sp - 3] = c; goto next; }
        case OP_ROT4: {
            jv d = stack[sp - 1];
            stack[sp - 1] = stack[sp - 2];
            stack[sp - 2] = stack[sp - 3];
            stack[sp - 3] = stack[sp - 4];
            stack[sp - 4] = d;
            goto next;
        }
        case OP_GET_LOC: stack[sp++] = stack[base + RD16(pc)]; pc += 2; goto next;
        case OP_PUT_LOC: stack[base + RD16(pc)] = stack[--sp]; pc += 2; goto next;
        case OP_SET_LOC: stack[base + RD16(pc)] = stack[sp - 1]; pc += 2; goto next;
        case OP_GET_LOC_CHK: {
            jv v = stack[base + RD16(pc)];
            uint32_t atom = RD32(pc + 2);
            pc += 6;
            if (v == JV_HOLE) { SYNC(); js_tdz_error(vm, atom); RELOAD(); break; }
            stack[sp++] = v;
            goto next;
        }
        case OP_PUT_LOC_CHK: case OP_SET_LOC_CHK: {
            /* an assignment to a let or a class before its declaration ran: V8's ReferenceError */
            uint32_t slot = RD16(pc), atom = RD32(pc + 2);
            pc += 6;
            if (stack[base + slot] == JV_HOLE) { SYNC(); js_tdz_error(vm, atom); RELOAD(); break; }
            stack[base + slot] = stack[sp - 1];
            if (op == OP_PUT_LOC_CHK) sp--;
            goto next;
        }
        case OP_PUT_ENV_CHK: case OP_SET_ENV_CHK: {
            uint32_t depth = code[pc], idx = RD16(pc + 1), atom = RD32(pc + 3);
            pc += 7;
            uint32_t e = frames[fi].env;
            for (uint32_t d = 0; d < depth; d++) e = objs[e].a;
            if (slots[objs[e].slots + idx] == JV_HOLE) { SYNC(); js_tdz_error(vm, atom); RELOAD(); break; }
            slots[objs[e].slots + idx] = stack[sp - 1];
            if (op == OP_PUT_ENV_CHK) sp--;
            goto next;
        }
        case OP_GET_ENV: {
            uint32_t depth = code[pc], idx = RD16(pc + 1);
            pc += 3;
            uint32_t e = frames[fi].env;
            for (uint32_t d = 0; d < depth; d++) e = objs[e].a;
            stack[sp++] = slots[objs[e].slots + idx];
            goto next;
        }
        case OP_PUT_ENV: case OP_SET_ENV: {
            uint32_t depth = code[pc], idx = RD16(pc + 1);
            pc += 3;
            uint32_t e = frames[fi].env;
            for (uint32_t d = 0; d < depth; d++) e = objs[e].a;
            slots[objs[e].slots + idx] = stack[sp - 1];
            if (op == OP_PUT_ENV) sp--;
            goto next;
        }
        case OP_GET_ENV_CHK: {
            uint32_t depth = code[pc], idx = RD16(pc + 1), atom = RD32(pc + 3);
            pc += 7;
            uint32_t e = frames[fi].env;
            for (uint32_t d = 0; d < depth; d++) e = objs[e].a;
            jv v = slots[objs[e].slots + idx];
            if (v == JV_HOLE) { SYNC(); js_tdz_error(vm, atom); RELOAD(); break; }
            stack[sp++] = v;
            goto next;
        }
        case OP_GET_GLOBAL: case OP_TYPEOF_GLOBAL: {
            uint32_t atom = RD32(pc), ic = op == OP_GET_GLOBAL ? RD32(pc + 4) : 0;
            pc += op == OP_GET_GLOBAL ? 8 : 4;
            if (ic) {
                js_ic c = vm->ics[ic];
                if (c.holder && objs[c.holder].shape == c.hshape) {
                    jv v = slots[objs[c.holder].slots + c.slot];
                    if (v != JV_HOLE && v != JV_TDZ) { stack[sp++] = v; goto next; }
                }
            }
            SYNC();
            int found = 0;
            jv v = js_global_get(vm, atom, ic, &found); RELOAD();
            if (vm->throwing) break;
            if (v == JV_TDZ) { js_tdz_error(vm, atom); RELOAD(); break; }
            if (!found && op == OP_GET_GLOBAL) { js_ref_error(vm, atom, " is not defined"); RELOAD(); break; }
            { jv rv_ = op == OP_TYPEOF_GLOBAL ? jv_str(found ? js_typeof(vm, v) : A_UNDEFINED) : v; RELOAD(); stack[sp++] = rv_; }
            break;
        }
        case OP_PUT_GLOBAL: case OP_SET_GLOBAL: {
            uint32_t atom = RD32(pc);
            pc += 8;
            jv v = stack[sp - 1];
            if (op == OP_PUT_GLOBAL) sp--;
            SYNC();
            jv cur;
            uint32_t f;
            int has_lex = js_get_own(vm, vm->global_lex, atom, &cur, &f);
            RELOAD();
            if (has_lex) {
                if (cur == JV_TDZ) { js_tdz_error(vm, atom); RELOAD(); break; }
                js_define(vm, vm->global_lex, atom, v, 0); RELOAD();
                break;
            }
            /* strict code's assignment to a name nowhere declared throws */
            if (funcs[frames[fi].func].flags & JF_STRICT) {
                int known = js_has(vm, vm->global, atom); RELOAD();
                if (!known) { js_ref_error(vm, atom, " is not defined"); RELOAD(); break; }
            }
            int sr = js_set(vm, jv_obj(vm->global), atom, v); RELOAD();
            if (sr == 2 && (funcs[frames[fi].func].flags & JF_STRICT)) { js_set_refused(vm, jv_obj(vm->global), atom); RELOAD(); }
            break;
        }
        case OP_DEF_VAR: {
            uint32_t atom = RD32(pc);
            pc += 4;
            js_global_var(vm, atom & ~JS_SYM_KEY, (atom & JS_SYM_KEY) != 0); RELOAD();
            break;
        }
        case OP_DEF_LEX: {
            uint32_t atom = RD32(pc);
            pc += 4;
            jv cur;
            uint32_t f;
            int has_lex = js_get_own(vm, vm->global_lex, atom, &cur, &f) || js_global_fixed(vm, atom);
            RELOAD();
            if (has_lex) {
                SYNC();
                uint32_t m = js_str_concat(vm, js_str_ascii(vm, "Identifier '"), js_str_concat(vm, atom, js_str_ascii(vm, "' has already been declared"))); RELOAD();
                js_throw(vm, jv_obj(js_error_new(vm, vm->syntax_error_proto, m))); RELOAD();
                break;
            }
            js_define(vm, vm->global_lex, atom, JV_TDZ, 0); RELOAD();
            break;
        }
        case OP_DEF_FUNC: {
            uint32_t atom = RD32(pc);
            pc += 4;
            sp--;
            SYNC();
            js_global_func(vm, atom & ~JS_SYM_KEY, stack[sp], (atom & JS_SYM_KEY) != 0); RELOAD();
            break;
        }
        case OP_ENTER_ENV: {
            uint32_t n = RD16(pc);
            pc += 2;
            { uint32_t ne = js_env_new(vm, frames[fi].env, n); RELOAD(); frames[fi].env = ne; }
            break;
        }
        case OP_LEAVE_ENV: frames[fi].env = objs[frames[fi].env].a; goto next;
        case OP_COPY_ENV: {
            uint32_t old = frames[fi].env, n = objs[old].b;
            uint32_t e = js_env_new(vm, objs[old].a, n); RELOAD();
            for (uint32_t i = 0; i < n; i++) slots[objs[e].slots + i] = slots[objs[old].slots + i];
            frames[fi].env = e;
            break;
        }
        case OP_OBJECT: { jv rv_ = jv_obj(js_obj_new(vm, JK_PLAIN, vm->object_proto)); RELOAD(); stack[sp++] = rv_; } break;
        case OP_ARRAY: {
            uint32_t n = RD32(pc);
            pc += 4;
            uint32_t a = js_array_new(vm, n); RELOAD();
            for (uint32_t i = 0; i < n; i++) slots[objs[a].a + i] = stack[sp - n + i];
            sp -= n;
            stack[sp++] = jv_obj(a);
            break;
        }
        case OP_APPEND: js_array_push(vm, jv_idx(stack[sp - 2]), stack[sp - 1]); RELOAD(); sp--; break;
        case OP_APPEND_HOLE: js_array_push(vm, jv_idx(stack[sp - 1]), JV_HOLE); RELOAD(); break;
        case OP_SPREAD: {
            jv v = stack[sp - 1];
            uint32_t arr = jv_idx(stack[sp - 2]);
            SYNC();
            js_spread(vm, arr, v, pc - 1); RELOAD();
            sp--;
            break;
        }
        case OP_TO_PROPKEY: {
            SYNC();
            int kok = 1;
            uint32_t key = js_prop_key(vm, stack[sp - 1], &kok); RELOAD();
            if (!kok) break;
            stack[sp - 1] = js_key_is_sym(key) ? jv_sym(key & ~JS_SYM_KEY) : jv_str(key);
            goto next;
        }
        case OP_RUN_STATIC: {
            jv fn = stack[--sp];
            jv c = stack[sp - 1];
            objs[jv_idx(fn)].c = jv_idx(c);
            frames[fi].pc = pc;
            SYNC();
            js_call(vm, fn, c, 0, 0); RELOAD();
            break;
        }
        case OP_SET_PROTO_LIT: {
            jv v = stack[--sp];
            jv o = stack[sp - 1];
            if (jv_is_obj(v) || v == JV_NULL) { SYNC(); js_set_proto(vm, jv_idx(o), v == JV_NULL ? 0 : jv_idx(v)); RELOAD(); }
            goto next;
        }
        case OP_DEF_PROP: case OP_DEF_METHOD: {
            uint32_t atom = RD32(pc);
            pc += 4;
            jv v = stack[--sp];
            uint32_t o = jv_idx(stack[sp - 1]);
            if (op == OP_DEF_METHOD) objs[jv_idx(v)].c = o;
            js_define(vm, o, atom, v, op == OP_DEF_METHOD ? JS_SHAPE_HIDDEN : 0); RELOAD();
            break;
        }
        case OP_DEF_ELEM: case OP_DEF_METHOD_ELEM: {
            jv v = stack[sp - 1], k = stack[sp - 2];
            uint32_t o = jv_idx(stack[sp - 3]);
            SYNC();
            int kok = 1;
            uint32_t key = js_prop_key(vm, k, &kok); RELOAD();
            if (!kok) break;
            /* a class's computed static element named prototype: V8's TypeError */
            if (key == A_PROTOTYPE && (objs[o].flags & JO_CLASS_CTOR)) {
                js_throw_msg(vm, vm->type_error_proto, "Classes may not have a static property named 'prototype'"); RELOAD();
                break;
            }
            if (op == OP_DEF_METHOD_ELEM) objs[jv_idx(v)].c = o;
            js_define(vm, o, key, v, op == OP_DEF_METHOD_ELEM ? JS_SHAPE_HIDDEN : 0); RELOAD();
            sp -= 2;
            break;
        }
        case OP_DEF_GET: case OP_DEF_SET: case OP_DEF_GET_ELEM: case OP_DEF_SET_ELEM: {
            uint32_t atom;
            jv fn = stack[sp - 1];
            /* a class's accessor is not enumerable, an object literal's is */
            uint32_t hidden = code[pc] ? JS_SHAPE_HIDDEN : 0;
            pc++;
            if (op == OP_DEF_GET || op == OP_DEF_SET) { atom = RD32(pc); pc += 4; sp--; }
            else {
                SYNC();
                int kok = 1;
                atom = js_prop_key(vm, stack[sp - 2], &kok); RELOAD();
                if (!kok) break;
                sp -= 2;
            }
            uint32_t o = jv_idx(stack[sp - 1]);
            /* a class's computed static accessor named prototype: V8's TypeError, as a method's */
            if (hidden && atom == A_PROTOTYPE && (objs[o].flags & JO_CLASS_CTOR)) {
                js_throw_msg(vm, vm->type_error_proto, "Classes may not have a static property named 'prototype'"); RELOAD();
                break;
            }
            objs[jv_idx(fn)].c = o;
            int get = op == OP_DEF_GET || op == OP_DEF_GET_ELEM;
            js_define_accessor(vm, o, atom, get ? fn : JV_HOLE, get ? JV_HOLE : fn, hidden); RELOAD();
            break;
        }
        case OP_COPY_PROPS: {
            jv src = stack[--sp];
            uint32_t o = jv_idx(stack[sp - 1]);
            if (jv_is_obj(src) || jv_is_str(src)) {
                SYNC();
                jv so = js_to_object(vm, src); RELOAD();
                if (!vm->throwing) js_copy_own(vm, o, jv_idx(so), 0, 0);
                RELOAD();
            }
            break;
        }
        case OP_GET_PROP: case OP_GET_PROP2: {
            uint32_t atom = RD32(pc), ic = RD32(pc + 4);
            pc += 8;
            jv ov = stack[sp - 1];
            if (jv_is_obj(ov)) {
                uint32_t o = jv_idx(ov);
                js_ic c = vm->ics[ic];
                uint32_t sh = objs[o].shape;
                if (sh == c.shape) {
                    jv v = JV_HOLE;
                    if (c.holder == 0) v = slots[objs[o].slots + c.slot];
                    else if (c.holder == JS_IC_HOST) {
                        /* an attribute of the host's table: asked by its row */
                        SYNC();
                        v = js_host_read(vm, c.slot, ov); RELOAD();
                        if (vm->throwing) break;
                    } else if (c.holder != 0xFFFFFFFFu && objs[c.holder].shape == c.hshape) v = slots[objs[c.holder].slots + c.slot];
                    if (v != JV_HOLE) {
                        if (op == OP_GET_PROP) stack[sp - 1] = v;
                        else stack[sp++] = v;
                        goto next;
                    }
                }
                if (objs[o].kind == JK_ARRAY && atom == A_LENGTH) {
                    jv v = jv_num(objs[o].b);
                    if (op == OP_GET_PROP) stack[sp - 1] = v;
                    else stack[sp++] = v;
                    goto next;
                }
            }
            SYNC();
            /* an object pattern's first key read from nothing: V8's destructuring words */
            if (jv_is_nullish(ov) && js_destructure_at(vm, pc - 9, ov, atom)) { RELOAD(); break; }
            jv v = js_get_ic(vm, ov, atom, ic); RELOAD();
            if (vm->throwing) break;
            if (op == OP_GET_PROP) stack[sp - 1] = v;
            else stack[sp++] = v;
            break;
        }
        case OP_PUT_PROP: {
            uint32_t atom = RD32(pc), ic = RD32(pc + 4);
            pc += 8;
            jv v = stack[sp - 1], ov = stack[sp - 2];
            if (jv_is_obj(ov)) {
                uint32_t o = jv_idx(ov);
                js_ic c = vm->ics[ic];
                if (objs[o].shape == c.shape && c.shape && !(objs[o].flags & JO_FROZEN)) {
                    /* (a key deleted since, its slot a hole: added again at the end, on the slow path) */
                    if (c.holder == 0 && slots[objs[o].slots + c.slot] != JV_HOLE) {
                        slots[objs[o].slots + c.slot] = v;
                        stack[sp - 2] = v;
                        sp--;
                        goto next;
                    }
                    if (c.holder == JS_IC_HOST) {
                        SYNC();
                        js_host_write(vm, c.slot, ov, v); RELOAD();
                        if (vm->throwing) break;
                        stack[sp - 2] = v;
                        sp--;
                        break;
                    }
                    if (c.holder == 0xFFFFFFFFu && (objs[o].flags & (JO_EXTENSIBLE | JO_WATCHED)) == JO_EXTENSIBLE) {
                        js_obj_room(vm, o, c.slot); RELOAD();
                        objs[o].shape = c.hshape;
                        slots[objs[o].slots + c.slot] = v;
                        stack[sp - 2] = v;
                        sp--;
                        break;
                    }
                }
            }
            SYNC();
            int r = js_set_ic(vm, ov, atom, v, ic); RELOAD();
            if (vm->throwing) break;
            if (r == 2 && (funcs[frames[fi].func].flags & JF_STRICT)) { js_set_refused(vm, ov, atom); RELOAD(); break; }
            stack[sp - 2] = v;
            sp--;
            break;
        }
        case OP_GET_ELEM: case OP_GET_ELEM2: {
            jv k = stack[sp - 1], ov = stack[sp - 2];
            jv v = JV_HOLE;
            if (jv_is_obj(ov) && jv_is_num(k)) {
                uint32_t o = jv_idx(ov);
                double d = jv_dbl(k);
                if (objs[o].kind == JK_ARRAY && d >= 0 && d < (double)objs[o].b && d == (double)(uint32_t)d) {
                    v = slots[objs[o].a + (uint32_t)d];
                    if (v != JV_HOLE) {
                        if (op == OP_GET_ELEM) { sp--; stack[sp - 1] = v; }
                        else stack[sp - 1] = v;
                        goto next;
                    }
                } else if (objs[o].kind == JK_TYPEDARRAY && d >= 0 && d < (double)objs[o].b && d == (double)(uint32_t)d) {
                    v = js_ta_get(vm, o, (uint32_t)d); RELOAD();
                    if (op == OP_GET_ELEM) { sp--; stack[sp - 1] = v; }
                    else stack[sp - 1] = v;
                    goto next;
                }
            }
            if (v == JV_HOLE) {
                SYNC();
                v = js_get_value(vm, ov, k); RELOAD();
                if (vm->throwing) break;
            }
            if (op == OP_GET_ELEM) { sp--; stack[sp - 1] = v; }
            else stack[sp - 1] = v;
            break;
        }
        case OP_PUT_ELEM: {
            jv v = stack[sp - 1], k = stack[sp - 2], ov = stack[sp - 3];
            int done = 0;
            if (jv_is_obj(ov) && jv_is_num(k)) {
                uint32_t o = jv_idx(ov);
                double d = jv_dbl(k);
                if (objs[o].kind == JK_ARRAY && (objs[o].flags & JO_ELEM_SLOW) == JO_EXTENSIBLE && d >= 0 && d <= (double)objs[o].b && d == (double)(uint32_t)d) {
                    js_array_set(vm, o, (uint32_t)d, v); RELOAD();
                    done = 1;
                } else if (objs[o].kind == JK_TYPEDARRAY && d >= 0 && d < (double)objs[o].b && d == (double)(uint32_t)d) {
                    SYNC();
                    js_ta_set(vm, o, (uint32_t)d, v); RELOAD();
                    if (vm->throwing) break;
                    done = 1;
                }
            }
            if (!done) {
                SYNC();
                int r = js_set_value(vm, ov, k, v); RELOAD();
                if (vm->throwing) break;
                if (r == 2 && (funcs[frames[fi].func].flags & JF_STRICT)) {
                    uint32_t ka = js_prop_key(vm, k, &r); RELOAD();
                    if (vm->throwing) break;
                    js_set_refused(vm, ov, ka); RELOAD();
                    break;
                }
            }
            sp -= 2;
            stack[sp - 1] = v;
            break;
        }
        case OP_DEL_PROP: case OP_DEL_ELEM: {
            uint32_t atom = 0;
            if (op == OP_DEL_PROP) { atom = RD32(pc); pc += 4; SYNC(); }
            else {
                SYNC();
                int kok = 1;
                sp--;
                if (!jv_is_nullish(stack[sp - 1])) atom = js_prop_key(vm, stack[sp], &kok); RELOAD();
                if (!kok) break;
            }
            jv ov = stack[sp - 1];
            if (jv_is_nullish(ov)) { js_throw_msg(vm, vm->type_error_proto, "Cannot convert undefined or null to object"); RELOAD(); break; }
            int dr = jv_is_obj(ov) ? js_delete(vm, jv_idx(ov), atom) : !js_str_own(vm, ov, atom);
            RELOAD();
            if (vm->throwing) break;
            if (!dr && (funcs[frames[fi].func].flags & JF_STRICT)) { js_delete_refused(vm, ov, atom); RELOAD(); break; }
            stack[sp - 1] = jv_bool(dr);
            break;
        }
        case OP_IN: {
            jv ov = stack[--sp], k = stack[sp - 1];
            SYNC();
            if (!jv_is_obj(ov)) { js_in_error(vm, k, ov); RELOAD(); break; }
            int kok = 1;
            uint32_t key = js_prop_key(vm, k, &kok); RELOAD();
            if (!kok) break;
            uint32_t idx = 0;
            int found;
            int isarr = objs[jv_idx(ov)].kind == JK_ARRAY;
            int isidx = isarr && js_atom_index(vm, key, &idx);
            RELOAD();
            if (isidx && idx < objs[jv_idx(ov)].b && slots[objs[jv_idx(ov)].a + idx] != JV_HOLE) found = 1;
            else found = js_has(vm, jv_idx(ov), key);
            RELOAD();
            stack[sp - 1] = jv_bool(found);
            break;
        }
        case OP_INSTANCEOF: {
            jv c = stack[--sp];
            SYNC();
            int r = js_instance_of(vm, stack[sp - 1], c); RELOAD();
            stack[sp - 1] = jv_bool(r);
            break;
        }
        case OP_GET_SUPER: case OP_GET_SUPER_ELEM: {
            uint32_t atom = 0;
            SYNC();
            if (op == OP_GET_SUPER) { atom = RD32(pc); pc += 4; }
            else {
                int kok = 1;
                atom = js_prop_key(vm, stack[--sp], &kok); RELOAD();
                if (!kok) break;
            }
            uint32_t home = objs[frames[fi].callee].c;
            uint32_t p = home ? objs[home].proto : 0;
            uint32_t h = 0, e = 0;
            jv v = p ? js_obj_get(vm, p, atom, frames[fi].thisv, &h, &e) : home ? js_get(vm, JV_NULL, atom) : JV_UNDEF; RELOAD();
            if (vm->throwing) break;
            stack[sp++] = v;
            break;
        }
        case OP_PUT_SUPER: case OP_PUT_SUPER_ELEM: {
            /* super's [[Set]]: the home object's prototype's, this the receiver; a computed key converted now, after
               the value; the value left (a null prototype V8's TypeError, as a write to null) */
            uint32_t atom = 0;
            SYNC();
            if (op == OP_PUT_SUPER) { atom = RD32(pc); pc += 4; }
            else {
                int kok = 1;
                atom = js_prop_key(vm, stack[sp - 2], &kok); RELOAD();
                if (!kok) break;
            }
            jv v = stack[sp - 1];
            uint32_t home = objs[frames[fi].callee].c;
            uint32_t p = home ? objs[home].proto : 0;
            int strict = (funcs[frames[fi].func].flags & JF_STRICT) != 0;
            if (p) js_super_set(vm, p, atom, v, frames[fi].thisv, strict);
            else js_set(vm, JV_NULL, atom, v);
            RELOAD();
            if (vm->throwing) break;
            if (op == OP_PUT_SUPER_ELEM) { stack[sp - 2] = stack[sp - 1]; sp--; }
            break;
        }
        case OP_DELETE_SUPER:
            SYNC();
            js_throw_msg(vm, vm->reference_error_proto, "Unsupported reference to 'super'"); RELOAD();
            break;
        case OP_CLOSURE: {
            uint32_t func = RD32(pc);
            pc += 4;
            jv thisv = (funcs[func].flags & JF_ARROW) ? frames[fi].thisv : JV_UNDEF;
            if (funcs[func].flags & JF_LEXCTX) { thisv = js_ctx_of(vm, fi); RELOAD(); }
            uint32_t c = js_closure_new(vm, func, frames[fi].env, thisv); RELOAD();
            if (funcs[func].flags & JF_ARROW) objs[c].c = objs[frames[fi].callee].c;   /* super, through the arrow */
            stack[sp++] = jv_obj(c);
            break;
        }
        case OP_CALL: case OP_CALL0: case OP_NEW: case OP_CALL_ARR: case OP_NEW_ARR: case OP_SUPER_CALL: case OP_SUPER_CALL_ARR: {
            if (op == OP_CALL || op == OP_CALL0) {
                /* a closure's call, the common case: its frame made here, no record copied
                   (CALL0: no this on the stack, the callee's plain-call this) */
                uint32_t argc0 = RD16(pc);
                uint32_t nb = sp - argc0;
                jv cv = stack[nb - 1];
                if (jv_is_obj(cv) && (objs[jv_idx(cv)].flags & JO_FASTCALL)) {
                    uint32_t o = jv_idx(cv);
                    uint32_t func = objs[o].a;
                    uint32_t fl = funcs[func].flags, np = funcs[func].nparams, ns = funcs[func].nslots;
                    uint32_t n = vm->nframes;
                    jv tv0 = op == OP_CALL ? stack[nb - 2] : JV_UNDEF;
                    /* a sloppy function's this a primitive: boxed, on the general path */
                    int boxed = !(fl & (JF_STRICT | JF_ARROW)) && !jv_is_obj(tv0) && !jv_is_nullish(tv0) && tv0 != JV_HOLE;
                    if (!boxed && n + 1 < len(vm->frames) && sp + ns + JS_STACK_MARGIN < len(vm->stack)) {
                        uint32_t env0 = objs[o].b, code0 = funcs[func].code, hands0 = vm->nhandlers;
                        if (fl & JF_ARROW) tv0 = objs[o].x;
                        else if (!(fl & JF_STRICT) && !jv_is_obj(tv0)) tv0 = jv_obj(vm->global);
                        frames[fi].pc = pc + 2;
                        frames[n].func = func;
                        frames[n].pc = code0;
                        frames[n].base = nb;
                        frames[n].env = env0;
                        frames[n].callee = o;
                        frames[n].argc = argc0;
                        frames[n].sp0 = op == OP_CALL ? nb - 2 : nb - 1;
                        frames[n].flags = 0;
                        frames[n].thisv = tv0;
                        frames[n].newt = JV_UNDEF;
                        frames[n].args = 0;
                        frames[n].handlers = hands0;
                        frames[n].gen = 0;
                        uint32_t top = nb + (argc0 > np ? np : argc0);
                        if (argc0 > np && js_fn_sloppy(fl)) {
                            /* a sloppy function's arguments past its parameters: kept above its slots (js_enter's) */
                            uint32_t k = argc0 - np;
                            if (ns > np) for (uint32_t i = k; i-- > 0;) stack[nb + ns + i] = stack[nb + np + i];
                            while (top < nb + ns) stack[top++] = JV_UNDEF;
                            top += k;
                        } else while (top < nb + ns) stack[top++] = JV_UNDEF;
                        vm->nframes = n + 1;
                        fi = n;
                        pc = code0;
                        base = nb;
                        sp = top;
                        goto next;
                    }
                }
                if (op == OP_CALL0) {
                    /* any other callee: the stack made a call's, this undefined below it */
                    for (uint32_t i = sp; i >= nb; i--) stack[i] = stack[i - 1];
                    stack[nb - 1] = JV_UNDEF;
                    sp++;
                    op = OP_CALL;
                }
            }
            uint32_t argc;
            int construct = op == OP_NEW || op == OP_NEW_ARR, super = op == OP_SUPER_CALL || op == OP_SUPER_CALL_ARR;
            if (op == OP_CALL || op == OP_NEW || op == OP_SUPER_CALL) { argc = RD16(pc); pc += 2; }
            else {
                /* the arguments an array: spread onto the stack */
                uint32_t arr = jv_idx(stack[--sp]);
                argc = objs[arr].b;
                {
                    SYNC();
                    int roomy = js_room(vm, sp + argc + JS_STACK_MARGIN, vm->nframes + 2); RELOAD();
                    if (!roomy) { js_throw_msg(vm, vm->range_error_proto, "Maximum call stack size exceeded"); RELOAD(); break; }
                }
                for (uint32_t i = 0; i < argc; i++) {
                    jv ev = slots[objs[arr].a + i];
                    stack[sp++] = ev == JV_HOLE ? JV_UNDEF : ev;
                }
            }
            uint32_t sp0 = sp - argc - (construct || super ? 1 : 2);
            jv callee, thisv, newt = JV_UNDEF;
            if (super) {
                /* super(...): the parent class's constructor, constructing this class's new.target */
                uint32_t me = frames[fi].callee;
                newt = frames[fi].newt;
                if (HAS_CTX(fi)) { me = jv_idx(js_ctx_get(vm, fi, JCX_FN)); newt = js_ctx_get(vm, fi, JCX_NEWT); RELOAD(); }
                callee = objs[me].proto ? jv_obj(objs[me].proto) : JV_NULL;
                for (uint32_t i = 0; i < argc; i++) stack[sp - i] = stack[sp - i - 1];
                stack[sp - argc] = callee;
                sp++;
                sp0 = sp - argc - 1;
                thisv = JV_HOLE;
            } else if (construct) { callee = stack[sp0]; thisv = JV_HOLE; newt = callee; }
            else { callee = stack[sp0 + 1]; thisv = stack[sp0]; }
            /* (the frame's pc past the operands: an error's site is found by it) */
        called:
            SYNC();
            if (!CALLABLE(callee)) { js_call_fail(vm, op, fi, callee); RELOAD(); break; }
            uint32_t o = jv_idx(callee);
            if (objs[o].kind == JK_CLOSURE) {
                uint32_t flags = 0;
                if (construct || super) {
                    js_func f = funcs[objs[o].a];
                    if (f.flags & (JF_ARROW | JF_METHOD | JF_GENERATOR | JF_ASYNC)) { js_call_fail(vm, op, fi, callee); RELOAD(); break; }
                    flags = JFR_CONSTRUCT | (super ? JFR_SUPER : 0);
                    if (!(objs[o].flags & JO_DERIVED)) {
                        jv p = js_ctor_proto(vm, newt); RELOAD();
                        if (vm->throwing) break;
                        uint32_t made = js_obj_new(vm, JK_PLAIN, jv_is_obj(p) ? jv_idx(p) : vm->object_proto); RELOAD();
                        /* (the constructor V8 names the object by: new's own, not a class's that extends it) */
                        if (!super) objs[made].b = objs[o].a + 1;
                        thisv = jv_obj(made);
                    }
                } else if (objs[o].flags & JO_CLASS_CTOR) { js_class_call_error(vm, o); RELOAD(); break; }
                int entered = js_enter(vm, o, thisv, argc, newt, flags, sp0);
                RELOAD();
                if (!entered) break;
                fi = vm->nframes - 1;
                pc = frames[fi].pc;
                base = frames[fi].base;
                sp = vm->sp;
                break;
            }
            /* (a native or bound function constructed that is no constructor: js_call_other's error) */
            uint32_t at = sp0 + (construct || super ? 0 : 1);
            if (objs[o].kind == JK_BOUND || o == vm->call_fns[0] || o == vm->call_fns[1]) {
                /* the function it stands for, called in its place */
                uint32_t n = js_stand_in(vm, at, argc, construct || super ? &newt : 0); RELOAD();
                if (vm->throwing) break;
                if (n != ~0u) {
                    argc = n;
                    callee = stack[at];
                    if (!construct && !super) thisv = stack[sp0];
                    sp = vm->sp;
                    goto called;
                }
            }
            frames[fi].pc = pc | JS_PC_NATIVE;
            frames[fi].nsp = construct || super ? at | JS_PC_NATIVE : at;
            jv r = js_call_other(vm, callee, thisv, at + 1, argc, newt); RELOAD();
            sp = sp0;
            if (vm->throwing) break;
            if (super) SUPER_DONE(fi, r)
            stack[sp++] = r;
            break;
        }
        case OP_RETURN: case OP_RETURN_UNDEF: case OP_RETURN_LOC: {
            jv r = JV_UNDEF;
            if (op == OP_RETURN) r = stack[sp - 1];
            else if (op == OP_RETURN_LOC) r = stack[base + RD16(pc)];
            uint32_t rfl = frames[fi].flags;
            uint32_t gob = frames[fi].gen;
            if (gob) {
                if (objs[gob].kind == JK_ASYNC) {
                    uint32_t pr = objs[gob].c;
                    SYNC();
                    js_promise_resolve_with(vm, pr, r); RELOAD();
                    r = jv_obj(pr);
                } else if (objs[gob].kind == JK_ASYNCGEN) {
                    /* done: its request answered {r, true}, the requests left after it */
                    objs[gob].a = JG_DONE;
                    objs[gob].b = 0;
                    SYNC();
                    js_ag_complete(vm, gob, 0, r, 1); RELOAD();
                    js_ag_drain(vm, gob); RELOAD();
                    r = JV_UNDEF;
                }
                objs[gob].a = JG_DONE;
                objs[gob].b = 0;
            }
            if (rfl) {
                if (rfl & JFR_CONSTRUCT) {
                    if (!jv_is_obj(r)) {
                        if (r != JV_UNDEF && (objs[frames[fi].callee].flags & JO_DERIVED)) { SYNC(); js_derived_return(vm, fi); RELOAD(); break; }
                        jv tv = frames[fi].thisv;
                        if (tv == JV_HOLE) { SYNC(); tv = js_this_late(vm, fi); RELOAD(); if (vm->throwing) break; }
                        r = tv;
                    }
                    if (rfl & JFR_SUPER) {
                        /* a parent's constructor back to the super() that called it, its object that class's this */
                        vm->nhandlers = frames[fi].handlers;
                        vm->nframes = fi;
                        sp = frames[fi].sp0;
                        fi--;
                        pc = frames[fi].pc;
                        base = frames[fi].base;
                        SYNC();
                        SUPER_DONE(fi, r)
                        stack[sp++] = r;
                        break;
                    }
                }
                if (rfl & JFR_NATIVE_ENTRY) {
                    vm->nhandlers = frames[fi].handlers;
                    vm->nframes = fi;
                    vm->sp = frames[fi].sp0;
                    return r;
                }
            }
            vm->nhandlers = frames[fi].handlers;
            vm->nframes = fi;
            sp = frames[fi].sp0;
            stack[sp++] = r;
            fi--;
            pc = frames[fi].pc;
            base = frames[fi].base;
            goto next;
        }
        case OP_THIS: {
            jv t = frames[fi].thisv;
            if (t == JV_HOLE) { SYNC(); t = js_this_late(vm, fi); RELOAD(); if (vm->throwing) break; }
            stack[sp++] = t;
            goto next;
        }
        case OP_NEW_TARGET: {
            jv nt = js_ctx_get(vm, fi, JCX_NEWT); RELOAD();
            stack[sp++] = nt;
            goto next;
        }
        case OP_CALLEE: stack[sp++] = jv_obj(frames[fi].callee); goto next;
        case OP_ARGUMENTS: {
            uint32_t a = js_obj_new(vm, JK_ARGUMENTS, vm->object_proto); RELOAD();
            { uint32_t aa = frames[fi].args; if (!aa) { aa = js_array_new(vm, 0); RELOAD(); } objs[a].a = aa; }
            /* its length an ordinary property of its own (writable, configurable), as a sloppy function's callee; an
               unmapped one's (a strict function's, or one whose parameters are not plain names) is %ThrowTypeError%'s
               accessor, neither enumerable nor configurable */
            js_define(vm, a, A_LENGTH, jv_num(frames[fi].argc), JS_SHAPE_HIDDEN); RELOAD();
            /* its Symbol.iterator Array.prototype.values itself, an own property */
            js_define(vm, a, JS_KEY_ITERATOR, jv_obj(vm->array_values), JS_SHAPE_HIDDEN); RELOAD();
            if (funcs[frames[fi].func].flags & (JF_STRICT | JF_NONSIMPLE)) {
                js_define_accessor(vm, a, A_CALLEE, jv_obj(vm->throw_te), jv_obj(vm->throw_te), JS_SHAPE_HIDDEN | JS_SHAPE_FIXED); RELOAD();
            } else { js_define(vm, a, A_CALLEE, jv_obj(frames[fi].callee), JS_SHAPE_HIDDEN); RELOAD(); }
            stack[sp++] = jv_obj(a);
            break;
        }
        case OP_REST: {
            uint32_t from = RD16(pc);
            pc += 2;
            uint32_t args = frames[fi].args, r = js_array_new(vm, 0); RELOAD();
            /* the count taken once: the borrow checker holds objs dead past a push */
            uint32_t nargs = args ? objs[args].b : 0;
            for (uint32_t i = from; i < nargs; i++) js_array_push(vm, r, js_array_get(vm, args, i));
            RELOAD();
            stack[sp++] = jv_obj(r);
            break;
        }
        case OP_ADD: {
            jv b = stack[sp - 1], a = stack[sp - 2];
            if (jv_is_num(a) && jv_is_num(b)) { stack[sp - 2] = jv_num(jv_dbl(a) + jv_dbl(b)); sp--; goto next; }
            if (jv_is_str(a) && jv_is_str(b)) { { jv rv_ = jv_str(js_str_concat(vm, jv_idx(a), jv_idx(b))); RELOAD(); stack[sp - 2] = rv_; } sp--; goto next; }
            SYNC();
            jv r = js_add_slow(vm, a, b); RELOAD();
            if (vm->throwing) break;
            sp--;
            stack[sp - 1] = r;
            break;
        }
        ARITH(OP_SUB, x - y)
        ARITH(OP_MUL, x * y)
        ARITH(OP_DIV, x / y)
        ARITH(OP_MOD, js_mod(x, y))
        ARITH(OP_POW, js_pow(x, y))
        case OP_ADD_I: {
            jv a = stack[sp - 1];
            double y = (double)(int32_t)RD32(pc);
            pc += 4;
            if (jv_is_num(a)) { stack[sp - 1] = jv_num(jv_dbl(a) + y); goto next; }
            SYNC();
            jv r = js_add_slow(vm, a, jv_num(y)); RELOAD();
            if (vm->throwing) break;
            stack[sp - 1] = r;
            goto next;
        }
        ARITH_I(OP_SUB_I, OP_SUB, x - y)
        ARITH_I(OP_MUL_I, OP_MUL, x * y)
        ARITH_I(OP_MOD_I, OP_MOD, js_mod(x, y))
        case OP_BAND: case OP_BOR: case OP_BXOR: case OP_SHL: case OP_SAR: case OP_SHR: {
            jv b = stack[sp - 1], a = stack[sp - 2];
            if (!jv_is_num(a) || !jv_is_num(b)) {
                /* objects, strings, BigInts: the general path */
                SYNC();
                jv r = js_arith_slow(vm, op, a, b); RELOAD();
                if (vm->throwing) break;
                sp--;
                stack[sp - 1] = r;
                break;
            }
            double x = jv_dbl(a), y = jv_dbl(b);
            int32_t ia = js_to_int32(x), ib = js_to_int32(y);
            double r;
            if (op == OP_BAND) r = (double)(ia & ib);
            else if (op == OP_BOR) r = (double)(ia | ib);
            else if (op == OP_BXOR) r = (double)(ia ^ ib);
            else if (op == OP_SHL) r = (double)(int32_t)((uint32_t)ia << (ib & 31));
            else if (op == OP_SAR) r = (double)(ia >> (ib & 31));
            else r = (double)((uint32_t)ia >> (ib & 31));
            sp--;
            stack[sp - 1] = jv_num(r);
            break;
        }
        case OP_NEG: case OP_PLUS: case OP_BNOT: case OP_TONUM: case OP_INC: case OP_DEC: {
            jv a = stack[sp - 1];
            double x;
            if (jv_is_num(a)) x = jv_dbl(a);
            else {
                SYNC();
                /* ToNumeric: a BigInt stays one (unary + alone refuses it) */
                jv pa = jv_is_obj(a) ? js_to_primitive(vm, a, 0) : a; RELOAD();
                if (vm->throwing) break;
                if (jv_is_big(pa) && op != OP_PLUS) {
                    jv r = op == OP_NEG ? js_big_neg(vm, pa) : op == OP_BNOT ? js_big_not(vm, pa) : op == OP_INC ? js_big_inc(vm, pa, 1) :
                           op == OP_DEC ? js_big_inc(vm, pa, -1) : pa;
                    RELOAD();
                    if (vm->throwing) break;
                    stack[sp - 1] = r;
                    break;
                }
                x = js_to_number(vm, pa); RELOAD();
                if (vm->throwing) break;
            }
            double r = op == OP_NEG ? -x : op == OP_BNOT ? (double)(~js_to_int32(x)) : op == OP_INC ? x + 1 : op == OP_DEC ? x - 1 : x;
            stack[sp - 1] = jv_num(r);
            break;
        }
        case OP_NOT: { jv rv_ = jv_bool(!js_truthy(vm, stack[sp - 1])); RELOAD(); stack[sp - 1] = rv_; } break;
        case OP_TYPEOF: { jv rv_ = jv_str(js_typeof(vm, stack[sp - 1])); RELOAD(); stack[sp - 1] = rv_; } break;
        case OP_TOSTR: {
            jv a = stack[sp - 1];
            if (!jv_is_str(a)) {
                SYNC();
                uint32_t s = js_to_string(vm, a); RELOAD();
                if (!s) break;
                stack[sp - 1] = jv_str(s);
            }
            break;
        }
        case OP_EQ: case OP_NE: case OP_SEQ: case OP_SNE: {
            jv b = stack[sp - 1], a = stack[sp - 2];
            int r;
            if (op == OP_SEQ || op == OP_SNE) { r = js_strict_eq(vm, a, b); RELOAD(); }
            else { SYNC(); r = js_loose_eq(vm, a, b); RELOAD(); if (vm->throwing) break; }
            if (op == OP_NE || op == OP_SNE) r = !r;
            sp--;
            stack[sp - 1] = jv_bool(r);
            break;
        }
        REL(OP_LT, x < y, 0)
        REL(OP_LE, x <= y, 1)
        REL(OP_GT, x > y, 2)
        REL(OP_GE, x >= y, 3)
        case OP_JMP: {
            int32_t off = (int32_t)RD32(pc);
            pc = (uint32_t)((int32_t)pc + 4 + off);
            if (off < 0) { LOOP_TURN(); }
            goto next;
        }
        case OP_INC_LOC: case OP_DEC_LOC: {
            uint32_t slot = RD16(pc);
            pc += 2;
            jv v = stack[base + slot];
            double x;
            if (jv_is_num(v)) x = jv_dbl(v);
            else if (v == JV_HOLE) { SYNC(); js_inc_dead(vm, pc - 3); RELOAD(); break; }
            else {
                SYNC();
                jv pv = jv_is_obj(v) ? js_to_primitive(vm, v, 0) : v; RELOAD();
                if (vm->throwing) break;
                if (jv_is_big(pv)) {
                    jv r = js_big_inc(vm, pv, op == OP_INC_LOC ? 1 : -1); RELOAD();
                    if (vm->throwing) break;
                    stack[base + slot] = r;
                    goto next;
                }
                x = js_to_number(vm, pv); RELOAD();
                if (vm->throwing) break;
            }
            stack[base + slot] = jv_num(op == OP_INC_LOC ? x + 1 : x - 1);
            goto next;
        }
        JREL(OP_JLT, x < y, 0, 1)
        JREL(OP_JLE, x <= y, 1, 1)
        JREL(OP_JGT, x > y, 2, 1)
        JREL(OP_JGE, x >= y, 3, 1)
        JREL(OP_JNLT, x < y, 0, 0)
        JREL(OP_JNLE, x <= y, 1, 0)
        JREL(OP_JNGT, x > y, 2, 0)
        JREL(OP_JNGE, x >= y, 3, 0)
        JEQ_STRICT(OP_JSEQ, 1)
        JEQ_STRICT(OP_JSNE, 0)
        JEQ_LOOSE(OP_JEQ, 1)
        JEQ_LOOSE(OP_JNE, 0)
        JREL_LI(OP_JLT_LI, x < y, 0, 1)
        JREL_LI(OP_JLE_LI, x <= y, 1, 1)
        JREL_LI(OP_JGT_LI, x > y, 2, 1)
        JREL_LI(OP_JGE_LI, x >= y, 3, 1)
        JREL_LI(OP_JNLT_LI, x < y, 0, 0)
        JREL_LI(OP_JNLE_LI, x <= y, 1, 0)
        JREL_LI(OP_JNGT_LI, x > y, 2, 0)
        JREL_LI(OP_JNGE_LI, x >= y, 3, 0)
        ARITH_LI(OP_ADD_LI, OP_ADD, x + y)
        ARITH_LI(OP_SUB_LI, OP_SUB, x - y)
        ARITH_LI(OP_MUL_LI, OP_MUL, x * y)
        ARITH_LI(OP_MOD_LI, OP_MOD, js_mod(x, y))
        ARITH_LL(OP_ADD_LL, OP_ADD, x + y)
        ARITH_LL(OP_SUB_LL, OP_SUB, x - y)
        ARITH_LL(OP_MUL_LL, OP_MUL, x * y)
        case OP_JF: case OP_JT: {
            jv c = stack[--sp];
            int t;
            if (c == JV_TRUE) t = 1;
            else if (c == JV_FALSE) t = 0;
            else if (jv_is_num(c)) { double d = jv_dbl(c); t = d == d && d != 0; }
            else if (jv_is_str(c)) t = vm->strs[jv_idx(c)].len > 0;
            else if (jv_is_big(c)) { t = !js_big_is_zero(vm, c); RELOAD(); }
            else t = jv_is_obj(c) || jv_is_sym(c);
            if (t == (op == OP_JT)) {
                int32_t off = (int32_t)RD32(pc);
                pc = (uint32_t)((int32_t)pc + 4 + off);
                if (off < 0) { LOOP_TURN(); }
            } else pc += 4;
            goto next;
        }
        case OP_JF_KEEP: case OP_JT_KEEP: {
            int t = js_truthy(vm, stack[sp - 1]); RELOAD();
            if (t == (op == OP_JT_KEEP)) pc = pc + 4 + RD32(pc);
            else { pc += 4; sp--; }
            break;
        }
        case OP_JNN_KEEP: {
            if (!jv_is_nullish(stack[sp - 1])) pc = pc + 4 + RD32(pc);
            else { pc += 4; sp--; }
            goto next;
        }
        case OP_JNULLISH: {
            if (jv_is_nullish(stack[sp - 1])) { stack[sp - 1] = JV_UNDEF; pc = pc + 4 + RD32(pc); }
            else pc += 4;
            goto next;
        }
        case OP_TRY: {
            if (vm->nhandlers >= len(vm->handlers)) {
                SYNC();
                int room = js_handler_room(vm, 1);
                if (!room) js_throw_msg(vm, vm->range_error_proto, "Maximum call stack size exceeded");
                RELOAD();
                if (!room) break;
            }
            js_handler h = { fi, pc + 4 + RD32(pc), sp, frames[fi].env };
            vm->handlers[vm->nhandlers++] = h;
            pc += 4;
            break;
        }
        case OP_END_TRY: vm->nhandlers--; goto next;
        case OP_THROW: SYNC(); js_throw(vm, stack[--sp]); RELOAD(); break;
        case OP_THROW_REF: { uint32_t atom = RD32(pc); pc += 4; SYNC(); js_ref_error(vm, atom, " is not defined"); RELOAD(); break; }
        case OP_THROW_CONST: {
            /* V8's words name no variable */
            pc += 4;
            SYNC();
            js_throw_msg(vm, vm->type_error_proto, "Assignment to constant variable."); RELOAD();
            break;
        }
        case OP_ITER_IN: { SYNC(); { jv rv_ = js_forin(vm, stack[sp - 1]); RELOAD(); stack[sp - 1] = rv_; } break; }
        case OP_ITER_OF: {
            SYNC();
            jv it = js_iter_of_at(vm, stack[sp - 1], pc - 1); RELOAD();
            if (vm->throwing) break;
            stack[sp - 1] = it;
            break;
        }
        case OP_ITER_NEXT: {
            jv v;
            SYNC();
            int more = js_iter_step(vm, jv_idx(stack[sp - 1]), &v);
            RELOAD();
            if (more) { stack[sp++] = v; pc += 4; }
            else if (!vm->throwing) { sp--; pc = pc + 4 + RD32(pc); }
            break;
        }
        case OP_CLASS: {
            uint32_t func = RD32(pc);
            pc += 8;
            jv parent = stack[sp - 1];
            SYNC();
            uint32_t proto_parent = vm->object_proto, ctor_parent = vm->function_proto;
            int derived = parent != JV_HOLE;
            if (derived) {
                int ok = js_class_heritage(vm, parent, &proto_parent, &ctor_parent); RELOAD();
                if (!ok) break;
            }
            uint32_t proto = js_obj_new(vm, JK_PLAIN, proto_parent); RELOAD();
            uint32_t c = js_closure_new(vm, func, frames[fi].env, JV_UNDEF); RELOAD();
            objs[c].proto = ctor_parent;
            { uint32_t cs = js_shape_of(vm, ctor_parent); RELOAD(); objs[c].shape = cs; }
            objs[c].flags = (uint16_t)((objs[c].flags | JO_CLASS_CTOR | (derived ? JO_DERIVED : 0)) & ~JO_FASTCALL);
            objs[c].c = proto;
            js_define(vm, c, A_PROTOTYPE, jv_obj(proto), JS_SHAPE_PROTO); RELOAD();
            js_define(vm, proto, A_CONSTRUCTOR, jv_obj(c), JS_SHAPE_HIDDEN); RELOAD();
            stack[sp - 1] = jv_obj(c);
            stack[sp++] = jv_obj(proto);
            break;
        }
        case OP_SET_FIELDS: {
            jv fn = stack[--sp];
            uint32_t c = jv_idx(stack[sp - 1]);
            objs[c].x = fn;
            objs[jv_idx(fn)].c = objs[c].c;
            break;
        }
        case OP_INIT_FIELDS: {
            uint32_t me = frames[fi].callee;
            if (HAS_CTX(fi)) { me = jv_idx(js_ctx_get(vm, fi, JCX_FN)); RELOAD(); }
            jv fn = objs[me].x;
            if (CALLABLE(fn)) {
                frames[fi].pc = pc;
                SYNC();
                js_call(vm, fn, frames[fi].thisv, 0, 0); RELOAD();
            }
            break;
        }
        case OP_INIT_LEX: {
            uint32_t atom = RD32(pc);
            pc += 4;
            js_define(vm, vm->global_lex, atom, stack[--sp], 0); RELOAD();
            break;
        }
        case OP_JNULLISH2: {
            if (jv_is_nullish(stack[sp - 1])) { sp--; stack[sp - 1] = JV_UNDEF; pc = pc + 4 + RD32(pc); }
            else pc += 4;
            break;
        }
        case OP_GEN_START: case OP_YIELD: case OP_AWAIT: {
            /* the frame suspended into its object; what the caller (or the resumer) gets */
            jv r = JV_UNDEF;
            SYNC();
            if (op == OP_GEN_START) {
                jv pv = js_get(vm, jv_obj(frames[fi].callee), A_PROTOTYPE); RELOAD();
                if (vm->throwing) break;
                int ag = (funcs[frames[fi].func].flags & JF_ASYNC) != 0;
                uint32_t dp = ag ? vm->async_generator_proto : vm->generator_proto;
                uint32_t g = js_obj_new(vm, ag ? JK_ASYNCGEN : JK_GENERATOR, jv_is_obj(pv) ? jv_idx(pv) : dp); RELOAD();
                objs[g].x = jv_obj(frames[fi].callee);
                frames[fi].gen = g;
                js_gen_save(vm, fi, pc, sp); RELOAD();
                objs[g].a = JG_START;
                r = jv_obj(g);
            } else if (op == OP_YIELD) {
                r = stack[--sp];
                SYNC();
                js_gen_save(vm, fi, pc, sp); RELOAD();
                objs[frames[fi].gen].a = JG_YIELD;
            } else {
                jv v = stack[--sp];
                SYNC();
                uint32_t g = frames[fi].gen;
                uint32_t p2 = js_promise_of(vm, v); RELOAD();
                if (vm->throwing) break;
                js_gen_save(vm, fi, pc, sp); RELOAD();
                int ag = objs[g].kind == JK_ASYNCGEN;
                objs[g].a = ag ? JG_AWAIT : JG_YIELD;
                js_promise_react(vm, p2, JV_UNDEF, JV_UNDEF, jv_obj(g), 1); RELOAD();
                r = ag ? JV_UNDEF : jv_obj(objs[g].c);
            }
            vm->nhandlers = frames[fi].handlers;
            vm->nframes = fi;
            sp = frames[fi].sp0;
            if (frames[fi].flags & JFR_NATIVE_ENTRY) { vm->sp = sp; return r; }
            stack[sp++] = r;
            fi--;
            pc = frames[fi].pc;
            base = frames[fi].base;
            goto next;
        }
        case OP_ASYNC_START: {
            SYNC();
            uint32_t g = js_obj_new(vm, JK_ASYNC, 0); RELOAD();
            uint32_t pr = js_promise_new(vm); RELOAD();
            objs[g].c = pr;
            objs[g].a = JG_RUNNING;
            objs[g].x = jv_obj(frames[fi].callee);
            frames[fi].gen = g;
            goto next;
        }
        case OP_GEN_RESUME: {
            /* how the run was resumed: with a value (mode 0), a throw (1), or a return (2):
               the stack cut to its statement's (the slots, then u16 loops' iterators), the
               value on it, and the return path at i32 */
            uint32_t at = pc;
            int32_t off = (int32_t)RD32(at);
            uint32_t nit = RD16(at + 4);
            pc = at + 6;
            double m = jv_dbl(stack[--sp]);
            if (m == 0) goto next;
            if (m == 1) { jv e = stack[--sp]; SYNC(); js_throw(vm, e); RELOAD(); break; }
            jv v = stack[--sp];
            sp = base + funcs[frames[fi].func].nslots + nit;
            stack[sp++] = v;
            pc = (uint32_t)((int32_t)(at + 4) + off);
            goto next;
        }
        case OP_YIELD_STAR: {
            /* i32 done, i32 return, u16 the loops' iterators (GEN_RESUME's) */
            uint32_t at = pc;
            int32_t done_off = (int32_t)RD32(at), ret_off = (int32_t)RD32(at + 4);
            uint32_t nit = RD16(at + 8);
            pc = at + 10;
            double m = jv_dbl(stack[--sp]);
            jv recv = stack[--sp], it = stack[sp - 1];
            jv out = JV_UNDEF;
            int fin = 0, asret = 0;
            SYNC();
            js_yield_star(vm, it, recv, (int)m, &out, &fin, &asret); RELOAD();
            if (vm->throwing) break;
            if (!fin) { stack[sp++] = out; goto next; }
            if (asret) {
                sp = base + funcs[frames[fi].func].nslots + nit;
                stack[sp++] = out;
                pc = (uint32_t)((int32_t)(at + 8) + ret_off);
                goto next;
            }
            stack[sp - 1] = out;
            pc = (uint32_t)((int32_t)(at + 4) + done_off);
            goto next;
        }
        case OP_GET_ITER: {
            SYNC();
            jv it = js_iterator_object(vm, stack[sp - 1], pc - 1); RELOAD();
            if (vm->throwing) break;
            stack[sp - 1] = it;
            goto next;
        }
        case OP_ITER_CLOSE: {
            /* u8: 1 on an exception's way out, where an error the closing throws is lost */
            uint32_t quiet = code[pc];
            pc++;
            jv it = stack[--sp];
            if (jv_is_obj(it) && objs[jv_idx(it)].kind == JK_ITER && (objs[jv_idx(it)].c == JI_GEN || objs[jv_idx(it)].c == JI_PROTOCOL)) {
                SYNC();
                js_iter_close(vm, jv_idx(it)); RELOAD();
                if (quiet && vm->throwing == 1) { vm->throwing = 0; vm->exception = JV_UNDEF; }
            }
            if (vm->throwing) break;
            goto next;
        }
        case OP_REGEXP: {
            uint32_t re = RD32(pc);
            pc += 4;
            SYNC();
            jv r = js_re_object(vm, re); RELOAD();
            stack[sp++] = r;
            goto next;
        }
        case OP_PAT_ITER: {
            uint32_t slot = RD16(pc);
            pc += 2;
            jv v = stack[--sp];
            if (!PLAIN_ARRAY(v)) {
                SYNC();
                v = js_iter_of_at(vm, v, pc - 3); RELOAD();
                if (vm->throwing) break;
            }
            stack[base + slot] = v;
            goto next;
        }
        case OP_PAT_NEXT: case OP_PAT_REST: {
            uint32_t slot = base + RD16(pc), i = RD32(pc + 2);
            pc += 6;
            jv it = stack[slot], v = JV_UNDEF;
            if (op == OP_PAT_REST) { SYNC(); v = js_pat_rest(vm, slot, i); RELOAD(); }
            else if (jv_is_obj(it)) {
                uint32_t o = jv_idx(it);
                if (objs[o].kind == JK_ARRAY && i < objs[o].b) v = slots[objs[o].a + i];
                else v = JV_HOLE;
                if (v == JV_HOLE) { SYNC(); v = js_pat_step(vm, slot, i); RELOAD(); }
            }
            if (vm->throwing) break;
            stack[sp++] = v;
            goto next;
        }
        case OP_PAT_CLOSE: {
            uint32_t slot = base + RD16(pc), quiet = code[pc + 2];
            pc += 3;
            jv it = stack[slot];
            stack[slot] = JV_UNDEF;
            if (!jv_is_obj(it) || objs[jv_idx(it)].kind != JK_ITER) goto next;
            SYNC();
            js_iter_close(vm, jv_idx(it)); RELOAD();
            if (quiet && vm->throwing == 1) { vm->throwing = 0; vm->exception = JV_UNDEF; }
            break;
        }
        case OP_PAT_CHECK: {
            uint32_t key = RD32(pc);
            pc += 4;
            jv v = stack[sp - 1];
            if (!jv_is_nullish(v)) goto next;
            SYNC();
            if (!js_destructure_at(vm, pc - 5, v, key))
                js_throw_msg(vm, vm->type_error_proto, v == JV_NULL ? "Cannot read properties of null" : "Cannot read properties of undefined");
            RELOAD();
            break;
        }
        case OP_NAME_FN: {
            uint32_t prefix = code[pc];
            pc++;
            SYNC();
            js_name_fn(vm, stack[sp - 2], jv_idx(stack[sp - 1]), prefix); RELOAD();
            break;
        }
        case OP_THROW_LHS: SYNC(); js_lhs_error(vm, code[pc]); RELOAD(); break;
        case OP_AYIELD: {
            /* an async generator's yield, its value awaited before: the first request
               answered {v, false}; the next request's value and mode at once when one
               waits, else the frame suspended until a request resumes it */
            jv v = stack[--sp];
            uint32_t g = frames[fi].gen;
            SYNC();
            js_ag_complete(vm, g, 0, v, 0); RELOAD();
            if (vm->throwing) break;
            uint32_t q = objs[g].c;
            if (q && objs[q].b >= 3) {
                stack[sp++] = slots[objs[q].a + 1];
                stack[sp++] = slots[objs[q].a];
                goto next;
            }
            js_gen_save(vm, fi, pc, sp); RELOAD();
            objs[g].a = JG_YIELD;
            vm->nhandlers = frames[fi].handlers;
            vm->nframes = fi;
            sp = frames[fi].sp0;
            if (frames[fi].flags & JFR_NATIVE_ENTRY) { vm->sp = sp; return JV_UNDEF; }
            stack[sp++] = JV_UNDEF;
            fi--;
            pc = frames[fi].pc;
            base = frames[fi].base;
            goto next;
        }
        case OP_ITER_ASYNC: {
            SYNC();
            jv r = js_aiter_of_at(vm, stack[sp - 1], pc - 1); RELOAD();
            if (vm->throwing) break;
            stack[sp - 1] = r;
            goto next;
        }
        case OP_ITER_ANEXT: {
            jv out = JV_UNDEF;
            SYNC();
            js_aiter_call(vm, jv_idx(stack[sp - 1]), 3, JV_UNDEF, &out); RELOAD();
            if (vm->throwing) break;
            stack[sp++] = out;
            goto next;
        }
        case OP_ITER_ARESULT: {
            /* the step's result awaited: done ends the loop; its value, the record no longer mid-step */
            uint32_t at = pc;
            int32_t off = (int32_t)RD32(at);
            pc = at + 4;
            jv r = stack[sp - 1];
            SYNC();
            if (!jv_is_obj(r)) { js_result_error(vm, r); RELOAD(); break; }
            jv d = js_get(vm, r, A_DONE); RELOAD();
            if (vm->throwing) break;
            int dn = js_truthy(vm, d); RELOAD();
            if (dn) { sp -= 2; pc = (uint32_t)((int32_t)(at + 4) + off); goto next; }
            jv v = js_get(vm, r, A_VALUE); RELOAD();
            if (vm->throwing) break;
            objs[jv_idx(stack[sp - 2])].b = 0;
            stack[sp - 1] = v;
            goto next;
        }
        case OP_ITER_ACLOSE: {
            /* AsyncIteratorClose: return() called, its result left to await; nothing to
               await when the record is mid-step (an error of its own), already closed,
               has no return, or (quiet) its return threw */
            uint32_t quiet = code[pc];
            uint32_t at = pc + 1;
            int32_t off = (int32_t)RD32(at);
            pc = at + 4;
            uint32_t ro = jv_idx(stack[--sp]);
            if (objs[ro].b) { pc = (uint32_t)((int32_t)(at + 4) + off); goto next; }
            objs[ro].b = 1;
            jv out = JV_UNDEF;
            SYNC();
            int k = js_aiter_call(vm, ro, 4, JV_UNDEF, &out); RELOAD();
            if (k < 0 && quiet && vm->throwing == 1) { vm->throwing = 0; vm->exception = JV_UNDEF; k = 0; }
            if (vm->throwing) break;
            if (k == 0) { pc = (uint32_t)((int32_t)(at + 4) + off); goto next; }
            stack[sp++] = out;
            goto next;
        }
        case OP_ITER_ACHECK: {
            jv r = stack[--sp];
            if (!jv_is_obj(r)) { SYNC(); js_result_error(vm, r); RELOAD(); break; }
            goto next;
        }
        case OP_AYS_STEP: {
            /* an async yield*'s step: the inner iterator's next, throw or return called
               with what the generator received */
            uint32_t at = pc;
            int32_t nr_off = (int32_t)RD32(at), nt_off = (int32_t)RD32(at + 4);
            uint32_t nit = RD16(at + 8);
            pc = at + 10;
            double m = jv_dbl(stack[--sp]);
            jv recv = stack[--sp];
            uint32_t ro = jv_idx(stack[sp - 1]);
            jv out = JV_UNDEF;
            SYNC();
            int k = js_aiter_call(vm, ro, (int)m, recv, &out); RELOAD();
            if (vm->throwing) break;
            if (k == 0 && m == 2) {
                sp = base + funcs[frames[fi].func].nslots + nit;
                stack[sp++] = recv;
                pc = (uint32_t)((int32_t)(at + 4) + nr_off);
                goto next;
            }
            if (k == 0) { pc = (uint32_t)((int32_t)(at + 8) + nt_off); goto next; }
            stack[sp++] = jv_num(m);
            stack[sp++] = out;
            goto next;
        }
        case OP_AYS_RESULT: {
            uint32_t at = pc;
            int32_t d_off = (int32_t)RD32(at), r_off = (int32_t)RD32(at + 4);
            uint32_t nit = RD16(at + 8);
            pc = at + 10;
            jv r = stack[sp - 1];
            double m = jv_dbl(stack[sp - 2]);
            SYNC();
            if (!jv_is_obj(r)) { js_result_error(vm, r); RELOAD(); break; }
            jv d = js_get(vm, r, A_DONE); RELOAD();
            if (vm->throwing) break;
            int dn = js_truthy(vm, d);
            jv v = js_get(vm, r, A_VALUE); RELOAD();
            if (vm->throwing) break;
            if (!dn) { sp--; stack[sp - 1] = v; goto next; }
            if (m == 2) {
                sp = base + funcs[frames[fi].func].nslots + nit;
                stack[sp++] = v;
                pc = (uint32_t)((int32_t)(at + 8) + r_off);
                goto next;
            }
            sp -= 2;
            stack[sp - 1] = v;
            pc = (uint32_t)((int32_t)(at + 4) + d_off);
            goto next;
        }
        case OP_AYS_UNWRAP: {
            uint32_t at = pc;
            int32_t off = (int32_t)RD32(at);
            pc = at + 4;
            if (jv_dbl(stack[sp - 1]) != 2) { pc = (uint32_t)((int32_t)(at + 4) + off); goto next; }
            sp--;
            goto next;
        }
        case OP_AYS_RETMODE: {
            stack[sp - 1] = jv_num(jv_dbl(stack[sp - 1]) == 0 ? 2 : 1);
            goto next;
        }
        case OP_AYS_NOTHROW: {
            SYNC();
            js_throw_msg(vm, vm->type_error_proto, "The iterator does not provide a 'throw' method"); RELOAD();
            break;
        }
        case OP_CALL_EVAL: {
            /* eval called by its name: a direct eval when the name holds eval itself, the
               code compiled for this site and run in this frame's environment, with its
               this and super; any other function a plain call */
            uint32_t argc = RD16(pc), site = RD32(pc + 2);
            pc += 6;
            uint32_t sp0 = sp - argc - 1;
            jv callee = stack[sp0];
            if (jv_is_obj(callee) && jv_idx(callee) == vm->eval_fn) {
                jv code_v = argc ? stack[sp0 + 1] : JV_UNDEF;
                sp = sp0;
                SYNC();
                uint32_t cl = frames[fi].callee;
                uint32_t home = cl && objs[cl].kind == JK_CLOSURE ? objs[cl].c : 0;
                vm->eval_site = site;
                jv cx = js_ctx_of(vm, fi); RELOAD();
                jv r = js_eval_code(vm, code_v, JS_CC_DIRECT, frames[fi].env, cx, home); RELOAD();
                if (vm->throwing) break;
                stack[sp++] = r;
                goto next;
            }
            if (!CALLABLE(callee)) { frames[fi].pc = pc; SYNC(); js_call_error(vm, pc - 7, callee, 0); RELOAD(); break; }
            SYNC();
            jv r = js_call_values(vm, callee, sp0 + 1, argc); RELOAD();
            sp = sp0;
            if (vm->throwing) break;
            stack[sp++] = r;
            goto next;
        }
        case OP_DYN_GET: case OP_DYN_PUT: case OP_DYN_DEL: {
            /* a name looked for in a dynamic scope's object: a with's (HasProperty, its
               unscopables heeded) or a sloppy function's eval vars */
            uint32_t depth = code[pc], cell = RD16(pc + 1), atom = RD32(pc + 3), fl = code[pc + 7];
            uint32_t at = pc + 8;
            int32_t off = (int32_t)RD32(at);
            pc = at + 4;
            uint32_t e = frames[fi].env;
            for (uint32_t k = 0; k < depth; k++) e = objs[e].a;
            jv o = slots[objs[e].slots + cell];
            if (!jv_is_obj(o)) goto next;
            SYNC();
            int has = js_has(vm, jv_idx(o), atom); RELOAD();
            if (vm->throwing) break;
            if (has && (fl & 1)) {
                jv un = js_get(vm, o, JS_SYM_KEY | JSYM_UNSCOPABLES); RELOAD();
                if (vm->throwing) break;
                if (jv_is_obj(un)) {
                    jv blocked = js_get(vm, un, atom); RELOAD();
                    if (vm->throwing) break;
                    if (js_truthy(vm, blocked)) has = 0;
                    RELOAD();
                }
            }
            if (!has) goto next;
            if (op == OP_DYN_GET) {
                jv v = js_get(vm, o, atom); RELOAD();
                if (vm->throwing) break;
                if (fl & 2) stack[sp - 1] = o;
                stack[sp++] = v;
            } else if (op == OP_DYN_DEL) {
                int dr = js_delete(vm, jv_idx(o), atom); RELOAD();
                if (vm->throwing) break;
                stack[sp++] = jv_bool(dr);
            } else {
                js_set(vm, o, atom, stack[sp - 1]); RELOAD();
                if (vm->throwing) break;
                if (!(fl & 4)) sp--;
            }
            pc = (uint32_t)((int32_t)(at + 4) + off);
            goto next;
        }
        case OP_DEL_NAME: {
            uint32_t atom = RD32(pc);
            pc += 4;
            SYNC();
            /* (a script's let, const or class stays) */
            int lex = js_shape_find(vm, objs[vm->global_lex].shape, atom) != 0; RELOAD();
            int dr = lex ? 0 : js_delete(vm, vm->global, atom); RELOAD();
            if (vm->throwing) break;
            stack[sp++] = jv_bool(dr);
            goto next;
        }
        case OP_EVALVAR_DEF: {
            /* a sloppy eval's var: its caller's eval vars object made at the first one;
               a var already there kept, a function's value set */
            uint32_t depth = code[pc], cell = RD16(pc + 1), atom = RD32(pc + 3), isfn = code[pc + 7];
            pc += 8;
            jv v = stack[--sp];
            uint32_t e = frames[fi].env;
            for (uint32_t k = 0; k < depth; k++) e = objs[e].a;
            jv o = slots[objs[e].slots + cell];
            SYNC();
            if (!jv_is_obj(o)) {
                uint32_t vo = js_obj_new(vm, JK_PLAIN, 0); RELOAD();
                o = jv_obj(vo);
                e = frames[fi].env;
                for (uint32_t k = 0; k < depth; k++) e = objs[e].a;
                slots[objs[e].slots + cell] = o;
            }
            jv cur;
            uint32_t cf;
            int had = js_get_own(vm, jv_idx(o), atom, &cur, &cf); RELOAD();
            if (isfn || !had) { js_define(vm, jv_idx(o), atom, v, 0); RELOAD(); }
            goto next;
        }
        case OP_TO_OBJECT: {
            jv v = stack[sp - 1];
            if (jv_is_obj(v)) goto next;
            if (jv_is_nullish(v)) {
                SYNC();
                /* an object pattern's value checked (its first key computed, a rest, or none) */
                if (!js_destructure_at(vm, pc - 1, v, 0)) js_throw_msg(vm, vm->type_error_proto, "Cannot convert undefined or null to object");
                RELOAD();
                break;
            }
            SYNC();
            jv r = js_to_object(vm, v); RELOAD();
            if (vm->throwing) break;
            stack[sp - 1] = r;
            goto next;
        }
        case OP_GET_IMPORT: {
            /* an imported name: its exporter's cell (or the namespace), read as it is now */
            uint32_t b = RD32(pc), atom = RD32(pc + 4);
            pc += 8;
            js_modbind mb = vm->mod_binds[b];
            jv v = JV_HOLE;
            if (!mb.module) { if (mb.cell) v = jv_obj(mb.cell); }
            else {
                uint32_t env = vm->modules[mb.module].env;
                if (env) v = slots[objs[env].slots + mb.cell];
            }
            if (v == JV_HOLE) { SYNC(); js_tdz_error(vm, atom); RELOAD(); break; }
            stack[sp++] = v;
            goto next;
        }
        case OP_IMPORT_META: {
            SYNC();
            jv r = js_module_meta(vm, funcs[frames[fi].func].module); RELOAD();
            stack[sp++] = r;
            goto next;
        }
        case OP_IMPORT_DYN: {
            /* import(): the referrer this code's module, or (0) the classic scripts' base */
            sp--;
            jv spec = stack[--sp];
            uint32_t mod = funcs[frames[fi].func].module;
            uint32_t referrer = mod ? vm->modules[mod].url : 0;
            SYNC();
            jv r = js_module_dynamic(vm, spec, referrer); RELOAD();
            stack[sp++] = r;
            goto next;
        }
        case OP_PRIV_NEW: {
            uint32_t atom = RD32(pc);
            pc += 4;
            uint32_t y = js_sym_new(vm, atom); RELOAD();
            vm->syms[y].reg = JS_SYM_PRIVATE;
            stack[sp++] = jv_sym(y);
            break;
        }
        case OP_PRIV_GET: case OP_PRIV_GET2: {
            uint32_t kind = code[pc], atom = RD32(pc + 1), cls = RD32(pc + 5);
            pc += 9;
            jv k = stack[sp - 1], ov = stack[sp - 2];
            SYNC();
            jv v = js_priv_get(vm, ov, k, kind, atom, cls); RELOAD();
            if (vm->throwing) break;
            if (op == OP_PRIV_GET) { sp--; stack[sp - 1] = v; }
            else stack[sp - 1] = v;
            break;
        }
        case OP_PRIV_PUT: {
            uint32_t kind = code[pc], atom = RD32(pc + 1), cls = RD32(pc + 5);
            pc += 9;
            jv v = stack[sp - 1], k = stack[sp - 2], ov = stack[sp - 3];
            SYNC();
            js_priv_put(vm, ov, k, v, kind, atom, cls); RELOAD();
            if (vm->throwing) break;
            sp -= 2;
            stack[sp - 1] = v;
            break;
        }
        case OP_PRIV_DEFINE: case OP_PRIV_ACCESSOR: {
            uint32_t kind = code[pc], atom = RD32(pc + 1), cls = RD32(pc + 5);
            pc += 9;
            int acc = op == OP_PRIV_ACCESSOR;
            uint32_t base = sp - (acc ? 4 : 3);
            jv ov = stack[base], k = stack[base + 1];
            jv v = acc ? JV_UNDEF : stack[base + 2], g = acc ? stack[base + 2] : JV_UNDEF, st = acc ? stack[base + 3] : JV_UNDEF;
            SYNC();
            js_priv_add(vm, ov, k, v, g, st, kind, atom, cls); RELOAD();
            if (vm->throwing) break;
            sp = base + 1;
            break;
        }
        case OP_PRIV_IN: {
            uint32_t atom = RD32(pc);
            pc += 4;
            jv k = stack[sp - 1], ov = stack[sp - 2];
            if (!jv_is_obj(ov)) { SYNC(); js_in_error(vm, jv_str(atom), ov); RELOAD(); break; }
            uint32_t fl = 0;
            int has = js_priv_slot(vm, ov, k, &fl) != 0; RELOAD();
            sp--;
            stack[sp - 1] = jv_bool(has);
            goto next;
        }
        case OP_ARGUMENTS_MAPPED: {
            uint32_t np = RD16(pc);
            uint32_t a = js_obj_new(vm, JK_ARGUMENTS, vm->object_proto); RELOAD();
            { uint32_t aa = frames[fi].args; if (!aa) { aa = js_array_new(vm, 0); RELOAD(); } objs[a].a = aa; }
            js_define(vm, a, A_LENGTH, jv_num(frames[fi].argc), JS_SHAPE_HIDDEN); RELOAD();
            js_define(vm, a, JS_KEY_ITERATOR, jv_obj(vm->array_values), JS_SHAPE_HIDDEN); RELOAD();
            js_define(vm, a, A_CALLEE, jv_obj(frames[fi].callee), JS_SHAPE_HIDDEN); RELOAD();
            /* the map: each parameter given an argument, its cell in the function's environment */
            uint32_t argc = frames[fi].argc, nm = argc < np ? argc : np;
            uint32_t map = js_array_new(vm, 0); RELOAD();
            for (uint32_t i = 0; i < nm; i++) {
                uint32_t cell = RD16(pc + 2 + 2 * i);
                js_array_push(vm, map, cell == 0xFFFFu ? JV_UNDEF : jv_num((double)cell)); RELOAD();
            }
            objs[a].c = map;
            objs[a].x = jv_obj(frames[fi].env);
            pc += 2 + 2 * np;
            stack[sp++] = jv_obj(a);
            goto next;
        }
        case OP_HOME: {
            jv fn = stack[sp - 1], home = stack[sp - 1 - code[pc]];
            pc++;
            if (jv_is_obj(fn) && objs[jv_idx(fn)].kind == JK_CLOSURE && jv_is_obj(home)) objs[jv_idx(fn)].c = jv_idx(home);
            goto next;
        }
        case OP_DEF_FIELD: {
            uint32_t atom = RD32(pc), ic = RD32(pc + 4);
            pc += 8;
            SYNC();
            js_def_field(vm, atom, ic); RELOAD();
            if (vm->throwing) break;
            sp -= atom ? 1 : 2;
            goto next;
        }
        case OP_COPY_REST: {
            SYNC();
            js_copy_rest(vm); RELOAD();
            sp--;
            break;
        }
        case OP_NOP: goto next;
        /* every byte has its case (no default): the switch's jump has no range check */
        case OP_NOPS ... 255: {
            SYNC();
            js_throw_msg(vm, vm->syntax_error_proto, "the engine met an opcode it does not know"); RELOAD();
            break;
        }
        }
        if (vm->throwing) {
            RELOAD();
            uint32_t floor = frames[entry_frame].handlers;
            {
                /* the frames the exception leaves on its way to its handler (or out of
                   this run): a generator's run is over; an async run's catches it, its
                   promise rejected, the run returning the promise */
                int has_h = vm->throwing == 1 && vm->nhandlers > floor;
                int64_t lo = has_h ? (int64_t)vm->handlers[vm->nhandlers - 1].frame + 1 : (int64_t)entry_frame;
                int64_t caught = -1;
                for (int64_t f = fi; f >= lo && caught < 0; f--) {
                    uint32_t g = frames[f].gen;
                    if (!g) continue;
                    if ((objs[g].kind == JK_ASYNC || objs[g].kind == JK_ASYNCGEN) && vm->throwing == 1) caught = f;
                    objs[g].a = JG_DONE;
                    objs[g].b = 0;
                }
                if (caught >= 0) {
                    /* the frames above the run's dropped first: an async generator's request
                       answered may run code (a then getter) */
                    uint32_t af = (uint32_t)caught;
                    uint32_t g = frames[af].gen, aflags = frames[af].flags, asp0 = frames[af].sp0;
                    jv e = vm->exception;
                    vm->throwing = 0;
                    vm->exception = JV_UNDEF;
                    vm->nhandlers = frames[af].handlers;
                    vm->nframes = af;
                    vm->sp = asp0;
                    jv res = JV_UNDEF;
                    if (objs[g].kind == JK_ASYNC) {
                        uint32_t pr = objs[g].c;
                        js_promise_settle(vm, pr, 1, e); RELOAD();
                        res = jv_obj(pr);
                    } else {
                        js_ag_complete(vm, g, 1, e, 1); RELOAD();
                        js_ag_drain(vm, g); RELOAD();
                    }
                    sp = asp0;
                    if (aflags & JFR_NATIVE_ENTRY) { vm->sp = sp; return res; }
                    stack[sp++] = res;
                    fi = af - 1;
                    pc = frames[fi].pc;
                    base = frames[fi].base;
                    goto next;
                }
            }
            if (vm->throwing == 1 && vm->nhandlers > floor) {
                js_handler h = vm->handlers[--vm->nhandlers];
                vm->nframes = h.frame + 1;
                fi = h.frame;
                base = frames[fi].base;
                frames[fi].env = h.env;
                sp = h.sp;
                pc = h.pc;
                stack[sp++] = vm->exception;
                vm->exception = JV_UNDEF;
                vm->throwing = 0;
            } else {
                vm->nhandlers = floor;
                vm->nframes = entry_frame;
                vm->sp = frames[entry_frame].sp0;
                return JV_HOLE;
            }
        }
    }
}

/* ---- the VM's life ---- */

static const char *const js_atom_names[A_NATOMS] = {
    "", "length", "prototype", "constructor", "toString", "valueOf", "name", "message", "stack", "callee",
    "get", "set", "value", "writable", "enumerable", "configurable", "undefined", "null", "true", "false",
    "object", "function", "number", "string", "boolean", "symbol", "", "default", "done", "next",
    "then", "toJSON", "index", "input", "arguments", "cause", "lastIndex", "size",
    "return", "throw", "description", "status", "reason", "fulfilled", "rejected", "errors", "bigint", "caller",
    "stackTraceLimit", "prepareStackTrace", "add" };

/* the C stack's floor for the interpreter's calls from C: its limit less what C code may use past the last of them (the
   parser's and the page's own recursions, a deep value written) and what the process had at its start (its arguments
   and its environment, a quarter of the limit at most) */
static uint64_t js_c_floor(void) {
    uint64_t here = (uint64_t)(uintptr_t)__builtin_frame_address(0), room = 8u << 20;
    struct rlimit rl;
    if (getrlimit(RLIMIT_STACK, &rl) == 0) room = (uint64_t)rl.rlim_cur;        /* (none: the most there is) */
    if (room > (uint64_t)64 << 20) room = (uint64_t)64 << 20;
    uint64_t use = room / 8 * 5;
    return here > use ? here - use : 0;
}

void js_init(js_vm *vm) {
    memset(vm, 0, sizeof *vm);
    js_setup(vm);
}

/* a zeroed VM made ready (js_init's work after its memset): the host it was given, if
   any, kept */
void js_setup(js_vm *vm) {
    js_str dummy;
    memset(&dummy, 0, sizeof dummy);
    push(vm->strs, dummy);
    resize(vm->atom_slots, 1024);
    for (uint32_t i = 1; i < A_NATOMS; i++) {
        uint32_t s = js_str_utf8(vm, js_atom_names[i], strlen(js_atom_names[i]));
        js_atom(vm, s);
    }
    for (int d = 0; d < 10; d++) {
        char b[2] = { (char)('0' + d), 0 };
        vm->digit_strs[d] = js_atom_ascii(vm, b);
    }
    static const char *const wk[JSYM_N] = { "", "Symbol.iterator", "Symbol.asyncIterator", "Symbol.hasInstance",
        "Symbol.isConcatSpreadable", "Symbol.match", "Symbol.matchAll", "Symbol.replace", "Symbol.search", "Symbol.species",
        "Symbol.split", "Symbol.toPrimitive", "Symbol.toStringTag", "Symbol.unscopables" };
    for (uint32_t i = 0; i < JSYM_N; i++) {
        js_sym y = { i ? js_str_ascii(vm, wk[i]) : 0, 0 };
        push(vm->syms, y);
    }
    js_shape s0 = { 0, 0, 0, 0, 0, 0 };
    push(vm->shapes, s0);
    push(vm->shape_tid, 0);
    push(vm->shape_same, 0);
    resize(vm->roots, 64);
    resize(vm->trans, 1024);
    resize(vm->lookup, 3 * 4096);
    js_obj o0;
    memset(&o0, 0, sizeof o0);
    push(vm->objs, o0);
    push(vm->slots, JV_UNDEF);
    js_ic ic0 = { 0, 0, 0, 0 };
    push(vm->ics, ic0);
    js_func f0;
    memset(&f0, 0, sizeof f0);
    push(vm->funcs, f0);
    push(vm->code, (uint8_t)OP_NOP);
    push(vm->consts, JV_UNDEF);
    resize(vm->stack, JS_STACK_START);
    resize(vm->frames, 256);
    resize(vm->handlers, 4096);
    vm->exception = JV_UNDEF;
    vm->step_budget = 20000000000ull;
    vm->heap_cap = 1024ull * 1024 * 1024;
    vm->rng = 0x2545F491u;
    vm->over_this = JV_UNDEF;
    vm->c_floor = js_c_floor();
    js_builtins_init(vm);
}

/* the compiler's message thrown as a SyntaxError, without its own "SyntaxError: " and its " (line N)" (V8's message names
   no line: the error's position is the eval's); a source too deep for the C stack a RangeError */
jv js_compile_error(js_vm *vm, vector<char> *msg) {
    vector<char> err;
    append_range(err, data(*msg), len(*msg));
    if (len(err) > 12 && memcmp(data(err), "RangeError: ", 12) == 0) {
        push(err, 0);
        return js_throw_msg(vm, vm->range_error_proto, data(err) + 12);
    }
    size_t skip = len(err) > 13 && memcmp(data(err), "SyntaxError: ", 13) == 0 ? 13 : 0;
    size_t end = len(err);
    if (end > skip && err[end - 1] == ')') {
        size_t q = end - 1;
        while (q > skip && err[q - 1] >= '0' && err[q - 1] <= '9') q--;
        if (q >= skip + 7 && q < end - 1 && memcmp(data(err) + q - 7, " (line ", 7) == 0) end = q - 7;
    }
    uint32_t m = js_str_utf8(vm, data(err) + skip, end - skip);
    return js_throw(vm, jv_obj(js_error_new(vm, vm->syntax_error_proto, m)));
}

/* a text run as a script of its own, with no name (a page's setTimeout given a string) */
jv js_run_text(js_vm *vm, uint32_t s) {
    vector<char> text, err;
    uint32_t func = 0;
    js_str_to_utf8(vm, s, &text);
    if (!js_compile(vm, data(text), len(text), vm->script, 0, &func, &err)) return js_compile_error(vm, &err);
    uint32_t c = js_closure_new(vm, func, 0, JV_UNDEF);
    return js_call(vm, jv_obj(c), jv_obj(vm->global), 0, 0);
}

jv js_eval_code(js_vm *vm, jv code, int mode, uint32_t env, jv thisv, uint32_t home) {
    if (!jv_is_str(code)) return code;
    uint32_t site = mode == JS_CC_DIRECT ? vm->eval_site : 0, src = jv_idx(code), func = 0;
    int found = 0;
    size_t kept = 0;
    for (size_t i = len(vm->eval_cache); i-- > 0 && !found;) {
        js_evalcache c = vm->eval_cache[i];
        if (c.mode == (uint32_t)mode && c.site == site && js_str_eq(vm, c.src, src)) { func = c.func; found = 1 + (int)c.used; kept = i; }
    }
    if (found < 2) {
        vector<char> text;
        js_str_to_utf8(vm, src, &text);
        vector<char> err;
        js_source_eval(vm);
        if (!js_compile(vm, data(text), len(text), vm->script, mode, &func, &err)) return js_compile_error(vm, &err);
        js_evalcache c = { (uint32_t)mode, site, src, func, (uint32_t)found };
        if (found) vm->eval_cache[kept] = c;
        else {
            if (len(vm->eval_cache) >= JS_EVAL_CACHE_MAX) clear(vm->eval_cache);
            push(vm->eval_cache, c);
        }
    }
    uint32_t c = js_closure_new(vm, func, env, thisv);
    vm->objs[c].c = home;
    return js_call(vm, jv_obj(c), mode == JS_CC_DIRECT ? JV_UNDEF : thisv, 0, 0);
}

int js_eval(js_vm *vm, const char *src, size_t n, const char *name, uint32_t script) {
    clear(vm->out);
    clear(vm->trace);
    vm->script = script;
    uint32_t func = 0;
    if (name) js_source_is(vm, name, strlen(name), vm->script_line, vm->script_col);
    vm->script_line = vm->script_col = 0;
    if (!js_compile(vm, src, n, script, 0, &func, &vm->out)) return -1;
    uint32_t c = js_closure_new(vm, func, 0, JV_UNDEF);
    vm->throwing = 0;
    js_call(vm, jv_obj(c), jv_obj(vm->global), 0, 0);
    if (vm->throwing == 2) { vm->throwing = 0; append_range(vm->out, "the script ran past its step budget", 35); return -3; }
    if (vm->throwing) {
        jv e = vm->exception;
        vm->throwing = 0;
        vm->exception = JV_UNDEF;
        js_error_text(vm, e, &vm->out);
        js_error_describe(vm, e, &vm->trace);
        return -2;
    }
    return 0;
}
