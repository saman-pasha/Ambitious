/* src/script/input.c -- what a user does to a page, as its scripts see it: a pointer's
   moves, presses and clicks (Pointer Events, UI Events), keys (UI Events' KeyboardEvent),
   focus (HTML 6.6), and forms' submission (HTML 4.10.21) with FormData, and the
   navigations they make.

   THE POINTER is a mouse, as Playwright's drives Chromium. It comes onto the page at
   (0, 0), over the element there, at its first action, and moves straight to where it
   acts: the boundary events between the elements it leaves and enters (out, leave, over,
   enter, the pointer's then the mouse's), then a move; a press and a release (pointerdown
   and mousedown, pointerup and mouseup) at the element the layout's boxes put under the
   point (the view's: the deepest box or line fragment that holds it), the release's found
   again when a listener changed the page since the press, and the click at the nearest
   common ancestor of the two, as Chromium's. Its coordinates are the element's box's
   centre as the click began. A press moves focus to the focusable area it is in, or takes
   it away. enter and leave events reach their target alone.
   The layout is asked for only when what it decides can be seen: a click at an element
   with no element inside it, on a page where no listener hears the pointer's moves
   between elements, goes to that element while the page is as the click began, and its
   events' point is found when a listener first reads one of its coordinates: in the
   layout of the page as the click began, the document copied before the first change
   after it (a script's call or set, the host's own: script_click_keep) when there is one.
   An event's offsets (offsetX, offsetY) are its point's from its target's padding box as
   the layout has it when one is first read, then kept: Chromium's.

   USER ACTIONS come at load, one after another: the timers due run between them, the
   last one's for the horizon (src/shell/main.c's --click and its kin).

   NAMED PROPERTIES: a form's controls by their names and ids, before its own properties
   ([LegacyOverrideBuiltIns]); its elements collection holds the controls its form
   attribute names from anywhere in the document.

   KEYS are those of a US keyboard: each key down, its keypress when it makes a character
   (and for Enter), its default action, then up. The default actions: a character typed
   into a text field or a textarea (beforeinput, the value, input: none when the field
   takes none of it, a number field taking a number's characters alone and a field its
   maxlength's worth, as Chromium's editing does), Backspace's deletion,
   Enter's implicit submission of a field's form (or a line break in a textarea, a click
   on a button or link), Space's click on a button or a box, Tab's move to the next
   element in the sequential focus order (tabindex's positive values first, then the
   document's order), Shift+Tab's back.

   FOCUS: focus() and blur(), document.activeElement and hasFocus(); blur, focusout,
   focus and focusin in Chromium's order, a field's change before its blur when its value
   changed while it had focus.

   FORMS: a submit button's click, Enter's implicit submission, requestSubmit() (its
   interactive validation, below, which stops it) and submit() (no event); the form data
   set of each control type (a checked box's or radio's value or on, by its checkedness,
   each selected option, a textarea's value, the submitter's own), urlencoded, multipart
   or text/plain, its names and values in the form's encoding (its accept-charset's, else
   the document's) by the Encoding standard's encoder, a character it lacks written &#N;
   as Chromium writes it; GET with the set as its URL's query, POST as its body; a reset,
   each control's value, its dirty flag and its checkedness back to its default.

   CONSTRAINT VALIDATION (HTML 4.10.20): a listed element's validity (a ValidityState, its
   flags read live), willValidate and validationMessage, setCustomValidity, checkValidity()
   and reportValidity() on a control and on a form -- the flags and messages are
   src/html/forms.c's, which accessibility shares. A field keeps its own text (a number
   field's may be no number: its badInput) and whether the user's edit changed it last,
   which too long and too short wait for (a script's set clears it). A candidate that
   suffers from something fires invalid (cancelable, not bubbling); a report then focuses
   the control, a form's first one whose event no listener cancelled and that takes focus
   (rendered and visible), and writes Chromium's console error for each other one that
   cannot.

   NAVIGATION: a form's is planned, its task queued (HTML 4.10.21.3), a link's and
   location's (href, assign, replace, reload) made at once. Each is recorded with the
   fields it sent (their names, never a value); when it is made, the window's
   beforeunload fires (a page that asks to stay, by cancelling it or giving it a
   returnValue, recorded so: Chromium asks only once a user's gesture has activated the
   page, else writes its console's error, and its navigation goes on once the question is
   answered, as here), the loader makes its request, and the page stops (its timers and
   events end): its document stays the one that navigated, the page a navigation leads
   to fetched, not shown. As Chromium does, a form whose method is POST has its entry list
   constructed again as its navigation is made (the navigate event's formData), its
   formdata event fired a second time. A navigation to a fragment of the page changes
   location's hash, fires popstate at once and hashchange in a task. */
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <math.h>
#include <vector.pl>
#include <amb.pl>
#include "../net/url.h"
amb_interface(dom);
amb_interface(net);
amb_interface(html);
amb_interface(script);
#include "../net/base.h"
#include "../html/encoding.h"
#include "../html/encode.h"
#include "../js/js.h"
#include "../dom/dom.h"
#include "../html/forms.h"
#include "host.h"
#include "script.h"
#include "idl.h"
#include "idl/nodes.h"
#include "idl/input.h"
HTML_DECODE_DECL;
/* HTML's form controls (src/html/forms.c), the helpers that take vectors */
void form_sanitize(const dom_document *d, uint32_t x, const char *raw, size_t n, vector<char> *out);
void form_message(const dom_document *d, uint32_t x, uint32_t flags, const char *v, size_t n, vector<char> *out);
void form_options(const dom_document *d, uint32_t s, vector<uint32_t> *opts, vector<uint8_t> *how);
/* a form-associated custom element's state (src/script/custom.c): its flags and message, its form value */
uint32_t script_custom_flags(js_vm *vm, uint32_t x, vector<char> *msg);
int script_custom_form_value(js_vm *vm, uint32_t x, vector<char> *out);

/* script.c's, view.c's and the loader's, which take vectors or are another unit's */
int sh_utf8(js_vm *vm, jv v, vector<char> *out);
void sh_page_url_v(js_vm *vm, vector<char> *out);
int script_url_resolve(js_vm *vm, const char *s, size_t n, vector<char> *out);
void sh_text_of(const dom_document *d, uint32_t x, vector<char> *out);
int script_view_rendered(struct js_host *h, uint32_t x);
int script_view_visible(struct js_host *h, uint32_t x);
int script_view_fresh(struct js_host *h);
int script_view_border_box(struct js_host *h, uint32_t x, double *r);
int script_view_borders(struct js_host *h, uint32_t x, double *r);
uint32_t script_view_rects(struct js_host *h, uint32_t x, double *r, uint32_t max);
uint32_t script_view_rects_of(struct js_host *h, dom_document *d, uint32_t x, double *r, uint32_t max);
net_resource_h net_fetch_request(net_loader *l, const char *url, size_t url_len, net_kind kind, const char *method, const char *sent,
                                 size_t sent_n, const char *hdrs, size_t hdrs_n, uint32_t from);

<<<<<<< HEAD
enum {
    SI_UIEVENT = SH_INPUT_FIRST, SI_MOUSEEVENT, SI_POINTEREVENT, SI_KEYBOARDEVENT, SI_FOCUSEVENT, SI_INPUTEVENT, SI_SUBMITEVENT,
    SI_FORMDATAEVENT, SI_POPSTATEEVENT, SI_HASHCHANGEEVENT, SI_ILLEGAL, SI_CHARSET, SI_MODIFIER, SI_FORMDATA, SI_FD_APPEND, SI_FD_SET, SI_FD_GET, SI_FD_GETALL, SI_FD_HAS, SI_FD_DELETE,
    SI_SUBMIT, SI_REQUEST_SUBMIT, SI_RESET, SI_CHECK_VALIDITY, SI_REPORT_VALIDITY,
    SI_HAS_FOCUS, SI_COMPAT_MODE, SI_SET_CUSTOM, SI_VS_FIRST, SI_VS_LAST = SI_VS_FIRST + 10, SI_RV_GET, SI_RV_SET, SI_N
};
=======
>>>>>>> main
/* the modifier keys held, as bits */
#define SI_SHIFT 1u
#define SI_CTRL 2u
#define SI_ALT 4u
#define SI_META 8u

static uint32_t si_atom(js_vm *vm, const char *s) { return js_atom_ascii(vm, s); }
/* a field of an event: its place in the facts (src/script/idl/input.pl), one read by this unit's C by its case */
static void si_set(js_vm *vm, jv ev, uint32_t field, jv v) { idl_set_field(vm, jv_idx(ev), field, v); }
#define SI_FIELD(m) IDL_KEPT(AREA_input, m)
static int si_is(const dom_document *d, uint32_t x, const char *name) { return sh_named(d, x, name); }
/* an attribute's value, as text into out: 0 when x has none of that name */
static int si_attr(const dom_document *d, uint32_t x, const char *name, vector<char> *out) {
    clear(*out);
    uint32_t at = sh_attr_z(d, x, name);
    if (!at) return 0;
    append_range(*out, text_ptr(d, d->attr[at].value), d->attr[at].value.len);
    return 1;
}
static int si_eq(const vector<char> *v, const char *w) { return len(*v) == strlen(w) && sh_ci_eq(data(*v), w, len(*v)); }
/* an input's type, lower-cased (text when it has none or one not known) */
static void si_type(const dom_document *d, uint32_t x, vector<char> *out) {
    if (!si_attr(d, x, "type", out) || !len(*out)) { clear(*out); append_range(*out, "text", 4); }
    for (size_t i = 0; i < len(*out); i++) if ((*out)[i] >= 'A' && (*out)[i] <= 'Z') (*out)[i] = (char)((*out)[i] + 32);
}
static int si_input_is(const dom_document *d, uint32_t x, const char *t) {
    if (!si_is(d, x, "input")) return 0;
    vector<char> ty;
    si_type(d, x, &ty);
    return si_eq(&ty, t);
}

/* ---- a control's value: as typed or set (the wrapper's own), else its default ---- */

static void si_value(js_vm *vm, uint32_t x, vector<char> *out) {
    clear(*out);
    jv v = js_get(vm, sh_wrap(vm, x), si_atom(vm, "value"));
    if (!vm->throwing && jv_is_str(v)) js_str_to_utf8(vm, jv_idx(v), out);
    vm->throwing = 0;
}
static void si_value_set(js_vm *vm, uint32_t x, const char *p, size_t n) {
    jv s = sh_str(vm, p, n);
    js_set(vm, sh_wrap(vm, x), si_atom(vm, "value"), s);
}
/* a field a key types text into: a textarea, an input of a text type */
static int si_editable(const dom_document *d, uint32_t x) {
    if (si_is(d, x, "textarea")) return !sh_attr_z(d, x, "readonly") && !sh_attr_z(d, x, "disabled");
    if (!si_is(d, x, "input") || sh_attr_z(d, x, "readonly") || sh_attr_z(d, x, "disabled")) return 0;
    static const char *const texts[] = { "text", "search", "url", "tel", "email", "password", "number" };
    for (size_t i = 0; i < sizeof texts / sizeof texts[0]; i++) if (si_input_is(d, x, texts[i])) return 1;
    vector<char> ty;
    si_type(d, x, &ty);
    static const char *const others[] = { "checkbox", "radio", "submit", "reset", "button", "image", "hidden", "file", "range", "color",
                                          "date", "month", "week", "time", "datetime-local" };
    for (size_t i = 0; i < sizeof others / sizeof others[0]; i++) if (si_eq(&ty, others[i])) return 0;
    return 1;
}

/* ---- constraint validation (HTML 4.10.20): a field's own text, the user's edit, a custom
   message; the flags themselves are src/html/forms.c's, which accessibility shares ---- */

int script_listed(const dom_document *d, uint32_t x) {
    static const char *const listed[] = { "button", "fieldset", "input", "object", "output", "select", "textarea" };
    if (!sh_is_elem(d, x)) return 0;
    for (size_t i = 0; i < sizeof listed / sizeof listed[0]; i++) if (si_is(d, x, listed[i])) return 1;
    return 0;
}
/* a value the host keeps on x's wrapper (JV_HOLE for none, or no wrapper) */
static jv si_state(js_vm *vm, uint32_t x, uint32_t field) {
    return x < len(vm->wrappers) && vm->wrappers[x] ? idl_field(vm, vm->wrappers[x], field) : JV_HOLE;
}
/* a field's own value, as typed or set (its wrapper's, not sanitized): 1 and its text in out;
   0 when it has none, its default holding */
int script_field_raw(js_vm *vm, uint32_t x, vector<char> *out) {
    clear(*out);
    jv cur = si_state(vm, x, KEPT_value);
    if (cur == JV_HOLE || !jv_is_str(cur)) return 0;
    js_str_to_utf8(vm, jv_idx(cur), out);
    return 1;
}
/* the user's edit changed x's value last: its dirty value flag set and its last change the
   user's, which too long and too short wait for (a script's set clears it) */
static void si_edited(js_vm *vm, uint32_t x) {
    jv w = sh_wrap(vm, x);
    if (jv_is_obj(w)) idl_set_field(vm, jv_idx(w), KEPT_edited, JV_TRUE);
}
/* x's custom validity message (setCustomValidity's): 1 when one is set (not empty), its text in out */
static int si_custom(js_vm *vm, uint32_t x, vector<char> *out) {
    clear(*out);
    jv cur = si_state(vm, x, KEPT_custom);
    if (cur == JV_HOLE || !jv_is_str(cur)) return 0;
    js_str_to_utf8(vm, jv_idx(cur), out);
    return len(*out) > 0;
}
/* the UTF-16 code units of a UTF-8 text */
static size_t si_units(const char *p, size_t n) {
    size_t u = 0;
    for (size_t i = 0; i < n; i++) {
        unsigned char c = (unsigned char)p[i];
        if ((c & 0xC0) != 0x80) u += c >= 0xF0 ? 2 : 1;
    }
    return u;
}
static void si_value(js_vm *vm, uint32_t x, vector<char> *out);
/* the flags of x's validity state (src/html/forms.c's) for its value as it is, the user's
   edit (and a number field's text that is no number, its bad input), its custom message */
static uint32_t si_flags(js_vm *vm, uint32_t x) {
    vector<char> v, raw, c;
    uint32_t how = 0;
    /* a form-associated custom element's: what setValidity gave */
    if (script_custom_face(vm->host, x)) return script_custom_flags(vm, x, &c);
    if (si_custom(vm, x, &c)) how |= FORM_HOW_CUSTOM;
    if (si_is(vm->host->d, x, "input") || si_is(vm->host->d, x, "textarea")) {
        si_value(vm, x, &v);
        if (si_state(vm, x, KEPT_edited) == JV_TRUE) {
            how |= FORM_HOW_EDITED;
            if (si_is(vm->host->d, x, "input") && form_input_type(vm->host->d, x) == FORM_NUMBER && script_field_raw(vm, x, &raw) &&
                len(raw) && !len(v))
                how |= FORM_HOW_BAD;
        }
    }
    return form_validity(vm->host->d, x, data(v), len(v), how);
}
/* x's ValidityState, the same one each time (a form-associated custom element's, its ElementInternals') */
jv script_validity_object(js_vm *vm, uint32_t x) {
    jv w = sh_wrap(vm, x);
    return jv_is_obj(w) ? idl_same(vm, jv_idx(w), AREA_input, Validity_validity) : JV_NULL;
}
jv script_validation_message(js_vm *vm, uint32_t x) {
    vector<char> v, msg;
    if (script_custom_face(vm->host, x)) {
        if (!script_custom_will_validate(vm, x)) return jv_str(A_EMPTY);
        script_custom_flags(vm, x, &msg);
        return sh_str(vm, data(msg), len(msg));
    }
    if (!form_will_validate(vm->host->d, x)) return jv_str(A_EMPTY);
    if (si_custom(vm, x, &msg)) return sh_str(vm, data(msg), len(msg));
    uint32_t f = si_flags(vm, x);
    if (!f) return jv_str(A_EMPTY);
    if (si_is(vm->host->d, x, "input") || si_is(vm->host->d, x, "textarea")) si_value(vm, x, &v);
    form_message(vm->host->d, x, f, data(v), len(v), &msg);
    return sh_str(vm, data(msg), len(msg));
}

