// tests/net/docserve.js DIR -- each file NAME of DIR served as any type: /TYPE/SUBTYPE/NAME (/none/none/NAME: with no
// Content-Type; ?attach: as a Content-Disposition's attachment; ?charset=X: its type's parameter; ?status=N: with that
// status); prints its port (tests/integ/documents.sh)
const http = require('http'), fs = require('fs'), path = require('path'), dir = process.argv[2];
http.createServer((q, r) => {
  const u = new URL(q.url, 'http://h'), m = decodeURIComponent(u.pathname).match(/^\/([^/]*)\/([^/]*)\/(.*)$/);
  const f = m && path.join(dir, path.basename(m[3]));
  if (!f || !fs.existsSync(f)) { r.writeHead(404); r.end(); return; }
  const h = m[1] === 'none' ? {} : { 'Content-Type': m[1] + '/' + m[2] + (u.searchParams.has('charset') ? ';charset=' + u.searchParams.get('charset') : '') };
  if (u.searchParams.has('attach')) h['Content-Disposition'] = 'attachment; filename="x"';
  r.writeHead(+(u.searchParams.get('status') || 200), h);
  r.end(fs.readFileSync(f));
}).listen(0, '127.0.0.1', function () { console.log(this.address().port); });
