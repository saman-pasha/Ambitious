/* src/layout/text.h -- a document's text as it is rendered (src/layout/text.c): what innerText reads and what the
   command `ambitious text' prints. A unit that includes this has said amb_interface(dom) first; the two that make one
   (src/script/view.c, src/shell/main.c) declare page_text_make themselves, whose stores the others do not know. */
#ifndef AMB_TEXT_H
#define AMB_TEXT_H
#include <stdint.h>
#include <stddef.h>
#include <vector.pl>

/* a document's nodes as its rendering has them, made of its cascade and its layout (page_text_make) and good until it
   changes: what each node is there (src/layout/text.c's TX_*), and each text node's text as its line boxes hold it,
   cnt bytes of buf from off */
typedef struct page_text {
    vector<uint32_t> is;
    vector<uint32_t> off;
    vector<uint32_t> cnt;
    vector<char> buf;
} page_text;

/* void page_text_make(const dom_document *d, const css_style *st, const layout_tree *lt, page_text *pt):
   the document d as st styles it and lt lays it out (the flat tree's links as the cascade left them) */
/* the element x's innerText, appended to out: its rendered text (HTML 3.2.7) when it is rendered, else its textContent */
void page_text_inner(const dom_document *d, const page_text *pt, uint32_t x, vector<char> *out);
/* the document's title (HTML 3.1.4), appended to out: its title element's text, white space stripped and collapsed */
void page_text_title(const dom_document *d, vector<char> *out);

#endif
