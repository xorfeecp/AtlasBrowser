import http.server, json, os, re, socketserver, sys, urllib.parse
class H(http.server.SimpleHTTPRequestHandler):
    protocol_version = 'HTTP/1.1'
    def log_message(s, *a): pass
    def do_GET(s):
        u = urllib.parse.urlsplit(s.path)
        if u.path == '/report':
            open('/tmp/report.jsonl', 'a').write(json.dumps(dict(urllib.parse.parse_qsl(u.query))) + '\n')
            s.send_response(204); s.send_header('Content-Length', '0'); s.end_headers(); return
        f = '.' + u.path
        if not os.path.isfile(f): s.send_error(404); return
        d = open(f, 'rb').read(); a, b, code = 0, len(d) - 1, 200
        m = re.match(r'bytes=(\d+)-(\d*)', s.headers.get('Range', ''))
        if m: a = int(m[1]); b = int(m[2]) if m[2] else b; code = 206
        s.send_response(code); s.send_header('Content-Type', s.guess_type(f)); s.send_header('Accept-Ranges', 'bytes'); s.send_header('Cache-Control', 'max-age=600')
        if m: s.send_header('Content-Range', f'bytes {a}-{b}/{len(d)}')
        s.send_header('Content-Length', str(b - a + 1)); s.end_headers()
        try: s.wfile.write(d[a:b + 1])
        except ConnectionError: pass
class S(socketserver.ThreadingMixIn, http.server.HTTPServer): daemon_threads = True
S(('', 8000), H).serve_forever()
