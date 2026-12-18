"""Local stand-in for api.higgsfield.ai used by the end-to-end test. Usage: mock_higgsfield.py PORT MEDIA_DIR LOG"""
import json, sys, threading
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer

PORT, MEDIA, LOG = int(sys.argv[1]), sys.argv[2], sys.argv[3]
KEY = "Key test_id:test_secret_123"
polls = {}
lock = threading.Lock()

def log(entry):
    with lock, open(LOG, "a") as f:
        f.write(json.dumps(entry) + "\n")

class H(BaseHTTPRequestHandler):
    def log_message(self, *a): pass
    def reply(self, code, obj=None, raw=None, ctype="application/json"):
        data = raw if raw is not None else json.dumps(obj).encode()
        self.send_response(code); self.send_header("Content-Type", ctype)
        self.send_header("Content-Length", str(len(data))); self.end_headers(); self.wfile.write(data)
    def authed(self):
        if self.headers.get("Authorization") != KEY:
            self.reply(401, {"detail": "Invalid credentials"}); return False
        return True
    def do_POST(self):
        body = self.rfile.read(int(self.headers.get("Content-Length") or 0)).decode()
        log({"method": "POST", "path": self.path, "body": body, "idem": self.headers.get("Idempotency-Key")})
        if not self.authed(): return
        if self.path.startswith("/estimate/"):
            return self.reply(200, {"usd": "9.5" if "expensive" in body else "0.25"})
        if self.path.endswith("/cancel"):
            return self.reply(202, {"status": "canceled"})
        rid = "req-%d" % len(polls)
        polls[rid] = {"n": 0, "image": "image" in self.path or "soul" in self.path, "nsfw": "forbidden" in body}
        self.reply(200, {"status": "queued", "request_id": rid,
                         "status_url": "http://127.0.0.1:%d/requests/%s/status" % (PORT, rid),
                         "cancel_url": "http://127.0.0.1:%d/requests/%s/cancel" % (PORT, rid)})
    def do_GET(self):
        log({"method": "GET", "path": self.path})
        if self.path.startswith("/files/"):
            with open(MEDIA + "/" + self.path.split("?")[0][7:], "rb") as f:
                return self.reply(200, raw=f.read(), ctype="application/octet-stream")
        if not self.authed(): return
        rid = self.path.split("/")[2]
        p = polls[rid]; p["n"] += 1
        if p["n"] == 1: return self.reply(200, {"status": "queued", "request_id": rid})
        if p["n"] == 2: return self.reply(200, {"status": "in_progress", "request_id": rid})
        if p["nsfw"]: return self.reply(200, {"status": "nsfw", "request_id": rid})
        base = "http://127.0.0.1:%d/files/" % PORT
        if p["image"]: return self.reply(200, {"status": "completed", "images": [{"url": base + "still.png"}]})
        return self.reply(200, {"status": "completed", "video": {"url": base + "clip.mp4?sig=abc"}})

ThreadingHTTPServer(("127.0.0.1", PORT), H).serve_forever()
