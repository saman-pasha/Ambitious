// cr-text.js URL -- the page's visible text in Chromium, once it has been quiet for a while; the console's errors on stderr
const { chromium } = require('playwright');
(async () => {
  const b = await chromium.launch({ proxy: { server: process.env.HTTPS_PROXY, bypass: 'localhost,127.0.0.1' } });
  const p = await b.newPage({ viewport: { width: 800, height: 600 } }); const errs = [];
  p.on('pageerror', (e) => errs.push('error ' + e.message.split('\n')[0]));
  await p.goto(process.argv[2], { waitUntil: 'load', timeout: 60000 }).catch((e) => console.error('goto: ' + e.message.split('\n')[0]));
  await p.waitForTimeout(3000);
  process.stdout.write(await p.evaluate(() => document.body.innerText) + '\n'); console.error(errs.join('\n')); await b.close();
})();
