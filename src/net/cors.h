/* src/net/cors.h -- cross-origin resource sharing (the Fetch standard's CORS protocol) as
   Chromium 159 has it, and the headers a page may send and read: what the loader (src/net/net.c)
   asks of a response before it gives it to a page of another origin, and what the script module
   (src/script/fetch.c, src/script/cors.c) asks of a header. src/net/cors.c says what each does.
   Included after amb_interface(net), whose cors names its answers. */
#ifndef NET_CORS_H
#define NET_CORS_H
#include <stdint.h>
#include <stddef.h>

/* the CORS check of a response's head (n bytes: its status line and header lines) for a request
   of the origin (serialized; null for an opaque one), its credentials included or not:
   NET_CORS_ALLOWED, or why not, and in *value the header value the refusal names */
net_cors cors_check(const char *head, size_t n, const char *origin, int include, vector<char> *value);

/* a method another origin may be asked by with no preflight: GET, HEAD, POST */
int cors_safe_method(const char *method);
/* a request header another origin may be sent with no preflight, by its name (in any case) and value */
int cors_safe_header(const char *name, size_t nn, const char *value, size_t vn);
/* the names of a request's header lines (each ending in CRLF) that want a preflight, lower case,
   sorted, each once, a comma between: how many */
uint32_t cors_unsafe_names(const char *lines, size_t n, vector<char> *out);

/* a preflight's answer (its status and head) read for the request it was sent for: its origin,
   its URL, its credentials included or not, its method, the names that wanted it
   (cors_unsafe_names'). NET_CORS_ALLOWED, the answer kept as long as its Access-Control-Max-Age
   says from now (ms); or why not, and in *value what the refusal names */
net_cors cors_preflight(int status, const char *head, size_t n, const char *origin, const char *url, int include, const char *method,
                        const char *names, size_t names_n, int64_t now, vector<char> *value);
/* whether an answer kept lets that request go with no preflight of its own; one that does not is
   forgotten */
int cors_preflight_kept(const char *origin, const char *url, int include, const char *method, const char *names, size_t names_n, int64_t now);

/* a refusal in Chromium's words, what follows `blocked by CORS policy: ': value what it names,
   preflight whether it is of the preflight's answer, xhr whether an XMLHttpRequest asked */
void cors_words(net_cors why, const char *value, size_t vn, int preflight, int xhr, vector<char> *out);

/* a header (its name in any case, a value) a script may not give a request (Fetch's forbidden
   request-headers): 1 */
int cors_forbidden(const char *name, size_t nn, const char *value, size_t vn);
/* one a no-cors request may carry, of itself; cors_no_cors_fits whether the values of all such
   that it carries are short enough together (128 bytes) */
int cors_no_cors_header(const char *name, size_t nn, const char *value, size_t vn);

/* the names of the headers of a response of another origin that its page may read: the
   safelisted ones and those its Access-Control-Expose-Headers names, or every one for a * (when
   its credentials are not included), lower case, each between newlines; and whether a name is one */
void cors_exposed(const char *head, size_t n, int include, vector<char> *out);
int cors_is_exposed(const vector<char> *exposed, const char *name, size_t nn);

/* the next of a head's header lines from *at (0 at first): its name's and value's places in the
   head, the white space round the value aside; 0 at its end. A line with no name is passed */
int cors_line_next(const char *head, size_t n, size_t *at, size_t *name, size_t *name_n, size_t *value, size_t *value_n);

/* a port no request goes to: 1 for the eighty Chromium refuses (the mail's, the name servers',
   the printers' ...) */
int net_port_unsafe(int port);
/* Chromium's name of an outcome that is a network error, as its console says it: net::ERR_FAILED */
const char *net_error_name(net_outcome o);

#endif
