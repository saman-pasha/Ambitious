/* src/layout/measure.c -- the measures of a font the cascade resolved (src/css/measure.h): the face that draws it, as
   layout picks it, and what that face's tables say. A web font is read from the bytes the page's loader holds, once a
   process for the same bytes (lay_mfonts), whatever page they are of: a later cascade that asks the same font finds it
   read. Beside the answers Chromium 159 gives: tests/pages/units-font.html, units-web.html (PLAN.md 12bt) */
#include <stdint.h>
#include <string.h>
#include <vector.pl>
#include <amb.pl>
#include "../paint/font.h"

amb_interface(dom);
amb_interface(css);
amb_interface(net);

#include "../css/measure.h"
#include "measure.h"

uint32_t lay_web_record(const css_style *st, const vector<int32_t> *webface, const char *fam, double weight, int italic) {
    uint32_t best = 0;
    double bscore = 1e9;
    for (uint32_t fi = 1; fi < st->face_len && fi < len(*webface); fi++) {
        if (at(*webface, fi) < 0) continue;
        amb_span sp = st->face[fi].family;
        const char *t = text_ptr(st, sp);
        size_t k = 0, i = 0;
        int same = 1;
        for (; i < sp.len && same; i++) {
            char c = t[i];
            if (c == ' ' || c == '\t') continue;
            if (c >= 'A' && c <= 'Z') c = (char)(c + 32);
            if (fam[k] != c) same = 0;
            else k++;
        }
        if (!same || fam[k]) continue;
        double score = (st->face[fi].italic != (uint8_t)italic) * 10000.0 + (weight > st->face[fi].weight ? weight - st->face[fi].weight :
                       st->face[fi].weight - weight);
        if (score < bscore) { bscore = score; best = fi; }
    }
    return best;
}

/* the web fonts read for their measures: each one's bytes (their length, a hash of them) and its face, -1 for bytes
   that are no font. As many as an amb_fonts holds; read anew past that */
typedef struct lay_mface { uint64_t hash; uint32_t len; int32_t face; } lay_mface;
static amb_fonts lay_mfonts;
static vector<lay_mface> lay_mfaces;
static int lay_mloaded;

static uint64_t lay_mhash(const uint8_t *p, size_t n) {
    uint64_t h = 1469598103934665603ull;
    size_t i = 0;
    for (; i + 8 <= n; i += 8) {
        uint64_t w;
        memcpy(&w, p + i, 8);
        h = (h ^ w) * 1099511628211ull;
        h ^= h >> 29;
    }
    for (; i < n; i++) h = (h ^ p[i]) * 1099511628211ull;
    return h;
}
/* the face in lay_mfonts of the font the loader's resource r is; -1 when it is none */
static int lay_mface_of(const net_loader *net, uint32_t r) {
    amb_span body = net->resource[r].body;
    if (!body.len) return -1;
    lay_mface m;
    m.len = body.len;
    m.hash = lay_mhash((const uint8_t *)bytes_ptr(net, body), body.len);
    for (size_t k = 0; k < len(lay_mfaces); k++)
        if (at(lay_mfaces, k).hash == m.hash && at(lay_mfaces, k).len == m.len) return at(lay_mfaces, k).face;
    if (lay_mfonts.nfaces >= AMB_WEBFIRST + AMB_MAXWEB) {
        amb_fonts_load(&lay_mfonts);
        clear(lay_mfaces);
    }
    vector<uint8_t> bytes;
    append_range(bytes, (const uint8_t *)bytes_ptr(net, body), body.len);
    m.face = amb_fonts_add(&lay_mfonts, data(bytes), len(bytes));
    push(lay_mfaces, m);
    return m.face;
}

/* the measures of the font f of the store st (css_measure_fn): the web font of its family, or the built-in face it
   names, or the default's */
static int lay_measure(const css_style *st, const net_loader *net, const css_fontof *f, css_measures *m) {
    if (!lay_mloaded) { amb_fonts_load(&lay_mfonts); lay_mloaded = 1; }
    int bold = f->weight >= 600, face = -1;
    int generic = strcmp(f->fam, "serif") == 0 || strcmp(f->fam, "sans-serif") == 0 || strcmp(f->fam, "monospace") == 0;
    if (!generic && net && st->face_len > 1) {
        vector<int32_t> webface;
        resize(webface, (size_t)st->face_len);
        for (uint32_t fi = 1; fi < st->face_len; fi++) {
            uint32_t r = st->face[fi].font.index;
            webface[fi] = r && r < net->resource_len ? 0 : -1;
        }
        /* a record whose bytes are no font is no face of the family's */
        for (uint32_t fi = lay_web_record(st, &webface, f->fam, f->weight, f->italic); fi && face < 0;
             fi = lay_web_record(st, &webface, f->fam, f->weight, f->italic)) {
            face = lay_mface_of(net, st->face[fi].font.index);
            if (face >= 0) break;
            webface[fi] = -1;
        }
    }
    if (face < 0) face = amb_face_named(f->fam, bold, f->italic);
    if (face < 0) face = amb_face_named("serif", bold, f->italic);
    double asc, desc, gap;
    amb_face_metrics(&lay_mfonts, face, f->size, &asc, &desc, &gap);
    m->line = asc + desc + gap;
    amb_face_measures(&lay_mfonts, face, f->size, f->upright, &m->ex, &m->cap, &m->ch, &m->ic);
    return 1;
}

void layout_measures(void) { css_set_measure(lay_measure); }