/* ---- the form's encoding (HTML 4.10.21.7; Encoding's encode, its html error mode) ---- */

/* a UTF-8 sequence's code point and length (a bad byte read as itself) */
static uint32_t si_cp(const char *s, size_t n, size_t *used) {
    unsigned char c = (unsigned char)s[0];
    uint32_t cp = c, need = 0;
    if (c >= 0xF0) { cp = c & 7; need = 3; }
    else if (c >= 0xE0) { cp = c & 15; need = 2; }
    else if (c >= 0xC0) { cp = c & 31; need = 1; }
    if (need >= n) { *used = 1; return c; }
    for (uint32_t k = 1; k <= need; k++) cp = (cp << 6) | ((unsigned char)s[k] & 0x3F);
    *used = need + 1;
    return cp;
}
/* text (UTF-8) in the encoding enc (its number; -1 UTF-8), by the Encoding standard's
   encoder (src/html/encoding.c) in its html error mode, as Chromium writes a form: a
   character the encoding lacks as &#N; (N its code point in decimal), those characters
   given to the encoder in its place (ISO-2022-JP's escapes back to ASCII before them);
   the encoder's state ended with the text (measured in Shift_JIS, EUC-KR, GBK, gb18030,
   EUC-JP, Big5, ISO-2022-JP and windows-1252) */
static void si_encode(int enc, const char *s, size_t n, vector<char> *out) {
    clear(*out);
    enc = enc < 0 ? -1 : html_output_encoding(enc);
    if (enc < 0 || strcmp(html_enc_name(enc), "UTF-8") == 0) { append_range(*out, s, n); return; }
    int state = 0;
    uint8_t b[8];
    for (size_t i = 0;;) {
        uint32_t cp = 0xFFFFFFFFu;
        if (i < n) {
            size_t used = 1;
            cp = (unsigned char)s[i] < 0x80 ? (unsigned char)s[i] : si_cp(s + i, n - i, &used);
            i += used;
        }
        uint32_t err = 0;
        size_t got = html_encode_cp(enc, cp, b, &state, &err);
        for (size_t q = 0; q < got; q++) push(*out, (char)b[q]);
        if (err) {
            char ref[16];
            int rn = snprintf(ref, sizeof ref, "&#%u;", err);
            for (int q = 0; q < rn; q++) {
                uint32_t e2 = 0;
                size_t g2 = html_encode_cp(enc, (unsigned char)ref[q], b, &state, &e2);
                for (size_t k = 0; k < g2; k++) push(*out, (char)b[k]);
            }
        }
        if (cp == 0xFFFFFFFFu) break;
    }
}
/* the encoding a form submits in: its accept-charset's first known label, else the
   document's; UTF-16's as UTF-8 (-1) */
static int si_form_enc(js_vm *vm, uint32_t form) {
    const dom_document *d = vm->host->d;
    int enc = vm->host->charset - 1;
    uint32_t at = sh_attr_z(d, form, "accept-charset");
    if (at) {
        const char *t = text_ptr(d, d->attr[at].value);
        size_t n = d->attr[at].value.len, i = 0;
        while (i < n) {
            while (i < n && sh_ws(t[i])) i++;
            size_t e = i;
            while (e < n && !sh_ws(t[e])) e++;
            int got = e > i ? html_enc_of_label(t + i, e - i) : -1;
            if (got >= 0) { enc = got; break; }
            i = e;
        }
    }
    if (enc >= 0 && (strcmp(html_enc_name(enc), "UTF-16BE") == 0 || strcmp(html_enc_name(enc), "UTF-16LE") == 0)) enc = -1;
    return enc;
}

void script_charset(js_vm *vm, const char *name, size_t n) {
    int enc = html_enc_of_label(name, n);
    vm->host->charset = enc >= 0 ? enc + 1 : 0;
}

/* ---- events ---- */

/* an event of an interface, with its flags; a UI event's detail and view */
static jv si_event(js_vm *vm, const char *type, uint32_t flags, uint32_t iface, double detail) {
    jv ev = sh_event_of(vm, iface, si_atom(vm, type), flags);
    if (iface >= IDL_UIEvent && iface <= IDL_IFACES[IDL_UIEvent].last) {
        si_set(vm, ev, UIEvent_view, jv_obj(vm->global));
        if (detail > 0) si_set(vm, ev, UIEvent_detail, jv_num(detail));
    }
    return ev;
}
static void si_modifiers(js_vm *vm, jv ev, uint32_t mods) {
    if (mods & SI_CTRL) si_set(vm, ev, EventModifier_ctrlKey, JV_TRUE);
    if (mods & SI_SHIFT) si_set(vm, ev, EventModifier_shiftKey, JV_TRUE);
    if (mods & SI_ALT) si_set(vm, ev, EventModifier_altKey, JV_TRUE);
    if (mods & SI_META) si_set(vm, ev, EventModifier_metaKey, JV_TRUE);
}
/* a mouse event's point, in the page (which is the screen, here) */
static void si_point_fields(js_vm *vm, jv ev, double x, double y) {
    si_set(vm, ev, SI_FIELD(MouseEvent_clientX), jv_num(x));
    si_set(vm, ev, SI_FIELD(MouseEvent_clientY), jv_num(y));
    si_set(vm, ev, SI_FIELD(MouseEvent_screenX), jv_num(x));
    si_set(vm, ev, SI_FIELD(MouseEvent_screenY), jv_num(y));
}
static double si_number(js_vm *vm, uint32_t ev, uint32_t field) {
    jv v = idl_field(vm, ev, field);
    return v != JV_HOLE && jv_is_num(v) ? jv_dbl(v) : 0;
}
/* its offsets: its point's from its target's padding box, as the layout has it now; found when first read */
static void si_offset_fields(js_vm *vm, uint32_t ev) {
    struct js_host *h = vm->host;
    jv t = idl_field(vm, ev, Event_target);
    uint32_t target = t != JV_HOLE && jv_is_obj(t) ? sh_node(vm, t, 0) : 0;
    vm->throwing = 0;
    double x = si_number(vm, ev, SI_FIELD(MouseEvent_clientX)), y = si_number(vm, ev, SI_FIELD(MouseEvent_clientY)), r[4], b[4], ox = x, oy = y;
    if (target && !sh_connected(h->d, target)) target = 0;
    if (target) sh_view(vm);
    if (target && script_view_border_box(h, target, r) && script_view_borders(h, target, b)) { ox = x - r[0] - b[3]; oy = y - r[1] - b[0]; }
    si_set(vm, jv_obj(ev), SI_FIELD(MouseEvent_offsetX), jv_num(ox));
    si_set(vm, jv_obj(ev), SI_FIELD(MouseEvent_offsetY), jv_num(oy));
}
/* a mouse event's or a pointer event's fields: where, which button, which held */
static void si_mouse_fields(js_vm *vm, jv ev, uint32_t target, double x, double y, int button, int buttons, uint32_t related, int pointer) {
    struct js_host *h = vm->host;
    /* a user's click whose point no one has asked for yet: its element and its click's
       number kept, the point found when a listener reads it (si_find_point). A script's click()
       (no target here) has no position: its point and its offsets 0 */
    if (h->pt_lazy && target) {
        vm->objs[jv_idx(ev)].a |= EV_LAZYPOINT;
        si_set(vm, ev, KEPT_point, jv_num((double)h->pt_click * 4294967296.0 + (double)h->pt_lazy));
    } else si_point_fields(vm, ev, x, y);
    if (!target) {
        si_set(vm, ev, SI_FIELD(MouseEvent_offsetX), jv_num(x));
        si_set(vm, ev, SI_FIELD(MouseEvent_offsetY), jv_num(y));
    }
    if (button) si_set(vm, ev, MouseEvent_button, jv_num(button));
    if (buttons) si_set(vm, ev, MouseEvent_buttons, jv_num(buttons));
    if (related) si_set(vm, ev, MouseEvent_relatedTarget, sh_wrap(vm, related));
    if (pointer) {
        si_set(vm, ev, PointerEvent_pointerId, jv_num(1));
        si_set(vm, ev, PointerEvent_pointerType, sh_cstr(vm, "mouse"));
        si_set(vm, ev, PointerEvent_isPrimary, JV_TRUE);
        if (buttons) si_set(vm, ev, PointerEvent_pressure, jv_num(0.5));
    }
}
/* a mouse or pointer event dispatched: enter and leave reach their target alone, and
   neither bubbles nor can be cancelled; 1 unless cancelled */
static int si_mouse(js_vm *vm, uint32_t target, const char *type, double x, double y, int button, int buttons, double detail, uint32_t related) {
    int pointer = strncmp(type, "pointer", 7) == 0;
    int boundary = strstr(type, "enter") != 0 || strstr(type, "leave") != 0;
    uint32_t flags = EV_TRUSTED | (boundary ? EV_NOPATH : EV_BUBBLES | EV_CANCELABLE | EV_COMPOSED);
    jv ev = si_event(vm, type, flags, pointer ? IDL_PointerEvent : IDL_MouseEvent, pointer ? 0 : detail);
    si_mouse_fields(vm, ev, target, x, y, button, buttons, related, pointer);
    return sh_dispatch(vm, target, ev);
}

/* ---- where the pointer is: the element the layout puts at a point ---- */

static uint32_t si_depth(const dom_document *d, uint32_t x) {
    uint32_t n = 0;
    for (uint32_t y = d->node[x].parent; y; y = d->node[y].parent) n++;
    return n;
}
static uint32_t si_hit(js_vm *vm, double x, double y) {
    struct js_host *h = vm->host;
    sh_view(vm);
    const dom_document *d = h->d;
    uint32_t best = 0, bd = 0;
    for (size_t i = 0; i < len(h->vboxes); i++) {
        sh_vbox v = h->vboxes[i];
        double x0 = v.x - v.p[3] - v.b[3], y0 = v.y - v.p[0] - v.b[0];
        double x1 = v.x + v.w + v.p[1] + v.b[1], y1 = v.y + v.h + v.p[2] + v.b[2];
        if (x < x0 || x >= x1 || y < y0 || y >= y1 || !d->node[v.node].live) continue;
        uint32_t dp = si_depth(d, v.node);
        if (!best || dp >= bd) { best = v.node; bd = dp; }
    }
    for (size_t i = 0; i < len(h->vfrags); i++) {
        sh_vfrag f = h->vfrags[i];
        if (x < f.x || x >= f.x + f.w || y < f.y || y >= f.y + f.h) continue;
        uint32_t el = f.node;
        if (el && d->node[el].live && d->node[el].kind == DOM_NODE_KIND_TEXT) el = d->node[el].parent;
        if (!el || !sh_is_elem(d, el)) continue;
        uint32_t dp = si_depth(d, el);
        if (!best || dp >= bd) { best = el; bd = dp; }
    }
    if (!best) best = sh_elem_child(d, 1, 0);
    return best;
}
/* the nearest common inclusive ancestor of a and b (a shadow root's host above it): a
   click's target, its press's and its release's, as Chromium's; 0 for none */
static uint32_t si_common(const dom_document *d, uint32_t a, uint32_t b) {
    for (uint32_t y = a; y; ) {
        for (uint32_t z = b; z; ) {
            if (y == z) return y;
            uint32_t p = d->node[z].parent;
            z = p && d->node[p].kind == DOM_NODE_KIND_FRAGMENT && d->node[p].host ? d->node[p].host : p;
        }
        uint32_t p = d->node[y].parent;
        y = p && d->node[p].kind == DOM_NODE_KIND_FRAGMENT && d->node[p].host ? d->node[p].host : p;
    }
    return 0;
}
/* the elements from x up to the root, in order (x first) */
static void si_chain(const dom_document *d, uint32_t x, vector<uint32_t> *out) {
    clear(*out);
    for (uint32_t y = x; y && y != 1; y = d->node[y].parent) push(*out, y);
}
static int si_in(const vector<uint32_t> *chain, uint32_t x) {
    for (size_t i = 0; i < len(*chain); i++) if ((*chain)[i] == x) return 1;
    return 0;
}
/* the pointer moved to a point: the boundary events from the element under it to the
   one there, then a move */
/* the boundary events of the pointer at (x, y) coming onto the element to from the one it
   was over: a move's, and a release's whose element a press's listener changed */
static void si_boundary(js_vm *vm, double x, double y, uint32_t to) {
    struct js_host *h = vm->host;
    const dom_document *d = h->d;
    uint32_t from = h->mouse_in ? h->hover : 0;
    if (from && (!d->node[from].live || !sh_connected(d, from))) from = 0;
    if (to != from) {
        vector<uint32_t> oc, nc;
        if (from) si_chain(d, from, &oc);
        si_chain(d, to, &nc);
        static const char *const kinds[] = { "pointer", "mouse" };
        for (int k = 0; k < 2; k++) {
            char over[32], out[32], enter[32], leave[32];
            snprintf(over, sizeof over, "%sover", kinds[k]);
            snprintf(out, sizeof out, "%sout", kinds[k]);
            snprintf(enter, sizeof enter, "%senter", kinds[k]);
            snprintf(leave, sizeof leave, "%sleave", kinds[k]);
            int bt = k == 0 ? -1 : 0;
            if (from) {
                si_mouse(vm, from, out, x, y, bt, 0, 0, to);
                for (size_t i = 0; i < len(oc); i++) if (!si_in(&nc, oc[i])) si_mouse(vm, oc[i], leave, x, y, bt, 0, 0, to);
            }
            si_mouse(vm, to, over, x, y, bt, 0, 0, from);
            for (size_t i = len(nc); i > 0; i--) if (!si_in(&oc, nc[i - 1])) si_mouse(vm, nc[i - 1], enter, x, y, bt, 0, 0, from);
        }
        h->hover = to;
    }
}
static void si_move(js_vm *vm, double x, double y) {
    struct js_host *h = vm->host;
    uint32_t to = si_hit(vm, x, y);
    si_boundary(vm, x, y, to);
    h->mouse_in = 1;
    h->mouse_x = x;
    h->mouse_y = y;
    si_mouse(vm, to, "pointermove", x, y, -1, 0, 0, 0);
    si_mouse(vm, to, "mousemove", x, y, 0, 0, 0, 0);
}

/* ---- focus ---- */

