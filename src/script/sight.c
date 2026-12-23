/* src/script/sight.c -- what a script is told of the layout as it changes: ResizeObserver (Resize Observer 1), an
   element's boxes that changed their sizes, and IntersectionObserver (Intersection Observer 2), how much of an element
   is in sight.

   WHEN. A frame of a page here is a turn of its virtual clock's 16 ms, and one is asked for only when it may tell
   something: an element is observed anew, or the DOM changed since the last (script_sight_look, at each checkpoint while
   anything is observed). After the frame's requestAnimationFrame callbacks: the sizes first, each observer in the order
   they were made, then again for what lies deeper in the tree while a callback changes a size there; what changed no
   deeper waits for the next frame. Then what is in sight, whose observers are called in a task after it. Each look costs
   a layout, where the page changed; so one that changes without end is looked at less and less often: after every 16
   looks, half as often as before, down to four times a second.

   WHERE. The sight is the viewport's, which does not scroll, or a root element's, its margins put on; what clips an
   element on its way up to there (overflow, along its containing blocks) cuts it (src/script/view.c). A frame's own
   viewport is its documents' sight: what hides the frame in its parent is not asked.

   An observer with something observed is kept by the host with its callback; the element is known by its number and
   its generation, one the page destroyed is dropped. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <math.h>
#include <vector.pl>
#include <amb.pl>
#include "../js/js.h"
amb_interface(dom);
amb_interface(net);
amb_interface(script);
#include "../dom/dom.h"
#include "host.h"
#include "script.h"
#include "idl.h"
#include "idl/nodes.h"
#include "idl/sight.h"

int sh_utf8(js_vm *vm, jv v, vector<char> *out);
int script_view_clip(struct js_host *h, uint32_t x, uint32_t root, const double *margin, uint32_t percent, double *seen, double *bounds);
int script_view_bare(struct js_host *h, uint32_t x);
int script_view_border_box(struct js_host *h, uint32_t x, double *r);
int script_view_borders(struct js_host *h, uint32_t x, double *r);
int script_view_paddings(struct js_host *h, uint32_t x, double *r);
int script_view_vertical(struct js_host *h, uint32_t x);
int script_view_plain(struct js_host *h, uint32_t x);

static uint32_t sg_len(const js_vm *vm, uint32_t a) { return vm->objs[a].b; }

/* what of a resize is watched: the content box, the border box, the content box in the device's pixels */
enum { SG_CONTENT, SG_BORDER, SG_DEVICE };

/* ---- an observer's elements ---- */

static uint32_t sg_find(const struct js_host *h, uint32_t obs, uint32_t x) {
    for (size_t i = 0; i < len(h->sights); i++)
        if (h->sights[i].live && h->sights[i].obs == obs && h->sights[i].node == x && h->sights[i].gen == h->d->node[x].gen) return (uint32_t)i + 1;
    return 0;
}
static void sg_drop(struct js_host *h, uint32_t i) {
    h->sights[i].live = 0;
    h->sights[i].told = 0;
    h->nsights--;
    /* none left: the list begun again (but for a frame that goes through it) */
    if (!h->nsights && !h->sight_busy) clear(h->sights);
}
/* x observed by the observer obs, of its class and its number among the observers */
static void sg_add(js_vm *vm, uint32_t obs, uint32_t x, uint32_t resize, uint32_t box) {
    struct js_host *h = vm->host;
    sh_sight s;
    memset(&s, 0, sizeof s);
    s.obs = obs;
    s.serial = vm->objs[obs].a;
    s.node = x;
    s.gen = h->d->node[x].gen;
    s.run = vm->cur_run;
    s.resize = resize;
    s.box = box;
    s.live = 1;
    s.at = -1;
    s.w = s.h = -1;
    push(h->sights, s);
    h->nsights++;
    h->sight_new = 1;
}
/* the element of an observer's method's argument: 0 with the TypeError thrown */
static uint32_t sg_element(js_vm *vm, jv v) {
    uint32_t x = sh_node(vm, v, 0);
    if (vm->throwing) return 0;
    if (!x || !sh_is_elem(vm->host->d, x)) { idl_throw(vm, "parameter 1 is not of type 'Element'."); return 0; }
    return x;
}

/* ---- the frame ---- */

/* the frame that will look at the layout asked for, at the end of the frame that runs or of the next, when an observed
   element's size or place may have changed since the last look */
