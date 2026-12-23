/* src/html/place.c -- where a page's scripts stand in its text, for their errors' stacks: V8 counts an inline script's
   lines and columns from its document's start, and an event handler attribute's from the end of its element's start tag
   (blink::JSEventHandlerForContentAttribute, whose place is the parser's then).

   The tree builder notes the elements it makes for a script's start tag or a tag with an on* attribute, with its token;
   when the text is read to its end each has the place of the token after its start tag. A line and a column count from
   1, a column in UTF-16 units. A fragment's scripts (innerHTML's, a document.write's) have no place. */
#include <stdio.h>
#include <string.h>
#include <vector.pl>
#include <amb.pl>
amb_interface(dom);
amb_interface(html);
#include "place.h"

typedef struct place_note { uint32_t node, gen, token; } place_note;
static vector<place_note> g_notes;
static vector<html_place> g_places;
static const void *g_doc;       /* the document they are of */
static int g_noting;

void html_place_start(void) {
    clear(g_notes);
    clear(g_places);
    g_doc = 0;
    g_noting = 1;
}

void html_place_note(const html_parser *p, uint32_t t, uint32_t node, uint32_t gen) {
    if (!g_noting) return;
    amb_span nm = p->token[t].name;
    int want = nm.len == 6 && memcmp(bytes_ptr(p, nm), "script", 6) == 0;
    for (uint32_t a = p->token[t].first_attr; a && !want; a = p->tattr[a].next) {
        amb_span an = p->tattr[a].name;
        want = an.len > 2 && memcmp(bytes_ptr(p, an), "on", 2) == 0;
    }
    if (!want) return;
    place_note e = { node, gen, t };
    push(g_notes, e);
}

/* a column in bytes made one in UTF-16 units: the line begins at from */
static uint32_t place_units(const char *in, size_t n, size_t from, uint32_t col) {
    uint32_t u = 1;
    for (size_t i = from; i < from + col - 1 && i < n; i++) {
        uint8_t c = (uint8_t)in[i];
        u += (c & 0xC0) == 0x80 ? 0u : c >= 0xF0 ? 2u : 1u;
    }
    return u;
}

void html_place_end(const html_parser *p, const dom_document *d, const char *in, size_t n) {
    vector<uint32_t> lines;
    g_noting = 0;
    if (!len(g_notes)) return;
    g_doc = (const void *)d;
    push(lines, 0u);
    for (size_t i = 0; i < n; i++) if (in[i] == '\n') push(lines, (uint32_t)i + 1);
    for (size_t k = 0; k < len(g_notes); k++) {
        place_note e = g_notes[k];
        uint32_t t = e.token + 1;
        if (t >= p->token_len) continue;
        html_place o = { e.node, e.gen, p->token[t].line, p->token[t].col };
        if (o.line && o.line <= len(lines)) o.col = place_units(in, n, lines[o.line - 1], o.col);
        push(g_places, o);
    }
    clear(g_notes);
}

int html_place_at(const dom_document *d, size_t i, html_place *out) {
    if (g_doc != (const void *)d || i >= len(g_places)) return 0;
    *out = g_places[i];
    return 1;
}
