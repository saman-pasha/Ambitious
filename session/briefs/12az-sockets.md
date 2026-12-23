# 12az: `WebSocket` and `EventSource`

Needs 12at's items 1 (the interface table) and 2 (events) on `main`, 12bo's CORS in the loader. `tests/chromium.idl` has every interface, member, length and flag. You own `WebSocket`, `CloseEvent`,
`EventSource` and, last, `WebSocketStream`; in the loader the opening handshake, the frames and the event stream's reading (`src/net/`), in contracts of their own.

**Today** `WebSocket is not defined` ends the script of a live page (chat, dashboards, development servers' reload clients) at its first line.

**Measured**, Chromium 159: `12az/sockets.html` with `12az/server.py PORT` beside this file (a WebSocket and event-stream server that also serves the directory), its console in `12az/sockets.chromium`; every line is the
same each run (start the server afresh for each: `/events-204` counts its visits). Its lines show what is easily got wrong: `bufferedAmount` 13 after the four sends, `send` on a closing socket a console line and no exception,
the handshake's headers and their order, `error` before `close` only when the connection fails, 1006 and `wasClean` false, an event stream's `retry`, `id` cleared by a bare `id`, the unfinished last event dropped.

In order of value:

1. **`WebSocket`** over `ws:` and `wss:` (the loader's connections, proxy with CONNECT, TLS as it is; HTTP/1.1's upgrade, then RFC 8441 over an HTTP/2 connection whose server allows it): the constructor's checks, protocols, the
   key, masks, fragments, pings answered, text checked as UTF-8, `binaryType`, close both ways, `permessage-deflate` with its windows and context takeover (zlib is linked), a server's limits: a frame of
   2^63 bytes, a control frame in parts, reserved bits, a message past the profile's size.
2. **`EventSource`**: the stream's grammar byte by byte across reads, `retry`, `Last-Event-ID`, reconnecting (in virtual time), 204 and errors that end it, a wrong type, CORS and `withCredentials`, redirects.
3. **Time.** Scripts run in virtual time and the loader waits in real time, so a socket needs a rule of its own, written down in the contract: while a connection is open and nothing else in the loop is due, the
   loop waits for bytes in real time, that time is added to the page's clock, and the wait ends with the horizon (10 s) or `AMB_NET_TIMEOUT`; a page whose socket is silent must not take ten real seconds to
   print: end the wait once a quiet time has passed (choose it by measuring real pages, name it, let the profile change it). Every page without a socket keeps its time.
4. **The reasoner**: a socket and an event source are resources of the page (`net_resource` with its method, status, bytes each way, `net_failure`), so `ambitious net` and the privacy rules see them; `docs/security.md` says
   that a page can open sockets to this machine and what the server's `Origin` check is for; `connect-src` of 12bp's policy, mixed content (`ws:` from `https:` refused in Chromium's words).
5. **`WebSocketStream`** once 12av's streams are there.

**Watch for**: a server that sends without end, one that stops inside a frame, one that never answers the close, a page that opens a thousand sockets (Chromium's limits a host), sockets left open at the page's end (closed with 1001).

Gates: the page above through the repository's own test servers (`tests/integ/net*.sh` show the way), again with a collection at every chance; the frames' reader fuzzed under valgrind; from npm in the scratchpad only: `socket.io-client`
and `graphql-ws` against small local servers, `reconnecting-websocket`, a `vite` page's client.