void script_sight_look(js_vm *vm) {
    struct js_host *h = vm->host;
    if (!h->nsights || h->sight_asked || (!h->sight_new && h->sight_rev == dom_revision(h->d))) return;
    h->sight_asked = 1;
    double at = h->in_frame ? vm->now : floor(vm->now) + 16;
    if (h->sight_looks >= 16) {
        double next = h->sight_at + (16 << (h->sight_looks < 64 ? h->sight_looks / 16 : 4));
        if (next > at) at = next;
    }
    sh_task(vm, at - vm->now, SH_TASK_SIGHT, 0);
}
/* the observer obs's callback, given its entries */
static void sg_call(js_vm *vm, uint32_t obs, uint32_t run, uint32_t entries) {
    jv args[2] = { jv_obj(entries), jv_obj(obs) };
    uint32_t saved = vm->cur_run;
    vm->cur_run = run;
    js_call(vm, idl_field(vm, obs, KEPT_sight_callback), jv_obj(obs), args, 2);
    if (vm->throwing == 1) {
        jv e = vm->exception;
        vm->throwing = 0;
        vm->exception = JV_UNDEF;
        js_report_error(vm, e, SCRIPT_PHASE_TIMER);
    }
    vm->cur_run = saved;
    sh_checkpoint(vm);
}
/* whether the i-th's element is still the one it was, else dropped */
static int sg_alive(struct js_host *h, uint32_t i) {
    sh_sight s = h->sights[i];
    if (!s.live) return 0;
    if (s.node < h->d->node_len && h->d->node[s.node].live && h->d->node[s.node].gen == s.gen) return 1;
    sg_drop(h, i);
    return 0;
}
/* a frozen array of one ResizeObserverSize */
static jv sg_sizes(js_vm *vm, double inline_size, double block_size) {
    uint32_t o = idl_new(vm, IDL_ResizeObserverSize, 0), a = js_array_new(vm, 0);
    idl_set_field(vm, o, ResizeObserverSize_inlineSize, jv_num(inline_size));
    idl_set_field(vm, o, ResizeObserverSize_blockSize, jv_num(block_size));
    js_array_push(vm, a, jv_obj(o));
    return idl_frozen(vm, a);
}
static jv sg_rect(js_vm *vm, const double *v) {
    static const uint32_t fs[] = { DOMRectReadOnly_x, DOMRectReadOnly_y, DOMRectReadOnly_width, DOMRectReadOnly_height };
    uint32_t r = idl_new(vm, IDL_DOMRectReadOnly, 0);
    for (size_t i = 0; i < 4; i++) idl_set_field(vm, r, fs[i], jv_num(v[i] == 0 ? 0 : v[i]));
    return jv_obj(r);
}

/* ---- the sizes ---- */

/* the element x's boxes: its content box (x, y from its padding box's corner, its width, its height), its border box's
   width and height, its content box's in whole pixels; all 0 for one with no box of its own */
static void sg_boxes(struct js_host *h, uint32_t x, double *v) {
    double r[4], b[4], p[4];
    memset(v, 0, 8 * sizeof v[0]);
    if (!sh_connected(h->d, x) || !script_view_border_box(h, x, r) || !script_view_borders(h, x, b) || !script_view_paddings(h, x, p)) return;
    double cw = r[2] - b[1] - b[3] - p[1] - p[3], ch = r[3] - b[0] - b[2] - p[0] - p[2], cx = r[0] + b[3] + p[3], cy = r[1] + b[0] + p[0];
    v[0] = p[3];
    v[1] = p[0];
    v[2] = cw > 0 ? cw : 0;
    v[3] = ch > 0 ? ch : 0;
    v[4] = r[2];
    v[5] = r[3];
    v[6] = floor(cx + v[2] + 0.5) - floor(cx + 0.5);
    v[7] = floor(cy + v[3] + 0.5) - floor(cy + 0.5);
}
static uint32_t sg_depth(const dom_document *d, uint32_t x) {
    uint32_t n = 0;
    for (uint32_t y = x; y && n <= d->node_len; y = dom_flat_parent(d, y)) n++;
    return n;
}
/* which two of an element's boxes' measures an observation of a box is of */
static int sg_which(uint32_t box) { return box == SG_BORDER ? 4 : box == SG_DEVICE ? 6 : 2; }
/* the entry of the i-th, told now: its element's boxes as they were last laid out, though a callback before this one changed
   the page; the size it was told last is then this one */
