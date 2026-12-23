# Security: the boundaries, audited

*Phase 11, brought up to date in Phase 12 (2026-12-23).* Ambitious puts a process boundary between the engine and anything
that reasons, and a contract on each side of it. This audit goes through each
boundary: what crosses it, what checks it, and the test that shows the check
holds. The gaps it found are fixed, and listed at the end; the gaps that remain
are listed after them.

## 1. The engine to the reasoner: snapshots

**What crosses.** One fact a line, written by code generated from the module's
contract (`include/amb.pl`, `prolog/amb/gen_c.pl`). Everything that came from
a page (text, attribute values, URLs, selectors, declarations) crosses only
inside a quoted atom. `amb_put_qatom` escapes `'` and `\`, and writes every
other control character as `\xN\`, so page content cannot end its atom, its
fact or its line.

**What checks it.** The reasoner, `prolog/amb/reasoner.pl`, reads a line at a
time with `read_term_from_atom`. Each line must be ground, and must be either
a section header or a fact the section's module declares. Every argument must
match the shape in the schema: a handle of the section's own document, a value
of the declared enum, an atom, an integer or a number. A snapshot with
anything else in it is refused whole. A section's fingerprint must equal the
schema's, so an engine built from another text of the contract cannot be
reasoned over by this one. There is no `consult`, so no directive can run.

**Tested.** `tests/reason/snapshots.pl` covers nine kinds of bad snapshot and
an injection attempt that stays data. `tests/exec/fuzz_pipeline` runs every
module's exporter over 60 documents of tag soup and random bytes.

## 2. The reasoner to the engine: requests

**What crosses.** `amb_request(Doc, Rev, Op)` lines, which the reasoner only
proposes.

**What checks it.** The engine reads requests with its own lexer
(`amb_lex_*`), never a Prolog reader, and applies one only if all of these
hold:
- its operation is requestable in the contract;
- its document is this one;
- its revision is the batch's, so an old batch is refused whole;
- every handle in it is live, with the right generation;
- the operation's generated preconditions hold.

It then runs through the same C function every caller uses. A name argument
must be a valid name (`amb_valid_name`). Anything else is refused, with the
reason.

**Tested.** `tests/integ/loop` (the batch applied, then refused as stale) and
`tests/exec/dom_*` (the dispatcher's refusals).

## 3. The network to the engine

- **Bounds:** 32 MB a body, five redirects; a connect waited for four
  minutes, a proxy's tunnel and a TLS handshake 30 seconds each, and an answer
  as long as the server takes, as Chromium waits (12y: a server that never
  answers holds the run, as it holds Chromium's tab; `AMB_NET_TIMEOUT`, in ms,
  caps every wait); a PNG at most
  2^24 pixels, and inflate bounded by the size its image needs. Over HTTP/2
  (12q), the bounds Chromium announces: a frame of 16,384 bytes, a header list
  of 256 KB, HPACK's table of 64 KB, a stream's window of 6 MB; 256 streams
  at once at most. A decoded body, gzip, deflate, br or zstd, stops at 32 MB,
  and a zstd frame's window at 8 MB (Chromium's limit, RFC 9659's). A
  compression dictionary (12y) is at most 32 MB and 64 of them are kept, each
  only from a potentially trustworthy URL its page may read, for URLs of its
  own origin; a dcb or dcz body that names another dictionary's hash fails, and
  its decoded body stops at 32 MB too. The profile's dictionaries are written
  readable by its owner alone.
- **Parsing:** URLs are parsed into fixed buffers that truncate, never
  overflow. An image's size is read only from header bytes that exist. The
  PNG decoder checks every chunk length, colour type, bit depth and filter.
- **Same-origin, in C:** a page that is no file of this machine may not read a
  `file:` URL by any of its parts (an image, a script, a sheet, a font, a
  `fetch`), nor show one in a frame. A site's denied kinds (the profile's
  permissions) are blocked by the loader before any fetch.
- **TLS:** `https:` over TLS 1.2 or later, through the system's OpenSSL. A
  server's certificate must lead to an authority of the system's store (or of
  `SSL_CERT_FILE`) and name the host; a load that fails this is
  `tls_verify_failed`, and there is no way to go on past it.
- **What a script may read** (12bo, `src/net/cors.c`): of another origin's
  answer, what its server permits, as Fetch has it: `Access-Control-Allow-Origin`
  naming the page's origin (or `*`, for a request without cookies), of its headers
  the seven anyone may see and those the server exposes, `Set-Cookie` never. A
  request a form could not have made (another method, a header a script sets, a
  body of another type) is asked about first, by a preflight without cookies, and
  not sent unless the server allows its method and headers; the profile's cookies
  go to another origin only when the script asks for them, and the answer is then
  read only if the server says `Access-Control-Allow-Credentials: true`. An answer
  asked for in `no-cors` mode is opaque: no status, no header, no body. A header a
  script may never set (`Host`, `Cookie`, `Origin`, `Sec-` and its kin) is left
  out. A redirect to a `file:`, `data:` or `blob:` URL is not followed, and no
  request goes to the ports of other programs Chromium lists (22, 25, 6000 ...).
- **Tested:** `tests/integ/net` (blocked, too_many_redirects, http_error, a
  certificate nobody known signed and one that names another host),
  `tests/integ/script-net` (the refusals, each with Chromium's console line),
  `tests/integ/script-cors` (two servers of two origins, over HTTP/1.1 and
  HTTP/2: what each answer lets a page read, and what each server was sent,
  against Chromium's; hostile heads, a thousand redirects, a URL of 10 MB),
  `tests/integ/net-h2` (a body past 32 MB over HTTP/2, a reset stream, a
  GOAWAY, a stalled stream), `tests/exec/png_decode`, `tests/exec/net_url`,
  and `tests/exec/net_hpack`, `net_h2` and `net_zstd`, each with blocks,
  conversations or frames broken at random, under valgrind.

## 4. The profile

The keeper writes six declared kinds of fact, and only from named commands. A
profile query is checked to be read-only before it runs: only the profile's
own predicates and pure tests. A private session uses a memory store, and
never opens the profile's directory. The profile lives in its own process and
store, so no page snapshot holds it and the reasoner cannot read it.
**Tested:** `tests/integ/profile`, where the profile's files are byte-identical
after a private session and a writing query is refused.

## 5. Memory and processes

- **Memory safety.** All engine code is cicilang's Safe C, ownership- and
  borrow-checked at compile time (`tests/safe`: six refusals). ccllib vectors
  stop the program at an index past their end rather than read past it. Store
  handles are checked by generation. The exec gate runs every exec test,
  fuzzer included, under valgrind.
- **Processes.** The reasoner and the keeper are started with `fork`/`execv`
  and an argument vector, never through a shell. A goal or a URL is one
  argument, whatever it holds. The session's work directory is made `0700`.
- **The sandbox** (12i, `src/rt/amb_proc.c`). The reasoner and the keeper run
  with limits (address space, processor time, open files, a file's size, no
  core), in a network namespace with no device, writing beneath one directory
  alone (Landlock), under a syscall filter that ends them at a call they have
  no use for: no socket, no new process, no signal to the engine. `ambitious
  sandbox` tries each on this machine and says what holds; `AMB_SANDBOX=0`
  turns it off. **Tested:** `tests/integ/sandbox`.

## Fixed by this audit

| what | before | now |
|---|---|---|
| markup nested 100,000 deep | the engine crashed (`SIGSEGV`: layout, paint and the accessibility tree recurse) | the parser keeps the DOM within 512 open elements, as Blink's does (`tests/exec/hostile`) |
| a selector nested 20,000 deep (`:is(:is(...))`) | crashed | nesting is bounded at 16; past it nothing matches |
| descendant combinators made to backtrack (`div div ... p` over 400 divs) | exponential time | a match past its first 256 tests of a compound (or of a selector longer than 512 bytes) keeps what it finds, for the whole cascade (`src/css/match.c`, 12bd): no test is made twice; each match has 4,096 of its own, and those that run out share 4 million more a cascade |
| a sheet's `@media` (`@supports`, `@layer`, `@scope`, `@container`) nested 100,000 deep | crashed (12bd found it) | a rule is read a thousand blocks deep, and what is deeper is passed over |
| the `&`s of a nested rule, fifty thousand in one compound or one argument, under a parent of 200 KB (a page of 250 KB) | what they stand for was written out for each: 6.3 GB, then abort | a rule's selectors stop at 256 KB once their `&`s are written out, a single one's as a list's, and a sheet's at 16 MB in all: the rule is dropped, the page's peak is @@MEM@@ MB |
| forty thousand comments in one compound (240 KB) | read in quadratic time, 8 to 12 s | read once: 0.04 s |
| ten `:is()` lists of 250 classes, more keys than the rules' index had places | the index never found a free one: no end | the index grows as it fills: 0.03 s |
| sixty rules nested in a list of ten thousand classes, over five thousand elements | each selector's text read again for each element: 32 s | a long selector is read once a cascade: about 1 s |
| a snapshot past 16 MiB | the reasoner exited 1 and said nothing | read a line at a time; a failed command says so |

## What is not done

- **The engine itself is not confined.** It reads what the network sends with
  the rights of the user who runs it. Safe C's checks (section 5) are the only
  wall there, where Chromium also puts a site's process in a sandbox.
- **What a server or a page asks a browser to refuse is not refused**, each
  measured beside Chromium 159, which does: `Content-Security-Policy`, a
  frame's `X-Frame-Options`, a script sent as `text/plain` with `nosniff`, a
  script whose `integrity` does not match, an insecure script of a secure page
  (the rules' `net_mixed_content/2` names it, nothing stops it).
- **No private-network rule.** A page may make the engine connect to any host
  and to any port but Chromium's refused ones, `localhost` included: its images,
  scripts and frames are fetched from there, and its scripts can send a `POST`
  there, though they cannot read the answers. What goes out unasked is what a
  form could send (in `no-cors` mode a `Content-Type: application/json` is held
  back since 12bo); anything else waits for the server's yes to a preflight. A
  server of this machine that acts on a plain `POST` must still ask for a token.
  Chromium asks its user before a public page reaches a local address; there is
  nobody here to ask.
- **No limit on a script's work.** A loop that never ends holds the run until
  it is stopped from outside, so an agent calls Ambitious under `timeout`. A
  script that keeps all it makes takes all the memory there is or, under
  `ulimit -v`, all it is given, and then the program aborts with no message.
  Timers that never end do end: a page's run for ten seconds of its own time.
