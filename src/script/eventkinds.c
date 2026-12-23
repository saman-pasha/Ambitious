/* src/script/eventkinds.c -- what the events' interfaces answer beyond their dictionaries' fields (src/script/idl/
   eventkinds.pl): the constructors that change what they were given (a pointer's angles, an input's kind), the values
   that follow from others (a wheel's old deltas, a mouse event's layer), document.createEvent() and the init methods of
   DOM 2 and 3, a touch's lists. The point of a mouse event is src/script/input.c's. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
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
#include "idl/events.h"
#include "idl/input.h"
#include "idl/frames.h"
#include "idl/window.h"
#include "idl/eventkinds.h"

int script_view_style(struct js_host *h, uint32_t x, const char *name, size_t n, vector<char> *out);
int script_view_border_box(struct js_host *h, uint32_t x, double *out);
void sh_view(js_vm *vm);

#define EK_PI 3.14159265358979323846

static double ek_number(js_vm *vm, uint32_t o, uint32_t field) {
    jv v = idl_field(vm, o, field);
    return v != JV_HOLE && jv_is_num(v) ? jv_dbl(v) : 0;
}
static int ek_given(js_vm *vm, uint32_t o, uint32_t field) { return idl_field(vm, o, field) != JV_HOLE; }

/* ---- a pointer's angles (Pointer Events 4.1.4, Chromium's numbers) ---- */

static double ek_radians(double degrees) { return degrees * (EK_PI / 180); }
/* a tilt as an angle between -90 and 90 */
static double ek_tilt(double t) {
    t = fmod(t, 180);
    return t > 90 ? t - 180 : t < -90 ? t + 180 : t;
}
static void ek_from_tilts(double tx, double ty, double *altitude, double *azimuth) {
    double x = ek_radians(tx), y = ek_radians(ty);
    int edge = tx == 90 || tx == -90 || ty == 90 || ty == -90;
    if (tx == 0) *azimuth = ty > 0 ? EK_PI / 2 : ty < 0 ? 3 * EK_PI / 2 : 0;
    else if (ty == 0) *azimuth = tx < 0 ? EK_PI : 0;
    else if (edge) *azimuth = 0;
    else {
        *azimuth = atan2(tan(y), tan(x));
        if (*azimuth < 0) *azimuth += 2 * EK_PI;
    }
    if (edge) *altitude = 0;
    else if (tx == 0) *altitude = EK_PI / 2 - fabs(y);
    else if (ty == 0) *altitude = EK_PI / 2 - fabs(x);
    else *altitude = atan(1 / sqrt(pow(tan(x), 2) + pow(tan(y), 2)));
}
static double ek_degrees(double r) { return round(r * 180 / EK_PI); }
static void ek_from_angles(double altitude, double azimuth, double *tx, double *ty) {
    double full = 2 * EK_PI, half = EK_PI / 2;
    if (azimuth < 0) azimuth = full - fmod(-azimuth, full);
    else if (azimuth > full) azimuth = fmod(azimuth, full);
    if (altitude < 0) altitude = half - fmod(-altitude, half);
    else if (altitude > half) altitude = fmod(altitude, half);
    if (altitude != 0) {
        *tx = ek_degrees(atan(cos(azimuth) / tan(altitude)));
        *ty = ek_degrees(atan(sin(azimuth) / tan(altitude)));
        return;
    }
    *tx = azimuth == half || azimuth == 3 * half ? 0 : azimuth < half || azimuth > 3 * half ? 90 : -90;
    *ty = azimuth == 0 || azimuth == EK_PI || azimuth == full ? 0 : azimuth < EK_PI ? 90 : -90;
}
/* a pointer event's constructor: the angles follow from the tilts, the tilts from the angles, when only the ones are given */
static jv ek_pointer(js_vm *vm, uint32_t iface, uint32_t args, uint32_t argc) {
    jv ev = script_event_new(vm, iface, args, argc);
    if (ev == JV_HOLE) return ev;
    uint32_t o = jv_idx(ev);
    int tilts = ek_given(vm, o, PointerEvent_tiltX) || ek_given(vm, o, PointerEvent_tiltY);
    int angles = ek_given(vm, o, PointerEvent_azimuthAngle) || ek_given(vm, o, IDL_KEPT(AREA_eventkinds, PointerEvent_altitudeAngle));
    if (tilts && !angles) {
        double alt = 0, az = 0;
        ek_from_tilts(ek_tilt(ek_number(vm, o, PointerEvent_tiltX)), ek_tilt(ek_number(vm, o, PointerEvent_tiltY)), &alt, &az);
        idl_set_field(vm, o, PointerEvent_azimuthAngle, jv_num(az));
        idl_set_field(vm, o, IDL_KEPT(AREA_eventkinds, PointerEvent_altitudeAngle), jv_num(alt));
    } else if (angles && !tilts) {
        double tx = 0, ty = 0;
        int given = ek_given(vm, o, IDL_KEPT(AREA_eventkinds, PointerEvent_altitudeAngle));
        ek_from_angles(given ? ek_number(vm, o, IDL_KEPT(AREA_eventkinds, PointerEvent_altitudeAngle)) : EK_PI / 2,
                       ek_number(vm, o, PointerEvent_azimuthAngle), &tx, &ty);
        idl_set_field(vm, o, PointerEvent_tiltX, jv_num(tx));
        idl_set_field(vm, o, PointerEvent_tiltY, jv_num(ty));
    }
    return ev;
}

