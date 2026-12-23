/* src/shell/document.h -- a page's or a frame's document made of the bytes that came, by their type (src/shell/document.c).
   A unit that includes this has said amb_interface(dom) and amb_interface(html) first. */
#ifndef AMB_DOCUMENT_H
#define AMB_DOCUMENT_H
#include <stddef.h>

/* what a document is: HTML's (XML's and SVG's read as it, too); a text's or JSON's, in a pre; one image's, or one film's or
   sound's; or none, which a browser saves and does not show */
enum { AMB_DOC_HTML, AMB_DOC_TEXT, AMB_DOC_JSON, AMB_DOC_IMAGE, AMB_DOC_MEDIA, AMB_DOC_NONE };

/* the document of the bytes src, served as type (with its parameters; empty: with none) from url, made in d, as shown in a
   window of vw x vh: which of the above (of AMB_DOC_NONE nothing is made), the type found, without its parameters, in found */
int amb_document_make(html_parser *p, dom_document *d, const char *src, size_t n, const char *type, const char *url, double vw, double vh,
                      char *found, size_t cap);

/* whether the bytes src, served as type, are a document a browser shows */
int amb_document_shown(const char *src, size_t n, const char *type, const char *url);
/* the refresh a page's meta asks for (HTML 4.2.5.3): 1, with after how many seconds, and in the document's text where the
   address it goes to is (len 0: its own) */
int amb_document_refresh(const dom_document *d, double *after, amb_span *to);

#endif
