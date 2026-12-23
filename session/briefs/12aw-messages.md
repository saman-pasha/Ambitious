# 12aw: messages, workers, tasks by priority

Needs 12at's items 1 (the interface table), 2 (events, aborting) and 3 (`structuredClone` with its transfers, `Blob` and its URLs) on `main`. `tests/chromium.idl` has every interface, member, length and flag.
You own `MessageChannel`, `MessagePort`, `BroadcastChannel`, `Worker`, `SharedWorker`, the workers' globals (`WorkerGlobalScope`, `DedicatedWorkerGlobalScope`, `SharedWorkerGlobalScope`,
`WorkerNavigator`, `WorkerLocation`), `ServiceWorkerContainer` and its kin, `Scheduler`, `TaskController`, `TaskSignal`, `LockManager`, `Lock`; `window.postMessage` is there (`src/script/frames.c`)
and moves onto your one message path.

**Today** none of them exists, so React's scheduler falls back to timers, and a page that starts a worker stops at `Worker is not defined`.

**Measured**, Chromium 159: `12aw/messages.html` beside this file with its worker files, its console in `12aw/messages.chromium` (serve the directory on 127.0.0.1: `python3 -m http.server`, then
`node cr-console.js URL 900`). Three runs: everything one document does itself keeps its order (microtasks, `postTask` by priority, each port's messages, timers); what comes from another thread moves.
Chromium runs `scheduler.yield()`'s rest before a port's first message and a `user-visible` task after the timers of 0 ms already due. On a `file:` page every worker but a blob's or a
data URL's is refused: `Failed to construct 'Worker': Script at 'file:///...' cannot be accessed from origin 'null'.`

In order of value:

1. **`MessageChannel` and `MessagePort`**: one task a message on the event loop (`sh_task`'s queue in virtual time; a message costs no time), `onmessage` starting the port, `start()`, `close()` and its event,
   ports as transferables through ports and windows, messages held till a port starts, `messageerror`; a port with a listener keeps its peer alive while either can be reached (a gate for the collector: a cycle
   of two ports with nothing outside must go).
2. **`Worker`**: a realm of its own (`frames.c` shows how further VMs share one loop) with a worker's globals and none of the window's, classic scripts and modules, `importScripts` (loads at once, the
   caller's encoding and errors), blob and data URLs, `name`, `close()`, `terminate()`, its timers, `fetch`, `XMLHttpRequest` with synchronous sends, `crypto`, `performance`; an uncaught error to the worker's `onerror`, then the `Worker`'s
   (`Uncaught RangeError: from the worker`, file, line, column, `error` null), then the page's console; workers of workers. A worker runs in turns with the page on the one clock; one that never
   ends its turn is stopped as an endless script of the page is (12bp's limit), and `Atomics.wait` in it runs the others until it is woken or its time is over.
3. **`scheduler`**: `postTask` with its three priorities, `delay`, `signal` and `TaskController.setPriority`, `yield()`; their place among timers and messages as measured.
4. **`BroadcastChannel`** between documents and workers of one origin; **`navigator.locks`** (modes, `ifAvailable`, `steal`, `signal`, `query`).
5. **`SharedWorker`** (one a name, URL and origin), **`navigator.serviceWorker`** as a page sees it on a first visit: `register()` loads, checks and installs the script (its `install` and `activate` events, `ready`),
   `controller` null, no fetch taken over; its errors on `file:` and across origins in Chromium's words.
6. The reasoner: each worker a script run with its own console lines (`ambitious script` names it), the rules of `prolog/amb` told that a worker reads or sends what it does.

**Watch for**: the memory of a VM each (a page with 32 workers), the page's end (a worker with nothing left to do ends the wait), a worker started by a script the page no longer has, faults on hostile
input: a message with a million ports, a worker that starts itself, `terminate()` inside a message's own handler.

Gates: a page an item with Chromium's console, again with a collection at every chance (`AMB_GC_STRESS`); from npm in the scratchpad only: React's `scheduler` with its real `MessageChannel` path, `comlink`, `pdfjs-dist`'s
worker start, `partytown` if time allows.