/* ---- constructors ---- */

/* an input event's kind: Chromium knows these names (Input Events 4.1.2), another is none */
static int ek_input_type(const char *s, size_t n) {
    static const char names[] =
        " insertText insertLineBreak insertParagraph insertOrderedList insertUnorderedList insertHorizontalRule insertFromPaste insertFromDrop"
        " insertFromYank insertTranspose insertReplacementText insertCompositionText insertLink deleteWordBackward deleteWordForward"
        " deleteSoftLineBackward deleteSoftLineForward deleteHardLineBackward deleteHardLineForward deleteContentBackward deleteContentForward"
        " deleteByCut deleteByDrag historyUndo historyRedo formatBold formatItalic formatUnderline formatStrikeThrough formatSuperscript"
        " formatSubscript formatJustifyCenter formatJustifyFull formatJustifyRight formatJustifyLeft formatIndent formatOutdent formatRemove"
        " formatSetBlockTextDirection ";
    for (const char *q = names; *q == ' ' && q[1]; q = strchr(q + 1, ' '))
        if ((size_t)(strchr(q + 1, ' ') - q - 1) == n && memcmp(q + 1, s, n) == 0) return 1;
    return 0;
}
static jv ek_input(js_vm *vm, uint32_t iface, uint32_t args, uint32_t argc) {
    jv ev = script_event_new(vm, iface, args, argc);
    if (ev == JV_HOLE) return ev;
    jv k = idl_field(vm, jv_idx(ev), InputEvent_inputType);
    if (k == JV_HOLE) return ev;
    vector<char> t;
    js_str_to_utf8(vm, jv_idx(k), &t);
    if (!ek_input_type(data(t), len(t))) idl_set_field(vm, jv_idx(ev), InputEvent_inputType, jv_str(A_EMPTY));
    return ev;
}
/* new Touch(init): its numbers kept as floats, its radii no less than 0 */
static jv ek_touch(js_vm *vm, uint32_t iface, jv init) {
    if (!idl_is_init(vm, iface, init)) return JV_HOLE;
    uint32_t o = idl_new(vm, iface, 0);
    if (!idl_init(vm, o, init)) return JV_HOLE;
    static const uint32_t fields[] = { Touch_radiusX, Touch_radiusY, Touch_screenX, Touch_screenY, Touch_clientX, Touch_clientY, Touch_pageX,
                                       Touch_pageY, Touch_rotationAngle, Touch_force };
    for (uint32_t i = 0; i < sizeof fields / sizeof fields[0]; i++) {
        double v = (double)(float)ek_number(vm, o, fields[i]);
        idl_set_field(vm, o, fields[i], jv_num(i < 2 && v < 0 ? 0 : v));
    }
    return jv_obj(o);
}
jv script_eventkinds_new(js_vm *vm, uint32_t m, uint32_t iface, uint32_t args, uint32_t argc, jv newt) {
    (void)newt;
    jv a0 = js_arg(vm, args, argc, 0), a1 = js_arg(vm, args, argc, 1);
    uint32_t t;
    switch (m) {
    case PointerEvent_new: return ek_pointer(vm, iface, args, argc);
    case InputEvent_new: return ek_input(vm, iface, args, argc);
    case Touch_new: return ek_touch(vm, iface, a0);
    case InputDeviceCapabilities_new: {
        uint32_t o = idl_new(vm, iface, 0);
        return idl_is_init(vm, iface, a0) && idl_init(vm, o, a0) ? jv_obj(o) : JV_HOLE;
    }
    /* its only argument the dictionary, its type its own */
    case ClipboardChangeEvent_new: return script_event_made(vm, iface, js_atom_ascii(vm, "clipboardchange"), 0, a0);
    /* the dictionary not looked at */
    case VirtualKeyboardGeometryChangeEvent_new: t = sh_to_string(vm, a0); return t ? script_event_made(vm, iface, js_atom(vm, t), 0, JV_UNDEF) : JV_HOLE;
    /* bubbles and is composed whatever the dictionary says */
    default: t = sh_to_string(vm, a0); return t ? script_event_made(vm, iface, js_atom(vm, t), EV_BUBBLES | EV_COMPOSED, a1) : JV_HOLE;
    }
}

