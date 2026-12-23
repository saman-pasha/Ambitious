// cr-console.js URL [WAIT-MS] -- Chromium's console of a page, whole lines, at 800x600
const { chromium } = require('playwright');
(async () => {
  const b = await chromium.launch({ args: ['--no-proxy-server'] }), p = await b.newPage({ viewport: { width: 800, height: 600 } });
  p.on('console', m => console.log(m.text())); p.on('pageerror', e => console.log('UNCAUGHT ' + e.message));
  await p.goto(process.argv[2]); await p.waitForTimeout(+process.argv[3] || 700); await b.close();
})();