static uint32_t sg_size_entry(js_vm *vm, uint32_t i) {
    struct js_host *h = vm->host;
    uint32_t x = h->sights[i].node;
    double v[8];
    h->view_held = 1;
    sg_boxes(h, x, v);
    int vertical = script_view_vertical(h, x), told = sg_which(h->sights[i].box);
    h->view_held = 0;
    h->sights[i].w = v[told];
    h->sights[i].h = v[told + 1];
    uint32_t e = idl_new(vm, IDL_ResizeObserverEntry, 0);
    idl_set_field(vm, e, ResizeObserverEntry_target, sh_wrap(vm, x));
    idl_set_field(vm, e, ResizeObserverEntry_contentRect, sg_rect(vm, v));
    static const uint32_t fs[] = { ResizeObserverEntry_contentBoxSize, ResizeObserverEntry_borderBoxSize, ResizeObserverEntry_devicePixelContentBoxSize };
    for (int k = 0; k < 3; k++) {
        double w = v[2 + 2 * k], t = v[3 + 2 * k];
        jv s = vertical ? sg_sizes(vm, t, w) : sg_sizes(vm, w, t);
        idl_set_field(vm, e, fs[k], s);
    }
    return e;
}
static int sg_order(const void *a, const void *b) {
    uint64_t x = *(const uint64_t *)a, y = *(const uint64_t *)b;
    return x < y ? -1 : x > y;
}
/* the sizes that changed, told (Resize Observer 3.4 and HTML's update of the rendering): 1 when one changed that waits for
   the next frame, no deeper than what was told last */
static int sg_sizes_told(js_vm *vm) {
    struct js_host *h = vm->host;
    uint32_t least = 0;
    int any = 0;
    for (size_t i = 0; i < len(h->sights) && !any; i++) any = h->sights[i].live && h->sights[i].resize;
    if (!any) return 0;
    for (;;) {
        /* those that changed, deeper than the last told */
        uint32_t shallow = ~0u;
        int more = 0;
        vector<uint64_t> due;
        sh_view(vm);
        for (size_t i = 0; i < len(h->sights); i++) {
            h->sights[i].due = 0;
            if (!h->sights[i].resize || !sg_alive(h, (uint32_t)i)) continue;
            sh_sight s = h->sights[i];
            double v[8];
            sg_boxes(h, s.node, v);
            int k = sg_which(s.box);
            if (v[k] == s.w && v[k + 1] == s.h) continue;
            uint32_t depth = sg_depth(h->d, s.node);
            if (depth <= least) { more = 1; continue; }
            if (depth < shallow) shallow = depth;
            h->sights[i].due = 1;
            push(due, (uint64_t)s.serial << 32 | i);
        }
        if (shallow == ~0u) return more;
        /* each observer's, in the order the observers were made (a callback may drop one that is due, or add more) */
        if (len(due) > 1) qsort(data(due), len(due), sizeof(uint64_t), sg_order);
        for (size_t k = 0; k < len(due);) {
            uint32_t serial = (uint32_t)(due[k] >> 32), obs = 0, run = 0, es = js_array_new(vm, 0);
            for (; k < len(due) && (uint32_t)(due[k] >> 32) == serial; k++) {
                uint32_t i = (uint32_t)due[k];
                if (!h->sights[i].due || !h->sights[i].live) continue;
                h->sights[i].due = 0;
                if (!obs) { obs = h->sights[i].obs; run = h->sights[i].run; }
                js_array_push(vm, es, jv_obj(sg_size_entry(vm, i)));
            }
            if (!obs) continue;
            sg_call(vm, obs, run, es);
            if (vm->throwing) return 0;
        }
        least = shallow;
    }
}

/* ---- what is in sight ---- */

