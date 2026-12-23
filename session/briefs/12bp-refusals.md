# 12bp: what a browser refuses, and what stops a script

After 12bo (both work in `src/net/net.c`, `src/script/fetch.c` and the module scripts). `docs/security.md`, "What is not done", is the list this package
closes. Measured on 2026-12-23 with `12bp-prot.py` (local servers, one over TLS: make `c.pem` and `k.pem` with openssl first) and `12bp-cr.js` (Chromium's console):

| a page with | Chromium 159 | Ambitious |
|---|---|---|
| `Content-Security-Policy: script-src 'none'` and an inline script | refused, a console line | runs it |
| a script whose `integrity` does not match | refused, a console line with the digest computed | runs it |
| a `text/plain` script sent with `nosniff` | refused, a console line | runs it |
| a frame that says `X-Frame-Options: DENY` | an error page, a console line | shows it and runs its scripts |
| an `http:` script on an `https:` page (not of a loopback address, which is trusted) | blocked, "Mixed Content: ..." | runs it; `net_mixed_content/2` names it |
| redirects | 19 followed, the 20th `ERR_TOO_MANY_REDIRECTS` | 5 followed |
| `document.referrer` | `""` or the address | undefined |
| a script that never returns, one that fills memory | asks its user; the tab ends at some 4 GB | runs for ever; aborts with no message when the memory it may have is gone |

1. **Content-Security-Policy**, headers and `<meta>`, several at once, report-only too: every fetch directive (`default-src`, `script-src` with `-elem` and `-attr`, `style-src`, `img-src`,
   `connect-src`, `frame-src`, `font-src`, ...), nonces, hashes, `strict-dynamic`, `unsafe-inline`, `unsafe-eval` (the engine's `eval` and `Function`), `base-uri`,
   `form-action`, `frame-ancestors`, `sandbox`, `upgrade-insecure-requests`; the `securitypolicyviolation` event; Chromium's words for each. `Trusted Types` last, if at all.
2. **`integrity`** (sha256, sha384, sha512, several, the strongest counts; needs CORS for another origin) for scripts, modules, style sheets and `preload`; **`nosniff`** and the types a classic
   script and a style sheet may have; opaque response blocking (ORB) for `no-cors` requests.
3. **`X-Frame-Options`**; **mixed content**: scripts, frames, `fetch`, fonts blocked, images upgraded, as Chromium does, trusted origins excepted.
4. **`Referrer-Policy`** (header, `<meta>`, `referrerpolicy`, `rel=noreferrer`), `document.referrer`; `Strict-Transport-Security`, kept in the profile; Chromium's redirect limit.
5. **A script's limits.** A budget of time for one task and of memory for one page, off unless asked for in a private run of a person, on by default for the commands an agent calls (decide from what each command
   is for, and write it down): past it the script ends, an error the console and `script_error` facts report, and the page as it stands is laid out and printed. In place of an abort with no message, V8's
   heap limit as V8 words it. It must not cost the interpreter's loop anything measurable (the collector's turn of a loop is the place to look).
6. The facts and rules: what was refused, by which policy, and `why` over it; `advise` for a page whose own policy breaks it.

Gates: one page a directive, whole consoles against Chromium's, over HTTP/1.1, HTTP/2 and TLS; policies malformed on purpose; what an ordinary page costs before and after.
