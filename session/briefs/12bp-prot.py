# a page over TLS and one over TCP, whose answers try one protection each: what is run or drawn is said on the console
import http.server, sys, threading, ssl
SRI = 'sha384-AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA'
def page(b, **h): return (b, dict({'Content-Type': 'text/html'}, **h))
R = {
 '/csp': page('<!doctype html><script>console.log("RAN inline under script-src none")</script><p>x', **{'Content-Security-Policy': "script-src 'none'"}),
 '/sri': page('<!doctype html><script src="/say.js?sri" integrity="%s"></script><p>x' % SRI),
 '/nosniff': page('<!doctype html><script src="/plain"></script><p>x'),
 '/xfo': page('<!doctype html><iframe src="http://127.0.0.1:18821/deny"></iframe><p>x'),
 '/mixed': page('<!doctype html><script src="http://insecure.test:18821/say.js?mixed"></script><script>fetch("http://insecure.test:18821/say.js").then(()=>console.log("RAN mixed fetch"),e=>console.log("fetch refused"))</script><p>x'),
 '/deny': page('<!doctype html><script>console.log("RAN a frame that says DENY")</script>', **{'X-Frame-Options': 'DENY'}),
 '/say.js': ('console.log("RAN "+document.currentScript.src)', {'Content-Type': 'text/javascript', 'Access-Control-Allow-Origin': '*'}),
 '/plain': ('console.log("RAN a text/plain script sent with nosniff")', {'Content-Type': 'text/plain', 'X-Content-Type-Options': 'nosniff'}),
}
class H(http.server.BaseHTTPRequestHandler):
    def do_GET(s):
        if s.path[:2] == '/r':
            n = int(s.path[2:]); s.send_response(302 if n else 200); n and s.send_header('Location', '/r%d' % (n - 1)); s.send_header('Content-Type', 'text/html'); s.send_header('Content-Length', '0'); s.end_headers(); return
        b, h = R.get(s.path.split('?')[0], ('', {'Content-Type': 'text/plain'})); b = b.encode()
        s.send_response(200); [s.send_header(k, v) for k, v in h.items()]; s.send_header('Content-Length', str(len(b))); s.end_headers(); s.wfile.write(b)
    def log_message(s, *a): pass
a = http.server.ThreadingHTTPServer(('127.0.0.1', 18820), H); b = http.server.ThreadingHTTPServer(('127.0.0.1', 18821), H); t = http.server.ThreadingHTTPServer(('127.0.0.1', 18822), H)
c = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER); c.load_cert_chain('c.pem', 'k.pem'); t.socket = c.wrap_socket(t.socket, server_side=True)
for s in (a, b, t): threading.Thread(target=s.serve_forever, daemon=True).start()
threading.Event().wait(float(sys.argv[1]))
