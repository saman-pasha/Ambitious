// tests/net/platform.js [--log FILE] ROOT -- the platform gates' site over HTTP/1.1 on 127.0.0.1, on a free port, which it
// prints first (a page at http://localhost:PORT/ is the same site from another origin). ROOT's files, typed by their
// extension, PORT in an .html file the server's port; a request's query may say
//   h=NAME:VALUE  a header line of the answer (more than one may be given)
//   s=NNN         its status      d=MS  how long it waits first
// Besides the files, for any method: /echo..., the request as text: its method and path, each header line, an empty line,
// its body (its bytes as Latin-1). --log appends a line a request: its method, its path, its Cookie, its Content-Type and
// its body when it has them, CR and LF written \r and \n.
const http = require('http'), fs = require('fs'), path = require('path');
const argv = process.argv.slice(2);
const at = argv.indexOf('--log'), log = at < 0 ? '' : argv.splice(at, 2)[1], root = path.resolve(argv[0]);
const types = { '.html': 'text/html', '.js': 'text/javascript', '.mjs': 'text/javascript', '.css': 'text/css', '.json': 'application/json', '.txt': 'text/plain',
  '.png': 'image/png', '.svg': 'image/svg+xml', '.ttf': 'font/ttf', '.woff': 'font/woff', '.woff2': 'font/woff2' };
const server = http.createServer((q, r) => {
  const u = new URL(q.url, 'http://x'), chunks = [];
  q.on('data', (c) => chunks.push(c));
  q.on('end', () => {
    const sent = Buffer.concat(chunks), head = [];
    for (const h of u.searchParams.getAll('h')) { const i = h.indexOf(':'); head.push([h.slice(0, i), h.slice(i + 1).trim()]); }
    const answer = (status, type, body) => {
      if (!head.some((h) => h[0].toLowerCase() === 'content-type')) head.unshift(['Content-Type', type]);
      r.writeHead(status, head.flat().concat(['Content-Length', String(body.length)])); r.end(q.method === 'HEAD' ? undefined : body);
    };
    if (log) fs.appendFileSync(log, [q.method + ' ' + q.url, q.headers.cookie && 'cookie: ' + q.headers.cookie, q.headers['content-type'] && 'content-type: ' + q.headers['content-type'], sent.length && sent.toString('latin1').replace(/\r/g, '\\r').replace(/\n/g, '\\n')].filter(Boolean).join(' | ') + '\n');
    setTimeout(() => {
      const status = +(u.searchParams.get('s') || 200);
      if (u.pathname.startsWith('/echo')) return answer(status, 'text/plain', Buffer.from(q.method + ' ' + q.url + '\n' + q.rawHeaders.reduce((a, x, i) => a + x + (i % 2 ? '\n' : ': '), '') + '\n' + sent.toString('latin1'), 'latin1'));
      const f = path.join(root, path.normalize(u.pathname));
      fs.readFile(f, (e, b) => {
        if (e || !f.startsWith(root)) return answer(404, 'text/plain', Buffer.from('not found'));
        const x = path.extname(f);
        answer(status, types[x] || 'application/octet-stream', x === '.html' ? Buffer.from(b.toString('latin1').replace(/PORT/g, String(server.address().port)), 'latin1') : b);
      });
    }, +(u.searchParams.get('d') || 0));
  });
});
server.keepAliveTimeout = 60000;
server.listen(0, '127.0.0.1', () => console.log(server.address().port));