/* how much of the i-th's element its observer sees now: an entry when it passed one of the thresholds since the last look */
static void sg_seen(js_vm *vm, uint32_t i) {
    struct js_host *h = vm->host;
    sh_sight s = h->sights[i];
    double box[4], seen[4], bounds[4], margin[4];
    memset(box, 0, sizeof box);
    memset(seen, 0, sizeof seen);
    memset(bounds, 0, sizeof bounds);
    jv root = idl_field(vm, s.obs, IntersectionObserver_root), ms = idl_field(vm, s.obs, KEPT_sight_margins), ls = idl_field(vm, s.obs, KEPT_sight_levels);
    uint32_t rx = jv_is_obj(root) ? sh_node(vm, root, 0) : 0, percent = 0;
    for (uint32_t k = 0; k < 4; k++) {
        margin[k] = jv_dbl(js_array_get(vm, jv_idx(ms), 2 * k));
        if (js_array_get(vm, jv_idx(ms), 2 * k + 1) == JV_TRUE) percent |= 1u << k;
    }
    int hit = 0, level = 0;
    double ratio = 0;
    if (sh_connected(h->d, s.node) && !script_view_bare(h, s.node)) {
        script_bounding(vm, s.node, box);
        memcpy(seen, box, sizeof seen);
        hit = script_view_clip(h, s.node, rx == 1 ? 0 : rx, margin, percent, seen, bounds);
        if (hit < 0) {
            memset(box, 0, sizeof box);
            memset(seen, 0, sizeof seen);
            memset(bounds, 0, sizeof bounds);
            hit = 0;
        }
    }
    if (hit) {
        double area = box[2] * box[3];
        ratio = area > 0 ? (double)(float)(seen[2] * seen[3] / area) : 1;
        if (ratio > 1) ratio = 1;
        uint32_t n = sg_len(vm, jv_idx(ls));
        for (uint32_t k = 0; k < n && jv_dbl(js_array_get(vm, jv_idx(ls), k)) <= ratio; k++) level++;
    }
    int visible = level > 0 && idl_field(vm, s.obs, IntersectionObserver_trackVisibility) == JV_TRUE && script_view_plain(h, s.node);
    if (s.at == level && s.visible == (uint32_t)visible) return;
    h->sights[i].at = level;
    h->sights[i].visible = (uint32_t)visible;
    uint32_t e = idl_new(vm, IDL_IntersectionObserverEntry, 0), a = js_array_new(vm, 0);
    for (int k = 0; k < 4; k++) js_array_push(vm, a, jv_num(bounds[k]));
    for (int k = 0; k < 4; k++) js_array_push(vm, a, jv_num(box[k]));
    for (int k = 0; k < 4; k++) js_array_push(vm, a, jv_num(seen[k]));
    idl_set_field(vm, e, KEPT_sight_rects, jv_obj(a));
    idl_set_field(vm, e, IntersectionObserverEntry_time, jv_num(vm->now));
    idl_set_field(vm, e, IntersectionObserverEntry_isIntersecting, jv_bool(level > 0));
    idl_set_field(vm, e, IntersectionObserverEntry_isVisible, jv_bool(visible));
    idl_set_field(vm, e, IntersectionObserverEntry_intersectionRatio, jv_num(ratio));
    idl_set_field(vm, e, IntersectionObserverEntry_target, sh_wrap(vm, s.node));
    if (!h->sights[i].told) h->sights[i].told = js_array_new(vm, 0);
    js_array_push(vm, h->sights[i].told, jv_obj(e));
    /* its observer waits for its call: once, after those that wait */
    for (size_t k = 0; k < len(h->sight_wait); k++) if (h->sight_wait[k] == s.obs) return;
    push(h->sight_wait, s.obs);
}
/* an observer's entries not told yet, as an array; none left */
static uint32_t sg_take(js_vm *vm, uint32_t obs) {
    struct js_host *h = vm->host;
    uint32_t a = js_array_new(vm, 0);
    for (size_t i = 0; i < len(h->sights); i++) {
        uint32_t t = h->sights[i].told;
        if (h->sights[i].obs != obs || !t) continue;
        h->sights[i].told = 0;
        for (uint32_t k = 0; k < sg_len(vm, t); k++) js_array_push(vm, a, js_array_get(vm, t, k));
    }
    return a;
}
/* the observers that wait for their calls, called, each with its entries: those found through one list of all that have some,
   by their observers' numbers (a callback may take another's, drop it, observe more) */
