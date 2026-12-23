// what the cors-*.html and fetch-*.html pages share: the site's two origins (tests/net/cors.js puts
// the ports in place of PORTA and PORTB, one that none answers in place of PORTC), the URL of an
// answer that is as its query says, and a fetch or an XMLHttpRequest written to the console: its
// events, its response or how it failed.
const A = 'http://127.0.0.1:PORTA', B = 'http://127.0.0.1:PORTB', L = 'http://localhost:PORTB';
const ACAO = 'Access-Control-Allow-Origin: ';
// the headers that are the connection's or the moment's, left out unless a page sets raw
let raw = false;
const moment = ['connection', 'date', 'keep-alive', 'transfer-encoding'];
function u(o, name, q) {
  const parts = [];
  for (const k in (q || {})) for (const v of [].concat(q[k])) parts.push(k + '=' + encodeURIComponent(v));
  return o + '/r/' + name + (parts.length ? '?' + parts.join('&') : '');
}
// an answer to anyone whose preflight has the lines ph
const pre = (...ph) => ({ h: ACAO + '*', ph: [ACAO + '*'].concat(ph) });
async function f(label, url, init) {
  try {
    const r = await fetch(url, init);
    let t;
    try { t = await r.text(); } catch (e) { t = 'text: ' + e; }
    console.log(label + ': ' + r.type + ' ' + r.status + ' ' + JSON.stringify(r.statusText) + ' ok=' + r.ok + ' redirected=' + r.redirected + ' url=' + r.url +
      ' [' + [...r.headers].filter((h) => raw || !moment.includes(h[0])).map((h) => h.join('=')).join('; ') + '] ' + JSON.stringify(t));
  } catch (e) { console.log(label + ': ' + e.name + ': ' + e.message); }
}
function x(label, method, url, opt) {
  return new Promise((ok) => {
    opt = opt || {};
    const q = new XMLHttpRequest();
    const ev = [];
    for (const n of ['loadstart', 'progress', 'load', 'error', 'abort', 'timeout', 'loadend']) q.addEventListener(n, () => {
      ev.push(n);
      if (n !== 'loadend') return;
      const h = q.getAllResponseHeaders().split('\r\n').filter((l) => raw || !moment.includes(l.split(':')[0]));
      console.log(label + ': ' + ev.join(',') + ' status=' + q.status + ' ' + JSON.stringify(q.statusText) + ' url=' + q.responseURL + ' ' + JSON.stringify(q.responseText) + ' [' + h.join('; ') + ']');
      ok();
    });
    try {
      q.open(method, url);
      if (opt.cred) q.withCredentials = true;
      for (const k in (opt.headers || {})) q.setRequestHeader(k, opt.headers[k]);
      if (opt.upload) q.upload.onprogress = () => {};
      q.send(opt.body);
    } catch (e) { console.log(label + ': threw ' + e.name + ': ' + e.message); ok(); }
  });
}