/* a tabindex attribute's value, as HTML's rules for integers read it: 0 and *ok unset when none is valid */
static int si_tabindex_attr(const dom_document *d, uint32_t x, int *ok) {
    vector<char> v;
    *ok = 0;
    if (!si_attr(d, x, "tabindex", &v)) return 0;
    size_t i = 0;
    while (i < len(v) && sh_ws(v[i])) i++;
    int neg = 0;
    if (i < len(v) && (v[i] == '-' || v[i] == '+')) { neg = v[i] == '-'; i++; }
    if (i >= len(v) || v[i] < '0' || v[i] > '9') return 0;
    long n = 0;
    while (i < len(v) && v[i] >= '0' && v[i] <= '9' && n < 100000000) n = n * 10 + (v[i++] - '0');
    *ok = 1;
    return (int)(neg ? -n : n);
}
/* whether an element is focusable by itself (HTML 6.6.2), disabled aside */
static int si_native(const dom_document *d, uint32_t x) {
    if ((si_is(d, x, "a") || si_is(d, x, "area")) && sh_attr_z(d, x, "href")) return 1;
    if (si_is(d, x, "button") || si_is(d, x, "select") || si_is(d, x, "textarea") || si_is(d, x, "iframe")) return 1;
    if (si_is(d, x, "input")) return !si_input_is(d, x, "hidden");
    if (si_is(d, x, "summary")) return 1;
    vector<char> ce;
    if (si_attr(d, x, "contenteditable", &ce) && !si_eq(&ce, "false")) return 1;
    return 0;
}
static int si_disabled(const dom_document *d, uint32_t x) {
    static const char *const forms[] = { "button", "input", "select", "textarea", "optgroup", "option", "fieldset" };
    for (size_t i = 0; i < sizeof forms / sizeof forms[0]; i++) if (si_is(d, x, forms[i])) return sh_attr_z(d, x, "disabled") != 0;
    return 0;
}
/* a focusable area: connected, rendered, not disabled, focusable by itself or by tabindex */
static int si_focusable(js_vm *vm, uint32_t x) {
    const dom_document *d = vm->host->d;
    if (!sh_is_elem(d, x) || !sh_connected(d, x) || si_disabled(d, x)) return 0;
    int ok = 0;
    si_tabindex_attr(d, x, &ok);
    if (!ok && !si_native(d, x)) return 0;
    /* the element a user clicks, and what holds it, are rendered */
    for (uint32_t y = vm->host->pt_lazy; y; y = d->node[y].parent) if (y == x) return 1;
    sh_view(vm);
    return script_view_rendered(vm->host, x) && script_view_visible(vm->host, x);
}
/* an element's place in the sequential focus order: its tabindex, or 0 for one focusable
   by itself; -1 for none */
static int si_tab_order(js_vm *vm, uint32_t x) {
    if (!si_focusable(vm, x)) return -1;
    int ok = 0, t = si_tabindex_attr(vm->host->d, x, &ok);
    return ok ? (t < 0 ? -1 : t) : 0;
}

uint32_t script_active(js_vm *vm) {
    struct js_host *h = vm->host;
    const dom_document *d = h->d;
    if (h->focus && h->focus < d->node_len && d->node[h->focus].live && d->node[h->focus].gen == h->focus_gen && sh_connected(d, h->focus))
        return h->focus;
    h->focus = 0;
    uint32_t html = sh_elem_child(d, 1, 0), body = 0;
    for (uint32_t c = html ? d->node[html].first_child : 0; c && !body; c = d->node[c].next_sibling) if (si_is(d, c, "body")) body = c;
    return body;
}
static void si_focus_event(js_vm *vm, uint32_t target, const char *type, uint32_t related) {
    int bubbles = strcmp(type, "focusin") == 0 || strcmp(type, "focusout") == 0;
    jv ev = si_event(vm, type, EV_TRUSTED | EV_COMPOSED | (bubbles ? EV_BUBBLES : 0), IDL_FocusEvent, 0);
    if (related) si_set(vm, ev, FocusEvent_relatedTarget, sh_wrap(vm, related));
    sh_dispatch(vm, target, ev);
}
/* a field that leaves focus with its value changed since it took it: its change event */
static void si_change_check(js_vm *vm, uint32_t x) {
    struct js_host *h = vm->host;
    const dom_document *d = h->d;
    if (!si_editable(d, x)) return;
    vector<char> v;
    si_value(vm, x, &v);
    if (len(v) == len(h->fvalue) && memcmp(data(v), data(h->fvalue), len(v)) == 0) return;
    sh_fire(vm, x, "change", EV_BUBBLES);
}
/* focus from the element that had it (0: none) to x (0: the body), its events in order */
static void si_focus_move(js_vm *vm, uint32_t from, uint32_t to) {
    struct js_host *h = vm->host;
    if (from) {
        si_change_check(vm, from);
        si_focus_event(vm, from, "blur", to);
        si_focus_event(vm, from, "focusout", to);
    }
    h->focus = to;
    h->focus_gen = to ? h->d->node[to].gen : 0;
    clear(h->fvalue);
    if (to) {
        if (si_editable(h->d, to)) si_value(vm, to, &h->fvalue);
        si_focus_event(vm, to, "focus", from);
        si_focus_event(vm, to, "focusin", from);
    }
}
int script_focus(js_vm *vm, uint32_t x) {
    struct js_host *h = vm->host;
    if (!si_focusable(vm, x)) return 0;
    uint32_t cur = script_active(vm);
    uint32_t from = h->focus && cur == h->focus ? cur : 0;
    if (from == x) return 0;
    si_focus_move(vm, from, x);
    return 1;
}
void script_blur(js_vm *vm, uint32_t x) {
    struct js_host *h = vm->host;
    if (!h->focus || script_active(vm) != x) return;
    si_focus_move(vm, x, 0);
}
/* the press's focus: the focusable area the pressed element is in, or none */
static void si_press_focus(js_vm *vm, uint32_t x) {
    const dom_document *d = vm->host->d;
    for (uint32_t y = x; y && y != 1; y = d->node[y].parent)
        if (si_focusable(vm, y)) { script_focus(vm, y); return; }
    if (vm->host->focus) script_blur(vm, script_active(vm));
}
/* Tab's move: the next (back: the previous) element of the sequential focus order */
static void si_tab(js_vm *vm, int back) {
    const dom_document *d = vm->host->d;
    vector<uint32_t> order;
    vector<int> keys;
    for (uint32_t c = sh_next_in(d, 1, 1); c; c = sh_next_in(d, c, 1)) {
        if (d->node[c].kind != DOM_NODE_KIND_ELEMENT) continue;
        int t = si_tab_order(vm, c);
        if (t < 0) continue;
        push(order, c);
        push(keys, t);
    }
    /* positive tabindexes first, ascending, the document's order among equals; then 0s */
    vector<uint32_t> seq;
    for (int pass = 0; pass < 2; pass++) {
        if (pass == 0) {
            int last = 0;
            for (;;) {
                int next = 0;
                for (size_t i = 0; i < len(keys); i++) if (keys[i] > last && (!next || keys[i] < next)) next = keys[i];
                if (!next) break;
                for (size_t i = 0; i < len(keys); i++) if (keys[i] == next) push(seq, order[i]);
                last = next;
            }
        } else for (size_t i = 0; i < len(keys); i++) if (keys[i] == 0) push(seq, order[i]);
    }
    if (!len(seq)) return;
    uint32_t cur = vm->host->focus ? script_active(vm) : 0;
    size_t at = len(seq);
    for (size_t i = 0; i < len(seq); i++) if (seq[i] == cur) at = i;
    size_t next;
    if (at == len(seq)) next = back ? len(seq) - 1 : 0;
    else if (back) { if (at == 0) return; next = at - 1; }
    else { if (at + 1 >= len(seq)) return; next = at + 1; }
    script_focus(vm, seq[next]);
}

/* ---- forms: the form data set (HTML 4.10.21.4) ---- */

/* an element's form owner: its form attribute's form, or its nearest form ancestor (src/html/forms.c) */
static uint32_t si_form_of(const dom_document *d, uint32_t x) { return form_owner(d, x); }
uint32_t script_form_owner(const dom_document *d, uint32_t x) { return si_form_of(d, x); }
/* a submit button: a button of type submit (its default), an input of type submit or image */
static int si_submit_button(const dom_document *d, uint32_t x) {
    if (si_is(d, x, "button")) {
        vector<char> t;
        return !si_attr(d, x, "type", &t) || si_eq(&t, "submit") || (!si_eq(&t, "button") && !si_eq(&t, "reset"));
    }
    return si_input_is(d, x, "submit") || si_input_is(d, x, "image");
}
/* the entry list's newlines as the form's serializations make them: CR, LF and CRLF all CRLF */
static void si_crlf(const char *s, size_t n, vector<char> *out) {
    for (size_t i = 0; i < n; i++) {
        if (s[i] == '\r') { append_range(*out, "\r\n", 2); if (i + 1 < n && s[i + 1] == '\n') i++; }
        else if (s[i] == '\n') append_range(*out, "\r\n", 2);
        else push(*out, s[i]);
    }
}
/* an option's value: its value attribute, else its text with white space collapsed */
static void si_option_value(const dom_document *d, uint32_t o, vector<char> *out) {
    if (si_attr(d, o, "value", out)) return;
    vector<char> t;
    sh_text_of(d, o, &t);
    clear(*out);
    for (size_t i = 0; i < len(t); i++) {
        if (sh_ws(t[i])) { if (len(*out) && (*out)[len(*out) - 1] != ' ') push(*out, ' '); }
        else push(*out, t[i]);
    }
    while (len(*out) && (*out)[len(*out) - 1] == ' ') pop(*out);
}
/* an entry of the list owner's: its name, value and control */
static void si_fd_add(struct js_host *h, uint32_t owner, const char *n, size_t nn, const char *v, size_t vn, uint32_t control) {
    sh_fd e;
    memset(&e, 0, sizeof e);
    e.owner = owner;
    e.noff = (uint32_t)len(h->ntext);
    append_range(h->ntext, n, nn);
    e.nlen = (uint32_t)nn;
    e.voff = (uint32_t)len(h->ntext);
    append_range(h->ntext, v, vn);
    e.vlen = (uint32_t)vn;
    e.control = control;
    e.live = 1;
    push(h->fds, e);
}
/* a form's entry list, as the list of owner: each control the form owns, in tree order,
   that has a name and is not disabled; a button only as the submitter */
static void si_entries(js_vm *vm, uint32_t form, uint32_t submitter, uint32_t owner);
/* a FormData of its own, empty */
static uint32_t si_fd_new(js_vm *vm) {
    uint32_t o = idl_new(vm, IDL_FormData, HK_FORMDATA);
    vm->objs[o].a = o;
    return o;
}
/* a form's entry list constructed (HTML 4.10.21.4): a FormData filled from its controls,
   then the form's formdata event fired with it, its listeners free to change it; 0 while
   the same form's list is being constructed */
static uint32_t si_form_list(js_vm *vm, uint32_t form, uint32_t submitter) {
    struct js_host *h = vm->host;
    if (h->building == form) return 0;
    uint32_t o = si_fd_new(vm);
    si_entries(vm, form, submitter, o);
    uint32_t was = h->building;
    h->building = form;
    jv ev = si_event(vm, "formdata", EV_TRUSTED | EV_BUBBLES, IDL_FormDataEvent, 0);
    si_set(vm, ev, FormDataEvent_formData, jv_obj(o));
    sh_dispatch(vm, form, ev);
    h->building = was;
    return o;
}
static void si_entries(js_vm *vm, uint32_t form, uint32_t submitter, uint32_t owner) {
    struct js_host *h = vm->host;
    const dom_document *d = h->d;
    vector<char> name, v, ty;
    for (uint32_t c = sh_next_in(d, 1, 1); c; c = sh_next_in(d, c, 1)) {
        if (d->node[c].kind != DOM_NODE_KIND_ELEMENT) continue;
        int input = si_is(d, c, "input"), select = si_is(d, c, "select"), area = si_is(d, c, "textarea"), button = si_is(d, c, "button");
        int face = !input && !select && !area && !button && script_custom_face(h, c);
        if (!input && !select && !area && !button && !face) continue;
        if (si_form_of(d, c) != form || si_disabled(d, c)) continue;
        /* a control in a datalist, or in a disabled fieldset (but its first legend), is none */
        int barred = 0;
        for (uint32_t y = d->node[c].parent; y && !barred; y = d->node[y].parent) {
            if (si_is(d, y, "datalist")) barred = 1;
            if (si_is(d, y, "fieldset") && sh_attr_z(d, y, "disabled")) barred = 1;
        }
        if (barred) continue;
        if (button || (input && (si_input_is(d, c, "submit") || si_input_is(d, c, "image") || si_input_is(d, c, "reset") || si_input_is(d, c, "button"))))
            if (c != submitter) continue;
        if (input && si_input_is(d, c, "image")) {
            /* the submitter image's coordinates, as name.x and name.y */
            vector<char> nx;
            si_attr(d, c, "name", &name);
            append_range(nx, data(name), len(name));
            if (len(nx)) push(nx, '.');
            push(nx, 'x');
            si_fd_add(h, owner, data(nx), len(nx), "0", 1, c);
            nx[len(nx) - 1] = 'y';
            si_fd_add(h, owner, data(nx), len(nx), "0", 1, c);
            continue;
        }
        if (!si_attr(d, c, "name", &name) || !len(name)) continue;
        if (face) {
            /* its form value, a string (setFormValue's; null sends nothing) */
            if (sh_attr_z(d, c, "disabled") || !script_custom_form_value(vm, c, &v)) continue;
            si_fd_add(h, owner, data(name), len(name), data(v), len(v), c);
            continue;
        }
        if (input && (si_input_is(d, c, "checkbox") || si_input_is(d, c, "radio"))) {
            if (!form_checked(d, c)) continue;
            if (!si_attr(d, c, "value", &v)) { clear(v); append_range(v, "on", 2); }
            si_fd_add(h, owner, data(name), len(name), data(v), len(v), c);
            continue;
        }
        if (input && si_input_is(d, c, "file")) { si_fd_add(h, owner, data(name), len(name), "", 0, c); continue; }
        if (select) {
            /* each selected option; a single select with none selected, its first enabled one */
            uint32_t first = 0;
            int any = 0;
            for (uint32_t o = sh_next_in(d, c, c); o; o = sh_next_in(d, o, c)) {
                if (!si_is(d, o, "option")) continue;
                if (!first && !sh_attr_z(d, o, "disabled")) first = o;
                if (!sh_attr_z(d, o, "selected") || sh_attr_z(d, o, "disabled")) continue;
                si_option_value(d, o, &v);
                si_fd_add(h, owner, data(name), len(name), data(v), len(v), c);
                any = 1;
                if (!sh_attr_z(d, c, "multiple")) break;
            }
            if (!any && first && !sh_attr_z(d, c, "multiple") && !sh_attr_z(d, c, "size")) {
                si_option_value(d, first, &v);
                si_fd_add(h, owner, data(name), len(name), data(v), len(v), c);
            }
            continue;
        }
        si_value(vm, c, &v);
        si_fd_add(h, owner, data(name), len(name), data(v), len(v), c);
    }
}

/* the entries of a list as application/x-www-form-urlencoded (URL 5.2): a byte kept, a
   space +, the rest %XX; names and values' newlines CRLF */
