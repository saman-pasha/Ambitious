export const meta = {
  name: 'ambitious-packages',
  description: 'Packages of Ambitious, each built from its brief in a worktree of its own, attacked by a fresh agent, repaired',
  phases: [
    { title: 'Build', detail: 'one agent per package, each in its own worktree' },
    { title: 'Attack', detail: 'a fresh agent per package tries to break it against Chromium or node' },
    { title: 'Repair', detail: 'the confirmed defects fixed, the gates run again' },
  ],
}

// args: { rules: conventions.md, scratch: the scratchpad, packages: [{ key, title, brief: a file, first?: what to land first, lens?: what the attacker should look at }] }
const RULES = args.rules, S = args.scratch
const intro = `Read ${RULES} first: it holds the working rules for every package (language, building, testing, measuring, finishing). Follow them exactly.`

const BUILD = {
  type: 'object',
  properties: {
    worktree: { type: 'string', description: 'absolute path of your worktree (git rev-parse --show-toplevel)' },
    branch: { type: 'string' },
    commit: { type: 'string', description: 'the last commit, full hash (a READY one)' },
    gates: { type: 'string', description: 'the eight stages as they printed (GREEN or RED each), and when the full run was' },
    done: { type: 'array', items: { type: 'string' }, description: 'each feature finished, with its measured result (N of M regions, values, lines against Chromium or node)' },
    remains: { type: 'array', items: { type: 'string' }, description: 'each part of the brief not done, and where docs/limitations.md says so' },
    cost: { type: 'string', description: 'measured cost on ordinary pages or programs, before and after' },
    libraries: { type: 'array', items: { type: 'string' }, description: 'each library or real page tried: runs as in Chromium, or what it lacks' },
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

const results = await pipeline(
  args.packages,
  (p) => agent(`${intro}

You build package **${p.key}, ${p.title}**. Your brief is ${p.brief}: read it whole; it is in order of value. Land it item by item: when one is right and all eight stages are GREEN, a READY commit, which is merged into main while you go on with the next.${p.first ? ' ' + p.first : ''} What does not get done goes into docs/limitations.md, exactly.`,
    { label: `build:${p.key}`, phase: 'Build', isolation: 'worktree', schema: BUILD }),
  (b, p) => b && agent(`${intro} One difference: you are not building; you are trying to break finished work, so do not commit.

Package ${p.key} of Ambitious (${p.title}) is finished in the worktree ${b.worktree} (branch ${b.branch}, commit ${b.commit}). Its author claims:
${b.done.map((d) => '- ' + d).join('\n')}
and says this remains: ${b.remains.join('; ') || 'nothing'}. Cost: ${b.cost}.
What it was asked for is in ${p.brief}.

Work in that worktree (cd to it; its build is there: check it is current with make -j2 before trusting it). Do not trust the claims: write your own probes, different from the fixtures already there (combinations, edge sizes, malformed input, deep nesting, huge input, interactions with features that already worked, whatever the package touches), run each in Chromium 159 (tools/bench/console.js, shot.js, boxes.js) or node, and compare.${p.lens ? ' ' + p.lens : ''} Check that pages and programs that do not use the feature behave and cost as before. Read the diff against main (git diff main...HEAD) for memory errors, stale borrows, unbounded work on hostile input, and tests loosened to pass. Run the full gates once. Report only defects you reproduced, each with both measured answers; put scratch probes in ${S}/attack-${p.key}/.`,
    { label: `attack:${p.key}`, phase: 'Attack', schema: ATTACK }).then((a) => ({ b, a })),
  (r, p) => {
    if (!r) return null
    const { b, a } = r
    if (!a) return { key: p.key, build: b, attack: null, repair: null }
    const real = a.defects.filter((d) => d.severity !== 'low' || d.kind === 'doc-claim-false')
    if (!real.length) return { key: p.key, build: b, attack: a, repair: null }
    return agent(`${intro}

You repair package ${p.key} (${p.title}) in its worktree ${b.worktree} (branch ${b.branch}, commit ${b.commit}): cd there, work and commit there. Its brief is ${p.brief}. main has moved on: merge it first. A reviewer found these defects, each with a reproduction and both answers:
${JSON.stringify(real, null, 1)}

Reproduce each before you touch anything (a reviewer can be wrong: say so if one does not hold). Fix the cause, not the symptom; add the reproduction to the package's fixtures. What cannot be fixed within the package goes into docs/limitations.md, exactly. Then run all eight stages, and commit (a READY commit: the rules say how).`,
      { label: `repair:${p.key}`, phase: 'Repair', schema: REPAIR }).then((f) => ({ key: p.key, build: b, attack: a, repair: f }))
  },
)
return results
