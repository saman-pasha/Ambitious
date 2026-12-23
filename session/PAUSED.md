# Work paused, 2026-12-23 23:46 UTC

The user asked to push everything and to pause until told otherwise. All agents, builds, tests and servers were stopped.
Nothing starts again before the user says so.

- `main` is `05ea3eb`: all eight stages of `make test` were GREEN on it; it has everything that is finished.
- This branch holds the unfinished work. **None of it is finished, and what is described below as "not built" or "not run" is just that.**
  Each package's last state is one of this commit's parents; the README at the root says which. Where a package had changes not
  committed yet, they are in one commit on top of its own, called "Safety copy of ...".
- `session/` has the briefs, the scripts, the agents' rules (`conventions.md`), and in `session/evidence/` the measurements, one archive a
  folder (`tar xf NAME.tar.xz`): probe pages with Chromium's answers beside ours.

## To take a package up

    git fetch origin claude/lucid-keller-u34ns3
    git worktree add -b NAME ../NAME HASH          # the hash from the README
    git log -3 --stat HEAD                         # a "Safety copy of" commit on top: undo it with git reset --soft HEAD^ if wanted

The scripts name the folder they were used in (`S=/tmp/claude-0/s/.../scratchpad`): set it first. The toolchain is made by `toolchain/`
as on `main`. In the same session the workflows can be resumed from where they stopped: 12bo `wf_c0d6a771-db9`, 12bt `wf_d1bf9078-a3b`,
12at-2 and 12at-3 `wf_97a3cc4f-e64` (all three `wave.js`), 12bd, 12be, 12bf `wf_fa78e159-54e` (`wave1.js`), 12at-1's repair
`wf_bb187a69-946` (`wave2a.js`), the reviewers of 12bw `wf_9ef2eb6e-5ae` (`attack.js`). Otherwise start them anew from the branches.

## Where each package stopped

**12bw-repair** (branch `names`): scripts see the page as far as the parser has read it; custom elements; slots kept as the page changes.
Main is merged in. The build of the merge was stopped half-way, so nothing has run on this state. Before the merge: 0 to 3 of 300
lines of random slot pages differed from Chromium; 2,000 components took 0.24 s (main: about 25 s of processor time).
Next: build; `sh tests/run.sh integ script-slots`, `script-custom`, `script-reading`; `slots/t.sh`; goldens of the DOM; the findings
below; the eight stages; `main`, before `fragments`. The words for `dom.h`'s head comment are in `slots/edit-order.py`.

**names-console** (branch `names-bv`, on an older state of `names`): elements as names of the window and the document; the console.
The last cures pass the syntax check only and are not built. On the build before them, of the eleven pages of
`tests/integ/script-names.sh` (no `.expect` yet) five were the same and six differed in one to five places. Next: merge `names`, add `window.status` (Chromium: an own
accessor of the window, enumerable, configurable, a string, '' at first), take objects out of the console's pages where our text of an
object differs by design, build, gate, `PLAN.md`, `docs/limitations.md`, a fresh reviewer.

**12au-fragments** (branch `fragments`): further documents (`createHTMLDocument`, `DOMParser`, a template's own document), attributes as
nodes, several nodes at once, nodes a script keeps in a session. Its merged state was being built; the new `tests/exec` programs have
been neither compiled nor run. Next: build, the pages `frag/a1` to `a9`, `ins*`, `attr`, `cs`, `k1`; 12bo's READY merged first, then main (23
files conflict); where it meets `names`: `custom.c` of `names` wins, every `dom_log_mutation` becomes `dom_logged`.

**12bo-web-apps**: apps rendered in the browser and a page's text (items 1 to 7 written, main merged up to `05ea3eb`). It was gathering
the last differences from its gates before a rebuild; its last commits add the default streams and the observers' calls in one pass.
Next: the rebuild, the gates, the stages, its READY commit; then a fresh reviewer. After it: tell the reasoning session, as promised,
that pages of React apps and `ambitious text URL` are on `main`.

**12at-events** (item 2: `createEvent`, event classes, handlers as text): main merged; six files and the new `focus.c` were being mended.
**12at-platform** (item 3: cookies, performance, idle callbacks, Blob, `structuredClone`, `CSS.supports`): main merged; its build ran.
**12at-interfaces** (item 1) is on `main` whole; two reviewers had just begun on it. One had found: an iterator result whose `value`
getter throws makes `Array.from` go on for ever and eat the memory (core-js's bundle does that); `isConnected` is false for what is
inside a connected shadow tree (cured on 12bo's branch by its account).

**12bt-conditions**: media queries and units are on `main`; item 3 (pseudo-classes, what is a selector) is built and measured, its stages
were running; item 6 (math) is written and not committed: it is the "Safety copy of" commit.

**12bd-css-nesting** (repairs after its reviewer): main merged; escapes, comments and long names mended; new test pages not committed yet.
**12be-boxes-tables** (lines about what does not wrap): a crash of a styled first line was found on `main` too (6 of 12 seeds of its
fuzz abort there) and is cured on the branch but for one site; the plan's and the limitations' entries are written.
**12bf-js-stacks** (item 2: iteration, `for-in`, evals' names, bound functions; a new `math.c`): built and being held to node's answers;
eleven changed files not committed yet. 18 answers of a sloppy direct eval still differ (`evidence/for-12bf`).

## What the three reviewers of 12bw had found when they were stopped

They looked at `5786405`, before the slots were rewritten and before the merge; none had written its report. Their cases are in
`evidence/attack.tar.xz` (`attack/bw/elements/final`, `pages/hand`, `pages/cases`, `rest/pages`), each with Chromium's output and ours.
Every case has still to be run on the present state.

- *A page that never ends:* a script puts a host into its own shadow root (`final/01`, `pause/never-ends-roots-1164.min.html`). 12bo's
  branch refuses that by its commit's account.
- *A page that ends the browser:* `<svg>` followed by about 27,000 pieces of `<![CDATA[x]]>` (26,000 pass, with about 1 GB of memory).
- *Nodes misplaced* where the parser moves the children of misnested formatting elements (`<b>`, `<i>`, `<u>`) after a script in between
  has changed the page (`final/02`, `03b`, `32`; `rest/pages`).
- *Web components,* 38 small pages in `final`, each 1 to 10 lines from Chromium, the names say what about: a body lost, a select's chosen
  content, `document.write` in an attribute's callback, another element made in an upgrade's constructor, a pending upgrade moved,
  a host's children, the order after `innerHTML`, microtasks after a callback, slotchange of declared roots (three pages; the slots have
  been rewritten since), built-in elements extended, `new` before `super()`, `onclick` of a failed element, `observedAttributes` given as a
  set, refusals of `define`, `disabledFeatures`, attributes of a namespace, form callbacks, `whenDefined`, scripts in roots that are put
  in, scripts without an end tag, scripts in SVG, observers, a node put before itself, manual slots declared, `is`, depth 512, a
  frameset that replaces the body.

## The order meant for going on

1. 12bw to `main` (the findings above first), then 12bv, then 12au's first piece; 12bo as soon as it is READY, before 12au.
2. The packages in progress to their READY commits, each attacked by a fresh reviewer, then `main`, all eight stages GREEN each time.
3. Then 12bs, 12bx, 12by, 12bz, 12bm, 12bb, 12ax, 12aw, 12bl, 12ay, 12bp, 12ar, 12av, 12ba, 12az, 12as, 12bc, 12bn, 12bu and the later CSS
   packages; their briefs are in `session/briefs/`.
