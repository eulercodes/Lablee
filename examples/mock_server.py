#!/usr/bin/env python3
"""Minimal HTTP detector for testing remote profiles. Usage: mock_server.py PORT [TOKEN]
Requires 'Authorization: Bearer TOKEN' (default secret123) or '?api_key=TOKEN'. Replies in a Roboflow-like shape."""
import json
import sys
from http.server import BaseHTTPRequestHandler, HTTPServer
from urllib.parse import parse_qs, urlparse

PORT = int(sys.argv[1])
TOKEN = sys.argv[2] if len(sys.argv) > 2 else "secret123"


class H(BaseHTTPRequestHandler):
    def do_POST(self):
        q = parse_qs(urlparse(self.path).query)
        ok = self.headers.get("Authorization") == f"Bearer {TOKEN}" or q.get("api_key", [""])[0] == TOKEN
        n = int(self.headers.get("Content-Length", 0))
        body = self.rfile.read(n)
        if not ok:
            self.send_response(401)
            self.end_headers()
            self.wfile.write(b'{"error":"unauthorized"}')
            return
        reply = {
            "received_bytes": len(body),
            "content_type": self.headers.get("Content-Type", "").split(";")[0],
            "predictions": [
                {"class": "person", "confidence": 0.93, "x": 100, "y": 80, "width": 60, "height": 40},
                {"class": "person", "confidence": 0.10, "x": 10, "y": 10, "width": 6, "height": 6},
                {"label": "car", "score": 0.77, "bbox": [200, 100, 300, 180]},
            ],
        }
        out = json.dumps(reply).encode()
        self.send_response(200)
        self.send_header("Content-Type", "application/json")
        self.send_header("Content-Length", str(len(out)))
        self.end_headers()
        self.wfile.write(out)

    def log_message(self, *a):
        pass


HTTPServer(("127.0.0.1", PORT), H).serve_forever()
