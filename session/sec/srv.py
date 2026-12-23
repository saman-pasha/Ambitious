import http.server, sys, threading, ssl
class H(http.server.BaseHTTPRequestHandler):
    def do_GET(s):
        b = b'secret of localhost' if s.path == '/x' else open('page.html','rb').read()
        s.send_response(200); s.send_header('Content-Type','text/html'); s.send_header('Content-Length',str(len(b))); s.end_headers(); s.wfile.write(b)
        sys.stderr.write('GOT %d %s\n' % (s.server.server_port, s.path)); sys.stderr.flush()
    def log_message(s, *a): pass
srv = [http.server.ThreadingHTTPServer(('127.0.0.1', p), H) for p in (18801, 18802)]
t = http.server.ThreadingHTTPServer(('127.0.0.1', 18843), H)
c = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER); c.load_cert_chain('c.pem', 'k.pem'); t.socket = c.wrap_socket(t.socket, server_side=True); srv.append(t)
for s in srv: threading.Thread(target=s.serve_forever, daemon=True).start()
threading.Event().wait(float(sys.argv[1]))
