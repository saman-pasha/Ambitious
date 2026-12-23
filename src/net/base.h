/* src/net/base.h -- a document's base URL (HTML 2.4.3), against which all the document names is
   resolved: its parts, its links and forms, its styles, what its scripts ask for (src/net/base.c
   says how it is found). Included after the interfaces of dom and net.

   A document's resource record keeps it for the loader, the cascade and the layout: its base while
   its based is set, else its final URL. What a page may read, its origin and its referrer are its own
   URL's, never its base's: a page of the network whose base names a file: URL reads no file. */
#ifndef NET_BASE_H
#define NET_BASE_H
#include <stdint.h>
#include <stddef.h>

/* the document's first base element with an href, in tree order; the first with a target: 0 for
   none. A shadow tree's, a template's and another namespace's are not the document's. late (nlate of
   them): base elements the parser has not come to yet, which a script of the parse does not have */
uint32_t net_base_element(const dom_document *d, const uint32_t *late, size_t nlate);
uint32_t net_base_target(const dom_document *d, const uint32_t *late, size_t nlate);
/* the first with an href of a further document's tree, root its node (contracts/dom.pl, create_document) */
uint32_t net_base_of(const dom_document *d, uint32_t root);

/* where a document's base came from: its fallback base URL; a base element's href; the fallback, that
   href being a data: or a javascript: URL, which no base may be */
enum { BASE_FALLBACK, BASE_ELEMENT, BASE_REFUSED };
/* the base URL of d into out: the href of its base element x (0: none) resolved, in the document's
   encoding, against the fallback base URL (the document's own URL; an about:srcdoc or about:blank
   document's, the base of the one that made it); about:blank for an href that is no URL, against
   which nothing relative resolves, as Chromium has it. Where it came from */
int net_document_base(const dom_document *d, uint32_t x, const char *fallback, int enc, char *out, size_t cap);

/* a header's value of an answer's head (src/net/net.c), its name in lower case, matched without case: 0 for none */
int net_header(const char *head, size_t hn, const char *name, char *out, size_t cap);
/* what a document is made of, the answer r: its type into out, with the charset its server named, as a Content-Type has
   them. 0 when its server says it is to be saved, whatever it is (RFC 6266: a Content-Disposition whose type is not
   inline) */
int net_document_type(const net_loader *l, uint32_t r, char *out, size_t cap);
/* 1 when the record r holds a document to show: an answer, an error's too (404) when it comes with one */
int net_document_comes(const net_loader *l, uint32_t r);

/* the base of the document whose record is page, into out: empty for no page and for a URL longer
   than cap; and the record told what it is now */
void net_base_text(const net_loader *l, uint32_t page, char *out, size_t cap);
void net_base_tell(net_loader *l, uint32_t page, const char *base);

/* a script of the parse, the element after, gave the document another base (its record told): each
   part after it in the tree that was asked for by a URL its own is no more is asked for again, as
   Chromium's parser does what its preload scanner did too early, and the first answer is then no
   element's. denied: the kinds the profile denies the site, as net_fetch_subresources has them; made:
   how many nodes the parser made, whose parts alone these are (what a script inserted keeps the URL it
   was inserted with) */
void net_fetch_moved(net_loader *l, dom_document *d, net_resource_h page, uint32_t denied, uint32_t after, uint32_t made);
/* the parts the n elements of the list (links and images, live) name now, asked for together: what a
   script made or changed (src/script/parts.c). Each element's record is made; one it had is let go first */
void net_fetch_late(net_loader *l, dom_document *d, net_resource_h page, uint32_t denied, const uint32_t *list, size_t n);

#endif
