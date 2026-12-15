"""Loopback-only fixture for browser QA of the exact firmware phone HTML.

This simulates the HTTP contract, not an ESP32 radio or a physical OTA write.
Firmware model, artwork decode and OTA image checks have separate native tests.
"""
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
import json
from pathlib import Path
import re
from urllib.parse import parse_qs, urlsplit

ROOT = Path(__file__).resolve().parents[2]
tokens = []
for key, name, kind, power, defense, health in re.findall(
        r'\{0x([0-9A-F]{8})u, "([^"]+)", "([^"]*)", "([^"]*)", "([^"]*)", "([^"]*)"',
        (ROOT / "src/fab/fab_catalog.cpp").read_text()):
    tokens.append(dict(id=key, name=name, type=kind, power=power, defense=defense, health=health))
state = dict(version="2.1.0", board="FAB-PUCK-185B-v2", session="local-test-only", names=["Player 1", "Player 2"],
             format=0, initial=[40, 40], life=[40, 40], duration=3300, elapsed=0, remaining=3300, running=False,
             brightness=75, sound=False, dim=60, sleep=300, storage=True, artwork_count=42,
             record_limited=False, record_error=False, favorites=[], tokens=[])


class Fixture(BaseHTTPRequestHandler):
    def log_message(self, *args):
        pass

    def send(self, data, status=200, kind="application/json"):
        if isinstance(data, (dict, list)):
            data = json.dumps(data).encode()
        elif isinstance(data, str):
            data = data.encode()
        self.send_response(status)
        self.send_header("Content-Type", kind)
        self.send_header("Content-Length", str(len(data)))
        self.send_header("Cache-Control", "no-store")
        self.end_headers()
        self.wfile.write(data)

    def do_GET(self):
        path = urlsplit(self.path)
        if path.path == "/":
            return self.send((ROOT / "web/fab/index.html").read_bytes(), kind="text/html")
        if path.path == "/api/state":
            return self.send(state)
        if path.path == "/api/catalog":
            return self.send(dict(tokens=tokens))
        if path.path.startswith("/art/") and re.fullmatch(r"/art/[0-9A-F]{8}\.jpg", path.path):
            return self.send((ROOT / "data/tokens" / Path(path.path).name).read_bytes(), kind="image/jpeg")
        if path.path == "/api/records":
            return self.send(dict(files=[dict(name="match-00000001.csv", bytes=2400, current=True)]))
        if path.path == "/api/export":
            if self.headers.get("X-Puck-Token") != state["session"]:
                return self.send(dict(error="Session required"), 403)
            if parse_qs(path.query).get('file') == ['judge.csv']:
                return self.send('round,table,call_seconds,extension_minutes\r\n4,128,2,3\r\n', kind="text/csv")
            return self.send('elapsed_seconds,action,player,field,token_id,token_name,before,after\r\n0,"new_match","Player 1","life",00000000,"",40,40\r\n', kind="text/csv")
        return self.send(dict(error="Not found"), 404)

    def do_POST(self):
        body = self.rfile.read(int(self.headers.get("Content-Length", 0)))
        if self.headers.get("X-Puck-Token") != state["session"]:
            return self.send(dict(error="Session required"), 403)
        values = {k: v[0] for k, v in parse_qs(body.decode(errors="replace")).items()}
        path = urlsplit(self.path).path
        if path == "/api/favorite":
            key = values["id"]
            if key in state["favorites"]:
                state["favorites"].remove(key)
            elif len(state["favorites"]) < 8:
                state["favorites"].append(key)
            else:
                return self.send(dict(error="Favorites are full (8 max)."), 409)
        elif path in ("/api/push", "/api/preview", "/api/display"):
            ids = values["ids"].split(",") if path == "/api/display" else [values["id"]]
            if len(ids) > 4 or len(set(ids)) != len(ids) or any(key not in [t["id"] for t in tokens] for key in ids):
                return self.send(dict(error="Invalid token selection"), 400)
            if path == "/api/push":
                key = ids[0]
                if not any(t["id"] == key for t in state["tokens"]):
                    if "existing" in values:
                        return self.send(dict(error="This token is no longer on the table."), 409)
                    slot = next((i for i in range(8) if not any(t["slot"] == i for t in state["tokens"])), None)
                    if slot is None:
                        return self.send(dict(error="Token table is full."), 409)
                    state["tokens"].append(dict(slot=slot, id=key, quantity=1, life=0, tapped=False))
        elif path == "/api/token":
            token = next(t for t in state["tokens"] if t["slot"] == int(values["slot"]))
            field = values["field"]
            token[field] = not token[field] if field == "tapped" else max(0, min(999, token[field] + int(values["delta"])))
        elif path == "/api/remove":
            state["tokens"] = [t for t in state["tokens"] if t["slot"] != int(values["slot"])]
        elif path == "/api/settings":
            state["names"] = [values["me"], values["you"]]
            for key in ("brightness", "dim", "sleep"):
                state[key] = int(values[key])
            state["sound"] = values["sound"] == "1"
        elif path == "/api/new-match":
            state.update(format=int(values["format"]), initial=[int(values["me"]), int(values["you"])],
                         duration=int(values["minutes"]) * 60, running=False, tokens=[])
        elif path == "/api/update":
            return self.send(dict(error="Use an ESP32-S3 1.85B application image, not a factory image."), 400)
        else:
            return self.send(dict(error="Not found"), 404)
        return self.send(dict(ok=True))


if __name__ == "__main__":
    print("Phone UI fixture: http://127.0.0.1:8765 (no real device connected)", flush=True)
    ThreadingHTTPServer(("127.0.0.1", 8765), Fixture).serve_forever()
