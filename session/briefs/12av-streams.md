# 12av: streams, and bodies that are streams

Needs 12at's items 1 (the interface table), 2 (aborting) and 3 (`Blob`, `structuredClone`) on `main`; what it moves through ports needs 12aw's. `tests/chromium.idl` has every interface, member, length and
flag. You own every `Readable*`, `Writable*` and `Transform*` interface, the two queuing strategies, `TextDecoderStream`, `TextEncoderStream`, `CompressionStream`, `DecompressionStream`, `body` of
`Request` and `Response`, `Blob.stream()`, `FileReader`.

**Today** `ReadableStream is not defined`, and `response.body` is not there: code that reads an answer piece by piece (chat pages, `for await (const chunk of response.body)`, wasm and tar loaders) stops.

**Measured**, Chromium 159: `12av/streams.html` beside this file (serve the directory on 127.0.0.1), its console in `12av/streams.chromium`, the same each run. Its words are Chromium's own and not V8's or node's: a
closed reader, a locked stream, a body already read. Note `write failed` before `abort done` before `closed failed`, a pull asked again after each enqueue while the desired size is above 0, the empty third
answer of a decoder that has nothing to say.

In order of value:

1. **The Streams Standard** (streams.spec.whatwg.org) as it is written, its abstract operations by their names, over the engine's promises, in a unit of its own: default and byte streams, both readers, controllers, `tee`
   (its two forms), `pipeTo` and `pipeThrough` with every option and their order of closing, errors and aborting, async iteration with `preventCancel`, writers, back pressure, transforms with `cancel`. The numbers of
   microtasks are observable: hold the order of `then`s to Chromium's, not only the values.
2. **Bodies**: `Response` and `Request` made from a stream and read as one, `body`, `bodyUsed`, `clone` as a tee, a network answer as a byte stream whose chunks come as the loader has them (the loader reads an answer whole today:
   chunks of its reads are right, and an endless answer must end with the page's time and memory limits, not hang), `fetch` with `signal` errored while reading, `duplex: 'half'`.
3. **`Blob.stream()`**, `FileReader` with its events and states, `TextDecoderStream` and `TextEncoderStream` over the engine's codecs, `CompressionStream` and `DecompressionStream` (`gzip`, `deflate`, `deflate-raw`, `br`, `zstd` where Chromium
   159 has them) over the loader's own decoders and zlib.
4. **Transferring** a stream through `postMessage` and `structuredClone`.

**Watch for**: recursion (a source whose `pull` enqueues at once a million times must not grow the C stack), a chunk's buffer detached while it is read, `respond()` with more bytes than were asked for, a stream kept alive by nothing but
its own pending read, and what a stream costs: a pipe of 1 MB in 1 KB chunks beside node 22's time.

Gates: the page above and a page an item with Chromium's console, again with a collection at every chance; web-platform-tests' `streams/` (from GitHub into the scratchpad only) counted beside Chromium's own passes, every
difference named; from npm in the scratchpad only: `web-streams-polyfill`'s tests, `@microsoft/fetch-event-source`, `eventsource-parser`.
