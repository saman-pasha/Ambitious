export const meta = {
  name: 'ambitious-wave-1',
  description: 'Three packages of Ambitious (CSS nesting, box sizing and tables, JS stacks), each built, attacked, repaired',
  phases: [
    { title: 'Build', detail: 'one agent per package, each in its own worktree' },
    { title: 'Attack', detail: 'a fresh agent per package tries to break it against Chromium or node' },
    { title: 'Repair', detail: 'the confirmed defects fixed, the gates run again' },
  ],
}

const RULES = args.rules
const intro = `Read ${RULES} first: it holds the working rules for every package (language, building, testing, measuring, finishing). Follow them exactly.`

const PACKAGES = [
  {
    key: '12bd-css-nesting',
    prompt: `${intro}

You build package **12bd, CSS Nesting and the cascade's leftovers in scoped trees** (src/css/css.c; the CSSOM in src/css/cssom.c and src/script/cssom.c already reads and writes nested rules as Chromium does, so take its reading as the reference for what nested syntax is). docs/limitations.md's CSS row lists what is missing. In order of value:

1. Nested style rules in the cascade: \`.a { & .b { } }\`, \`.a { .b & { } }\`, \`&.x\`, \`& + &\`, relaxed nesting (\`.a { .b { } }\`, \`.a { p { } }\`: a nested selector with no & is a descendant of &), selector lists, \`&\` in :is()/:not()/:has(), \`&\` at the top level (:scope), deep nesting, and the specificity of & (the most specific of the parent's list, as :is()). A nested selector Chromium drops is dropped alone.
2. Nested declarations: declarations after a nested rule keep their place in the order of appearance; grouping rules inside a style rule (\`@media\`, \`@supports\`, \`@container\`, \`@layer\`, \`@scope\`, \`@starting-style\`) with bare declarations and nested rules in them.
3. Nested rules everywhere styles come from: linked, @import'ed, adopted and shadow trees' sheets, rules added through the CSSOM (insertRule, nested CSSStyleRule.style), and the reasoner's explanations (css_explain and css_lost name the nested rule and its selector sensibly: look at how the facts name rules now and choose the most useful form).
4. The scoped-tree leftovers of the same row: \`:host\` inside :is(), :where() and :not(); a rootless @scope at a shadow tree's top; tree-scoped names (@keyframes, @font-face, @counter-style, @property) and cascade layers ranked per tree. Do as many as measure cleanly.

The cascade's speed matters: a page without nesting must cost what it costs today (rule buckets, the ancestor Bloom filter: PLAN.md's performance notes; measure a large page before and after). Do not add new CSS properties: others are adding rows to the property table.`,
  },
  {
    key: '12be-boxes-tables',
    prompt: `${intro}

You build package **12be, sizing by ratio and the tables' and floats' leftovers** (src/layout/layout.c, with src/css/css.c's property table and contracts/css.pl). docs/limitations.md's Layout and CSS rows list what is missing. In order of value:

1. \`aspect-ratio\` (CSS Sizing 4, 4): computed values; blocks with an auto width or height, box-sizing, min/max interplay, min-height: auto from the content; inline-blocks, floats, absolutely positioned boxes with insets, flex items (their automatic minimum size too), grid items (stretched or not); replaced elements (\`auto && <ratio>\`: an img with and without a natural ratio). Measure each class in Chromium first: it is used on nearly every modern page.
2. Floats between two blocks whose margins collapse, with no white space after them, go below the collapsed margin; Chromium places them after the first block's own margin (tests/pages/floatorder.html's neighbours; the clause is in docs/limitations.md). Find Chromium's rule (LayoutNG's unpositioned floats and margin struts), including at a parent's start, with clearance, and inside BFC roots.
3. Tables: \`visibility: collapse\` on rows, row groups and columns takes them out as Chromium does; percentage heights of rows, row groups and cells; the \`rules\`, \`frame\` and \`cellpadding\` attributes; a right-to-left table's columns run from the right.
4. \`text-align-last\`, \`tab-size\`, and \`text-indent\`'s hanging and each-line, if time allows.

Add properties to the cascade's table where they are needed (CSS_NPROPS and contracts/css.pl with them); keep your rows together so that a merge with other packages' rows is easy. A page that uses none of this must lay out exactly as today.`,
  },
  {
    key: '12bf-js-stacks',
    prompt: `${intro}

You build package **12bf, errors' stacks and deep recursion, as V8 has them** (src/js/; the page's side in src/script/ where uncaught errors are printed). docs/limitations.md's JavaScript row lists what is missing. In order of value:

1. \`Error.prototype.stack\` as node writes it: the header line (name and message, as V8 builds it at construction), then \`    at f (file:line:col)\` frames with V8's forms: plain functions, methods (\`Object.m\`, \`Class.m\`, \`Class.static\`), \`new C\`, anonymous functions, arrow functions, getters and setters (\`get x\`), async frames, eval frames, native frames (\`at Array.map (<anonymous>)\`), module code and top level. \`stack\` is an own accessor or data property as V8's (measure \`Object.getOwnPropertyDescriptor\`), \`Error.stackTraceLimit\`, \`Error.captureStackTrace(obj, fn)\`, \`Error.prepareStackTrace(err, sites)\` with CallSite's methods, DOMException-like host errors untouched. The engine records a function's line today, not a call's position: record positions per call with small cost (measure compile time and memory on a large library before and after; a program that never reads a stack must not run slower in the interpreter: benchmark).
2. Uncaught errors in a page's console: what Chromium prints for a thrown Error's stack (measure with tools/bench/console.js; keep every existing console fixture's answer).
3. Recursion through natives (a \`map\` callback that recurses, a getter that reads a getter, JSON.stringify's toJSON, Array.prototype.sort's comparator, Proxy traps, valueOf) as deep as node's (some 2,500 through map and 5,800 through getters; we throw at 400): the interpreter's C frame per nested run is about 5 KB; make it smaller or run natives' callbacks on the VM's own frames, and set the limit from the machine's stack so that no page can crash the process. The RangeError's message stays V8's.
4. \`Array.fromAsync\`, and the parser's leftovers in the same row (duplicate exports, a module's function with a var's name, \`-->\` and \`<!--\` in modules, reserved words imported as names, an octal escape in a strict property key, sloppy code's function as an if's branch in a block of its own: Annex B.3.4).

Hold everything to node (tests/js/NAME.js with NAME.expect from node), and keep the engine's speed: run the benchmarks docs/performance.md names for the script engine before and after.`,
  },
]