/* ---- the attributes ---- */

/* a mouse's old names of its two targets (UI Events, legacy): it goes from the related one to its own, but as it leaves;
   none is anything but a node, or a pointer event's */
static jv ek_from_to(js_vm *vm, uint32_t m, uint32_t o) {
    if (idl_iface_of(vm->objs[o].c) == IDL_PointerEvent) return JV_NULL;
    int out = vm->objs[o].b == js_atom_ascii(vm, "mouseout") || vm->objs[o].b == js_atom_ascii(vm, "mouseleave");
    jv v = (m == MouseEvent_fromElement) == out ? script_event_target(vm, o) : idl_field(vm, o, MouseEvent_relatedTarget);
    return v != JV_HOLE && jv_is_obj(v) && idl_is(vm, v, IDL_Node) ? v : JV_NULL;
}
/* a computed length of x in px, 0 for a word (normal, auto) */
static double ek_px(js_vm *vm, uint32_t x, const char *prop) {
    vector<char> v;
    if (!script_view_style(vm->host, x, prop, strlen(prop), &v)) return 0;
    push(v, 0);
    return strtod(data(v), 0);
}
static int ek_style_is(js_vm *vm, uint32_t x, const char *prop, const char *begins) {
    vector<char> v;
    size_t n = strlen(begins);
    return script_view_style(vm->host, x, prop, strlen(prop), &v) && len(v) >= n && memcmp(data(v), begins, n) == 0;
}
/* whether node x is a block among its parent's children, in their flow: the lines beside it make blocks of their own */
static int ek_block(js_vm *vm, uint32_t x) {
    double r[4];
    return vm->host->d->node[x].kind == DOM_NODE_KIND_ELEMENT && script_view_border_box(vm->host, x, r) && !ek_style_is(vm, x, "display", "inline") &&
           ek_style_is(vm, x, "float", "none") && !ek_style_is(vm, x, "position", "absolute") && !ek_style_is(vm, x, "position", "fixed");
}
int script_inline_origin(js_vm *vm, uint32_t x, double *r) {
    struct js_host *h = vm->host;
    const dom_document *d = h->d;
    uint32_t c = x, p = d->node[x].parent, blocks = 0;
    while (p && !script_view_border_box(h, p, r)) { c = p; p = d->node[p].parent; }
    if (!p) return 0;
    for (uint32_t y = d->node[p].first_child; y && !blocks; y = d->node[y].next_sibling) blocks = (uint32_t)ek_block(vm, y);
    if (blocks) {
        /* its lines are of a block without an element: from the content's left, and the top of the first of the lines
           between the blocks on its two sides */
        vector<uint8_t> in;
        resize(in, (size_t)d->node_len, (uint8_t)0);
        for (uint32_t y = c; y && !ek_block(vm, y); y = d->node[y].prev_sibling) in[y] = 1;
        for (uint32_t y = d->node[c].next_sibling; y && !ek_block(vm, y); y = d->node[y].next_sibling) in[y] = 1;
        double top = 0, line = ek_px(vm, p, "line-height");
        int any = 0;
        for (size_t f = 0; f < len(h->vfrags); f++) {
            uint32_t y = h->vfrags[f].node;
            while (y && y < d->node_len && d->node[y].parent != p) y = d->node[y].parent;
            if (!y || y >= d->node_len || !in[y]) continue;
            double t = h->vfrags[f].y - (line > 0 ? (line - h->vfrags[f].h) / 2 : 0);
            if (!any || t < top) top = t;
            any = 1;
        }
        r[0] += ek_px(vm, p, "border-left-width") + ek_px(vm, p, "padding-left");
        if (any) r[1] = top;
    }
    r[0] += ek_px(vm, x, "border-left-width");
    r[1] += ek_px(vm, x, "border-top-width");
    return 1;
}
/* whether an element is painted in a layer of its own: positioned, see-through, transformed */
static int ek_layered(js_vm *vm, uint32_t x) {
    static const char *const names[] = { "position", "opacity", "transform" }, *const plain[] = { "static", "1", "none" };
    for (int i = 0; i < 3; i++) {
        vector<char> v;
        if (!script_view_style(vm->host, x, names[i], strlen(names[i]), &v) || !len(v)) continue;
        if (len(v) != strlen(plain[i]) || memcmp(data(v), plain[i], len(v)) != 0) return 1;
    }
    return 0;
}
/* a mouse event's point in the nearest layer at or above its target, else in the page */
static jv ek_layer(js_vm *vm, uint32_t m, uint32_t o) {
    jv at = script_input_get(vm, m == MouseEvent_layerX ? MouseEvent_clientX : MouseEvent_clientY, o), t = script_event_target(vm, o);
    double v = floor(jv_dbl(at)), r[4];
    uint32_t x = jv_is_obj(t) && idl_is(vm, t, IDL_Node) ? sh_node(vm, t, 0) : 0;
    vm->throwing = 0;
    const dom_document *d = vm->host->d;
    if (x && sh_connected(d, x)) {
        sh_view(vm);
        for (uint32_t y = x; y && y != 1; y = d->node[y].parent) {
            if (d->node[y].kind != DOM_NODE_KIND_ELEMENT || !ek_layered(vm, y)) continue;
            if (script_view_border_box(vm->host, y, r)) v = trunc(v - r[m == MouseEvent_layerX ? 0 : 1]);
            break;
        }
    }
    return jv_num(v > 2147483647.0 ? 2147483647.0 : v < -2147483648.0 ? -2147483648.0 : v);
}
/* a wheel's turn and its deltas of old: what the dictionary did not give follows from the other */
static jv ek_wheel(js_vm *vm, uint32_t m, uint32_t o) {
    uint32_t dx = IDL_KEPT(AREA_eventkinds, WheelEvent_deltaX), dy = IDL_KEPT(AREA_eventkinds, WheelEvent_deltaY);
    uint32_t wx = IDL_KEPT(AREA_eventkinds, WheelEvent_wheelDeltaX), wy = IDL_KEPT(AREA_eventkinds, WheelEvent_wheelDeltaY);
    if (m == WheelEvent_wheelDelta) {
        double y = jv_dbl(ek_wheel(vm, WheelEvent_wheelDeltaY, o));
        return y != 0 ? jv_num(y) : ek_wheel(vm, WheelEvent_wheelDeltaX, o);
    }
    if (m == WheelEvent_deltaX || m == WheelEvent_deltaY) {
        double d = ek_number(vm, o, m == WheelEvent_deltaX ? dx : dy), w = ek_number(vm, o, m == WheelEvent_deltaX ? wx : wy);
        return jv_num(d != 0 || w == 0 ? d : -w);
    }
    double w = ek_number(vm, o, m == WheelEvent_wheelDeltaX ? wx : wy);
    return jv_num(w != 0 ? w : (double)js_to_int32(ek_number(vm, o, m == WheelEvent_wheelDeltaX ? dx : dy)));
}
/* a list the dictionary gave, a new array each time; its items */
static uint32_t ek_items(js_vm *vm, uint32_t o, uint32_t field) {
    jv l = idl_field(vm, o, field);
    uint32_t a = js_array_new(vm, 0), n = l == JV_HOLE ? 0 : vm->objs[jv_idx(l)].b;
    for (uint32_t i = 0; i < n; i++) js_array_push(vm, a, js_array_get(vm, jv_idx(l), i));
    return a;
}
jv script_eventkinds_get(js_vm *vm, uint32_t m, uint32_t o) {
    switch (m) {
    case MouseEvent_fromElement: case MouseEvent_toElement: return ek_from_to(vm, m, o);
    case MouseEvent_layerX: case MouseEvent_layerY: return ek_layer(vm, m, o);
    case WheelEvent_deltaX: case WheelEvent_deltaY: case WheelEvent_wheelDeltaX: case WheelEvent_wheelDeltaY: case WheelEvent_wheelDelta:
        return ek_wheel(vm, m, o);
    case PointerEvent_altitudeAngle: {
        jv v = idl_field(vm, o, IDL_KEPT(AREA_eventkinds, m));
        return v == JV_HOLE ? jv_num(EK_PI / 2) : v;
    }
    case TouchEvent_touches: return sh_fixed_list(vm, IDL_TouchList, ek_items(vm, o, TouchEvent_given_touches));
    case TouchEvent_targetTouches: return sh_fixed_list(vm, IDL_TouchList, ek_items(vm, o, TouchEvent_given_targetTouches));
    case TouchEvent_changedTouches: return sh_fixed_list(vm, IDL_TouchList, ek_items(vm, o, TouchEvent_given_changedTouches));
    case BeforeInstallPromptEvent_platforms: return idl_frozen(vm, ek_items(vm, o, BeforeInstallPromptEvent_given_platforms));
    case BeforeInstallPromptEvent_userChoice: return idl_throw_dom(vm, "InvalidStateError", "userChoice cannot be accessed on this event.");
    case BlobEvent_timecode: {
        jv v = idl_field(vm, o, IDL_KEPT(AREA_eventkinds, m));
        return v == JV_HOLE ? jv_num(0.0 / 0.0) : v;
    }
    default: return JV_UNDEF;
    }
}

