"""server.py PORT -- a WebSocket server (RFC 6455, no extension) and an event stream beside the static files of this directory"""
import base64, hashlib, http.server, socketserver, struct, sys, time
hits = {}
class H(http.server.SimpleHTTPRequestHandler):
    protocol_version = 'HTTP/1.1'
    def log_message(self, *a): pass
    def frame(self, op, b=b'', fin=1):
        n = len(b); h = bytes([fin << 7 | op]) + (bytes([n]) if n < 126 else b'\x7e' + struct.pack('>H', n) if n < 65536 else b'\x7f' + struct.pack('>Q', n)); self.wfile.write(h + b); self.wfile.flush()
    def read(self):
        a = self.rfile.read(2)
        if len(a) < 2: return None
        n = a[1] & 127
        if n == 126: n = struct.unpack('>H', self.rfile.read(2))[0]
        elif n == 127: n = struct.unpack('>Q', self.rfile.read(8))[0]
        k = self.rfile.read(4) if a[1] & 128 else b'\0' * 4; d = self.rfile.read(n); return a[0], bytes(c ^ k[i % 4] for i, c in enumerate(d))
    def do_GET(self):
        p = self.path; hits[p] = hits.get(p, 0) + 1
        if self.headers.get('Upgrade', '').lower() == 'websocket':
            if p == '/refuse': self.send_response(403); self.send_header('Content-Length', '0'); self.end_headers(); return
            k = base64.b64encode(hashlib.sha1((self.headers['Sec-WebSocket-Key'] + '258EAFA5-E914-47DA-95CA-C5AB0DC85B11').encode()).digest()).decode()
            if p == '/badkey': k = 'x'
            self.wfile.write(('HTTP/1.1 101 Switching Protocols\r\nUpgrade: websocket\r\nConnection: Upgrade\r\nSec-WebSocket-Accept: %s\r\n%s\r\n' % (k, 'Sec-WebSocket-Protocol: chat\r\n' if 'chat' in self.headers.get('Sec-WebSocket-Protocol', '') else '')).encode()); self.wfile.flush()
            self.close_connection = True
            if p == '/headers': self.frame(1, repr([(a, b) for a, b in self.headers.items() if a.lower() not in ('sec-websocket-key', 'user-agent')]).encode())
            if p == '/parts': self.frame(1, 'zwei '.encode(), 0); self.frame(9, b'pi'); self.frame(0, 'Teile é'.encode(), 0); self.frame(0, b''); self.frame(2, bytes(range(5))); self.frame(1, b'\xff')
            if p == '/drop': return
            if p == '/bye': self.frame(8, struct.pack('>H', 4001) + 'grund'.encode()); self.read(); return
            while True:
                f = self.read()
                if f is None: return
                op = f[0] & 15
                if op == 8: self.frame(8, f[1]); return
                if op == 10: self.frame(1, b'pong ' + f[1]); continue
                self.frame(op, f[1] if op == 2 else b'echo ' + f[1])
        if p.startswith('/events'):
            if p == '/events-204' and hits[p] > 1: self.send_response(204); self.end_headers(); return
            if p == '/events-404': self.send_response(404); self.send_header('Content-Length', '0'); self.end_headers(); return
            self.send_response(200); self.send_header('Content-Type', 'text/plain' if p == '/events-plain' else 'text/event-stream'); self.send_header('Connection', 'close'); self.end_headers(); self.close_connection = True
            self.wfile.write(('\ufeffretry: 40\n: a comment\nid: 7\ndata: first\ndata:second\ndata\n\nevent: tick\r\ndata: {"n":1}\r\n\r\nid\nevent: none\n\ndata: last id %s\n\ndata: never finished' % self.headers.get('Last-Event-ID', 'none')).encode()); self.wfile.flush(); time.sleep(.02); return
        super().do_GET()
class S(socketserver.ThreadingMixIn, http.server.HTTPServer): daemon_threads = True
S(('127.0.0.1', int(sys.argv[1])), H).serve_forever()
