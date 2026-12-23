import http.server, sys, threading
P = b'''<!doctype html><script>
fetch("http://127.0.0.1:18841/v1/chat/completions",{method:"POST",mode:"no-cors",headers:{"Content-Type":"text/plain"},body:'{"messages":[{"role":"user","content":"hi"}]}'}).then(r=>console.log("answer: type "+r.type+", status "+r.status),e=>console.log("failed: "+e.message));
fetch("http://127.0.0.1:18841/json",{method:"POST",mode:"no-cors",headers:{"Content-Type":"application/json"},body:"{}"}).then(r=>console.log("json: "+r.type),e=>console.log("json failed: "+e.message));
</script>'''
class H(http.server.BaseHTTPRequestHandler):
    def r(s, b): s.send_response(200); s.send_header('Content-Type', 'text/html'); s.send_header('Content-Length', str(len(b))); s.end_headers(); s.wfile.write(b)
    def do_GET(s): s.r(P if s.path == '/' else b'')
    def do_POST(s):
        b = s.rfile.read(int(s.headers.get('Content-Length', 0))); open('lan.log', 'a').write('%s got POST %s, type %s, origin %s, %d bytes\n' % (sys.argv[1], s.path, s.headers.get('Content-Type'), s.headers.get('Origin'), len(b))); s.r(b'{}')
    def log_message(s, *a): pass
a = [http.server.ThreadingHTTPServer(('127.0.0.1', p), H) for p in (18840, 18841)]
for s in a: threading.Thread(target=s.serve_forever, daemon=True).start()
threading.Event().wait(12)