static void sg_calls(js_vm *vm) {
    struct js_host *h = vm->host;
    vector<uint32_t> obs;
    vector<uint64_t> told;
    append_range(obs, data(h->sight_wait), len(h->sight_wait));
    for (size_t i = 0; i < len(h->sights); i++) if (h->sights[i].told) push(told, (uint64_t)h->sights[i].serial << 32 | i);
    if (len(told) > 1) qsort(data(told), len(told), sizeof(uint64_t), sg_order);
    /* (those that wait stay among the host's roots till each is called) */
    for (size_t k = 0; k < len(obs) && vm->throwing != 2; k++) {
        uint32_t serial = vm->objs[obs[k]].a, run = 0, es = js_array_new(vm, 0);
        size_t lo = 0, hi = len(told);
        while (lo < hi) {
            size_t m = (lo + hi) / 2;
            if ((uint32_t)(told[m] >> 32) < serial) lo = m + 1; else hi = m;
        }
        for (; lo < len(told) && (uint32_t)(told[lo] >> 32) == serial; lo++) {
            uint32_t i = (uint32_t)told[lo], t = i < len(h->sights) && h->sights[i].serial == serial ? h->sights[i].told : 0;
            if (!t) continue;
            h->sights[i].told = 0;
            run = h->sights[i].run;
            for (uint32_t q = 0; q < sg_len(vm, t); q++) js_array_push(vm, es, js_array_get(vm, t, q));
        }
        if (sg_len(vm, es)) sg_call(vm, obs[k], run, es);
    }
    size_t rest = len(h->sight_wait);
    for (size_t k = len(obs); k < rest; k++) h->sight_wait[k - len(obs)] = h->sight_wait[k];
    resize(h->sight_wait, rest - len(obs), 0u);
}
/* a frame's look at the layout, or (arg 1) the calls of those it found something for */
void script_sight_task(js_vm *vm, uint32_t arg) {
    struct js_host *h = vm->host;
    if (arg) { sg_calls(vm); return; }
    h->sight_asked = 0;
    h->sight_new = 0;
    h->sight_busy = 1;
    h->sight_at = (int)vm->now;
    h->sight_looks++;
    int again = sg_sizes_told(vm);
    if (vm->throwing != 2) {
        sh_view(vm);
        size_t n = len(h->sights);
        /* those with a root of their own first */
        for (int rooted = 1; rooted >= 0; rooted--)
            for (size_t i = 0; i < n; i++) {
                if (h->sights[i].resize || !sg_alive(h, (uint32_t)i)) continue;
                jv root = idl_field(vm, h->sights[i].obs, IntersectionObserver_root);
                int elem = jv_is_obj(root) && root != sh_wrap(vm, 1);
                if (elem == rooted) sg_seen(vm, (uint32_t)i);
            }
        if (len(h->sight_wait)) sh_task(vm, 0, SH_TASK_SIGHT, 1);
    }
    h->sight_busy = 0;
    if (!h->nsights) clear(h->sights);
    h->sight_rev = dom_revision(h->d);
    if (again) h->sight_new = 1;
    script_sight_look(vm);
}
/* the engine's values the unit's state holds: each observer that observes, the entries it is not told yet */
void script_sight_roots(js_vm *vm, vector<jv> *out) {
    struct js_host *h = vm->host;
    for (size_t i = 0; i < len(h->sights); i++) {
        if (!h->sights[i].live) continue;
        push(*out, jv_obj(h->sights[i].obs));
        if (h->sights[i].told) push(*out, jv_obj(h->sights[i].told));
    }
    for (size_t i = 0; i < len(h->sight_wait); i++) push(*out, jv_obj(h->sight_wait[i]));
}

/* ---- an intersection observer's options ---- */

/* a margin (rootMargin, scrollMargin): one to four lengths in absolute units or percentages, as CSS's margin has them;
   out has its four sides, each a number and whether it is of a hundred (whole pixels otherwise), text its serialization */
