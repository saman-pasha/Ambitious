// the workflow script run with a stand-in for the agents: its stages, prompts and results
const fs = require('fs'); const src = fs.readFileSync(process.argv[2], 'utf8').replace('export const meta', 'const meta');
const args = JSON.parse(process.argv[3]); const calls = [];
const agent = async (prompt, o) => { calls.push([o.phase, o.label, prompt.length]); if (/undefined|\[object/.test(prompt)) throw new Error('a hole in the prompt of ' + o.label + ': ' + prompt.match(/.{40}(undefined|\[object).{40}/s));
  if (o.phase === 'Build') return { worktree: '/w', branch: 'b', commit: 'c', gates: 'g', done: ['x'], remains: [], cost: 'k', design: 'd', counts: 'n', libraries: [], merge_risks: [] };
  if (o.phase === 'Attack') return { defects: [{ title: 't', repro: 'r', expected: 'e', actual: 'a', kind: 'slow', severity: 'high' }], probed: 'p', gates: 'g' };
  return { commit: 'c2', gates: 'g', fixed: ['f'], not_fixed: [] }; };
const parallel = (fs) => Promise.all(fs.map((f) => f().catch((e) => { console.log('threw', e.message); return null; })));
const pipeline = (items, ...st) => Promise.all(items.map(async (it, i) => { let r = it; for (const s of st) { try { r = await s(r, it, i); } catch (e) { console.log('threw', e.message); return null; } } return r; }));
const phase = () => {}, log = console.log, AF = Object.getPrototypeOf(async () => {}).constructor;
new AF('agent', 'parallel', 'pipeline', 'phase', 'log', 'args', 'budget', src)(agent, parallel, pipeline, phase, log, args, {}).then((r) => { console.log(calls.map((c) => c.join(' ')).join('\n')); console.log(JSON.stringify(r).slice(0, 300)); });
