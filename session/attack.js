export const meta = {
  name: 'attack-a-built-tree',
  description: 'Fresh reviewers try to break one built tree of Ambitious, each through a lens of its own, against Chromium',
  phases: [{ title: 'Attack' }, { title: 'Check' }],
}
const FINDINGS = {
  type: 'object',
  properties: {
    findings: {
      type: 'array',
      items: {
        type: 'object',
        properties: {
          title: { type: 'string', description: 'the fault in one line' },
          severity: { type: 'string', enum: ['crash', 'wrong', 'regression', 'cost', 'minor'] },
          page: { type: 'string', description: 'absolute path of the smallest page (or command file) that shows it' },
          run: { type: 'string', description: 'the exact command that shows it here' },
          chromium: { type: 'string', description: "Chromium's output, the lines that matter" },
          ours: { type: 'string', description: 'the output here, the lines that matter' },
          cause: { type: 'string', description: 'where in the sources, if you found it: file:line and why; else empty' },
        },
        required: ['title', 'severity', 'page', 'run', 'chromium', 'ours', 'cause'],
      },
    },
    tried: { type: 'string', description: 'what was tried and held, with counts; what was not tried' },
  },
  required: ['findings', 'tried'],
}
const VERDICTS = {
  type: 'object',
  properties: {
    verdicts: {
      type: 'array',
      items: {
        type: 'object',
        properties: {
          title: { type: 'string' },
          real: { type: 'boolean' },
          also_on_main: { type: 'string', enum: ['yes', 'no', 'not checked'] },
          why: { type: 'string', description: 'what you ran and saw; for one that is not real, why' },
        },
        required: ['title', 'real', 'also_on_main', 'why'],
      },
    },
  },
  required: ['verdicts'],
}
const a = args
const common = `You review a finished piece of work in Ambitious, a web browser written in cicilang Safe C. You are given a BUILT tree; you find where it is wrong, you change nothing in it.

THE WORK: ${a.what}

READ FIRST: ${a.rules} (how to work here; its rules hold for you: never write into the main checkout or another tree, no builds, no killing by pattern, never disable TLS checks), then ${a.read}.

HOW TO RUN IT: \`sh ${a.tree}/bin/ambitious script PAGE.html\` runs a page's scripts and prints its console (lines "console LEVEL [SCRIPT] TEXT") and its uncaught errors; \`sh ${a.tree}/bin/ambitious\` with no arguments lists the other commands. The tree before this work, for comparison: \`sh /home/user/Ambitious/bin/ambitious ...\`. Never run an executable of these trees under \`ulimit -v\` below 4000000.
CHROMIUM (the measure; 159) says what is right: \`NODE_PATH=$(npm root -g) node ${a.scratch}/briefs/cr-console.js file:///ABSOLUTE/PAGE.html\` prints a page's console the same way; Playwright is installed (require('playwright')) for anything else. Load many pages in one browser when you compare many.
${a.scratch}/chk/ours.sh TREE PAGE.html prints the lines that differ from PAGE.chromium.

NOT TO REPORT (known, others' work): ${a.known}

RULES: write your pages and scripts into ${a.scratch}/attack/${a.key}/KEY/ (your lens's key). Do not build and do not edit the tree. Four processors are shared with eight other packages: one heavy process of yours at a time, no run longer than ten minutes. Shrink every case to the smallest page that shows it, find its cause in the sources if you can, and report DISTINCT causes: ten cases of one cause are one finding. Run every finding you report twice in both browsers. An honest "nothing found, this is what I tried" is a good answer; a guess is not.`
const out = await pipeline(
  a.lenses,
  l => agent(`${common}\n\nYOUR LENS (key ${l.key}): ${l.text}`, { label: `attack:${l.key}`, phase: 'Attack', schema: FINDINGS }),
  (r, l) => r && r.findings.length ? agent(`${common}

ANOTHER REVIEWER (lens ${l.key}) reports the findings below. Try to refute each one: run its page in both browsers yourself, read the page for a mistake of its own (an order Chromium itself does not keep from run to run, a page that asks for something on the list of what is known, a serialization of the page's that differs, a time limit), and say whether the tree before this work (/home/user/Ambitious) shows the same. One verdict for each finding, by its title. Write nothing but your notes, into ${a.scratch}/attack/${a.key}/${l.key}-check/.

FINDINGS: ${JSON.stringify(r.findings)}`, { label: `check:${l.key}`, phase: 'Check', schema: VERDICTS }).then(v => ({ key: l.key, ...r, verdicts: v && v.verdicts }), e => ({ key: l.key, ...r, error: String(e) })) : { key: l.key, ...(r || { error: 'no answer' }) }
)
return out
