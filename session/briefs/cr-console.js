// cr-console.js URL [WAIT-MS] -- Chromium's console of a page, whole lines, at 800x600; CR_FLAGS: more of its command line's switches
// (a WebAssembly page needs CR_FLAGS=--disable-features=WebAssemblyTrapHandler here: this machine ends the tab at a trapped load)
const { chromium } = require('playwright');
(async () => {
  const b = await chromium.launch({ args: ['--no-proxy-server', ...(process.env.CR_FLAGS || '').split(' ').filter(Boolean)] }), p = await b.newPage({ viewport: { width: 800, height: 600 } });
  p.on('console', m => console.log(m.text())); p.on('pageerror', e => console.log('UNCAUGHT ' + e.message));
  await p.goto(process.argv[2]); await p.waitForTimeout(+process.argv[3] || 700); await b.close();
})();