/* ---- document.createEvent() ---- */

static jv ek_create(js_vm *vm, jv a0) {
    static const struct { const char *name; uint16_t iface; } kinds[] = {
        { "beforeunloadevent", IDL_BeforeUnloadEvent }, { "compositionevent", IDL_CompositionEvent }, { "customevent", IDL_CustomEvent },
        { "devicemotionevent", IDL_DeviceMotionEvent }, { "deviceorientationevent", IDL_DeviceOrientationEvent }, { "dragevent", IDL_DragEvent },
        { "event", IDL_Event }, { "events", IDL_Event }, { "htmlevents", IDL_Event }, { "svgevents", IDL_Event }, { "focusevent", IDL_FocusEvent },
        { "hashchangeevent", IDL_HashChangeEvent }, { "keyboardevent", IDL_KeyboardEvent }, { "keyboardevents", IDL_KeyboardEvent },
        { "messageevent", IDL_MessageEvent }, { "mouseevent", IDL_MouseEvent }, { "mouseevents", IDL_MouseEvent }, { "storageevent", IDL_StorageEvent },
        { "textevent", IDL_TextEvent }, { "transitionevent", IDL_TransitionEvent }, { "uievent", IDL_UIEvent }, { "uievents", IDL_UIEvent } };
    uint32_t s = sh_to_string(vm, a0);
    if (!s) return JV_HOLE;
    vector<char> t;
    js_str_to_utf8(vm, s, &t);
    for (size_t k = 0; k < sizeof kinds / sizeof kinds[0]; k++) {
        size_t i = 0;
        while (i < len(t) && kinds[k].name[i] && (t[i] >= 'A' && t[i] <= 'Z' ? t[i] + 32 : t[i]) == kinds[k].name[i]) i++;
        if (i == len(t) && !kinds[k].name[i]) return sh_event_of(vm, kinds[k].iface, A_EMPTY, EV_BLANK);
    }
    char m[300];
    snprintf(m, sizeof m, "The provided event type ('%.*s') is invalid.", (int)len(t) < 200 ? (int)len(t) : 200, data(t));
    return idl_throw_dom(vm, "NotSupportedError", m);
}

