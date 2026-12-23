const fs = require('fs'); const S = '/tmp/claude-0/s/892025117140/scratchpad/inv/';
const t = fs.readFileSync(S + 'names.txt', 'utf8'); const j = JSON.parse(t.slice(t.indexOf('JSON') + 4).split('\n')[0]);
// a member that every element shows is asked of a div alone
const m = Object.fromEntries(j); const el = new Set(m['<div>']);
const ask = {}; for (const [n, l] of j) ask[n] = (n[0] === '<' && n !== '<div>') || n.startsWith('svg:') || n === 'mathml' ? l.filter((x) => !el.has(x)) : l;
fs.writeFileSync(S + 'ask.html', `<!DOCTYPE html><title>ask</title><body><script>${fs.readFileSync(S + 'make.txt', 'utf8')}
const ask = ${JSON.stringify(ask)};
for (const [n, o, why] of O) { if (!o) { console.log(n + ': NO OBJECT ' + why); continue; } const miss = ask[n].filter((k) => { try { return !(k in o); } catch (e) { return true; } }); if (miss.length) console.log(n + ' (' + miss.length + ' of ' + ask[n].length + '): ' + miss.join(' ')); }
</script></body>`);