static void si_urlbyte(vector<char> *out, unsigned char c) {
    if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '*' || c == '-' || c == '.' || c == '_') push(*out, (char)c);
    else if (c == ' ') push(*out, '+');
    else {
        static const char hex[] = "0123456789ABCDEF";
        push(*out, '%');
        push(*out, hex[c >> 4]);
        push(*out, hex[c & 15]);
    }
}
static void si_urlencoded(struct js_host *h, uint32_t owner, int enc, vector<char> *out) {
    clear(*out);
    int first = 1;
    for (size_t i = 0; i < len(h->fds); i++) {
        sh_fd e = h->fds[i];
        if (!e.live || e.owner != owner) continue;
        vector<char> n, v, t;
        si_crlf(data(h->ntext) + e.noff, e.nlen, &t);
        si_encode(enc, data(t), len(t), &n);
        clear(t);
        si_crlf(data(h->ntext) + e.voff, e.vlen, &t);
        si_encode(enc, data(t), len(t), &v);
        if (!first) push(*out, '&');
        first = 0;
        for (size_t k = 0; k < len(n); k++) si_urlbyte(out, (unsigned char)n[k]);
        push(*out, '=');
        for (size_t k = 0; k < len(v); k++) si_urlbyte(out, (unsigned char)v[k]);
    }
}
/* as multipart/form-data (RFC 7578), the boundary given; as text/plain */
static void si_multipart(struct js_host *h, uint32_t owner, int enc, const char *boundary, vector<char> *out) {
    clear(*out);
    for (size_t i = 0; i < len(h->fds); i++) {
        sh_fd e = h->fds[i];
        if (!e.live || e.owner != owner) continue;
        append_range(*out, "--", 2);
        append_range(*out, boundary, strlen(boundary));
        static const char disp[] = "\r\nContent-Disposition: form-data; name=\"";
        append_range(*out, disp, sizeof disp - 1);
        vector<char> nm, v, t;
        si_encode(enc, data(h->ntext) + e.noff, e.nlen, &nm);
        for (size_t k = 0; k < len(nm); k++) {
            char c = nm[k];
            if (c == '"') append_range(*out, "%22", 3);
            else if (c == '\n') append_range(*out, "%0A", 3);
            else if (c == '\r') append_range(*out, "%0D", 3);
            else push(*out, c);
        }
        append_range(*out, "\"\r\n\r\n", 5);
        si_crlf(data(h->ntext) + e.voff, e.vlen, &t);
        si_encode(enc, data(t), len(t), &v);
        append_range(*out, data(v), len(v));
        append_range(*out, "\r\n", 2);
    }
    append_range(*out, "--", 2);
    append_range(*out, boundary, strlen(boundary));
    append_range(*out, "--\r\n", 4);
}
static void si_text_plain(struct js_host *h, uint32_t owner, int enc, vector<char> *out) {
    clear(*out);
    for (size_t i = 0; i < len(h->fds); i++) {
        sh_fd e = h->fds[i];
        if (!e.live || e.owner != owner) continue;
        vector<char> t, c;
        si_crlf(data(h->ntext) + e.noff, e.nlen, &c);
        si_encode(enc, data(c), len(c), &t);
        append_range(*out, data(t), len(t));
        push(*out, '=');
        clear(c);
        si_crlf(data(h->ntext) + e.voff, e.vlen, &c);
        si_encode(enc, data(c), len(c), &t);
        append_range(*out, data(t), len(t));
        append_range(*out, "\r\n", 2);
    }
}

/* ---- navigation ---- */

/* a BeforeUnloadEvent's returnValue (a DOMString: what is set is its string), kept on the
   event */
static jv si_rv(js_vm *vm, jv ev) {
    jv cur = idl_field(vm, jv_idx(ev), SI_FIELD(BeforeUnloadEvent_returnValue));
    return cur != JV_HOLE && jv_is_str(cur) ? cur : jv_str(A_EMPTY);
}
void script_unload_returned(js_vm *vm, jv ev, jv r) {
    if (r == JV_UNDEF || r == JV_NULL) return;
    vm->objs[jv_idx(ev)].a |= EV_PREVENTED;
    if (!js_str_eq(vm, jv_idx(si_rv(vm, ev)), A_EMPTY)) return;
    uint32_t t = jv_is_str(r) ? jv_idx(r) : js_to_string(vm, r);
    if (!t) { vm->throwing = 0; return; }
    si_set(vm, ev, SI_FIELD(BeforeUnloadEvent_returnValue), jv_str(t));
}
/* the window's beforeunload, as a navigation n is made (HTML 7.4.2.4, prompt to unload):
   cancelable, its returnValue empty. The page asks to stay when a listener cancelled it
   or gave its returnValue a text (a handler's return value does both): Chromium shows its
   dialog only on a page a user's gesture has activated, and else writes its console's
   error; the navigation goes on either way here, as Chromium's does once the dialog is
   accepted (Playwright's answer, measured), the question kept with it */
static void si_unload(js_vm *vm, uint32_t n) {
    struct js_host *h = vm->host;
    h->unloading = 1;
    jv ev = si_event(vm, "beforeunload", EV_TRUSTED | EV_CANCELABLE, IDL_BeforeUnloadEvent, 0);
    sh_dispatch(vm, JS_WINDOW, ev);
    h->unloading = 0;
    int asked = (vm->objs[jv_idx(ev)].a & EV_PREVENTED) || !js_str_eq(vm, jv_idx(si_rv(vm, ev)), A_EMPTY);
    if (n) h->rt->navigation[n].asked = (uint8_t)asked;
    if (asked && !h->activated) {
        static const char msg[] = "Blocked attempt to show a 'beforeunload' confirmation panel for a frame that never had a user gesture since "
                                  "its load. https://www.chromestatus.com/feature/5082396709879808";
        js_console(vm, 3, js_str_utf8(vm, msg, sizeof msg - 1));
    }
}
/* the navigation n made: beforeunload, the loader's request (the body and type kept for
   it), the page stopped */
static void si_go(js_vm *vm, uint32_t n) {
    struct js_host *h = vm->host;
    si_unload(vm, n);
    char method[16], hdrs[300];
    amb_span ms = h->rt->navigation[n].method;
    snprintf(method, sizeof method, "%.*s", (int)ms.len, text_ptr(h->rt, ms));
    hdrs[0] = 0;
    if (len(h->nav_ctype)) snprintf(hdrs, sizeof hdrs, "Content-Type: %.*s\r\n", (int)len(h->nav_ctype), data(h->nav_ctype));
    net_resource_h r = net_fetch_request(h->nt, data(h->nav_url), len(h->nav_url), NET_KIND_DOCUMENT, method, data(h->nav_body),
                                         len(h->nav_body), hdrs, strlen(hdrs), h->page);
    h->rt->navigation[n].resource = r;
    h->rt->navigation[n].status = h->nt->resource[r.index].status;
    h->navigated = 1;
}
/* a navigation's record (its URL's first shown bytes: a form's GET's without the query of
   its fields, whose values are not kept); a form's planned (its task makes it), another's
   made at once (none for another browsing context's, a javascript: URL's, or one asked
   for while beforeunload is fired); a form's fields recorded with it, by name */
static void si_navigate(js_vm *vm, script_nav_cause cause, const char *method, const char *url, size_t shown, const char *body,
                        size_t bn, const char *ctype, uint32_t form, uint32_t submitter, const char *target, uint32_t owner) {
    struct js_host *h = vm->host;
    dom_document *d = h->d;
    amb_span m = text_add(h->rt, method, strlen(method));
    amb_span u = text_add(h->rt, url, shown);
    amb_span t = text_add(h->rt, target, strlen(target));
    script_navigation_h nh = navigation_new(h->rt);
    uint32_t n = nh.index;
    dom_node_h none = { 0, 0, 0 };
    h->rt->navigation[n].run = vm->cur_run;
    h->rt->navigation[n].cause = cause;
    h->rt->navigation[n].method = m;
    h->rt->navigation[n].url = u;
    h->rt->navigation[n].form = form ? node_handle(d, form) : none;
    h->rt->navigation[n].submitter = submitter ? node_handle(d, submitter) : none;
    h->rt->navigation[n].target = t;
    net_resource_h rnone = { 0, 0, 0 };
    h->rt->navigation[n].resource = rnone;
    uint32_t fields = 0;
    if (owner)
        for (size_t i = 0; i < len(h->fds); i++) {
            sh_fd e = h->fds[i];
            if (!e.live || e.owner != owner) continue;
            fields++;
            vector<char> fname;
            append_range(fname, data(h->ntext) + e.noff, e.nlen);
            amb_span fn = text_add(h->rt, data(fname), len(fname));
            script_form_field_h fh = form_field_new(h->rt);
            h->rt->form_field[fh.index].navigation = n;
            h->rt->form_field[fh.index].name = fn;
            h->rt->form_field[fh.index].control = e.control ? node_handle(d, e.control) : none;
        }
    h->rt->navigation[n].fields = fields;
    /* another browsing context's navigation leaves this page as it is */
    int here = !target[0] || strcmp(target, "_self") == 0 || strcmp(target, "_top") == 0 || strcmp(target, "_parent") == 0;
    if (!here || strncmp(url, "javascript:", 11) == 0 || h->unloading) return;
    clear(h->nav_url);
    append_range(h->nav_url, url, strlen(url));
    clear(h->nav_body);
    append_range(h->nav_body, body, bn);
    clear(h->nav_ctype);
    append_range(h->nav_ctype, ctype, strlen(ctype));
    h->nav_planned = n;
    if (cause == SCRIPT_NAV_CAUSE_FORM) sh_task(vm, 0, SH_TASK_NAV, n);
    else si_go(vm, n);
}
/* the page's URL without its fragment, and a URL's: equal when only the fragment differs */
static size_t si_unfrag(const char *u) {
    size_t i = 0;
    while (u[i] && u[i] != '#') i++;
    return i;
}
static void si_hash_task(js_vm *vm, const char *old, const char *now);
void script_navigate(js_vm *vm, uint32_t cause, const char *url, size_t n) {
    vector<char> abs, page;
    /* encoding-parsed: its query in the document's encoding (a link's, location's, as Chromium's) */
    if (!script_url_resolve(vm, url, n, &abs)) return;
    push(abs, 0);
    sh_page_url_v(vm, &page);
    push(page, 0);
    size_t a = si_unfrag(data(abs)), b = si_unfrag(data(page));
    if (abs[a] == '#' && a == b && memcmp(data(abs), data(page), a) == 0 && cause != SCRIPT_NAV_CAUSE_RELOAD) {
        si_hash_task(vm, data(page), data(abs));
        return;
    }
    si_navigate(vm, (script_nav_cause)cause, "GET", data(abs), len(abs) - 1, "", 0, "", 0, 0, "", 0);
}

/* ---- a form submitted (HTML 4.10.21.3) ---- */

/* an attribute of the submitter (formaction ...) or else the form's (action ...) */
static int si_form_attr(const dom_document *d, uint32_t form, uint32_t submitter, const char *sub, const char *mine, vector<char> *out) {
    if (submitter && si_attr(d, submitter, sub, out)) return 1;
    return si_attr(d, form, mine, out);
}
/* where x's navigation goes (HTML's get an element's target): its submitter's formtarget when it has one, else its
   own target; and the target of the document's first base element with one when that is empty (measured: Chromium
   takes an empty one for none). A NUL at its end */
static void si_target(js_vm *vm, uint32_t x, uint32_t submitter, vector<char> *out) {
    struct js_host *h = vm->host;
    const dom_document *d = h->d;
    if (!submitter || !si_attr(d, submitter, "formtarget", out)) si_attr(d, x, "target", out);
    if (!len(*out)) {
        uint32_t b = net_base_target(d, data(h->base_late), len(h->base_late));
        if (b) si_attr(d, b, "target", out);
    }
    push(*out, 0);
}
/* a form's constraint validation (HTML 4.10.20.2, interactively 4.10.21.3 when report is
   set): each candidate the form owns that suffers from something, in tree order, fired its
   invalid event; then, reported, the first whose event no listener cancelled and that takes
   focus focused (Chromium shows its message there), and Chromium's console error for each
   other such one that does not. 1 when every one is valid */
static int si_form_valid(js_vm *vm, uint32_t form, int report) {
    struct js_host *h = vm->host;
    vector<uint32_t> bad;
    for (uint32_t c = sh_next_in(h->d, 1, 1); c; c = sh_next_in(h->d, c, 1)) {
        int face = script_custom_face(h, c);
        if ((!script_listed(h->d, c) && !face) || form_owner(h->d, c) != form) continue;
        if (!(face ? script_custom_will_validate(vm, c) : form_will_validate(h->d, c)) || !si_flags(vm, c)) continue;
        push(bad, c);
    }
    vector<uint32_t> unhandled;
    for (size_t i = 0; i < len(bad); i++) {
        if (h->navigated) return 0;
        if (sh_fire(vm, bad[i], "invalid", EV_CANCELABLE)) push(unhandled, bad[i]);
    }
    if (!report || !len(bad)) return len(bad) == 0;
    int shown = 0;
    for (size_t i = 0; i < len(unhandled) && !shown; i++) {
        uint32_t c = unhandled[i];
        if (!h->d->node[c].live || !si_focusable(vm, c)) continue;
        script_focus(vm, c);
        shown = 1;
    }
    for (size_t i = 0; i < len(unhandled); i++) {
        uint32_t c = unhandled[i];
        if (h->d->node[c].live && si_focusable(vm, c)) continue;
        vector<char> nm, msg;
        si_attr(h->d, c, "name", &nm);
        static const char head[] = "An invalid form control with name='", tail[] = "' is not focusable.";
        append_range(msg, head, sizeof head - 1);
        append_range(msg, data(nm), len(nm));
        append_range(msg, tail, sizeof tail - 1);
        js_console(vm, 3, js_str_utf8(vm, data(msg), len(msg)));
    }
    return 0;
}
/* the submission of form by submitter (0: none); submit() skips the validation and the
   submit event (via_submit) */
