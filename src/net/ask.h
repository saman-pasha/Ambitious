/* src/net/ask.h -- how a page asks the loader for a resource: as much of Fetch's request as the
   loader (src/net/net.c) reads, and the fetch that takes it. Included after the interfaces of dom
   and net (amb_interface(net)), whose modes these are.

   The mode decides what another origin's answer is to the page: no_cors, an element's without
   crossorigin, one it uses but may not read; cors, one its server must give it leave to read
   (src/net/cors.h); same_origin, none; navigate, a document's. The credentials mode says whose
   cookies go with the request and may be set by its answer. The zero value is a navigation's:
   every cookie, redirects followed, the cache as RFC 9111 has it. */
#ifndef NET_ASK_H
#define NET_ASK_H
#include <stdint.h>
#include <stddef.h>

/* what a redirect does (Fetch's redirect mode): it is followed; it is a failure; it is the
   answer, given as it came */
enum { ASK_FOLLOW, ASK_ERROR, ASK_MANUAL };
/* the cache (Fetch's cache mode): as RFC 9111 has it; neither read nor written; written alone;
   its copy asked about first, however fresh; its copy taken, however stale; its copy or nothing */
enum { ASK_DEFAULT, ASK_NO_STORE, ASK_RELOAD, ASK_NO_CACHE, ASK_FORCE_CACHE, ASK_ONLY_IF_CACHED };
/* a preflight wanted whatever the request holds (an XMLHttpRequest whose upload is listened to);
   an element's or a module's request, whose Origin goes first of its lines, to its own origin
   too; a font's; a frame's document, which the page whose frame it is asks for, not its reader */
#define ASK_PREFLIGHT 1u
#define ASK_ORIGIN 2u
#define ASK_FONT 4u
#define ASK_FRAME 8u

typedef struct net_ask {
    net_mode mode;
    net_credentials credentials;
    uint32_t redirect, cache, flags;
} net_ask;

/* how an element asks (HTML's create a potential-CORS request): one with a crossorigin attribute
   in cors mode, with its cookies only to its own origin (every one's for use-credentials), and so
   a module script, with one or without; any other in no_cors mode */
void net_ask_of(const dom_document *doc, uint32_t x, net_ask *ask);
/* the loader's page: the resource of the document whose parts it holds, 0 before it is asked for */
uint32_t net_page_of(const net_loader *l);

/* a URL fetched as ask says for the page whose resource from is (its URL and its origin are the
   request's; 0 for none), by a method, with a body and header lines of its own (each ending in
   CRLF); referrer, the URL its Referer is made from when that is not the page's (a module's), or
   empty. The resource it became */
net_resource_h net_fetch_as(net_loader *l, const char *url, size_t url_len, net_kind kind, const net_ask *ask, const char *method,
                            const char *sent, size_t sent_n, const char *hdrs, size_t hdrs_n, uint32_t from, const char *referrer);
/* when the last answer from the network began to come: its first byte, in ms of the system's monotonic clock */
int64_t net_answer_began(void);

#endif
