// tools/bench/console.js [--stacks] PAGE -- the page loaded in Chromium (Playwright's headless
// shell), each console message it writes printed in order, a line each, the page's timers
// given a second; then each error nothing caught, `error: NAME: MESSAGE`. The
// reference a test page's expected console comes from.
// With --stacks each error as Chromium's console words it, whatever was thrown, its stack's
// lines after it; the page's directory cut from every place in them (`at f (PAGE:9:1)`).
const { chromium } = require('playwright');
const path = require('path');
(async () => {
  const stacks = process.argv[2] === '--stacks';
  const file = path.resolve(process.argv[stacks ? 3 : 2]);
  const browser = await chromium.launch();
  const page = await browser.newPage({ viewport: { width: 800, height: 600 } });
  const lines = [], errors = [];
  page.on('console', (m) => lines.push(m.text()));
  if (stacks) {
    const cdp = await page.context().newCDPSession(page);
    await cdp.send('Runtime.enable');
    cdp.on('Runtime.exceptionThrown', (e) => {
      // (an error of another origin's script comes without its value: its text and its calls)
      const d = e.exceptionDetails, x = d.exception || { description: [d.text.replace(/^Uncaught (\(in promise\) )?/, '')].concat(
        ((d.stackTrace || {}).callFrames || []).map((f) => { const at = f.url + ':' + (f.lineNumber + 1) + ':' + (f.columnNumber + 1); return '    at ' + (f.functionName ? f.functionName + ' (' + at + ')' : at); })).join('\n') };
      errors.push('error: ' + (x.description !== undefined ? x.description : x.unserializableValue !== undefined ? x.unserializableValue : 'value' in x ? String(x.value) : x.type));
    });
  } else page.on('pageerror', (e) => errors.push('error: ' + e.name + ': ' + e.message));
  await page.goto('file://' + file, { waitUntil: 'load' });
  await page.waitForTimeout(1000);
  await browser.close();
  const out = lines.concat(errors).map((l) => l + '\n').join('');
  process.stdout.write(stacks ? out.split('file://' + path.dirname(file) + '/').join('') : out);
})();
