export const meta = {
  name: 'ambitious-interfaces',
  description: 'The interface table every Web API package builds on (12at item 1): built, attacked by two reviewers, repaired',
  phases: [
    { title: 'Build', detail: 'one agent, in its own worktree' },
    { title: 'Attack', detail: 'two fresh agents: semantics with real libraries; speed, memory and hostile scripts' },
    { title: 'Repair', detail: 'the confirmed defects fixed, the gates run again' },
  ],
}

const RULES = args.rules, BRIEF = args.brief, S = args.scratch, KEY = '12at-interfaces'
const intro = `Read ${RULES} first: it holds the working rules for every package (language, building, testing, measuring, finishing). Follow them exactly.`

const BUILD = {
  type: 'object',
  properties: {
    worktree: { type: 'string', description: 'absolute path of your worktree (git rev-parse --show-toplevel)' },
    branch: { type: 'string' },
    commit: { type: 'string', description: 'the last commit, full hash (a READY one)' },
    gates: { type: 'string', description: 'the eight stages as they printed (GREEN or RED each), and when the full run was' },
    done: { type: 'array', items: { type: 'string' }, description: 'each part finished, with its measured result' },
    remains: { type: 'array', items: { type: 'string' } },
    counts: { type: 'string', description: "tools/bench/idl.js -d's last line, before and after" },
    cost: { type: 'string', description: 'each timing of the brief, before and after' },
    design: { type: 'string', description: 'the shape you chose, where it differs from the recommended one and why; how a package adds a member (the text at the head of the header)' },
    libraries: { type: 'array', items: { type: 'string' }, description: 'each library tried: runs as in Chromium, or what it lacks' },
    merge_risks: { type: 'array', items: { type: 'string' } },
  },
  required: ['worktree', 'branch', 'commit', 'gates', 'done', 'remains', 'counts', 'cost', 'design', 'libraries', 'merge_risks'],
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
          expected: { type: 'string', description: "Chromium's answer, as measured" },
          actual: { type: 'string', description: "Ambitious's answer, as measured" },
          kind: { type: 'string', enum: ['wrong-result', 'regression', 'crash-or-memory', 'slow', 'doc-claim-false', 'test-too-loose', 'hard-to-extend'] },
          severity: { type: 'string', enum: ['high', 'medium', 'low'] },
        },
        required: ['title', 'repro', 'expected', 'actual', 'kind', 'severity'],
      },
    },
    probed: { type: 'string', description: 'what you tried that held, briefly' },
    gates: { type: 'string', description: 'what you ran of the gates, GREEN or RED each' },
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
const b = await agent(`${intro}

You build package **12at's item 1, the interfaces**. Your brief is ${BRIEF}: read it whole. Six packages wait for it, so make the READY commit as soon as the table, the lookup order and the reflection are right and all eight stages are GREEN; what is left of the brief goes into a second READY commit.`,
  { label: `build:${KEY}`, phase: 'Build', isolation: 'worktree', schema: BUILD })
if (!b) return { build: null }

const LENSES = [
  { key: 'semantics', text: `Your lens: is it what Chromium does? Web IDL's rules (lookup order, named and indexed properties, unforgeable, replaceable and forwarded attributes, receivers, inheritance across every interface there is, iframes' realms), scripts that patch, shadow, wrap, freeze, proxy or subclass, custom elements of every kind, and real libraries from npm (React 19, Vue 3, Svelte 5, lit, jQuery, zone.js, DOMPurify, Alpine, htmx, MobX, core-js, others you choose; in ${S}/attack-${KEY}-semantics/, never in the repository), each page's console held to Chromium's. A library that stops for a member not implemented yet is no defect of this package: list it under "probed".` },
  { key: 'cost', text: `Your lens: what does it cost and can it break? Time each operation of the brief's list before (${args.main}, main's build of the commit the branch began at) and after, a page's set-up, a page with 100,000 nodes read through every accessor, memory; the collector at every chance; valgrind; hostile scripts (a prototype changed inside a getter that is running, interfaces deleted from the window, a million reflective looks, deep prototype chains, accessors that throw, recursion through getters and setters, the prototype of an interface's prototype replaced); read the diff for stale borrows, unbounded work and tests loosened to pass; and add one invented interface with an attribute, a method, a constant and a reflected attribute by following the header's instructions alone: say what was unclear or took more than it says (kind "hard-to-extend"), then take it out again.` },
]
phase('Attack')
const attacks = (await parallel(LENSES.map((l) => () => agent(`${intro} One difference: you are not building; you are trying to break finished work, so do not commit, and leave no change behind.

Package ${KEY} of Ambitious is finished in the worktree ${b.worktree} (branch ${b.branch}, commit ${b.commit}). Make yourself a copy to work in, so that you and another reviewer do not disturb each other: git worktree add --detach ${S}/attack-${KEY}-${l.key}/tree ${b.commit}, then cp -a ${b.worktree}/build into it if make -q agrees there, else build it with make -j2. Its author claims:
${b.done.map((d) => '- ' + d).join('\n')}
and says this remains: ${b.remains.join('; ') || 'nothing'}. Cost: ${b.cost}. Design: ${b.design}
What it was asked for is in ${BRIEF}.

${l.text}

Do not trust the claims: write your own probes, different from the fixtures already there, run each in Chromium 159 (tools/bench/console.js) and in Ambitious, and compare. Report only defects you reproduced, each with both measured answers; keep your probes in ${S}/attack-${KEY}-${l.key}/. When you are done, remove your worktree (git worktree remove --force).`,
  { label: `attack:${l.key}`, phase: 'Attack', schema: ATTACK })))).filter(Boolean)

const real = attacks.flatMap((a) => a.defects).filter((d) => d.severity !== 'low' || d.kind === 'doc-claim-false' || d.kind === 'hard-to-extend')
if (!real.length) return { build: b, attacks, repair: null }
phase('Repair')
const r = await agent(`${intro}

You repair package ${KEY} in its worktree ${b.worktree} (branch ${b.branch}, commit ${b.commit}): cd there, work and commit there. Its brief is ${BRIEF}. main may have moved on (the package's first READY commit is merged there, other packages too): merge main first. Two reviewers found these defects, each with a reproduction and both answers (some may be the same defect):
${JSON.stringify(real, null, 1)}

Reproduce each before you touch anything (a reviewer can be wrong: say so if one does not hold). Fix the cause, not the symptom; add the reproduction to the package's fixtures. What cannot be fixed within the package goes into docs/limitations.md, exactly. Then run all eight stages, and commit (a READY commit: the rules say how).`,
  { label: `repair:${KEY}`, phase: 'Repair', schema: REPAIR })
return { build: b, attacks, repair: r }
