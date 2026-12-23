const { chromium } = require('playwright');
(async () => {
  const b = await chromium.launch(); const p = await b.newPage({ viewport: { width: 800, height: 600 } });
  await p.setContent(`<!doctype html><body style="margin:0">
  <table id=a style="border-spacing:2.7px 3.99px"><tr><td id=a1>x<td id=a2>y<tr><td id=a3>x<td id=a4>y</table>
  <table id=b style="border-spacing:0.5px"><tr><td id=b1>x<td id=b2>y</table>
  <table id=c style="border-spacing:0.01px"><tr><td id=c1>x<td id=c2>y</table>
  <table id=d style="border-spacing:40000px 5px"><tr><td id=d1>x</table>
  <table id=e cellspacing=3.7><tr><td id=e1>x<td id=e2>y</table>
  <table id=f style="border-spacing:3px 1.5px;border-collapse:collapse"><tr><td id=f1>x<td id=f2>y</table>
  <table id=g style="border-spacing:1.3px;width:301.5px"><tr><td id=g1>x<td id=g2>y</table>
  <div id=t1 style="text-overflow:'--';overflow:hidden;width:60px;white-space:nowrap">some long text here</div>
  <div id=t2 style="text-overflow:'';overflow:hidden;width:60px;white-space:nowrap">some long text here</div>
  <div id=t3 style="text-overflow:clip '..';overflow:hidden;width:60px;white-space:nowrap">some long text here</div>
  <div id=t4 style="text-overflow:ellipsis ellipsis;overflow:hidden;width:60px;white-space:nowrap">some long text here</div>
  <div id=t5 style="text-overflow:fade;overflow:hidden;width:60px;white-space:nowrap">some long text here</div>
  <div id=t6 style="text-overflow:fade(20px);overflow:hidden;width:60px;white-space:nowrap">some long text here</div>
  <ul><li id=l1 style="list-style-type:symbols(cyclic '*' '+')">a<li id=l2 style="list-style-type:symbols('*' '+')">b<li id=l3 style="list-style-type:symbols(numeric 'a' 'b')">c<li id=l4 style="list-style-type:symbols(alphabetic 'a' 'b' 'c')">d<li id=l5 style="list-style-type:symbols(fixed 'q')">e<li id=l6 style="list-style-type:symbols(additive 'q')">e<li id=l7 style="list-style:symbols(symbolic 'x') inside">f<li id=l8 style="list-style-type:symbols(numeric 'a')">g<li id=l9 style="list-style-type:symbols(cyclic url(a.png))">h</ul>
  <div id=p1 style="background-position:1px 2px, 3px 4px">x</div>
  <div id=p2 style="background-image:none,none,none;background-position:1px 2px;background-size:3px, 4px 5px;background-repeat:repeat-x, no-repeat;background-origin:padding-box, border-box;background-clip:text, border-box;background-attachment:fixed, scroll;background-blend-mode:multiply, screen">x</div>
  </body>`);
  console.log('version', b.version());
  const r = await p.evaluate(() => {
    const o = [];
    for (const i of ['a','a1','a2','a3','a4','b','b1','b2','c','c1','c2','d','d1','e','e1','e2','f','f1','f2','g','g1','g2']) { const x = document.getElementById(i).getBoundingClientRect(); o.push(i + ' ' + [x.x, x.y, x.width, x.height].join(' ')); }
    for (const i of ['a','b','c','d','e','f','g']) { const c = getComputedStyle(document.getElementById(i)); o.push(i + ' border-spacing: ' + c.borderSpacing); }
    for (const i of ['t1','t2','t3','t4','t5','t6']) o.push(i + ' text-overflow: ' + getComputedStyle(document.getElementById(i)).textOverflow);
    for (let k = 1; k < 10; k++) o.push('l' + k + ' list-style-type: ' + getComputedStyle(document.getElementById('l' + k)).listStyleType + ' | list-style: ' + getComputedStyle(document.getElementById('l' + k)).listStyle);
    for (const i of ['p1', 'p2']) { const c = getComputedStyle(document.getElementById(i)); for (const n of ['backgroundPosition','backgroundPositionX','backgroundSize','backgroundRepeat','backgroundOrigin','backgroundClip','backgroundAttachment','backgroundBlendMode','backgroundImage','background']) o.push(i + ' ' + n + ': ' + c[n]); }
    return o;
  });
  console.log(r.join('\n'));
  await p.screenshot({ path: 'probe.png' });
  await b.close();
})();
