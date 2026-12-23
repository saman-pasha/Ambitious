#!/usr/bin/env python3
"""tests/integ/script-serve.py [--log FILE] ROOT... -- the script gates' site over HTTP/1.1
on 127.0.0.1, on a free port, which it prints first. A page at http://localhost:PORT/ is
the same site from another origin.

Each ROOT's files, the first that has the path, typed by their extension; in an .html
file PORT is replaced by the server's port. Besides the files, for any method:
  /echo...           200, text/plain: the request's method and path, its Content-Type,
                     then its body
  /status/NNN        that status, HTTP's reason phrase for it, a short body
  /redirect/PATH     302 to /PATH
  /cross/PATH        302 to /PATH at http://localhost:PORT
  /slow/MS           200, text/plain: slow text, after MS ms
  /later/MS/PATH     the file /PATH, after MS ms
  /drip/N/MS         200, text/plain: N parts of four letters, MS ms apart (chunked)
--log appends a line a request: its method, its path, and its body when it has one, its
CR and LF written \r and \n."""
import argparse
import http.server
import os
import socketserver
import sys
import threading
import time

ap = argparse.ArgumentParser()
ap.add_argument("--log")
ap.add_argument("roots", nargs="+")
args = ap.parse_args()
ROOTS = [os.path.abspath(r) for r in args.roots]
LOCK = threading.Lock()
TYPES = {".html": "text/html", ".js": "text/javascript", ".json": "application/json", ".txt": "text/plain",
         ".css": "text/css", ".png": "image/png", ".svg": "image/svg+xml"}


class Handler(http.server.BaseHTTPRequestHandler):
    protocol_version = "HTTP/1.1"

    def log_message(self, *a):
        pass

    def body(self):
        n = int(self.headers.get("Content-Length") or 0)
        return self.rfile.read(n) if n else b""

    def reply(self, status, ctype, body, extra=()):
        self.send_response(status)
        if ctype:
            self.send_header("Content-Type", ctype)
        for k, v in extra:
            self.send_header(k, v)
        self.send_header("Content-Length", str(len(body)))
        self.send_header("Connection", "close")
        self.end_headers()
        if self.command != "HEAD":
            self.wfile.write(body)

    def drip(self, n, ms):
        self.send_response(200)
        self.send_header("Content-Type", "text/plain")
        self.send_header("Transfer-Encoding", "chunked")
        self.end_headers()
        try:
            for i in range(n):
                self.wfile.write(b"4\r\nabc%d\r\n" % (i % 10))
                self.wfile.flush()
                time.sleep(ms / 1000.0)
            self.wfile.write(b"0\r\n\r\n")
        except (BrokenPipeError, ConnectionResetError):
            self.close_connection = True      # the page went away, as an aborted request's does

    def handle_any(self):
        sent = self.body()
        if args.log:
            with LOCK, open(args.log, "a") as f:
                body = sent.decode("utf-8", "replace").replace("\r", "\\r").replace("\n", "\\n")
                f.write("%s %s%s\n" % (self.command, self.path, (" | " + body) if sent else ""))
        port = self.server.server_address[1]
        path = self.path.split("#")[0]
        if path.startswith("/echo"):
            text = "%s %s\ncontent-type: %s\n\n" % (self.command, path, self.headers.get("Content-Type") or "")
            return self.reply(200, "text/plain", text.encode() + sent)
        if path.startswith("/status/"):
            code = int(path[8:11])
            return self.reply(code, "text/plain", ("status %d" % code).encode())
        if path.startswith("/redirect/"):
            return self.reply(302, "text/plain", b"moved", [("Location", "/" + path[10:])])
        if path.startswith("/cross/"):
            return self.reply(302, "text/plain", b"moved", [("Location", "http://localhost:%d/%s" % (port, path[7:]))])
        if path.startswith("/slow/"):
            time.sleep(int(path[6:]) / 1000.0)
            try:
                return self.reply(200, "text/plain", b"slow text")
            except (BrokenPipeError, ConnectionResetError):
                self.close_connection = True
                return None
        if path.startswith("/drip/"):
            n, ms = path[6:].split("/")
            return self.drip(int(n), int(ms))
        if path.startswith("/later/"):
            ms, path = path[7:].split("/", 1)
            time.sleep(int(ms) / 1000.0)
        rel = path.split("?")[0].lstrip("/") or "index.html"
        for root in ROOTS:
            full = os.path.normpath(os.path.join(root, rel))
            if full.startswith(root) and os.path.isfile(full):
                with open(full, "rb") as f:
                    data = f.read()
                ext = os.path.splitext(full)[1]
                if ext == ".html":
                    data = data.replace(b"PORT", str(port).encode())
                return self.reply(200, TYPES.get(ext, "application/octet-stream"), data)
        return self.reply(404, "text/plain", b"not found")

    do_GET = do_POST = do_PUT = do_DELETE = do_PATCH = do_HEAD = do_OPTIONS = handle_any


class Server(socketserver.ThreadingMixIn, http.server.HTTPServer):
    daemon_threads = True
    allow_reuse_address = True


srv = Server(("127.0.0.1", 0), Handler)
sys.stdout.write("%d\n" % srv.server_address[1])
sys.stdout.flush()
srv.serve_forever()
