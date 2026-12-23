/* src/script/reflect.c -- the attributes of the interfaces that only reflect a content attribute (HTML 2.6.1, as
   Chromium answers it): a row of the interfaces' table whose line is reflect(TYPE, ATTRIBUTE, DEFAULT) (idl.h) read and
   written, by its type alone. A read parses the attribute as HTML's rules do, white space before it and what follows a
   number passed over; a write puts the value's string there, a form control's state told of it (sh_set_attr_v). */
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <math.h>
#include <vector.pl>
#include <amb.pl>
amb_interface(dom);
amb_interface(net);
amb_interface(script);
#include "../js/js.h"
#include "host.h"
#include "script.h"
#include "idl.h"
#include "../dom/dom.h"
#include "../net/url.h"

/* the types' numbers, tools/gen-idl.pl's */
enum { RF_STRING = 1, RF_BOOLEAN, RF_LONG, RF_ULONG, RF_URL, RF_NULLABLE, RF_DOUBLE, RF_POSITIVE, RF_ENUM, RF_LIMITED, RF_FALLBACK,
       RF_CLAMPED, RF_LEGACY, RF_AMOUNT };

/* s[0, n) as HTML's rules for parsing integers read it: 1 and *v; 0 for no number (2: one past 2^53, *v its sign) */
static int rf_integer(const char *s, size_t n, double *v) {
    size_t i = 0;
    while (i < n && sh_ws(s[i])) i++;
    int neg = i < n && s[i] == '-';
    if (i < n && (s[i] == '-' || s[i] == '+')) i++;
    if (i >= n || s[i] < '0' || s[i] > '9') return 0;
    double x = 0;
    for (; i < n && s[i] >= '0' && s[i] <= '9'; i++) x = x * 10 + (s[i] - '0');
    *v = neg ? -x : x;
    return x > 9007199254740991 ? 2 : 1;
}
/* the same for floating-point numbers: 1 and *v, finite */
static int rf_float(const char *s, size_t n, double *v) {
    char b[400];
    size_t i = 0, k = 0;
    int digits = 0;
    while (i < n && sh_ws(s[i])) i++;
    if (i < n && (s[i] == '-' || s[i] == '+')) { if (s[i] == '-') b[k++] = '-'; i++; }
    for (; i < n && k < 380 && s[i] >= '0' && s[i] <= '9'; i++) { b[k++] = s[i]; digits = 1; }
    if (i + 1 < n && s[i] == '.' && s[i + 1] >= '0' && s[i + 1] <= '9') {
        b[k++] = '.';
        for (i++; i < n && k < 380 && s[i] >= '0' && s[i] <= '9'; i++) b[k++] = s[i];
        digits = 1;
    }
    if (!digits) return 0;
    if (i + 1 < n && (s[i] == 'e' || s[i] == 'E')) {
        size_t j = i + 1;
        int neg = s[j] == '-';
        if (s[j] == '-' || s[j] == '+') j++;
        if (j < n && s[j] >= '0' && s[j] <= '9') {
            b[k++] = 'e';
            if (neg) b[k++] = '-';
            for (; j < n && k < 390 && s[j] >= '0' && s[j] <= '9'; j++) b[k++] = s[j];
        }
    }
    b[k] = 0;
    *v = strtod(b, 0);
    return isfinite(*v) ? 1 : 0;
}

/* an enumerated attribute's state (s, n; its presence has): the keyword it is, the list's missing value's or its
   invalid value's (t: "k1,k2,...;MISSING;INVALID", ~ null) */
static jv rf_enum(js_vm *vm, const char *t, int has, const char *s, size_t n) {
    const char *q = strchr(t, ';'), *r = q ? strchr(q + 1, ';') : 0;
    if (!q || !r) return JV_UNDEF;
    for (const char *k = t; has && k < q;) {
        size_t l = 0;
        while (k + l < q && k[l] != ',') l++;
        if (l == n && sh_ci_eq(k, s, n)) return sh_str(vm, k, l);
        k += l + 1;
    }
    const char *a = has ? r + 1 : q + 1;
    size_t l = has ? strlen(a) : (size_t)(r - a);
    return l == 1 && a[0] == '~' ? JV_NULL : sh_str(vm, a, l);
}
/* the URL an attribute's value is, resolved against the document's: the value itself when it is none */
static jv rf_url(js_vm *vm, const char *s, size_t n) {
    char base[8400], out[8400];
    vector<char> v;
    append_range(v, s, n);
    sh_page_url(vm, base, sizeof base);
    url_parts p;
    if (url_parse(data(v), len(v), base, strlen(base), out, sizeof out, &p)) return sh_cstr(vm, out);
    return sh_str(vm, data(v), len(v));
}