/* ---- the init methods (UI Events' and DOM's legacy ones) ---- */

/* an argument as a type: an object of an interface or null, else the words of a refusal; a string, one missing as with
   says; a long */
static int ek_object(js_vm *vm, jv v, uint32_t iface, int n, const char *name) {
    if (jv_is_nullish(v) || idl_is(vm, v, iface) || idl_foreign(vm, v)) return 1;
    char m[80];
    snprintf(m, sizeof m, "parameter %d is not of type '%s'.", n, name);
    idl_throw(vm, m);
    return 0;
}
static jv ek_or_null(jv v) { return jv_is_obj(v) ? v : JV_NULL; }
static jv ek_long(js_vm *vm, jv v) {
    double d = v == JV_UNDEF ? 0 : js_to_number(vm, v);
    return vm->throwing ? JV_HOLE : jv_num((double)js_to_int32(d));
}
/* the four modifiers of the arguments from k on, in the methods' order: Control, Alt, Shift, Meta */
static void ek_modifiers(js_vm *vm, uint32_t o, uint32_t args, uint32_t argc, uint32_t k) {
    static const uint32_t fields[] = { EventModifier_ctrlKey, EventModifier_altKey, EventModifier_shiftKey, EventModifier_metaKey };
    for (uint32_t i = 0; i < 4; i++) idl_set_field(vm, o, fields[i], jv_bool(js_truthy(vm, js_arg(vm, args, argc, k + i))));
}
static jv ek_init_ui(js_vm *vm, uint32_t m, uint32_t o, uint32_t args, uint32_t argc) {
    jv view = js_arg(vm, args, argc, 3), rel = js_arg(vm, args, argc, 14), n[8];
    int mouse = m == MouseEvent_initMouseEvent, key = m == KeyboardEvent_initKeyboardEvent, text = m == CompositionEvent_initCompositionEvent || m == TextEvent_initTextEvent;
    if (!ek_object(vm, view, IDL_Window, 4, "Window") || (mouse && !ek_object(vm, rel, IDL_EventTarget, 15, "EventTarget"))) return JV_HOLE;
    uint32_t s = 0;
    if (text) { s = sh_to_string(vm, js_arg(vm, args, argc, 4)); if (!s) return JV_HOLE; }
    /* detail, the point on the screen, the point in the window, the button; a key's place */
    for (uint32_t i = 0; i < 6; i++) {
        uint32_t k = i < 5 ? 4 + i : mouse ? 13 : 5;
        int taken = mouse || (key && i == 5) || (!text && !key && i == 0);
        n[i] = taken ? ek_long(vm, js_arg(vm, args, argc, k)) : jv_num(0);
        if (vm->throwing) return JV_HOLE;
    }
    if (!script_event_init(vm, o, args, argc)) return vm->throwing ? JV_HOLE : JV_UNDEF;
    idl_set_field(vm, o, UIEvent_view, ek_or_null(view));
    if (text) { idl_set_field(vm, o, m == TextEvent_initTextEvent ? TextEvent_data : CompositionEvent_data, jv_str(s)); return JV_UNDEF; }
    if (key) {
        idl_set_field(vm, o, KeyboardEvent_key, jv_str(A_EMPTY));
        idl_set_field(vm, o, KeyboardEvent_location, jv_num((double)(uint32_t)js_to_int32(jv_dbl(n[5]))));
        ek_modifiers(vm, o, args, argc, 6);
        return JV_UNDEF;
    }
    idl_set_field(vm, o, UIEvent_detail, n[0]);
    if (!mouse) return JV_UNDEF;
    static const uint32_t at[] = { MouseEvent_screenX, MouseEvent_screenY, MouseEvent_clientX, MouseEvent_clientY, MouseEvent_offsetX, MouseEvent_offsetY };
    vm->objs[o].a &= ~EV_LAZYPOINT;
    for (uint32_t i = 0; i < 6; i++) idl_set_field(vm, o, IDL_KEPT(AREA_input, at[i]), i < 4 ? n[1 + i] : JV_HOLE);
    idl_set_field(vm, o, IDL_KEPT(AREA_input, MouseEvent_button), jv_num((double)(int16_t)js_to_int32(jv_dbl(n[5]))));
    idl_set_field(vm, o, MouseEvent_relatedTarget, ek_or_null(rel));
    ek_modifiers(vm, o, args, argc, 9);
    return JV_UNDEF;
}
/* a string argument: one missing is null, the empty text, or the string "undefined"'s own */
static jv ek_string(js_vm *vm, jv v, jv none, int nullable) {
    if (v == JV_UNDEF) return none;
    if (nullable && v == JV_NULL) return JV_NULL;
    uint32_t s = sh_to_string(vm, v);
    return s ? jv_str(s) : JV_HOLE;
}
static jv ek_init_storage(js_vm *vm, uint32_t o, uint32_t args, uint32_t argc) {
    static const uint32_t fields[] = { StorageEvent_key, StorageEvent_oldValue, StorageEvent_newValue, StorageEvent_url };
    jv v[4], area = js_arg(vm, args, argc, 7);
    for (uint32_t i = 0; i < 4; i++) { v[i] = ek_string(vm, js_arg(vm, args, argc, 3 + i), i < 3 ? JV_NULL : jv_str(A_EMPTY), i < 3); if (vm->throwing) return JV_HOLE; }
    if (!ek_object(vm, area, IDL_Storage, 8, "Storage")) return JV_HOLE;
    if (!script_event_init(vm, o, args, argc)) return vm->throwing ? JV_HOLE : JV_UNDEF;
    for (uint32_t i = 0; i < 4; i++) idl_set_field(vm, o, fields[i], v[i]);
    idl_set_field(vm, o, StorageEvent_storageArea, ek_or_null(area));
    return JV_UNDEF;
}
static jv ek_init_message(js_vm *vm, uint32_t o, uint32_t args, uint32_t argc) {
    jv origin = ek_string(vm, js_arg(vm, args, argc, 4), jv_str(A_EMPTY), 0), id = JV_HOLE, source = js_arg(vm, args, argc, 6), ports = js_arg(vm, args, argc, 7);
    if (origin != JV_HOLE) id = ek_string(vm, js_arg(vm, args, argc, 5), jv_str(A_EMPTY), 0);
    if (id == JV_HOLE || !ek_object(vm, source, IDL_EventTarget, 7, "EventTarget")) return JV_HOLE;
    ports = ports == JV_UNDEF ? idl_frozen(vm, js_array_new(vm, 0)) : idl_sequence(vm, ports, "MessagePort");
    if (ports == JV_HOLE) return JV_HOLE;
    if (!script_event_init(vm, o, args, argc)) return vm->throwing ? JV_HOLE : JV_UNDEF;
    jv v = js_arg(vm, args, argc, 3);
    idl_set_field(vm, o, MessageEvent_data, v == JV_UNDEF ? JV_NULL : v);
    idl_set_field(vm, o, MessageEvent_origin, origin);
    idl_set_field(vm, o, MessageEvent_lastEventId, id);
    idl_set_field(vm, o, MessageEvent_source, ek_or_null(source));
    idl_set_field(vm, o, MessageEvent_ports, ports);
    return JV_UNDEF;
}

