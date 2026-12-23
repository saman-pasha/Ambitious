// tests/net/cors.js [--tls CERT KEY] [--log FILE] ROOT... -- a site at two origins, served by one
// node process on two free ports of 127.0.0.1, which it prints first with a third, C, that none
// answers: "A B C". What A serves B serves too: a page of A asks B for what CORS then gives it or
// keeps from it. HTTP/1.1; with --tls, HTTP/2 (and HTTP/1.1 to one who asks for it).
//
// The files are ROOT's, the first that has the path, typed by their extension; in an .html, .js,
// .mjs or .css file PORTA, PORTB and PORTC are replaced by the ports (and with --tls the http: of a
// URL at A or B by https:), ROOT by the first ROOT. FILE.headers beside a file holds header lines its response adds. Besides the files, /r/NAME answers as its query says:
//   s=NNN        its status (200), st=WORDS its reason phrase (HTTP/1.1)
//   h=LINE       a header line it has (repeated: one more), ORIGIN in it the request's Origin
//   b=TEXT       its body (the path's name), t=TYPE its Content-Type (text/plain)
//   to=URL       its Location
//   etag=TAG     its ETag; a request whose If-None-Match is that one has a 304
//   count        its body is how many requests the path had: "got N"
//   echo         its body is the request: its method, its body and its headers, as JSON
// and an OPTIONS that asks for a method (a preflight), unless there is nopre, by ps=, ph= and pb=:
// the status (204), the header lines and the body of the preflight's answer. A path with a part `at'
// answers whatever is asked there, as its extension has it: a script that says its path, by the page's
// say() or on the console, a sheet, a page that says its base URL, a picture (what a page asked for is
// then the log's to say). /raw/NAME
// answers with bytes no honest server sends (RAW, below), over HTTP/1.1 alone.
//
// --log appends a line a request: the server (A or B), the method, the path, then those of its
// headers that a page has a part in, and its body.
'use strict';
const http = require('http');
const http2 = require('http2');
const fs = require('fs');
const path = require('path');

const args = { roots: [], log: null, tls: null };
for (let i = 2; i < process.argv.length; i++) {
  const o = process.argv[i];
  if (o === '--log') args.log = process.argv[++i];
  else if (o === '--tls') args.tls = [process.argv[++i], process.argv[++i]];
  else args.roots.push(path.resolve(o));
}
const TYPES = { '.html': 'text/html', '.js': 'text/javascript', '.mjs': 'text/javascript', '.json': 'application/json', '.txt': 'text/plain',
                '.css': 'text/css', '.png': 'image/png', '.svg': 'image/svg+xml', '.ttf': 'font/ttf', '.woff2': 'font/woff2' };
const LOGGED = ['accept', 'accept-language', 'authorization', 'content-type', 'content-language', 'origin', 'access-control-request-method',
                'access-control-request-headers', 'cookie', 'referer', 'sec-fetch-site', 'sec-fetch-mode', 'sec-fetch-dest', 'cache-control',
                'pragma', 'if-none-match', 'if-modified-since', 'range'];
const ports = {}, counts = {};
const fill = (s) => (args.tls ? s.replace(/http:(\/\/[\w.:@]*PORT[AB])/g, 'https:$1') : s).replace(/PORTB/g, ports.B).replace(/PORTA/g, ports.A).replace(/PORTC/g, ports.C);

function log(which, req, body) {
  if (!args.log) return;
  let s = which + ' ' + req.method + ' ' + req.url;
  for (const [k, v] of Object.entries(req.headers)) if (LOGGED.includes(k) || k.startsWith('x-')) s += ' | ' + k + ': ' + v;
  if (body.length) s += ' | body ' + JSON.stringify(body.toString());
  fs.appendFileSync(args.log, s + '\n');
}

