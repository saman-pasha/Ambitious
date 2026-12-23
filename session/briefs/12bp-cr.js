const { chromium } = require('playwright');
(async () => {
  const b = await chromium.launch({ args: ['--ignore-certificate-errors', '--no-proxy-server', '--host-resolver-rules=MAP insecure.test 127.0.0.1'] });
  for (const u of process.argv.slice(2)) {
    const p = await b.newPage(); const out = [];
    p.on('console', m => out.push(m.text().slice(0, 170))); await p.goto(u); await p.waitForTimeout(700); console.log('== ' + u + '\n   ' + out.join('\n   ')); await p.close();
  }
  await b.close();
})();
