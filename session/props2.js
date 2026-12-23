// the names CSSStyleDeclaration has in 159 (camelCase attributes), and those CSS.supports knows
const { chromium } = require('playwright');
(async () => {
  const b = await chromium.launch(); const p = await b.newPage(); await p.setContent('<!doctype html>');
  const names = await p.evaluate(() => { const s = document.createElement('div').style; const out = []; for (const k in s) out.push(k); return out; });
  console.log(JSON.stringify(names)); await b.close();
})();
