// tools/bench/navs.js URL SELECTOR... -- URL loaded anew in Chromium (Playwright's headless shell) for
// each selector, the element it names clicked: a line of the selector and the URL the page then asked
// for (its fragment left out), or - when it asked for no document (whatever other page the click opened).
const { chromium } = require('playwright');
(async () => {
  const [url, ...selectors] = process.argv.slice(2);
  const browser = await chromium.launch();
  for (const sel of selectors) {
    const context = await browser.newContext({ viewport: { width: 800, height: 600 } });
    const page = await context.newPage();
    await page.goto(url, { waitUntil: 'load' });
    let asked = '-';
    page.on('request', (r) => { if (r.isNavigationRequest() && r.frame() === page.mainFrame() && !r.redirectedFrom()) asked = r.url().replace(/#.*/s, ''); });
    await page.click(sel);
    await page.waitForTimeout(300);
    console.log(sel, asked);
    await context.close();
  }
  await browser.close();
})();
