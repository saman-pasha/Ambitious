/* src/net/jar.h -- the cookie jar (src/net/jar.c), as the loader (src/net/net.c) and a page's scripts (document.cookie and
   cookieStore, src/script/cookies.c) use it. Included after the interfaces of dom and net.

   Where a cookie is set or asked for is a URL's host and path, the site of the page at the top (net_url_site; a partitioned
   cookie is kept for it alone), and what these flags say. A vector cannot stand in a header's prototype: a unit that wants
   them declares

     void net_jar_pick(net_loader *l, const char *host, const char *path, const char *top, uint32_t flags, int64_t now,
                       vector<uint32_t> *out);     the cookies that go there, in the order a Cookie header has them
     void net_jar_text(const net_loader *l, const vector<uint32_t> *pick, vector<char> *out);     and those written so */
#ifndef NET_JAR_H
#define NET_JAR_H
#include <stdint.h>
#include <stddef.h>

/* over TLS, or a loopback host's over http:, which Chromium trusts as much; the request is of the page's own site, or a
   navigation of the top; a script's, which neither sees an HttpOnly cookie nor sets or overwrites one, and leaves no
   record of what was refused */
enum { JAR_SECURE = 1, JAR_SAME = 2, JAR_SCRIPT = 4 };

/* a Set-Cookie line (n bytes), or what a script gives document.cookie: the cookie it makes kept in the jar, or refused
   (RFC 6265bis 5.6 and 5.7, as Chromium 159 has them); now, seconds since the epoch; r, the resource whose response it is
   of, 0 for a script's. 1 when the jar changed by it */
int net_jar_set(net_loader *l, const char *host, const char *path, const char *top, uint32_t flags, int64_t now, const char *s, size_t n, uint32_t r);
/* the cookies whose time is up, expired */
void net_jar_expire(net_loader *l, int64_t now);
/* the jar of one loader made that of another: a frame's before it asks for something, its page's after */
void net_jar_share(const net_loader *from, net_loader *to);
/* the jar's persistent cookies written to the profile's file, when they changed; and read from it (net_keep) */
void net_jar_write(net_loader *l, int64_t now);
void net_jar_read(net_loader *l, const char *path, int64_t now);

/* ---- of src/net/net.c ---- */

/* where the cookies of a document at url are: its host and its path, and JAR_SECURE when it is one to trust; -1 when it
   keeps none (file:, data:, about:) */
int net_jar_place(const char *url, char *host, size_t host_cap, char *path, size_t path_cap);
/* where a host's registrable domain begins (its public suffix and one label more; the whole of an address, or of a name
   that has none), and whether a domain is a public suffix */
size_t net_registrable(const char *host);
int net_public_suffix(const char *domain);
/* the loader's clock, seconds since the epoch: AMB_NOW, or the time */
int64_t net_time(void);

#endif