const BUILD = {
  type: 'object',
  properties: {
    worktree: { type: 'string', description: 'absolute path of your worktree (git rev-parse --show-toplevel)' },
    branch: { type: 'string' },
    commit: { type: 'string', description: 'the last commit, full hash (a READY one)' },
    gates: { type: 'string', description: 'the eight stages as they printed (GREEN or RED each), and when the full run was' },
    done: { type: 'array', items: { type: 'string' }, description: 'each feature finished, with its measured result (N of M regions, values, lines against Chromium or node)' },
    remains: { type: 'array', items: { type: 'string' } },
    cost: { type: 'string', description: 'measured cost on ordinary pages or programs, before and after' },
    drift: { type: 'array', items: { type: 'string' }, description: 'stored fixtures Chromium 159 answers differently today' },
    findings: { type: 'array', items: { type: 'string' }, description: 'toolchain findings added to REPORT.md' },
    merge_risks: { type: 'array', items: { type: 'string' }, description: 'files and places another package may also touch' },
  },
  required: ['worktree', 'branch', 'commit', 'gates', 'done', 'remains', 'cost', 'merge_risks'],
}
const ATTACK = {
  type: 'object',
  properties: {
    defects: {
      type: 'array',
      items: {
        type: 'object',
        properties: {
          title: { type: 'string' },
          repro: { type: 'string', description: 'a complete page or program, or the path of one you wrote' },
          expected: { type: 'string', description: "Chromium's or node's answer, as measured" },
          actual: { type: 'string', description: "Ambitious's answer, as measured" },
          kind: { type: 'string', enum: ['wrong-result', 'regression', 'crash-or-memory', 'slow', 'doc-claim-false', 'test-too-loose'] },
          severity: { type: 'string', enum: ['high', 'medium', 'low'] },
        },
        required: ['title', 'repro', 'expected', 'actual', 'kind', 'severity'],
      },
    },
    probed: { type: 'string', description: 'what you tried that held, briefly' },
    gates: { type: 'string', description: 'the eight stages as you ran them yourself, GREEN or RED each' },
  },
  required: ['defects', 'probed', 'gates'],
}
const REPAIR = {
  type: 'object',
  properties: {
    commit: { type: 'string' },
    gates: { type: 'string' },
    fixed: { type: 'array', items: { type: 'string' } },
    not_fixed: { type: 'array', items: { type: 'string' }, description: 'each with why, and where docs/limitations.md now says so' },
  },
  required: ['commit', 'gates', 'fixed', 'not_fixed'],
}