static void si_submit(js_vm *vm, uint32_t form, uint32_t submitter, int via_submit) {
    struct js_host *h = vm->host;
    const dom_document *d = h->d;
    if (h->navigated || !sh_connected(d, form)) return;
    if (!via_submit) {
        if (!(submitter && sh_attr_z(d, submitter, "formnovalidate")) && !sh_attr_z(d, form, "novalidate") && !si_form_valid(vm, form, 1)) return;
        jv ev = si_event(vm, "submit", EV_TRUSTED | EV_BUBBLES | EV_CANCELABLE, IDL_SubmitEvent, 0);
        if (submitter) si_set(vm, ev, SubmitEvent_submitter, sh_wrap(vm, submitter));
        if (!sh_dispatch(vm, form, ev)) return;
        if (h->navigated || !sh_connected(d, form)) return;
    }
    uint32_t owner = si_form_list(vm, form, submitter);
    if (!owner || h->navigated || !sh_connected(d, form)) return;
    int enc = si_form_enc(vm, form);
    vector<char> action, method, enctype, target, body, abs;
    char ctype[200];
    /* an action resolved against the document's base; none, or an empty one, is the document's own URL */
    if (!si_form_attr(d, form, submitter, "formaction", "action", &action) || !len(action)) sh_page_url_v(vm, &action);
    /* the action encoding-parsed, in the document's encoding (measured: form.action) */
    if (!script_url_resolve(vm, data(action), len(action), &abs)) return;
    push(abs, 0);
    resize(abs, si_unfrag(data(abs)));
    push(abs, 0);
    int post = si_form_attr(d, form, submitter, "formmethod", "method", &method) && si_eq(&method, "post");
    si_target(vm, form, submitter, &target);
    ctype[0] = 0;
    if (post) {
        if (si_form_attr(d, form, submitter, "formenctype", "enctype", &enctype) && si_eq(&enctype, "multipart/form-data")) {
            static const char boundary[] = "----AmbitiousFormBoundary0123456789";
            si_multipart(h, owner, enc, boundary, &body);
            snprintf(ctype, sizeof ctype, "multipart/form-data; boundary=%s", boundary);
        } else if (len(enctype) && si_eq(&enctype, "text/plain")) {
            si_text_plain(h, owner, enc, &body);
            snprintf(ctype, sizeof ctype, "text/plain");
        } else {
            si_urlencoded(h, owner, enc, &body);
            snprintf(ctype, sizeof ctype, "application/x-www-form-urlencoded");
        }
        si_navigate(vm, SCRIPT_NAV_CAUSE_FORM, "POST", data(abs), len(abs) - 1, data(body), len(body), ctype, form, submitter, data(target), owner);
        return;
    }
    /* GET: the entry list as the URL's query, in place of its own */
    vector<char> q, url;
    si_urlencoded(h, owner, enc, &q);
    size_t cut = 0;
    while (abs[cut] && abs[cut] != '?' && abs[cut] != '#') cut++;
    append_range(url, data(abs), cut);
    push(url, '?');
    append_range(url, data(q), len(q));
    push(url, 0);
    si_navigate(vm, SCRIPT_NAV_CAUSE_FORM, "GET", data(url), cut, "", 0, "", form, submitter, data(target), owner);
}
/* implicit submission (HTML 4.10.21.2): the form's default button clicked, or the form
   submitted when it has one field that blocks implicit submission */
static void si_implicit(js_vm *vm, uint32_t field) {
    const dom_document *d = vm->host->d;
    uint32_t form = si_form_of(d, field);
    if (!form) return;
    uint32_t fields = 0;
    for (uint32_t c = sh_next_in(d, 1, 1); c; c = sh_next_in(d, c, 1)) {
        if (!sh_is_elem(d, c) || si_form_of(d, c) != form) continue;
        if (si_submit_button(d, c)) {
            if (!si_disabled(d, c)) sh_click_at(vm, c, 0);
            return;
        }
        if (si_editable(d, c) && si_is(d, c, "input")) fields++;
    }
    if (fields == 1) si_submit(vm, form, 0, 0);
}
/* a form's reset: its reset event, then each field's value back to its default, its dirty
   flag cleared, and an input's checkedness back to its checked attribute's (its group taken,
   its dirty checkedness flag cleared: src/html/forms.c) */
static void si_reset(js_vm *vm, uint32_t form) {
    struct js_host *h = vm->host;
    if (!sh_fire(vm, form, "reset", EV_BUBBLES | EV_CANCELABLE)) return;
    if (h->pt_armed) script_click_keep(vm);
    for (uint32_t c = sh_next_in(h->d, 1, 1); c; c = sh_next_in(h->d, c, 1)) {
        if (!sh_is_elem(h->d, c) || si_form_of(h->d, c) != form || (!si_is(h->d, c, "input") && !si_is(h->d, c, "textarea"))) continue;
        jv w = sh_wrap(vm, c);
        if (idl_field(vm, jv_idx(w), KEPT_value) != JV_HOLE) idl_set_field(vm, jv_idx(w), KEPT_value, JV_HOLE);
        if (idl_field(vm, jv_idx(w), KEPT_edited) != JV_HOLE) idl_set_field(vm, jv_idx(w), KEPT_edited, JV_HOLE);
        if (si_is(h->d, c, "input")) form_reset_checked(h->d, c);
    }
    script_custom_reset(vm, form);
}

void script_click_default(js_vm *vm, uint32_t x) {
    struct js_host *h = vm->host;
    const dom_document *d = h->d;
    if (h->navigated) return;
    /* the nearest link at or above the click, unless a button or field took it first */
    for (uint32_t y = x; y && y != 1; y = d->node[y].parent) {
        if (si_is(d, y, "button") || si_is(d, y, "input")) {
            if (si_disabled(d, y)) return;
            uint32_t form = si_form_of(d, y);
            if (form && si_submit_button(d, y)) { si_submit(vm, form, y, 0); return; }
            vector<char> t;
            if (form && ((si_is(d, y, "button") && si_attr(d, y, "type", &t) && si_eq(&t, "reset")) || si_input_is(d, y, "reset"))) si_reset(vm, form);
            return;
        }
        if ((si_is(d, y, "a") || si_is(d, y, "area")) && sh_attr_z(d, y, "href")) {
            vector<char> href, target;
            si_attr(d, y, "href", &href);
            si_target(vm, y, 0, &target);
            vector<char> abs;
            if (!target[0] || strcmp(data(target), "_self") == 0) { script_navigate(vm, SCRIPT_NAV_CAUSE_LINK, data(href), len(href)); return; }
            if (!script_url_resolve(vm, data(href), len(href), &abs)) return;
            push(abs, 0);
            si_navigate(vm, SCRIPT_NAV_CAUSE_LINK, "GET", data(abs), len(abs) - 1, "", 0, "", 0, 0, data(target), 0);
            return;
        }
    }
}

/* ---- hashchange ---- */

/* a navigation to a fragment of the page: location's hash at once, popstate at once (its
   state the history entry's), hashchange in a task unless the fragment is the one there was */
static void si_hash_task(js_vm *vm, const char *old, const char *now) {
    sh_location_set(vm, now);
    uint32_t a = js_obj_new(vm, JK_PLAIN, vm->object_proto);
    js_define(vm, a, si_atom(vm, "old"), sh_cstr(vm, old), 0);
    js_define(vm, a, si_atom(vm, "now"), sh_cstr(vm, now), 0);
    sh_dispatch(vm, JS_WINDOW, si_event(vm, "popstate", EV_TRUSTED, IDL_PopStateEvent, 0));
    /* the URLs' object the task's own argument, which keeps it until the task runs */
    if (strcmp(old, now) != 0) sh_task_obj(vm, 0, SH_TASK_HASH, a);
}
void script_input_task(js_vm *vm, uint32_t kind, uint32_t arg) {
    struct js_host *h = vm->host;
    if (kind == SH_TASK_NAV) {
        /* a form's planned navigation, unless another took its place */
        if (h->navigated || h->nav_planned != arg) return;
        dom_node_h fh = h->rt->navigation[arg].form;
        const dom_document *d = h->d;
        uint32_t form = fh.index && fh.index < d->node_len && d->node[fh.index].live && d->node[fh.index].gen == fh.gen ? fh.index : 0;
        vector<char> m;
        if (form && si_attr(d, form, "method", &m) && si_eq(&m, "post")) si_form_list(vm, form, 0);
        if (h->navigated || h->nav_planned != arg) return;
        si_go(vm, arg);
        return;
    }
    if (kind != SH_TASK_HASH) return;
    jv old = js_get(vm, jv_obj(arg), si_atom(vm, "old")), now = js_get(vm, jv_obj(arg), si_atom(vm, "now"));
    script_hash_event(vm, old, now);
}
/* hashchange at the window, for the URLs before and after (a fragment's navigation, history's) */
void script_hash_event(js_vm *vm, jv old, jv now) {
    jv ev = si_event(vm, "hashchange", EV_TRUSTED, IDL_HashChangeEvent, 0);
    si_set(vm, ev, HashChangeEvent_oldURL, old);
    si_set(vm, ev, HashChangeEvent_newURL, now);
    sh_dispatch(vm, JS_WINDOW, ev);
}
/* popstate at the window, a history entry's state */
void script_state_event(js_vm *vm, jv state) {
    jv ev = si_event(vm, "popstate", EV_TRUSTED, IDL_PopStateEvent, 0);
    si_set(vm, ev, PopStateEvent_state, state);
    sh_dispatch(vm, JS_WINDOW, ev);
}

/* ---- keys (UI Events' KeyboardEvent, a US keyboard) ---- */

/* a key by its name or character: its key, code and keyCode, the character it makes (0
   for none), and the modifier it is (0 for none) */
typedef struct si_key { char key[24], code[24]; uint32_t keycode, ch, mod; } si_key;
static int si_key_of(const char *name, size_t n, si_key *k) {
    memset(k, 0, sizeof *k);
    static const struct { const char *name, *code; uint32_t keycode, ch, mod; } named[] = {
        { "Enter", "Enter", 13, 13, 0 }, { "Tab", "Tab", 9, 0, 0 }, { "Backspace", "Backspace", 8, 0, 0 }, { "Escape", "Escape", 27, 0, 0 },
        { "Delete", "Delete", 46, 0, 0 }, { "ArrowLeft", "ArrowLeft", 37, 0, 0 }, { "ArrowUp", "ArrowUp", 38, 0, 0 },
        { "ArrowRight", "ArrowRight", 39, 0, 0 }, { "ArrowDown", "ArrowDown", 40, 0, 0 }, { "Home", "Home", 36, 0, 0 }, { "End", "End", 35, 0, 0 },
        { "PageUp", "PageUp", 33, 0, 0 }, { "PageDown", "PageDown", 34, 0, 0 }, { "Insert", "Insert", 45, 0, 0 },
        { "Shift", "ShiftLeft", 16, 0, SI_SHIFT }, { "Control", "ControlLeft", 17, 0, SI_CTRL }, { "Alt", "AltLeft", 18, 0, SI_ALT },
        { "Meta", "MetaLeft", 91, 0, SI_META }, { "Space", "Space", 32, 32, 0 } };
    for (size_t i = 0; i < sizeof named / sizeof named[0]; i++)
        if (n == strlen(named[i].name) && memcmp(name, named[i].name, n) == 0) {
            snprintf(k->key, sizeof k->key, "%s", strcmp(named[i].name, "Space") == 0 ? " " : named[i].name);
            snprintf(k->code, sizeof k->code, "%s", named[i].code);
            k->keycode = named[i].keycode;
            k->ch = named[i].ch;
            k->mod = named[i].mod;
            return 1;
        }
    if (n >= 2 && name[0] == 'F' && name[1] >= '1' && name[1] <= '9') {
        int f = atoi(name + 1);
        if (f >= 1 && f <= 12) {
            snprintf(k->key, sizeof k->key, "%.*s", (int)n, name);
            snprintf(k->code, sizeof k->code, "%.*s", (int)n, name);
            k->keycode = 111 + (uint32_t)f;
            return 1;
        }
    }
    if (n != 1) return 0;
    char c = name[0];
    k->key[0] = c;
    k->ch = (unsigned char)c;
    if (c >= 'a' && c <= 'z') { snprintf(k->code, sizeof k->code, "Key%c", c - 32); k->keycode = (uint32_t)(c - 32); return 1; }
    if (c >= 'A' && c <= 'Z') { snprintf(k->code, sizeof k->code, "Key%c", c); k->keycode = (uint32_t)c; return 1; }
    if (c >= '0' && c <= '9') { snprintf(k->code, sizeof k->code, "Digit%c", c); k->keycode = (uint32_t)c; return 1; }
    if (c == ' ') { snprintf(k->code, sizeof k->code, "Space"); k->keycode = 32; return 1; }
    /* the punctuation of a US keyboard: each character's key, the shifted ones' too */
    static const char plain[] = "-=[]\\;',./`", shifted[] = "_+{}|:\"<>?~";
    static const char *const codes[] = { "Minus", "Equal", "BracketLeft", "BracketRight", "Backslash", "Semicolon", "Quote", "Comma",
                                          "Period", "Slash", "Backquote" };
    static const uint32_t kcs[] = { 189, 187, 219, 221, 220, 186, 222, 188, 190, 191, 192 };
    for (int i = 0; i < 11; i++)
        if (c == plain[i] || c == shifted[i]) { snprintf(k->code, sizeof k->code, "%s", codes[i]); k->keycode = kcs[i]; return 1; }
    static const char digits_shifted[] = ")!@#$%^&*(";
    for (int i = 0; i < 10; i++)
        if (c == digits_shifted[i]) { snprintf(k->code, sizeof k->code, "Digit%d", i); k->keycode = (uint32_t)('0' + i); return 1; }
    snprintf(k->code, sizeof k->code, "Unidentified");
    return 1;
}
/* a keyboard event of a key at the focused element: 1 unless cancelled */
static int si_key_event(js_vm *vm, const char *type, const si_key *k, uint32_t mods) {
    uint32_t target = script_active(vm);
    if (!target) return 1;
    int press = strcmp(type, "keypress") == 0;
    jv ev = si_event(vm, type, EV_TRUSTED | EV_BUBBLES | EV_CANCELABLE | EV_COMPOSED, IDL_KeyboardEvent, 0);
    si_set(vm, ev, KeyboardEvent_key, sh_cstr(vm, k->key));
    si_set(vm, ev, KeyboardEvent_code, sh_cstr(vm, k->code));
    si_set(vm, ev, KeyboardEvent_keyCode, jv_num(press ? k->ch : k->keycode));
    if (press) si_set(vm, ev, KeyboardEvent_charCode, jv_num(k->ch));
    if (k->mod) si_set(vm, ev, KeyboardEvent_location, jv_num(1));
    si_modifiers(vm, ev, mods);
    return sh_dispatch(vm, target, ev);
}
/* an input event (beforeinput: cancelable, before the change) at a field */
static int si_input_event(js_vm *vm, uint32_t x, const char *type, const char *data_p, size_t dn, int has_data, const char *kind) {
    int before = strcmp(type, "beforeinput") == 0;
    jv ev = si_event(vm, type, EV_TRUSTED | EV_BUBBLES | EV_COMPOSED | (before ? EV_CANCELABLE : 0), IDL_InputEvent, 0);
    if (has_data) si_set(vm, ev, InputEvent_data, sh_str(vm, data_p, dn));
    si_set(vm, ev, InputEvent_inputType, sh_cstr(vm, kind));
    return sh_dispatch(vm, x, ev);
}
/* text put in at a field's end, as typing does: beforeinput, the value, input. What the
   field takes, as Chromium's editing has it: a number field's characters of a number alone
   (0-9 . e E + -), and no more than its maxlength allows (a text field's, a textarea's, in
   UTF-16 code units); a text it takes none of fires no input. The value is the field's own
   text (a number field's may be no number: its badInput), the user's edit its last change */
