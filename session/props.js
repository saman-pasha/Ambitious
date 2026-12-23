const { chromium } = require('playwright');
(async () => {
  const b = await chromium.launch(); const p = await b.newPage();
  await p.setContent('<!doctype html><div id=x></div>');
  const names = await p.evaluate(() => { const s = getComputedStyle(document.getElementById('x')); return [...s].map(n => [n, s.getPropertyValue(n)]); });
  require('fs').writeFileSync('/tmp/claude-0/s/892025117140/scratchpad/props159.json', JSON.stringify(names));
  console.log(names.length, 'computed properties in', await b.version());
  await b.close();
})();