phase('Build')
const results = await pipeline(
  PACKAGES,
  (p) => agent(p.prompt, { label: `build:${p.key}`, phase: 'Build', isolation: 'worktree', schema: BUILD }),
  (b, p) => b && agent(`${intro} One difference: you are not building; you are trying to break finished work, so do not commit.

Package ${p.key} of Ambitious is finished in the worktree ${b.worktree} (branch ${b.branch}, commit ${b.commit}). Its author claims:
${b.done.map((d) => '- ' + d).join('\n')}
and says this remains: ${b.remains.join('; ') || 'nothing'}.
What it was asked for:
---
${p.prompt.split('\n\n').slice(1).join('\n\n')}
---
Work in that worktree (cd to it; its build is there: check it is current with make -j2 before trusting it). Do not trust the claims: write your own probes, different from the fixtures already there (combinations, edge sizes, malformed input, deep nesting, huge input, interactions with features that already worked: writing modes, shadow trees, printing the reasoner's facts, zoom, iframes, generators, whatever the package touches), run each in Chromium 159 or node, and compare. Check that pages and programs that do not use the feature behave and cost as before. Read the diff against main (git diff main...HEAD) for memory errors, stale borrows, unbounded work on hostile input, and tests loosened to pass. Run the full gates once. Report only defects you reproduced, each with both measured answers; put scratch probes in /tmp/claude-0/s/892025117140/scratchpad/attack-${p.key}/.`,
    { label: `attack:${p.key}`, phase: 'Attack', schema: ATTACK }).then((a) => ({ b, a })),
  (r, p) => {
    if (!r) return null
    const { b, a } = r
    if (!a) return { key: p.key, build: b, attack: null, repair: null }
    const real = a.defects.filter((d) => d.severity !== 'low' || d.kind === 'doc-claim-false')
    if (!real.length) return { key: p.key, build: b, attack: a, repair: null }
    return agent(`${intro}

You repair package ${p.key} in its worktree ${b.worktree} (branch ${b.branch}, commit ${b.commit}): cd there, work and commit there. A reviewer found these defects, each with a reproduction and both answers:
${JSON.stringify(real, null, 1)}

Reproduce each before you touch anything (a reviewer can be wrong: say so if one does not hold). Fix the cause, not the symptom; add the reproduction to the package's fixtures. What cannot be fixed within the package goes into docs/limitations.md, exactly. Then run all eight stages, and commit (a READY commit: the rules say how).`,
      { label: `repair:${p.key}`, phase: 'Repair', schema: REPAIR }).then((f) => ({ key: p.key, build: b, attack: a, repair: f }))
  },
)
return results