static void si_insert(js_vm *vm, uint32_t x, const char *t, size_t n, const char *kind) {
    if (!si_input_event(vm, x, "beforeinput", t, n, strcmp(kind, "insertLineBreak") != 0, kind)) return;
    const dom_document *d = vm->host->d;
    vector<char> v;
    if (!script_field_raw(vm, x, &v)) si_value(vm, x, &v);
    int area = si_is(d, x, "textarea"), ty = area ? -1 : form_input_type(d, x);
    for (size_t i = 0; i < n && ty == FORM_NUMBER; i++)
        if (!((t[i] >= '0' && t[i] <= '9') || t[i] == '.' || t[i] == 'e' || t[i] == 'E' || t[i] == '+' || t[i] == '-')) return;
    vector<char> lim;
    if ((area || form_texty(ty)) && si_attr(d, x, "maxlength", &lim)) {
        long mx = -1;
        size_t q = 0;
        while (q < len(lim) && sh_ws(lim[q])) q++;
        if (q < len(lim) && lim[q] == '+') q++;
        if (q < len(lim) && lim[q] >= '0' && lim[q] <= '9') { mx = 0; while (q < len(lim) && lim[q] >= '0' && lim[q] <= '9' && mx < 1000000000) mx = mx * 10 + (lim[q++] - '0'); }
        if (mx >= 0 && (long)(si_units(data(v), len(v)) + si_units(t, n)) > mx) return;
    }
    append_range(v, t, n);
    si_value_set(vm, x, data(v), len(v));
    si_edited(vm, x);
    si_input_event(vm, x, "input", t, n, strcmp(kind, "insertLineBreak") != 0, kind);
}
/* a key pressed and released, its default action between */
static void si_press(js_vm *vm, const si_key *k, uint32_t mods) {
    struct js_host *h = vm->host;
    const dom_document *d = h->d;
    if (h->navigated) return;
    int go = si_key_event(vm, "keydown", k, mods);
    uint32_t at = script_active(vm);
    /* Enter at a link follows it on the key's going down, its keypress not sent (as
       Chromium's anchor does) */
    int link = at && (si_is(d, at, "a") || si_is(d, at, "area")) && sh_attr_z(d, at, "href");
    if (go && strcmp(k->key, "Tab") == 0) si_tab(vm, (mods & SI_SHIFT) != 0);
    else if (go && k->ch == 13 && link) sh_click_at(vm, at, EV_TRUSTED);
    else if (go && strcmp(k->key, "Backspace") == 0 && at && si_editable(d, at)) {
        vector<char> v;
        if (!script_field_raw(vm, at, &v)) si_value(vm, at, &v);
        if (len(v) && si_input_event(vm, at, "beforeinput", "", 0, 0, "deleteContentBackward")) {
            /* the last character, whole: its UTF-8 bytes */
            size_t e = len(v) - 1;
            while (e > 0 && ((unsigned char)v[e] & 0xC0) == 0x80) e--;
            si_value_set(vm, at, data(v), e);
            si_edited(vm, at);
            si_input_event(vm, at, "input", "", 0, 0, "deleteContentBackward");
        }
    } else if (go && k->ch && !(mods & (SI_CTRL | SI_ALT | SI_META))) {
        int press = si_key_event(vm, "keypress", k, mods);
        at = script_active(vm);
        if (press && at) {
            if (k->ch == 13) {
                if (si_is(d, at, "textarea") && si_editable(d, at)) si_insert(vm, at, "\n", 1, "insertLineBreak");
                else if (si_editable(d, at)) si_implicit(vm, at);
                else if (si_is(d, at, "button") || si_input_is(d, at, "submit") || si_input_is(d, at, "reset") || si_input_is(d, at, "button") ||
                         si_input_is(d, at, "image"))
                    sh_click_at(vm, at, EV_TRUSTED);
            } else if (si_editable(d, at)) {
                char t[8];
                size_t tn = 0;
                uint32_t c = k->ch;
                if (c < 0x80) t[tn++] = (char)c;
                else { t[tn++] = (char)(0xC0 | (c >> 6)); t[tn++] = (char)(0x80 | (c & 0x3F)); }
                si_insert(vm, at, t, tn, "insertText");
            }
        }
    }
    int space = k->ch == 32 && at && !si_editable(d, at) &&
                (si_is(d, at, "button") || si_input_is(d, at, "checkbox") || si_input_is(d, at, "radio") || si_input_is(d, at, "submit") ||
                 si_input_is(d, at, "reset") || si_input_is(d, at, "button"));
    if (h->navigated) return;
    int up = si_key_event(vm, "keyup", k, mods);
    if (up && space) sh_click_at(vm, at, EV_TRUSTED);
}
/* a key by its name, its modifiers held around it (Shift+A, Control+a): 0 when unknown */
static int si_key_named(js_vm *vm, const char *name, size_t n) {
    uint32_t mods = 0;
    si_key held[4];
    uint32_t nh = 0;
    size_t i = 0;
    for (;;) {
        size_t e = i;
        while (e < n && name[e] != '+') e++;
        if (e >= n || e == i) break;
        si_key m;
        if (!si_key_of(name + i, e - i, &m) || !m.mod || nh >= 4) break;
        mods |= m.mod;
        si_key_event(vm, "keydown", &m, mods);
        held[nh++] = m;
        i = e + 1;
    }
    si_key k;
    if (!si_key_of(name + i, n - i, &k)) return 0;
    if ((mods & SI_SHIFT) && k.key[0] >= 'a' && k.key[0] <= 'z' && !k.key[1]) { k.key[0] = (char)(k.key[0] - 32); k.ch = (unsigned char)k.key[0]; }
    si_press(vm, &k, mods);
    while (nh > 0) {
        nh--;
        mods &= ~held[nh].mod;
        si_key_event(vm, "keyup", &held[nh], mods);
    }
    return 1;
}

/* ---- a user's clicks ---- */

static uint32_t si_lazy_hit(js_vm *vm, uint32_t x);

/* a click (and a double click's second) where the element's box is: the pointer moved
   there, pressed and released, the click dispatched at the element under it */
/* whether an event of a type has a listener anywhere: added, or an on* handler */
static int si_heard(js_vm *vm, const char *type) {
    uint32_t t = si_atom(vm, type);
    for (size_t i = 0; i < len(vm->listeners); i++) {
        js_listener l = vm->listeners[i];
        if ((l.live || l.attr) && l.type == t) return 1;
    }
    char on[40];
    snprintf(on, sizeof on, "on%s", type);
    jv w = js_get(vm, jv_obj(vm->global), si_atom(vm, on));
    jv dv = js_get(vm, sh_wrap(vm, 1), si_atom(vm, on));
    vm->throwing = 0;
    return js_is_callable(vm, w) || js_is_callable(vm, dv);
}
/* a click at x that needs no layout: the view not up to date (when it is, its point costs
   nothing), x with no element inside it the point could be on, nothing hidden by its
   attribute, and no listener of the pointer's moves between elements. Its events then go
   to x, and their point is found only when a listener reads it */
static int si_click_lazy(js_vm *vm, uint32_t x) {
    struct js_host *h = vm->host;
    const dom_document *d = h->d;
    if (script_view_fresh(h) || si_input_is(d, x, "hidden")) return 0;
    for (uint32_t c = d->node[x].first_child; c; c = d->node[c].next_sibling) if (d->node[c].kind == DOM_NODE_KIND_ELEMENT) return 0;
    for (uint32_t y = x; y && y != 1; y = d->node[y].parent) if (sh_attr_z(d, y, "hidden")) return 0;
    static const char *const moves[] = { "pointerover", "pointerenter", "pointerout", "pointerleave", "pointermove",
                                         "mouseover", "mouseenter", "mouseout", "mouseleave", "mousemove" };
    for (size_t i = 0; i < sizeof moves / sizeof moves[0]; i++) if (si_heard(vm, moves[i])) return 0;
    return 1;
}
static int si_click(js_vm *vm, uint32_t x, int count) {
    struct js_host *h = vm->host;
    if (si_click_lazy(vm, x)) {
        /* the pointer at x, its moves heard by no one; the click's point left to be found,
           the document copied before its first change */
        h->pt_lazy = x;
        h->pt_click++;
        h->pt_rev = dom_revision(h->d);
        h->pt_found = 0;
        h->pt_armed = 1;
        h->pt_copied = 0;
        h->mouse_in = 1;
        h->hover = x;
        uint32_t at = x;
        for (int k = 1; k <= count && !h->navigated; k++) {
            /* x while the page is as the click began; else what the layout puts under the
               point now (a listener moved x): a press's target, a release's, and the click at
               their nearest common ancestor, as Chromium's */
            uint32_t t = k == 1 ? x : si_lazy_hit(vm, x);
            int pd = si_mouse(vm, t, "pointerdown", 0, 0, 0, 1, 0, 0);
            int md = pd && si_mouse(vm, t, "mousedown", 0, 0, 0, 1, k, 0);
            if (md) si_press_focus(vm, t);
            uint32_t u = si_lazy_hit(vm, x);
            if (u != t) si_boundary(vm, 0, 0, u);
            si_mouse(vm, u, "pointerup", 0, 0, 0, 0, 0, 0);
            si_mouse(vm, u, "mouseup", 0, 0, 0, 0, k, 0);
            at = si_common(h->d, t, u);
            if (!at) continue;
            jv ev = si_event(vm, "click", EV_TRUSTED | EV_BUBBLES | EV_CANCELABLE | EV_COMPOSED, IDL_PointerEvent, k);
            si_mouse_fields(vm, ev, at, 0, 0, 0, 0, 0, 1);
            h->click_ev = ev;
            sh_click_at(vm, at, EV_TRUSTED);
            h->click_ev = JV_UNDEF;
        }
        if (count == 2 && !h->navigated && at) si_mouse(vm, at, "dblclick", 0, 0, 0, 0, 2, 0);
        h->pt_lazy = 0;
        return 1;
    }
    sh_view(vm);
    double r[4 * 64], b[4];
    uint32_t n = script_view_rects(h, x, r, 64);
    if (!n) return 0;
    if (n > 64) n = 64;
    b[0] = r[0]; b[1] = r[1]; b[2] = r[2]; b[3] = r[3];
    for (uint32_t i = 1; i < n; i++) {
        double x1 = b[0] + b[2], y1 = b[1] + b[3];
        if (r[4 * i] < b[0]) b[0] = r[4 * i];
        if (r[4 * i + 1] < b[1]) b[1] = r[4 * i + 1];
        if (r[4 * i] + r[4 * i + 2] > x1) x1 = r[4 * i] + r[4 * i + 2];
        if (r[4 * i + 1] + r[4 * i + 3] > y1) y1 = r[4 * i + 1] + r[4 * i + 3];
        b[2] = x1 - b[0];
        b[3] = y1 - b[1];
    }
    double cx = b[0] + b[2] / 2, cy = b[1] + b[3] / 2;
    if (!h->mouse_in) si_move(vm, 0, 0);
    si_move(vm, cx, cy);
    uint32_t at = 0;
    for (int k = 1; k <= count && !h->navigated; k++) {
        uint32_t t = si_hit(vm, cx, cy);
        uint64_t rev = dom_revision(h->d);
        int pd = si_mouse(vm, t, "pointerdown", cx, cy, 0, 1, 0, 0);
        int md = pd && si_mouse(vm, t, "mousedown", cx, cy, 0, 1, k, 0);
        if (md) si_press_focus(vm, t);
        /* the release where the layout puts the point now, when a press's listener changed
           the page (the boundary events first, the pointer now over another element); the
           click at the nearest common ancestor of the two */
        uint32_t u = dom_revision(h->d) == rev ? t : si_hit(vm, cx, cy);
        if (u != t) si_boundary(vm, cx, cy, u);
        si_mouse(vm, u, "pointerup", cx, cy, 0, 0, 0, 0);
        si_mouse(vm, u, "mouseup", cx, cy, 0, 0, k, 0);
        at = si_common(h->d, t, u);
        if (!at) continue;
        /* the click, a mouse event of its own, through the click's behaviour and default */
        jv ev = si_event(vm, "click", EV_TRUSTED | EV_BUBBLES | EV_CANCELABLE | EV_COMPOSED, IDL_PointerEvent, k);
        si_mouse_fields(vm, ev, at, cx, cy, 0, 0, 0, 1);
        h->click_ev = ev;
        sh_click_at(vm, at, EV_TRUSTED);
        h->click_ev = JV_UNDEF;
    }
    if (count == 2 && !h->navigated && at) si_mouse(vm, at, "dblclick", cx, cy, 0, 0, 2, 0);
    return 1;
}

int script_action(js_vm *vm, uint32_t kind, uint32_t x, const char *text, size_t n, double horizon) {
    struct js_host *h = vm->host;
    if (h->navigated) return 0;
    script_ready(vm);
    h->phase = SCRIPT_PHASE_EVENT;
    /* a press or a key activates the page (HTML 6.4.1's sticky activation); focus given alone does not */
    if (kind != SCRIPT_ACT_FOCUS) h->activated = 1;
    int ok = 1;
    if (kind == SCRIPT_ACT_CLICK || kind == SCRIPT_ACT_DBLCLICK) ok = sh_is_elem(h->d, x) && si_click(vm, x, kind == SCRIPT_ACT_DBLCLICK ? 2 : 1);
    else if (kind == SCRIPT_ACT_FOCUS) { ok = sh_is_elem(h->d, x); if (ok) script_focus(vm, x); }
    else if (kind == SCRIPT_ACT_TYPE) {
        ok = sh_is_elem(h->d, x) && si_click(vm, x, 1);
        /* each character a key: UTF-8's lead bytes begin each */
        for (size_t i = 0; ok && i < n && !h->navigated; i++) {
            if (((unsigned char)text[i] & 0xC0) == 0x80) continue;
            if ((unsigned char)text[i] >= 0x80) continue;
            si_key_named(vm, text + i, 1);
        }
    } else if (kind == SCRIPT_ACT_KEY) ok = si_key_named(vm, text, n);
    else ok = 0;
    script_timers_after(vm, horizon);
    return ok;
}

/* ---- FormData (XHR 5) ---- */


uint32_t script_formdata_pairs(js_vm *vm, uint32_t o) {
    struct js_host *h = vm->host;
    uint32_t out = js_array_new(vm, 0);
    for (size_t i = 0; i < len(h->fds); i++) {
        sh_fd e = h->fds[i];
        if (!e.live || e.owner != o) continue;
        js_array_push(vm, out, sh_str(vm, data(h->ntext) + e.noff, e.nlen));
        js_array_push(vm, out, sh_str(vm, data(h->ntext) + e.voff, e.vlen));
    }
    return out;
}

/* ---- a form's named properties (HTML 4.10.3: [LegacyOverrideBuiltIns]) ---- */

static int si_attr_is(const dom_document *d, uint32_t x, const char *name, const vector<char> *w) {
    uint32_t at = sh_attr_z(d, x, name);
    return at && d->attr[at].value.len == len(*w) && memcmp(text_ptr(d, d->attr[at].value), data(*w), len(*w)) == 0;
}
/* the listed element the form owns whose id or name is the property's name, else such an
   img; the first in tree order when several are */
jv script_form_named(js_vm *vm, uint32_t form, uint32_t atom, int *handled) {
    const dom_document *d = vm->host->d;
    uint32_t idx;
    if (js_key_is_sym(atom) || js_atom_index(vm, atom, &idx)) return JV_UNDEF;
    vector<char> name;
    js_str_to_utf8(vm, atom, &name);
    if (!len(name) || name[0] == 1) return JV_UNDEF;
    for (int pass = 0; pass < 2; pass++)
        for (uint32_t c = sh_next_in(d, 1, 1); c; c = sh_next_in(d, c, 1)) {
            if (!sh_is_elem(d, c)) continue;
            int listed = si_is(d, c, "button") || si_is(d, c, "fieldset") || (si_is(d, c, "input") && !si_input_is(d, c, "image")) ||
                         si_is(d, c, "object") || si_is(d, c, "output") || si_is(d, c, "select") || si_is(d, c, "textarea");
            if (pass == 0 ? !listed : !si_is(d, c, "img")) continue;
            if (!si_attr_is(d, c, "id", &name) && !si_attr_is(d, c, "name", &name)) continue;
            if (si_form_of(d, c) != form) continue;
            *handled = 1;
            return sh_wrap(vm, c);
        }
    return JV_UNDEF;
}