static int sg_margin(js_vm *vm, const vector<char> *src, const char *name, uint32_t out, vector<char> *text) {
    static const char *const units[] = { "px", "%", "cm", "mm", "q", "in", "pt", "pc" };
    static const double px[] = { 1, 1, 96 / 2.54, 96 / 25.4, 96 / 101.6, 96, 96.0 / 72, 16 };
    double v[5];
    int pct[5], n = 0;
    char buf[160];
    vector<char> s;
    append_range(s, data(*src), len(*src));
    push(s, 0);
    size_t i = 0, m = len(*src);
    for (;;) {
        while (i < m && (s[i] == ' ' || (s[i] >= '\t' && s[i] <= '\r'))) i++;
        if (i + 1 < m && s[i] == '/' && s[i + 1] == '*') {
            i += 2;
            while (i + 1 < m && !(s[i] == '*' && s[i + 1] == '/')) i++;
            i = i + 2 < m ? i + 2 : m;
            continue;
        }
        if (i >= m) break;
        if (n == 4) {
            snprintf(buf, sizeof buf, "Extra text found at the end of %s.", name);
            idl_throw_dom(vm, "SyntaxError", buf);
            return 0;
        }
        size_t b = i;
        if (s[i] == '+' || s[i] == '-') i++;
        size_t digits = i;
        while (i < m && s[i] >= '0' && s[i] <= '9') i++;
        size_t whole = i - digits, part = 0;
        if (i + 1 < m && s[i] == '.' && s[i + 1] >= '0' && s[i + 1] <= '9') { size_t p = ++i; while (i < m && s[i] >= '0' && s[i] <= '9') i++; part = i - p; }
        if (i < m && (s[i] | 32) == 'e') {
            size_t e = i + 1;
            if (e < m && (s[e] == '+' || s[e] == '-')) e++;
            if (e < m && s[e] >= '0' && s[e] <= '9') { i = e; while (i < m && s[i] >= '0' && s[i] <= '9') i++; }
        }
        size_t u = i;
        if (i < m && s[i] == '%') i++;
        else while (i < m && (((s[i] | 32) >= 'a' && (s[i] | 32) <= 'z') || s[i] == '-' || s[i] == '_' || (s[i] & 0x80))) i++;
        int k = -1;
        for (int q = 0; q < 8 && whole + part > 0; q++) if (strlen(units[q]) == i - u && strncasecmp(data(s) + u, units[q], i - u) == 0) k = q;
        if (k < 0) {
            snprintf(buf, sizeof buf, "%s must be specified in absolute length units or percent.", name);
            idl_throw_dom(vm, "SyntaxError", buf);
            return 0;
        }
        char num[64];
        snprintf(num, sizeof num, "%.*s", (int)(u - b < 63 ? u - b : 63), data(s) + b);
        double x = strtod(num, 0) * px[k];
        pct[n] = k == 1;
        /* whole pixels, toward the smaller; one that no 32-bit number holds is the least of them, as there */
        v[n] = k == 1 ? (double)(float)x : !(x >= -2147483648.0 && x < 2147483648.0) ? -2147483648.0 : floor((double)(float)x);
        n++;
    }
    if (!n) { v[0] = 0; pct[0] = 0; n = 1; }
    static const int from[4][4] = { { 0, 0, 0, 0 }, { 0, 1, 0, 1 }, { 0, 1, 2, 1 }, { 0, 1, 2, 3 } };
    for (int q = 0; q < 4; q++) {
        int f = from[n - 1][q];
        js_array_push(vm, out, jv_num(v[f]));
        js_array_push(vm, out, jv_bool(pct[f]));
        snprintf(buf, sizeof buf, "%s%.6g%s", q ? " " : "", v[f], pct[f] ? "%" : "px");
        if (!pct[f]) snprintf(buf, sizeof buf, "%s%.0fpx", q ? " " : "", v[f]);
        append_range(*text, buf, strlen(buf));
    }
    return 1;
}
/* a member of the options, undefined when it has none; 0 when reading it threw */
static int sg_option(js_vm *vm, jv opts, const char *name, jv *v) {
    *v = JV_UNDEF;
    if (!jv_is_obj(opts)) return 1;
    *v = js_get(vm, opts, js_atom_ascii(vm, name));
    return !vm->throwing;
}
static int sg_number(js_vm *vm, jv v, const char *name, double *out) {
    *out = js_to_number(vm, v);
    if (vm->throwing) return 0;
    if (isfinite(*out)) return 1;
    char m[160];
    snprintf(m, sizeof m, "Failed to read the '%s' property from 'IntersectionObserverInit': The provided double value is non-finite.", name);
    idl_throw(vm, m);
    return 0;
}
/* the thresholds, sorted, onto the array out: floats, as there */
static int sg_levels(js_vm *vm, jv v, uint32_t out) {
    vector<jv> vals;
    vector<double> ls;
    double n;
    jv f = jv_is_obj(v) ? js_get(vm, v, JS_KEY_ITERATOR) : JV_UNDEF;
    if (vm->throwing) return 0;
    if (js_is_callable(vm, f)) {
        jv it = js_iter_of(vm, v), x = JV_UNDEF;
        if (vm->throwing) return 0;
        while (js_iter_step(vm, jv_idx(it), &x)) push(vals, x);
        if (vm->throwing) return 0;
    } else if (v != JV_UNDEF) push(vals, v);
    for (size_t i = 0; i < len(vals); i++) {
        if (!sg_number(vm, vals[i], "threshold", &n)) return 0;
        push(ls, n);
    }
    for (size_t i = 0; i < len(ls); i++)
        if (!(ls[i] >= 0 && ls[i] <= 1)) {
            js_throw_msg(vm, vm->range_error_proto, "Failed to construct 'IntersectionObserver': Threshold values must be numbers between 0 and 1");
            return 0;
        }
    if (!len(ls)) push(ls, 0.0);
    for (size_t a = 1; a < len(ls); a++)
        for (size_t b = a; b > 0 && ls[b - 1] > ls[b]; b--) { double t = ls[b]; ls[b] = ls[b - 1]; ls[b - 1] = t; }
    for (size_t i = 0; i < len(ls); i++) js_array_push(vm, out, jv_num((double)(float)ls[i]));
    return 1;
}
/* the options of a new intersection observer o, in the order Web IDL reads a dictionary's members: 0 when one was refused */
static int sg_options(js_vm *vm, uint32_t o, jv opts) {
    if (opts != JV_UNDEF && opts != JV_NULL && !jv_is_obj(opts)) { idl_throw(vm, "The provided value is not of type 'IntersectionObserverInit'."); return 0; }
    jv delay, root, rm, sm, th, tv;
    double wait = 0;
    vector<char> mt, st, mw, sw;
    if (!sg_option(vm, opts, "delay", &delay) || (delay != JV_UNDEF && !sg_number(vm, delay, "delay", &wait))) return 0;
    if (!sg_option(vm, opts, "root", &root)) return 0;
    if (root == JV_UNDEF) root = JV_NULL;
    if (root != JV_NULL) {
        uint32_t x = jv_is_obj(root) ? sh_node(vm, root, 0) : 0;
        if (vm->throwing) return 0;
        if (!x || !(x == 1 || sh_is_elem(vm->host->d, x))) {
            idl_throw(vm, "Failed to read the 'root' property from 'IntersectionObserverInit': The provided value is not of type '(Document or Element)'.");
            return 0;
        }
    }
    if (!sg_option(vm, opts, "rootMargin", &rm) || (rm != JV_UNDEF && !sh_utf8(vm, rm, &mt))) return 0;
    if (!sg_option(vm, opts, "scrollMargin", &sm) || (sm != JV_UNDEF && !sh_utf8(vm, sm, &st))) return 0;
    if (!sg_option(vm, opts, "threshold", &th)) return 0;
    uint32_t levels = js_array_new(vm, 0), margins = js_array_new(vm, 0), inner = js_array_new(vm, 0);
    /* (Web IDL has the numbers converted with the other members, before a margin is read) */
    if (!sg_levels(vm, th, levels) || !sg_option(vm, opts, "trackVisibility", &tv)) return 0;
    int track = tv != JV_UNDEF && js_truthy(vm, tv);
    wait = trunc(wait);
    if (track && wait < 100) {
        idl_throw_dom(vm, "NotSupportedError", "To enable the 'trackVisibility' option, you must also use a 'delay' option with a value of at least 100. "
                      "Visibility is more expensive to compute than the basic intersection; enabling this option may negatively affect your page's performance. "
                      "Please make sure you *really* need visibility tracking before enabling the 'trackVisibility' option.");
        return 0;
    }
    if (!sg_margin(vm, &mt, "rootMargin", margins, &mw) || !sg_margin(vm, &st, "scrollMargin", inner, &sw)) return 0;
    idl_set_field(vm, o, IntersectionObserver_root, root);
    idl_set_field(vm, o, IntersectionObserver_rootMargin, sh_str(vm, data(mw), len(mw)));
    idl_set_field(vm, o, IntersectionObserver_scrollMargin, sh_str(vm, data(sw), len(sw)));
    idl_set_field(vm, o, IntersectionObserver_delay, jv_num(wait == 0 ? 0 : wait));
    idl_set_field(vm, o, IntersectionObserver_trackVisibility, jv_bool(track));
    idl_set_field(vm, o, KEPT_sight_levels, jv_obj(levels));
    idl_set_field(vm, o, KEPT_sight_margins, jv_obj(margins));
    return 1;
}