function answer(req, res, body, name, u) {
  const pre = req.method === 'OPTIONS' && req.headers['access-control-request-method'] && !u.has('nopre');
  const lines = [];
  let status = +(u.get(pre ? 'ps' : 's') || (pre ? 204 : 200));
  let text = pre ? u.get('pb') || '' : fill(u.get('b') || 'body of ' + name);
  for (const l of u.getAll(pre ? 'ph' : 'h')) {
    const c = l.indexOf(':');
    lines.push([l.slice(0, c), fill(l.slice(c + 1).trim()).replace(/ORIGIN/g, req.headers.origin || 'none')]);
  }
  if (!pre) {
    if (u.has('to')) lines.push(['Location', fill(u.get('to'))]);
    if (u.has('count')) text = 'got ' + (counts[name] = (counts[name] || 0) + 1);
    if (u.has('etag')) {
      lines.push(['ETag', u.get('etag')]);
      if (req.headers['if-none-match'] === u.get('etag')) { status = 304; text = ''; }
    }
    if (u.has('echo')) {
      const sorted = {};
      for (const k of Object.keys(req.headers).sort()) sorted[k] = req.headers[k];
      text = JSON.stringify({ method: req.method, body: body.toString(), headers: sorted });
    }
    if (!lines.some(([k]) => k.toLowerCase() === 'content-type')) lines.push(['Content-Type', u.get('t') || 'text/plain']);
  }
  const head = {};
  for (const [k, v] of lines) { const l = k.toLowerCase(); head[l] = head[l] === undefined ? v : [].concat(head[l], v); }
  if (!args.tls && u.has('st')) res.writeHead(status, u.get('st'), head);
  else res.writeHead(status, head);
  res.end(req.method === 'HEAD' || status === 204 ? undefined : text);
}

function file(req, res, name) {
  for (const root of args.roots) {
    const f = path.resolve(root, '.' + decodeURIComponent(name));
    if (!f.startsWith(root + path.sep) || !fs.existsSync(f) || !fs.statSync(f).isFile()) continue;
    const ext = path.extname(f);
    let body = fs.readFileSync(f);
    if (['.html', '.js', '.mjs', '.css'].includes(ext)) body = Buffer.from(fill(body.toString('latin1')).replace(/\bROOT\b/g, args.roots[0]), 'latin1');
    const head = { 'content-type': TYPES[ext] || 'application/octet-stream' };
    if (fs.existsSync(f + '.headers'))
      for (const l of fs.readFileSync(f + '.headers', 'utf8').split('\n')) {
        const c = l.indexOf(':');
        if (c > 0) head[l.slice(0, c).toLowerCase()] = fill(l.slice(c + 1).trim()).replace(/ORIGIN/g, req.headers.origin || 'none');
      }
    res.writeHead(200, head);
    res.end(req.method === 'HEAD' ? undefined : body);
    return;
  }
  res.writeHead(404, { 'content-type': 'text/plain' });
  res.end('not found');
}

// a path with a part `at': what its extension names
const PIXEL = Buffer.from('iVBORw0KGgoAAAANSUhEUgAAAAEAAAABCAYAAAAfFcSJAAAADUlEQVR42mNk+M9QDwADhgGAWjR9awAAAABJRU5ErkJggg==', 'base64');
const AT = {
  '.js': (p) => `(self.say || console.log)('ran', ${JSON.stringify(p)});`,
  '.mjs': (p) => `(self.say || console.log)('module', ${JSON.stringify(p)}, import.meta.url);\nexport default ${JSON.stringify(p)};`,
  '.css': (p) => `.sheet { background: url(of-the-sheet.png) } /* ${p} */`,
  '.html': (p) => `<!DOCTYPE html><title>${p}</title><script>(parent.say || console.log)('page', location.pathname, document.baseURI)</script>`,
  '.png': () => PIXEL,
  '.txt': (p) => p,
};
function at(res, p, search) {
  const ext = path.extname(p);
  res.writeHead(200, { 'content-type': TYPES[ext] || 'text/plain', 'access-control-allow-origin': '*' });
  res.end((AT[ext] || AT['.txt'])(p + search));
}