jv script_eventkinds_call(js_vm *vm, uint32_t m, uint32_t o, uint32_t args, uint32_t argc) {
    switch (m) {
    case Document_createEvent: return ek_create(vm, js_arg(vm, args, argc, 0));
    case StorageEvent_initStorageEvent: return ek_init_storage(vm, o, args, argc);
    case MessageEvent_initMessageEvent: return ek_init_message(vm, o, args, argc);
    case PointerEvent_getCoalescedEvents: return jv_obj(ek_items(vm, o, PointerEvent_given_coalescedEvents));
    case PointerEvent_getPredictedEvents: return jv_obj(ek_items(vm, o, PointerEvent_given_predictedEvents));
    case InputEvent_getTargetRanges: return jv_obj(ek_items(vm, o, InputEvent_given_targetRanges));
    case TextFormatUpdateEvent_getTextFormats: return jv_obj(ek_items(vm, o, TextFormatUpdateEvent_given_textFormats));
    case BeforeInstallPromptEvent_prompt: return idl_throw_dom(vm, "InvalidStateError", "The prompt() method cannot be called.");
    case PaymentRequestUpdateEvent_updateWith: return idl_throw_dom(vm, "InvalidStateError", "Cannot update details when the event is not trusted");
    /* no sensor's reading is ever asked for: the question stays open, as in a page Chromium has not asked for */
    case DeviceMotionEvent_static_requestPermission: case DeviceOrientationEvent_static_requestPermission: {
        uint32_t p = js_promise_new(vm);
        js_promise_settle(vm, p, 0, jv_str(js_str_ascii(vm, "prompt")));
        return jv_obj(p);
    }
    default: return ek_init_ui(vm, m, o, args, argc);
    }
}
