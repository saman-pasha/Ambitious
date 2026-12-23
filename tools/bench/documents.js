// tools/bench/documents.js URL... -- what document Chromium makes of each URL (tests/integ/documents.sh's reference): its
// title, its tree as HTML, its body's innerText; or that it is no page but a download.
const { chromium } = require('playwright');
(async () => {
  const browser = await chromium.launch();
  const context = await browser.newContext({ acceptDownloads: true, viewport: { width: 800, height: 600 } });
  for (const url of process.argv.slice(2)) {
    const page = await context.newPage();
    let saved = false;
    page.on('download', () => { saved = true; });
    try { await page.goto(url, { waitUntil: 'load', timeout: 10000 }); } catch (e) { if (!saved) await page.waitForTimeout(300); }
    console.log('== ' + url.replace(/^[a-z]*:\/\/[^/]*/, '').replace(/^.*\/docs\//, 'file '));
    if (saved) console.log('no page');
    else {
      const d = await page.evaluate(() => [document.title, document.documentElement.outerHTML, document.body ? document.body.innerText : '']);
      console.log('title: ' + d[0] + '\n' + d[1] + '\n-- text\n' + d[2]);
    }
    await page.close();
  }
  await browser.close();
})();