/* ---- the members ---- */

jv script_sight_new(js_vm *vm, uint32_t m, uint32_t iface, uint32_t args, uint32_t argc, jv newt) {
    (void)newt;
    jv cb = js_arg(vm, args, argc, 0);
    if (!js_is_callable(vm, cb)) return idl_throw(vm, "parameter 1 is not of type 'Function'.");
    uint32_t o = idl_new(vm, iface, 0);
    if (m == IntersectionObserver_new && !sg_options(vm, o, js_arg(vm, args, argc, 1))) return JV_HOLE;
    idl_set_field(vm, o, KEPT_sight_callback, cb);
    /* its number among the observers, in the order they are made */
    vm->objs[o].a = ++vm->host->sight_serial;
    return jv_obj(o);
}
jv script_sight_get(js_vm *vm, uint32_t m, uint32_t o) {
    if (m == IntersectionObserver_thresholds) {
        uint32_t from = jv_idx(idl_field(vm, o, KEPT_sight_levels)), a = js_array_new(vm, 0);
        for (uint32_t i = 0; i < sg_len(vm, from); i++) js_array_push(vm, a, js_array_get(vm, from, i));
        return idl_frozen(vm, a);
    }
    /* an entry's rects: a new object at each read */
    uint32_t rs = jv_idx(idl_field(vm, o, KEPT_sight_rects)), at = m == IntersectionObserverEntry_rootBounds ? 0 : m == IntersectionObserverEntry_boundingClientRect ? 4 : 8;
    double v[4];
    for (uint32_t i = 0; i < 4; i++) v[i] = jv_dbl(js_array_get(vm, rs, at + i));
    return sg_rect(vm, v);
}
/* the box a ResizeObserver's options name: -1 with the TypeError thrown */
static int sg_box(js_vm *vm, jv opts) {
    static const char *const names[] = { "content-box", "border-box", "device-pixel-content-box" };
    if (opts != JV_UNDEF && opts != JV_NULL && !jv_is_obj(opts)) { idl_throw(vm, "The provided value is not of type 'ResizeObserverOptions'."); return -1; }
    jv v;
    vector<char> t;
    if (!sg_option(vm, opts, "box", &v)) return -1;
    if (v == JV_UNDEF) return SG_CONTENT;
    if (!sh_utf8(vm, v, &t)) return -1;
    for (int k = 0; k < 3; k++) if (len(t) == strlen(names[k]) && memcmp(data(t), names[k], len(t)) == 0) return k;
    vector<char> e;
    const char *head = "Failed to read the 'box' property from 'ResizeObserverOptions': The provided value '", *tail = "' is not a valid enum value of type ResizeObserverBoxOptions.";
    append_range(e, head, strlen(head));
    append_range(e, len(t) ? data(t) : "", len(t));
    append_range(e, tail, strlen(tail));
    push(e, 0);
    idl_throw(vm, data(e));
    return -1;
}
jv script_sight_call(js_vm *vm, uint32_t m, uint32_t o, uint32_t args, uint32_t argc) {
    struct js_host *h = vm->host;
    if (m == IntersectionObserver_takeRecords) return jv_obj(sg_take(vm, o));
    if (m == IntersectionObserver_disconnect || m == ResizeObserver_disconnect) {
        size_t n = len(h->sights);
        for (size_t i = 0; i < n && i < len(h->sights); i++) if (h->sights[i].live && h->sights[i].obs == o) sg_drop(h, (uint32_t)i);
        return JV_UNDEF;
    }
    uint32_t x = sg_element(vm, js_arg(vm, args, argc, 0));
    if (!x) return JV_HOLE;
    int resizes = m == ResizeObserver_observe, box = resizes ? sg_box(vm, js_arg(vm, args, argc, 1)) : 0;
    if (box < 0) return JV_HOLE;
    uint32_t at = sg_find(h, o, x);
    if (m == IntersectionObserver_unobserve || m == ResizeObserver_unobserve) {
        if (at) sg_drop(h, at - 1);
        return JV_UNDEF;
    }
    /* one observed already stays as it is, but for a resize's other box */
    if (at && (!resizes || h->sights[at - 1].box == (uint32_t)box)) return JV_UNDEF;
    if (at) sg_drop(h, at - 1);
    sg_add(vm, o, x, (uint32_t)resizes, (uint32_t)box);
    return JV_UNDEF;
}