/* ---- the members (src/script/idl/input.pl) ---- */

/* what a form's members and a control's do with a FormData's entries: the name's, or all */
static jv si_fd_one(js_vm *vm, uint32_t m, uint32_t o, jv a0, jv a1) {
    struct js_host *h = vm->host;
    vector<char> n, v;
    if (!sh_utf8(vm, a0, &n)) return JV_HOLE;
    if (m == FormData_append || m == FormData_set) {
        if (!sh_utf8(vm, a1, &v)) return JV_HOLE;
        if (m == FormData_set) {
            /* the first of the name takes the value, the others go */
            int put = 0;
            for (size_t i = 0; i < len(h->fds); i++) {
                sh_fd e = h->fds[i];
                if (!e.live || e.owner != o || e.nlen != len(n) || memcmp(data(h->ntext) + e.noff, data(n), len(n)) != 0) continue;
                if (!put) {
                    h->fds[i].voff = (uint32_t)len(h->ntext);
                    h->fds[i].vlen = (uint32_t)len(v);
                    append_range(h->ntext, data(v), len(v));
                    put = 1;
                } else h->fds[i].live = 0;
            }
            if (put) return JV_UNDEF;
        }
        si_fd_add(h, o, data(n), len(n), data(v), len(v), 0);
        return JV_UNDEF;
    }
    uint32_t all = m == FormData_getAll ? js_array_new(vm, 0) : 0;
    for (size_t i = 0; i < len(h->fds); i++) {
        sh_fd e = h->fds[i];
        if (!e.live || e.owner != o || e.nlen != len(n) || memcmp(data(h->ntext) + e.noff, data(n), len(n)) != 0) continue;
        if (m == FormData_delete) { h->fds[i].live = 0; continue; }
        if (m == FormData_has) return JV_TRUE;
        jv s = sh_str(vm, data(h->ntext) + e.voff, e.vlen);
        if (m == FormData_get) return s;
        js_array_push(vm, all, s);
    }
    return m == FormData_getAll ? jv_obj(all) : m == FormData_has ? JV_FALSE : m == FormData_get ? JV_NULL : JV_UNDEF;
}
static jv si_fd_all(js_vm *vm, uint32_t m, uint32_t o, jv a0, jv a1) {
    struct js_host *h = vm->host;
    if (m == FormData_forEach && !js_is_callable(vm, a0)) return idl_throw(vm, "parameter 1 is not of type 'Function'.");
    uint32_t out = js_array_new(vm, 0);
    for (size_t i = 0; i < len(h->fds); i++) {
        sh_fd e = h->fds[i];
        if (!e.live || e.owner != o) continue;
        jv k = sh_str(vm, data(h->ntext) + e.noff, e.nlen);
        jv val = sh_str(vm, data(h->ntext) + e.voff, e.vlen);
        if (m == FormData_keys) { js_array_push(vm, out, k); continue; }
        if (m == FormData_values) { js_array_push(vm, out, val); continue; }
        if (m == FormData_forEach) {
            jv cargs[3] = { val, k, jv_obj(o) };
            js_call(vm, a0, a1, cargs, 3);
            if (vm->throwing) return JV_HOLE;
            continue;
        }
        uint32_t pair = js_array_new(vm, 0);
        js_array_push(vm, pair, k);
        js_array_push(vm, pair, val);
        js_array_push(vm, out, jv_obj(pair));
    }
<<<<<<< HEAD
    case SI_FD_APPEND: case SI_FD_SET: case SI_FD_GET: case SI_FD_GETALL: case SI_FD_HAS: case SI_FD_DELETE: {
        uint32_t o = si_this_fd(vm, thisv);
        if (!o) return JV_HOLE;
        if (!sh_utf8(vm, a0, &n)) return JV_HOLE;
        if (id == SI_FD_APPEND || id == SI_FD_SET || id == SI_FD_DELETE) h->pairs_rev++;
        if (id == SI_FD_APPEND || id == SI_FD_SET) {
            if (!sh_utf8(vm, a1, &v)) return JV_HOLE;
            if (id == SI_FD_SET) {
                /* the first of the name takes the value, the others go */
                int put = 0;
                for (size_t i = 0; i < len(h->fds); i++) {
                    sh_fd e = h->fds[i];
                    if (!e.live || e.owner != o || e.nlen != len(n) || memcmp(data(h->ntext) + e.noff, data(n), len(n)) != 0) continue;
                    if (!put) {
                        h->fds[i].voff = (uint32_t)len(h->ntext);
                        h->fds[i].vlen = (uint32_t)len(v);
                        append_range(h->ntext, data(v), len(v));
                        put = 1;
                    } else h->fds[i].live = 0;
                }
                if (put) return JV_UNDEF;
            }
            si_fd_add(h, o, data(n), len(n), data(v), len(v), 0);
            return JV_UNDEF;
        }
        uint32_t all = id == SI_FD_GETALL ? js_array_new(vm, 0) : 0;
        for (size_t i = 0; i < len(h->fds); i++) {
            sh_fd e = h->fds[i];
            if (!e.live || e.owner != o || e.nlen != len(n) || memcmp(data(h->ntext) + e.noff, data(n), len(n)) != 0) continue;
            if (id == SI_FD_DELETE) { h->fds[i].live = 0; continue; }
            if (id == SI_FD_HAS) return JV_TRUE;
            jv s = sh_str(vm, data(h->ntext) + e.voff, e.vlen);
            if (id == SI_FD_GET) return s;
            js_array_push(vm, all, s);
        }
        if (id == SI_FD_GETALL) return jv_obj(all);
        if (id == SI_FD_HAS) return JV_FALSE;
        if (id == SI_FD_GET) return JV_NULL;
        return JV_UNDEF;
    }
    case SI_SET_CUSTOM: {
        uint32_t x = sh_node(vm, thisv, 0);
        if (vm->throwing) return JV_HOLE;
        if (!x || !script_listed(d, x)) return js_throw_msg(vm, vm->type_error_proto, "Illegal invocation");
        if (!argc) {
            char msg[200];
            snprintf(msg, sizeof msg, "Failed to execute 'setCustomValidity' on '%s': 1 argument required, but only 0 present.", si_interface_name(d, x));
            return js_throw_msg(vm, vm->type_error_proto, msg);
        }
        uint32_t m = jv_is_str(a0) ? jv_idx(a0) : js_to_string(vm, a0);
        if (!m) return JV_HOLE;
        jv w = sh_wrap(vm, x);
        if (jv_is_obj(w)) js_define(vm, jv_idx(w), si_atom(vm, "\001custom"), jv_str(m), JS_SHAPE_HIDDEN);
        return JV_UNDEF;
    }
    case SI_SUBMIT: case SI_REQUEST_SUBMIT: case SI_RESET: case SI_CHECK_VALIDITY: case SI_REPORT_VALIDITY: {
        uint32_t form = sh_node(vm, thisv, 0);
        if (vm->throwing) return JV_HOLE;
        /* a control's own check (HTML 4.10.20.3): a candidate that suffers from something fires
           its invalid event; reported, the control focused when no listener cancelled it */
        if ((id == SI_CHECK_VALIDITY || id == SI_REPORT_VALIDITY) && form && script_listed(d, form))
            return script_control_validity(vm, form, id == SI_REPORT_VALIDITY);
        if (!form || !si_is(d, form, "form")) return js_throw_msg(vm, vm->type_error_proto, "Illegal invocation");
        if (id == SI_SUBMIT) { si_submit(vm, form, 0, 1); return JV_UNDEF; }
        if (id == SI_RESET) { si_reset(vm, form); return JV_UNDEF; }
        if (id == SI_CHECK_VALIDITY || id == SI_REPORT_VALIDITY) return jv_bool(si_form_valid(vm, form, id == SI_REPORT_VALIDITY));
        uint32_t submitter = 0;
        if (argc && !jv_is_nullish(a0)) {
            submitter = sh_node(vm, a0, 0);
            if (vm->throwing) return JV_HOLE;
            if (!submitter || !si_submit_button(d, submitter))
                return js_throw_msg(vm, vm->type_error_proto, "Failed to execute 'requestSubmit' on 'HTMLFormElement': The specified element is not a submit button.");
            if (si_form_of(d, submitter) != form)
                return sh_dom_error(vm, "NotFoundError", "Failed to execute 'requestSubmit' on 'HTMLFormElement': The specified element is not owned by this form element.");
        }
        si_submit(vm, form, submitter, 0);
        return JV_UNDEF;
    }
    default: break;
    }
    *handled = 0;
    return JV_UNDEF;
=======
    return m == FormData_forEach ? JV_UNDEF : js_iter_of(vm, jv_obj(out));
}
jv script_input_new(js_vm *vm, uint32_t m, uint32_t iface, uint32_t args, uint32_t argc, jv newt) {
    (void)m;
    (void)iface;
    (void)newt;
    jv a0 = js_arg(vm, args, argc, 0), a1 = js_arg(vm, args, argc, 1);
    if (a0 == JV_UNDEF) return jv_obj(si_fd_new(vm));
    if (!idl_is(vm, a0, IDL_HTMLFormElement)) return idl_throw(vm, "parameter 1 is not of type 'HTMLFormElement'.");
    uint32_t form = sh_node(vm, a0, 0), submitter = jv_is_nullish(a1) ? 0 : sh_node(vm, a1, 0);
    if (vm->throwing) return JV_HOLE;
    uint32_t o = si_form_list(vm, form, submitter);
    if (vm->throwing) return JV_HOLE;
    return o ? jv_obj(o) : idl_throw_dom(vm, "InvalidStateError", "The form is constructing entry list.");
>>>>>>> main
}

/* a ValidityState's flag, read live from its element (src/html/forms.c) */
static jv si_validity_flag(js_vm *vm, uint32_t m, uint32_t o) {
    const dom_document *d = vm->host->d;
    uint32_t x = vm->objs[o].a;
    if (x >= d->node_len || !d->node[x].live || d->node[x].gen != vm->objs[o].b) return JV_FALSE;
    static const uint32_t of[10] = { ValidityState_valueMissing, ValidityState_typeMismatch, ValidityState_patternMismatch, ValidityState_tooLong,
                                     ValidityState_tooShort, ValidityState_rangeUnderflow, ValidityState_rangeOverflow, ValidityState_stepMismatch,
                                     ValidityState_badInput, ValidityState_customError };
    static const uint32_t bits[10] = { FORM_V_MISSING, FORM_V_TYPE, FORM_V_PATTERN, FORM_V_LONG, FORM_V_SHORT, FORM_V_UNDER,
                                       FORM_V_OVER, FORM_V_STEP, FORM_V_BAD, FORM_V_CUSTOM };
    uint32_t f = si_flags(vm, x);
    for (int i = 0; i < 10; i++) if (of[i] == m) return jv_bool((f & bits[i]) != 0);
    return jv_bool(f == 0);
}
static jv si_coordinate(js_vm *vm, uint32_t m, uint32_t ev);
static jv si_which(js_vm *vm, uint32_t ev);
jv script_input_get(js_vm *vm, uint32_t m, uint32_t o) {
    const dom_document *d = vm->host->d;
    uint32_t x = idl_kind(vm->objs[o].c) == HK_NODE ? vm->objs[o].a : 0;
    switch (m) {
    case MouseEvent_clientX: case MouseEvent_clientY: case MouseEvent_screenX: case MouseEvent_screenY: case MouseEvent_offsetX: case MouseEvent_offsetY:
        return si_coordinate(vm, m, o);
    case MouseEvent_movementX: case MouseEvent_movementY: return jv_num(trunc(si_number(vm, o, SI_FIELD(m))));
    case UIEvent_which: return si_which(vm, o);
    case BeforeUnloadEvent_returnValue: return si_rv(vm, jv_obj(o));
    /* the document's encoding, by each of its names; its mode (DOM 4.5) */
    case Document_characterSet: return sh_cstr(vm, vm->host->charset > 0 ? html_enc_name(vm->host->charset - 1) : "UTF-8");
    case Document_compatMode: return sh_cstr(vm, d->node[1].mode == DOM_DOCUMENT_MODE_QUIRKS ? "BackCompat" : "CSS1Compat");
    case Validity_willValidate:
        return jv_bool(script_custom_face(vm->host, x) ? script_custom_will_validate(vm, x) : form_will_validate(d, x));
    case Validity_validationMessage: return script_validation_message(vm, x);
    case Validity_validity: {
        uint32_t v = idl_new(vm, IDL_ValidityState, HK_VALIDITY);
        vm->objs[v].a = x;
        vm->objs[v].b = d->node[x].gen;
        return jv_obj(v);
    }
    default: return si_validity_flag(vm, m, o);
    }
}
void script_input_set(js_vm *vm, uint32_t m, uint32_t o, jv v) {
    (void)m;
    uint32_t t = js_to_string(vm, v);
    if (t) si_set(vm, jv_obj(o), SI_FIELD(BeforeUnloadEvent_returnValue), jv_str(t));
}

/* a modifier key's state in an event, by its name */
static jv si_modifier(js_vm *vm, uint32_t o, jv a0) {
    vector<char> n;
    if (!sh_utf8(vm, a0, &n)) return JV_HOLE;
    static const char *const keys[] = { "Shift", "Control", "Alt", "Meta" };
    static const uint32_t fields[] = { EventModifier_shiftKey, EventModifier_ctrlKey, EventModifier_altKey, EventModifier_metaKey };
    for (int i = 0; i < 4; i++)
        if (len(n) == strlen(keys[i]) && memcmp(data(n), keys[i], len(n)) == 0) return jv_bool(idl_field(vm, o, fields[i]) == JV_TRUE);
    return JV_FALSE;
}
static jv si_request_submit(js_vm *vm, uint32_t form, jv a0) {
    const dom_document *d = vm->host->d;
    uint32_t submitter = 0;
    if (!jv_is_nullish(a0)) {
        if (!idl_is(vm, a0, IDL_HTMLElement)) return idl_throw(vm, "parameter 1 is not of type 'HTMLElement'.");
        submitter = sh_node(vm, a0, 0);
        if (vm->throwing) return JV_HOLE;
        if (!submitter || !si_submit_button(d, submitter)) return idl_throw(vm, "The specified element is not a submit button.");
        if (si_form_of(d, submitter) != form) return idl_throw_dom(vm, "NotFoundError", "The specified element is not owned by this form element.");
    }
    si_submit(vm, form, submitter, 0);
    return JV_UNDEF;
}
jv script_input_call(js_vm *vm, uint32_t m, uint32_t o, uint32_t args, uint32_t argc) {
    jv a0 = js_arg(vm, args, argc, 0), a1 = js_arg(vm, args, argc, 1);
    uint32_t x = idl_kind(vm->objs[o].c) == HK_NODE ? vm->objs[o].a : 0;
    switch (m) {
    case EventModifier_getModifierState: return si_modifier(vm, o, a0);
    case Document_hasFocus: return JV_TRUE;
    case FormData_append: case FormData_set: case FormData_get: case FormData_getAll: case FormData_has: case FormData_delete:
        return si_fd_one(vm, m, o, a0, a1);
    case FormData_entries: case FormData_keys: case FormData_values: case FormData_forEach: return si_fd_all(vm, m, o, a0, a1);
    /* a control's own check (HTML 4.10.20.3): a candidate that suffers from something fires its invalid event; reported,
       the control focused when no listener cancelled it */
    case Validity_checkValidity: case Validity_reportValidity: return script_control_validity(vm, x, m == Validity_reportValidity);
    case Validity_setCustomValidity: {
        uint32_t t = js_to_string(vm, a0);
        if (!t) return JV_HOLE;
        idl_set_field(vm, o, KEPT_custom, jv_str(t));
        return JV_UNDEF;
    }
    case HTMLFormElement_submit: si_submit(vm, x, 0, 1); return JV_UNDEF;
    case HTMLFormElement_reset: si_reset(vm, x); return JV_UNDEF;
    case HTMLFormElement_requestSubmit: return si_request_submit(vm, x, a0);
    default: return jv_bool(si_form_valid(vm, x, m == HTMLFormElement_reportValidity));
    }
}