// hostile answers: a head of a megabyte, tens of thousands of lines, lists as long, redirects
// without end, control bytes in the headers CORS reads
const names = (n) => Array.from({ length: n }, (_, i) => 'x-' + i).join(', ');
const RAW = {
  head: () => 'HTTP/1.1 200 OK\r\nAccess-Control-Allow-Origin: *\r\nX-Long: ' + 'x'.repeat(1 << 20) + '\r\nContent-Length: 1\r\n\r\na',
  lines: () => 'HTTP/1.1 200 OK\r\nAccess-Control-Allow-Origin: *\r\nAccess-Control-Expose-Headers: *\r\n' +
    Array.from({ length: 20000 }, (_, i) => 'x-' + i + ': 1\r\n').join('') + 'Content-Length: 1\r\n\r\na',
  same: () => 'HTTP/1.1 200 OK\r\nAccess-Control-Allow-Origin: *\r\nAccess-Control-Expose-Headers: x-a\r\n' +
    'x-a: 1\r\n'.repeat(25000) + 'Content-Length: 1\r\n\r\na',
  expose: () => 'HTTP/1.1 200 OK\r\nAccess-Control-Allow-Origin: *\r\nAccess-Control-Expose-Headers: ' + names(25000) +
    '\r\nx-24999: last\r\nx-z: none\r\nContent-Length: 1\r\n\r\na',
  allow: (req) => req.method === 'OPTIONS'
    ? 'HTTP/1.1 204 No Content\r\nAccess-Control-Allow-Origin: *\r\nAccess-Control-Allow-Headers: ' + names(25000) + '\r\nAccess-Control-Max-Age: 99999999999999999999\r\n\r\n'
    : 'HTTP/1.1 200 OK\r\nAccess-Control-Allow-Origin: *\r\nContent-Length: 1\r\n\r\na',
  origin: () => 'HTTP/1.1 200 OK\r\nAccess-Control-Allow-Origin: ' + 'z'.repeat(100000) + '\r\nContent-Length: 1\r\n\r\na',
  control: () => 'HTTP/1.1 200 OK\r\nAccess-Control-Allow-Origin: *\x01\r\nContent-Length: 1\r\n\r\na',
  loop: (req) => 'HTTP/1.1 302 Found\r\nAccess-Control-Allow-Origin: *\r\nLocation: /raw/loop?' + (+(req.url.split('?')[1] || 0) + 1) + '\r\nContent-Length: 0\r\n\r\n',
  short: () => 'HTTP/1.1 200 OK\r\nAccess-Control-Allow-Origin: *\r\nContent-Length: 100\r\n\r\nabc',
  chunks: () => 'HTTP/1.1 200 OK\r\nAccess-Control-Allow-Origin: *\r\nTransfer-Encoding: chunked\r\n\r\nfffffffffffffffff\r\nabc',
  empty: () => '',
};

const site = (which) => (req, res) => {
  const parts = [];
  req.on('data', (d) => parts.push(d));
  req.on('end', () => {
    const body = Buffer.concat(parts), q = req.url.indexOf('?'), name = q < 0 ? req.url : req.url.slice(0, q);
    log(which, req, body);
    if (name.startsWith('/raw/')) { req.socket.write((RAW[name.slice(5)] || RAW.empty)(req)); req.socket.end(); }
    else if (/\/at\//.test(name)) at(res, name, q < 0 ? '' : req.url.slice(q));
    else if (name.startsWith('/r/')) answer(req, res, body, name, new URLSearchParams(q < 0 ? '' : req.url.slice(q + 1)));
    else file(req, res, name);
  });
};
const serve = (which) => args.tls
  ? http2.createSecureServer({ cert: fs.readFileSync(args.tls[0]), key: fs.readFileSync(args.tls[1]), allowHTTP1: true }, site(which))
  : http.createServer(site(which));
const A = serve('A'), B = serve('B'), C = http.createServer();
A.listen(0, '127.0.0.1', () => {
  ports.A = A.address().port;
  B.listen(0, '127.0.0.1', () => {
    ports.B = B.address().port;
    C.listen(0, '127.0.0.1', () => { ports.C = C.address().port; C.close(() => console.log(ports.A + ' ' + ports.B + ' ' + ports.C)); });
  });
});