jv script_reflect_get(js_vm *vm, uint32_t row, uint32_t o) {
    uint32_t x = sh_node(vm, jv_obj(o), 1);
    if (!x) return JV_HOLE;
    const dom_document *d = vm->host->d;
    uint32_t type = IDL_ROWS[row].m, def = IDL_ROWS[row].arg2, at = sh_attr_z(d, x, IDL_NAMES + IDL_NAME_AT[IDL_ROWS[row].arg1]);
    if (type == RF_BOOLEAN) return jv_bool(at != 0);
    if (type == RF_STRING || type == RF_LEGACY) return at ? sh_span(vm, d, d->attr[at].value) : def ? jv_str(idl_atom(vm, def)) : jv_str(A_EMPTY);
    if (type == RF_NULLABLE) return at ? sh_span(vm, d, d->attr[at].value) : JV_NULL;
    vector<char> t;
    if (at) append_range(t, text_ptr(d, d->attr[at].value), d->attr[at].value.len);
    if (type == RF_ENUM) return rf_enum(vm, IDL_NAMES + IDL_NAME_AT[def], at != 0, data(t), len(t));
    if (type == RF_URL) return at ? rf_url(vm, data(t), len(t)) : jv_str(A_EMPTY);
    double v = 0, dv = (double)(int32_t)def;
    if (type == RF_DOUBLE || type == RF_AMOUNT) {
        int ok = at && rf_float(data(t), len(t), &v) && (type == RF_DOUBLE || v > 0);
        return jv_num(ok ? (v == 0 ? 0 : v) : dv);
    }
    int ok = at ? rf_integer(data(t), len(t), &v) : 0;
    if (type == RF_CLAMPED) {
        int dn = 0, mn = 0, mx = 0;
        sscanf(IDL_NAMES + IDL_NAME_AT[def], "%d,%d,%d", &dn, &mn, &mx);
        if (!ok || v < 0) return jv_num(dn);
        return jv_num(v < mn ? mn : v > mx ? mx : v);
    }
    if (!ok || v > 2147483647 || v < -2147483648.0) return jv_num(dv);
    if (type != RF_LONG && v < 0) return jv_num(dv);
    if ((type == RF_POSITIVE || type == RF_FALLBACK) && v == 0) return jv_num(dv);
    return jv_num(v == 0 ? 0 : v);
}

/* an integer type's value written: ToInt32 or ToUint32, then the type's limits */
static void rf_set_integer(js_vm *vm, uint32_t row, uint32_t x, const char *name, jv v) {
    uint32_t type = IDL_ROWS[row].m, def = IDL_ROWS[row].arg2;
    double n = js_to_number(vm, v);
    if (vm->throwing) return;
    int32_t i = js_to_int32(n);
    char m[120];
    if (type == RF_LONG || type == RF_LIMITED) {
        if (type == RF_LIMITED && i < 0) {
            snprintf(m, sizeof m, "The value provided (%d) is not positive or 0.", (int)i);
            idl_throw_dom(vm, "IndexSizeError", m);
            return;
        }
        sh_set_attr_v(vm, x, name, jv_num(i));
        return;
    }
    if (type == RF_POSITIVE && i == 0) { idl_throw_dom(vm, "IndexSizeError", "The value provided is 0, which is an invalid size."); return; }
    int dn = (int)def;
    if (type == RF_CLAMPED) sscanf(IDL_NAMES + IDL_NAME_AT[def], "%d", &dn);
    if (i < 0 || (type == RF_FALLBACK && i == 0)) i = dn;
    sh_set_attr_v(vm, x, name, jv_num(i));
}

void script_reflect_set(js_vm *vm, uint32_t row, uint32_t o, jv v) {
    uint32_t x = sh_node(vm, jv_obj(o), 1);
    if (!x) return;
    uint32_t type = IDL_ROWS[row].m;
    const char *name = IDL_NAMES + IDL_NAME_AT[IDL_ROWS[row].arg1];
    dom_document *d = vm->host->d;
    if (type == RF_BOOLEAN) { sh_set_flag(vm, x, name, v); return; }
    int nullable = type == RF_NULLABLE;
    if (type == RF_ENUM) { const char *t = strchr(IDL_NAMES + IDL_NAME_AT[IDL_ROWS[row].arg2], ';'); nullable = t && t[1] == '~'; }
    if (nullable && jv_is_nullish(v)) { dom_remove_attribute(d, node_handle(d, x), name, strlen(name)); return; }
    if (type == RF_LONG || type == RF_ULONG || type == RF_POSITIVE || type == RF_LIMITED || type == RF_FALLBACK || type == RF_CLAMPED) {
        rf_set_integer(vm, row, x, name, v);
        return;
    }
    if (type == RF_DOUBLE || type == RF_AMOUNT) {
        double n = js_to_number(vm, v);
        if (vm->throwing) return;
        if (!isfinite(n)) { idl_throw(vm, "The provided double value is non-finite."); return; }
        if (type == RF_AMOUNT && n <= 0) return;
        v = jv_num(n == 0 ? 0 : n);
    }
    if (type == RF_LEGACY && v == JV_NULL) v = jv_str(A_EMPTY);
    sh_set_attr_v(vm, x, name, v);
}