jv script_control_validity(js_vm *vm, uint32_t x, int report) {
    const dom_document *d = vm->host->d;
    int will = script_custom_face(vm->host, x) ? script_custom_will_validate(vm, x) : form_will_validate(d, x);
    if (!will || !si_flags(vm, x)) return JV_TRUE;
    if (sh_fire(vm, x, "invalid", EV_CANCELABLE) && report && vm->host->d->node[x].live && si_focusable(vm, x)) script_focus(vm, x);
    return JV_FALSE;
}

<<<<<<< HEAD
/* ---- the globals ---- */

void script_input_setup(js_vm *vm) {
    struct js_host *h = vm->host;
    uint32_t ev = h->protos[HP_EVENT];
    uint32_t ui = js_obj_new(vm, JK_PLAIN, ev);
    uint32_t mouse = js_obj_new(vm, JK_PLAIN, ui);
    uint32_t pointer = js_obj_new(vm, JK_PLAIN, mouse);
    uint32_t key = js_obj_new(vm, JK_PLAIN, ui);
    uint32_t focus = js_obj_new(vm, JK_PLAIN, ui);
    uint32_t input = js_obj_new(vm, JK_PLAIN, ui);
    uint32_t submit = js_obj_new(vm, JK_PLAIN, ev);
    uint32_t formdata = js_obj_new(vm, JK_PLAIN, ev);
    uint32_t popstate = js_obj_new(vm, JK_PLAIN, ev), hashchange = js_obj_new(vm, JK_PLAIN, ev), unload = js_obj_new(vm, JK_PLAIN, ev);
    h->protos[HP_UIEVENT] = ui;
    h->protos[HP_MOUSEEVENT] = mouse;
    h->protos[HP_POINTEREVENT] = pointer;
    h->protos[HP_KEYBOARDEVENT] = key;
    h->protos[HP_FOCUSEVENT] = focus;
    h->protos[HP_INPUTEVENT] = input;
    h->protos[HP_SUBMITEVENT] = submit;
    h->protos[HP_FORMDATAEVENT] = formdata;
    h->protos[HP_POPSTATEEVENT] = popstate;
    h->protos[HP_HASHCHANGEEVENT] = hashchange;
    h->protos[HP_BEFOREUNLOADEVENT] = unload;
    sh_method(vm, mouse, "getModifierState", SI_MODIFIER, 1);
    sh_method(vm, key, "getModifierState", SI_MODIFIER, 1);
    static const char *const names[] = { "UIEvent", "MouseEvent", "PointerEvent", "KeyboardEvent", "FocusEvent", "InputEvent", "SubmitEvent",
                                         "FormDataEvent", "PopStateEvent", "HashChangeEvent" };
    uint32_t protos[] = { ui, mouse, pointer, key, focus, input, submit, formdata, popstate, hashchange };
    for (uint32_t i = 0; i < 10; i++) sh_interface(vm, names[i], SI_UIEVENT + i, protos[i]);
    sh_interface(vm, "BeforeUnloadEvent", SI_ILLEGAL, unload);
    uint32_t rva = si_atom(vm, "returnValue");
    js_define_accessor(vm, unload, rva, jv_obj(js_native_new(vm, SI_RV_GET, rva, 0)), jv_obj(js_native_new(vm, SI_RV_SET, rva, 1)), 0);
    /* the document's encoding, by each of its names */
    static const char *const cs[] = { "characterSet", "charset", "inputEncoding" };
    for (int i = 0; i < 3; i++) {
        uint32_t a = si_atom(vm, cs[i]);
        js_define_accessor(vm, h->protos[HP_DOCUMENT], a, jv_obj(js_native_new(vm, SI_CHARSET, a, 0)), JV_UNDEF, 0);
    }
    uint32_t cma = si_atom(vm, "compatMode");
    js_define_accessor(vm, h->protos[HP_DOCUMENT], cma, jv_obj(js_native_new(vm, SI_COMPAT_MODE, cma, 0)), JV_UNDEF, 0);
    uint32_t fd = js_obj_new(vm, JK_PLAIN, vm->object_proto);
    h->protos[HP_FORMDATA] = fd;
    static const char *const fm[] = { "append", "set", "get", "getAll", "has", "delete" };
    for (uint32_t i = 0; i < 6; i++) sh_method(vm, fd, fm[i], SI_FD_APPEND + i, i < 2 ? 2 : 1);
    script_pairs_setup(vm, HK_FORMDATA, fd);
    sh_interface(vm, "FormData", SI_FORMDATA, fd);
    uint32_t elem = h->protos[HP_ELEMENT];
    sh_method(vm, elem, "submit", SI_SUBMIT, 0);
    sh_method(vm, elem, "requestSubmit", SI_REQUEST_SUBMIT, 0);
    sh_method(vm, elem, "reset", SI_RESET, 0);
    sh_method(vm, elem, "checkValidity", SI_CHECK_VALIDITY, 0);
    sh_method(vm, elem, "reportValidity", SI_REPORT_VALIDITY, 0);
    sh_method(vm, elem, "setCustomValidity", SI_SET_CUSTOM, 1);
    /* ValidityState: its flags read live, each an accessor of its prototype, in Chromium's order */
    uint32_t vs = js_obj_new(vm, JK_PLAIN, vm->object_proto);
    h->protos[HP_VALIDITYSTATE] = vs;
    static const char *const vflags[11] = { "valueMissing", "typeMismatch", "patternMismatch", "tooLong", "tooShort", "rangeUnderflow",
                                            "rangeOverflow", "stepMismatch", "badInput", "customError", "valid" };
    for (uint32_t i = 0; i < 11; i++) {
        uint32_t a = si_atom(vm, vflags[i]);
        js_define_accessor(vm, vs, a, jv_obj(js_native_new(vm, SI_VS_FIRST + i, a, 0)), JV_UNDEF, 0);
    }
    js_define(vm, vs, JS_SYM_KEY | JSYM_TO_STRING_TAG, sh_cstr(vm, "ValidityState"), JS_SHAPE_HIDDEN);
    sh_interface(vm, "ValidityState", SI_ILLEGAL, vs);
    sh_method(vm, h->protos[HP_DOCUMENT], "hasFocus", SI_HAS_FOCUS, 0);
}

=======
>>>>>>> main
jv script_click_event(js_vm *vm, uint32_t trusted) {
    jv ev = si_event(vm, "click", (trusted ? EV_TRUSTED : 0) | EV_BUBBLES | EV_CANCELABLE | EV_COMPOSED, IDL_PointerEvent, 0);
    si_mouse_fields(vm, ev, 0, 0, 0, 0, 0, 0, 0);
    si_set(vm, ev, PointerEvent_pointerId, jv_num(-1));
    return ev;
}

jv script_click_copy(js_vm *vm, jv ev) {
    uint32_t f = vm->objs[jv_idx(ev)].a & (EV_TRUSTED | EV_LAZYPOINT);
    jv c = si_event(vm, "click", f | EV_BUBBLES | EV_CANCELABLE | EV_COMPOSED, IDL_PointerEvent, 0);
    static const uint32_t fields[] = { UIEvent_detail, SI_FIELD(MouseEvent_clientX), SI_FIELD(MouseEvent_clientY), SI_FIELD(MouseEvent_screenX),
                                       SI_FIELD(MouseEvent_screenY), SI_FIELD(MouseEvent_movementX), SI_FIELD(MouseEvent_movementY), MouseEvent_button, MouseEvent_buttons,
                                       MouseEvent_relatedTarget, EventModifier_ctrlKey, EventModifier_shiftKey, EventModifier_altKey,
                                       EventModifier_metaKey, PointerEvent_pointerId, PointerEvent_pointerType, PointerEvent_isPrimary,
                                       PointerEvent_width, PointerEvent_height, PointerEvent_pressure, KEPT_point };
    /* a lazy click's point stays to be found (its number and its element copied, KEPT_point); the copy's offsets are its
       own target's, found when read */
    for (size_t i = 0; i < sizeof fields / sizeof fields[0]; i++) {
        jv v = idl_field(vm, jv_idx(ev), fields[i]);
        if (v != JV_HOLE) si_set(vm, c, fields[i], v);
    }
    return c;
}

/* the document copied as the click began, before its first change since (the copy's
   buffers those of the click before, used again) */
void script_click_keep(js_vm *vm) {
    struct js_host *h = vm->host;
    h->pt_armed = 0;
    if (h->pt_found || dom_revision(h->d) != h->pt_rev) return;
    dom_copy(&h->pt_doc, h->d);
    h->pt_copied = 1;
}
/* the point of a user's click left to be found (x the element it is at, click its number):
   the centre of x's box as the layout had it when the click began -- the document's now
   while it has not changed since, else its copy's, the click's own while it is the last
   (an older click's, the document as it is now) */
static void si_click_point(js_vm *vm, uint32_t x, uint32_t click, double *px, double *py) {
    struct js_host *h = vm->host;
    int mine = click && click == h->pt_click;
    if (mine && h->pt_found) { *px = h->pt_cx; *py = h->pt_cy; return; }
    int then = mine && h->pt_copied && dom_revision(h->d) != h->pt_rev;
    double cx = 0, cy = 0, r[4 * 64];
    uint32_t n = 0;
    if (then) n = x && x < h->pt_doc.node_len && h->pt_doc.node[x].live ? script_view_rects_of(h, &h->pt_doc, x, r, 64) : 0;
    else {
        sh_view(vm);
        n = x && x < h->d->node_len && h->d->node[x].live ? script_view_rects(h, x, r, 64) : 0;
    }
    if (n > 64) n = 64;
    if (n) {
        double x0 = r[0], y0 = r[1], x1 = r[0] + r[2], y1 = r[1] + r[3];
        for (uint32_t i = 1; i < n; i++) {
            if (r[4 * i] < x0) x0 = r[4 * i];
            if (r[4 * i + 1] < y0) y0 = r[4 * i + 1];
            if (r[4 * i] + r[4 * i + 2] > x1) x1 = r[4 * i] + r[4 * i + 2];
            if (r[4 * i + 1] + r[4 * i + 3] > y1) y1 = r[4 * i + 1] + r[4 * i + 3];
        }
        cx = x0 + (x1 - x0) / 2;
        cy = y0 + (y1 - y0) / 2;
    }
    *px = cx;
    *py = cy;
    if (mine) { h->pt_found = 1; h->pt_armed = 0; h->pt_cx = cx; h->pt_cy = cy; }
}
/* a lazy click's target now: x while the document is as the click began, else the element
   the layout puts under the click's point */
static uint32_t si_lazy_hit(js_vm *vm, uint32_t x) {
    struct js_host *h = vm->host;
    if (dom_revision(h->d) == h->pt_rev) return x;
    double cx = 0, cy = 0;
    si_click_point(vm, x, h->pt_click, &cx, &cy);
    return si_hit(vm, cx, cy);
}
/* a mouse event's point, its click's when it was left to be found (the element and the click's number kept) */
static void si_find_point(js_vm *vm, uint32_t ev) {
    if (!(vm->objs[ev].a & EV_LAZYPOINT)) return;
    double u = si_number(vm, ev, KEPT_point), cx = 0, cy = 0;
    uint32_t click = (uint32_t)(u / 4294967296.0), x = (uint32_t)(u - (double)click * 4294967296.0);
    vm->objs[ev].a &= ~EV_LAZYPOINT;
    si_click_point(vm, x, click, &cx, &cy);
    si_point_fields(vm, jv_obj(ev), cx, cy);
}
/* a coordinate of a mouse event: whole pixels, but for a pointer event's that is no click (Pointer Events 4.2) */
static jv si_coordinate(js_vm *vm, uint32_t m, uint32_t ev) {
    si_find_point(vm, ev);
    int offset = m == MouseEvent_offsetX || m == MouseEvent_offsetY;
    if (offset && idl_field(vm, ev, SI_FIELD(m)) == JV_HOLE) si_offset_fields(vm, ev);
    double v = si_number(vm, ev, SI_FIELD(m));
    uint32_t t = vm->objs[ev].b;
    if (idl_iface_of(vm->objs[ev].c) == IDL_PointerEvent && t != si_atom(vm, "click") && t != si_atom(vm, "auxclick") && t != si_atom(vm, "contextmenu"))
        return jv_num(v);
    return jv_num(offset ? floor(v + 0.5) : floor(v));
}
/* UIEvent's which: a key's code, a mouse button's number from 1 (0 for a move of the pointer that holds none) */
static jv si_which(js_vm *vm, uint32_t ev) {
    uint32_t i = idl_iface_of(vm->objs[ev].c);
    if (i == IDL_KeyboardEvent) return jv_num(si_number(vm, ev, KeyboardEvent_keyCode));
    if (i < IDL_MouseEvent || i > IDL_IFACES[IDL_MouseEvent].last) return jv_num(0);
    double b = si_number(vm, ev, MouseEvent_button) + 1;
    if ((vm->objs[ev].a & EV_TRUSTED) && si_number(vm, ev, MouseEvent_buttons) == 0) {
        static const char *const moves[] = { "mousemove", "mouseover", "mouseout", "mouseenter", "mouseleave" };
        for (int k = 0; k < 5; k++) if (vm->objs[ev].b == si_atom(vm, moves[k])) b = 0;
    }
    return jv_num(b > 0 ? b : 0);
}

/* a FormData's entries as a request's body: multipart/form-data, and its content type */
void script_formdata_body(js_vm *vm, uint32_t owner, vector<char> *out, char *ctype, size_t cap) {
    static const char boundary[] = "----AmbitiousFormBoundary0123456789";
    si_multipart(vm->host, owner, -1, boundary, out);
    snprintf(ctype, cap, "multipart/form-data; boundary=%s", boundary);
}

/* the collector's roots of this unit (script.h's sh_fd, the user's state): the object of
   each FormData with a live entry (its entries are kept by its index), and the click event
   a user's click is dispatching */
void script_input_roots(js_vm *vm, vector<jv> *out) {
    struct js_host *h = vm->host;
    uint32_t last = 0;
    for (size_t i = 0; i < len(h->fds); i++) {
        sh_fd e = h->fds[i];
        if (!e.live || !e.owner || e.owner == last) continue;
        push(*out, jv_obj(e.owner));
        last = e.owner;
    }
    if (jv_is_obj(h->click_ev)) push(*out, h->click_ev);
}
