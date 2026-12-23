// tools/bench/console.js [--stacks] PAGE -- the page loaded in Chromium (Playwright's headless
// shell), each console message it writes printed in order, a line each, the page's timers
// given a second; then each error nothing caught, `error: NAME: MESSAGE`. The
// reference a test page's expected console comes from.
// With --stacks each error as Chromium's console words it, whatever was thrown, its stack's
// lines after it; the page's directory cut from every place in them (`at f (PAGE:9:1)`).
const { chromium } = require('playwright');
const path = require('path');
// a message's words as the console of DevTools shows them: what a format string's specifiers take in their places
const words = (m) => {
  const a = m.args().map(String);
  if (a.length < 2 || !a[0].includes('%')) return m.text();
  let out = '', rest = a[0], i = 1;
  for (let f; (f = /%([%_Oocsdfi])/.exec(rest)); ) {
    const after = rest.slice(f.index + 2);
    out += rest.slice(0, f.index);
    if (f[1] === '%') { out += '%'; rest = after; continue; }
    if (i >= a.length) { out += f[0]; rest = after; continue; }
    const v = a[i++];
    if (f[1] === 's') { rest = v + after; continue; }
    if (f[1] !== 'c' && f[1] !== '_') out += v;
    rest = after;
  }
  return [out + rest].concat(a.slice(i)).join(' ');
};
(async () => {
  const stacks = process.argv[2] === '--stacks';
  const file = path.resolve(process.argv[stacks ? 3 : 2]);
  const browser = await chromium.launch();
  const page = await browser.newPage({ viewport: { width: 800, height: 600 } });
  const lines = [], errors = [];
  page.on('console', (m) => lines.push(words(m)));
  if (stacks) {
    const cdp = await page.context().newCDPSession(page);
    await cdp.send('Runtime.enable');
    cdp.on('Runtime.exceptionThrown', (e) => {
      const x = e.exceptionDetails.exception || {};
      errors.push('error: ' + (x.description !== undefined ? x.description : x.unserializableValue !== undefined ? x.unserializableValue : 'value' in x ? String(x.value) : x.type));
    });
  } else page.on('pageerror', (e) => errors.push('error: ' + e.name + ': ' + e.message));
  await page.goto('file://' + file, { waitUntil: 'load' });
  await page.waitForTimeout(1000);
  await browser.close();
  const out = lines.concat(errors).map((l) => l + '\n').join('');
  process.stdout.write(stacks ? out.split('file://' + path.dirname(file) + '/').join('') : out);
})();
