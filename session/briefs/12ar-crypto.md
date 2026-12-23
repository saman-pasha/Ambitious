# 12ar: Web Crypto

Needs 12at's items 1 (the interface table) and 2 (`DOMException`) on `main`; item 3 gives `crypto.getRandomValues` and `randomUUID`: hold them to the page below and own them from then on. `tests/chromium.idl` has every
member, length and flag. You own `Crypto`, `SubtleCrypto` and `CryptoKey`.

**Today** `crypto is not defined`: login pages (PKCE's `digest('SHA-256')` of a verifier), session and analytics scripts, `uuid`, `jose` and `nanoid` stop at it. A React or Next.js page with a login does.

**Measured**, Chromium 159: `12ar/crypto.html` with its test keys `12ar/keys.js` (serve the directory on 127.0.0.1; made for the page, used nowhere else), its console in `12ar/crypto.chromium`, 180 lines, the same each
run. Read it whole before you design: what Chromium does is not what the standard says in many places. Of note:
- the algorithms are SHA-1/256/384/512, HMAC, AES-CTR/CBC/GCM/KW (128 and 256 bits: 192 is refused), ChaCha20-Poly1305, RSASSA-PKCS1-v1_5, RSA-PSS, RSA-OAEP, ECDSA and ECDH on P-256/384/521, Ed25519, X25519, HKDF, PBKDF2,
  ML-DSA-44/65/87, ML-KEM-768/1024 and MLKEM768-X25519; no SHA-3, Argon2, Ed448, X448, AES-OCB or SLH-DSA. `SubtleCrypto.supports` says so, by operation;
- three kinds of words: the arguments' (`Failed to execute 'digest' on 'SubtleCrypto': Algorithm: Unrecognized name`, `AesKeyGenParams: length: Missing required property`), the operations' own (`The "iv" has an unexpected
  length -- must be 16 bytes`), and none at all (`OperationError: ` for text that does not decrypt);
- a promise is settled when the call returns, a megabyte's digest too: its `then` runs before a microtask queued after the call;
- a key's `algorithm` and `usages` are one object each, not frozen, and changing them does not change the key; usages come back in the standard's order; a key can be cloned;
- PKCS#8 of an elliptic key carries its public point; a JWK's members come in the alphabet's order; RSA's length is rounded to what BoringSSL makes (1000 asked, 896 made).

In order of value:

1. **What pages call most**: `digest`, HMAC, AES-GCM and AES-CBC, PBKDF2 and HKDF, `importKey` and `exportKey` of `raw` and `jwk`, `generateKey` of secrets, with every check and its words; `isSecureContext`, and `crypto.subtle`
   undefined on a page over plain http that is not of this machine.
2. **Signatures and agreement**: RSA's three, ECDSA, ECDH, Ed25519, X25519, their keys as `spki`, `pkcs8`, `raw` and `jwk`, `getPublicKey`, `wrapKey` and `unwrapKey`.
3. **The newer ones** where the machine's OpenSSL has them (ML-KEM and ML-DSA came with 3.5: ask it at run time, and let `supports` say what is there; note in `docs/limitations.md` what is not).

**How**: a unit of its own (`src/script/crypto.c`, `src/script/idl/crypto.pl`) over OpenSSL's `EVP` calls. libcrypto is linked already; `src/net/net.c` declares by hand the few functions it uses, do the same. A key's bytes live
in the unit's own memory, not in the page's: wiped with `OPENSSL_cleanse` when the key is collected, never in a snapshot, a fact, the console or an error's words. Random bytes come from `RAND_bytes`, refused when it fails,
never from `Math.random`'s state.

**Watch for**: comparing a MAC or a tag in constant time (`CRYPTO_memcmp`); PKCS#1 v1.5 decryption, which Web Crypto does not have, must not come in by the back door; ECDSA's signature is r and s side by side in Web Crypto and DER
in OpenSSL; hostile input everywhere: a DER of a megabyte of nested tags, an RSA modulus of a million bits, PBKDF2 with 4,294,967,295 turns (a page's time limit must end it), an `ArrayBuffer` detached by a getter between the check
and the copy, a buffer that a worker or a getter changes while it is read (copy first), lengths near 2^32 on every multiplication.

Gates: the page above and a page an item with Chromium's console, again with a collection at every chance and under valgrind; the known answers of the RFCs (4231, 5869, 6070, 7539, 8032, 7748, NIST's GCM and Wycheproof's files
from GitHub into the scratchpad only), every refusal of Wycheproof's `invalid` cases kept; from npm in the scratchpad only: `jose`'s and `uuid`'s own tests, `@peculiar/webcrypto`'s vectors; web-platform-tests' `WebCryptoAPI/`
counted beside Chromium's own passes, every difference named.
