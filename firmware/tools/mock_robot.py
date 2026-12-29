"""
Robot falso para probar la app sin tener el Desk Buddy a mano.

Imita la API REST del firmware (ver docs/API.md) guardando todo en memoria.
Uso:
    python mock_robot.py [puerto]          (por defecto 8080)
En la app, en "¿No aparece?", escribe la IP del PC y el puerto, p. ej. 192.168.1.20:8080
(desde el emulador de Android el PC es 10.0.2.2:8080). El PIN sale por la consola.
"""
import json
import random
import secrets
import sys
import time
from datetime import datetime, timedelta
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer

STATE = {
    "token": None,
    "pin": None,
    "pin_exp": 0,
    "expression": "neutral",
    "message": None,
    "settings": {
        "name": "Buddy",
        "pomodoro": {"work": 25, "short": 5, "long": 15, "every": 4, "auto_break": True, "auto_work": False},
        "display": {"brightness": 70, "flip": False, "card_timeout": 15, "show_seconds": False},
        "night": {"enabled": True, "start": 1380, "end": 450, "screen_off": False},
        "liveliness": 60,
        "weather": {"enabled": True, "lat": 40.4168, "lon": -3.7038, "city": "Madrid"},
        "tz": "CET-1CEST,M3.5.0,M10.5.0/3",
        "countdowns": [{"name": "Vacaciones", "date": (datetime.now() + timedelta(days=23)).strftime("%Y-%m-%d")}],
    },
    "tasks": [],
    "next_id": 1,
    "pomo": {"state": "idle", "phase": "work", "end": 0, "remaining": 0, "total": 0, "done": 0},
    "stats": {"today": 3, "total": 57, "focus_minutes": 1425, "week": [3, 5, 4, 0, 6, 2, 1]},
    "boot": time.time(),
}


def add_task(d):
    t = {"id": STATE["next_id"], "title": d.get("title", ""), "type": d.get("type", "todo"),
         "date": d.get("date"), "time": d.get("time"), "days": d.get("days", []),
         "done": d.get("done", False), "remind": d.get("remind", True), "pending": False}
    STATE["next_id"] += 1
    STATE["tasks"].append(t)
    return t


add_task({"title": "Regar las plantas", "type": "weekly", "time": "19:00", "days": [1, 4]})
add_task({"title": "Llamar a mamá", "type": "once", "date": datetime.now().strftime("%Y-%m-%d"), "time": "18:30"})
add_task({"title": "Comprar pilas", "type": "todo"})
add_task({"title": "Tomar la vitamina", "type": "daily", "time": "09:00"})


def next_occurrence(t):
    if t["done"] or t["type"] == "todo":
        return None
    if t.get("snooze"):
        return t["snooze"]
    now = datetime.now()
    hh, mm = map(int, (t.get("time") or "09:00").split(":"))
    if t["type"] == "once":
        d = datetime.strptime(t["date"], "%Y-%m-%d").replace(hour=hh, minute=mm)
        return int(d.timestamp()) if d > now else None
    for i in range(8):
        d = (now + timedelta(days=i)).replace(hour=hh, minute=mm, second=0, microsecond=0)
        if d <= now:
            continue
        if t["type"] == "daily" or d.isoweekday() in t["days"]:
            return int(d.timestamp())
    return None


def task_json(t):
    o = {k: t[k] for k in ("id", "title", "type", "done", "remind", "pending")}
    if t["type"] == "once":
        o["date"] = t["date"]
    if t["type"] != "todo":
        o["time"] = t["time"]
    if t["type"] == "weekly":
        o["days"] = sorted(t["days"])
    o["next"] = next_occurrence(t)
    return o


def pomo_json():
    p = STATE["pomo"]
    s = STATE["settings"]["pomodoro"]
    rem = p["remaining"]
    if p["state"] == "running":
        rem = max(0, int(p["end"] - time.time()))
        if rem == 0:
            p["state"] = "waiting"
            p["phase"] = "short_break" if p["phase"] == "work" else "work"
    return {"state": p["state"], "phase": p["phase"], "remaining": rem, "total": p["total"],
            "done_in_cycle": p["done"], "every": s["every"], "stats": STATE["stats"]}


def pomo_start(phase):
    s = STATE["settings"]["pomodoro"]
    mins = {"work": s["work"], "short_break": s["short"], "long_break": s["long"]}[phase]
    STATE["pomo"].update(state="running", phase=phase, total=mins * 60, end=time.time() + mins * 60)


def merge(dst, src):
    for k, v in src.items():
        if isinstance(v, dict) and isinstance(dst.get(k), dict):
            merge(dst[k], v)
        else:
            dst[k] = v


class H(BaseHTTPRequestHandler):
    def _send(self, code, obj):
        body = json.dumps(obj, ensure_ascii=False).encode()
        self.send_response(code)
        self.send_header("Content-Type", "application/json; charset=utf-8")
        self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        self.wfile.write(body)

    def _err(self, code, e):
        self._send(code, {"ok": False, "error": e})

    def _body(self):
        n = int(self.headers.get("Content-Length") or 0)
        if not n:
            return {}
        try:
            return json.loads(self.rfile.read(n).decode())
        except Exception:
            return {}

    def _auth(self):
        a = self.headers.get("Authorization", "")
        if STATE["token"] and a == "Bearer " + STATE["token"]:
            return True
        self._err(401, "not_paired")
        return False

    def log_message(self, fmt, *args):
        print("  " + self.command, self.path)

    def do_GET(self): self.route("GET")
    def do_POST(self): self.route("POST")
    def do_PUT(self): self.route("PUT")
    def do_DELETE(self): self.route("DELETE")

    def route(self, m):
        p = self.path.split("?")[0]
        b = self._body() if m in ("POST", "PUT") else {}
        if p == "/api/info":
            return self._send(200, {"name": STATE["settings"]["name"], "id": "deskbuddy-mock", "fw": "1.0.0-mock",
                                    "authorized": self.headers.get("Authorization") == f"Bearer {STATE['token']}"})
        if p == "/api/pair" and m == "POST":
            if "pin" not in b:
                STATE["pin"] = f"{random.randint(100000, 999999)}"
                STATE["pin_exp"] = time.time() + 120
                print(f"\n  >>> PIN en la pantalla del robot: {STATE['pin']} <<<\n", flush=True)
                return self._send(200, {"ok": True, "expires_in": 120})
            if not STATE["pin"] or time.time() > STATE["pin_exp"]:
                return self._err(410, "pin_expired")
            if b["pin"] != STATE["pin"]:
                return self._err(403, "wrong_pin")
            STATE["pin"] = None
            STATE["token"] = STATE["token"] or secrets.token_hex(16)
            return self._send(200, {"ok": True, "token": STATE["token"]})
        if not self._auth():
            return
        if p == "/api/state":
            return self._send(200, {
                "name": STATE["settings"]["name"], "fw": "1.0.0-mock", "time": int(time.time()), "time_valid": True,
                "uptime": int(time.time() - STATE["boot"]), "free_heap": 143000, "expression": STATE["expression"],
                "screen": "eyes", "night": False, "message": STATE["message"],
                "pending_tasks": sum(1 for t in STATE["tasks"] if t["pending"]),
                "wifi": {"ssid": "MiFibra-2A4C", "ip": "192.168.1.137", "rssi": -58},
                "pomodoro": pomo_json(),
                "weather": {"temp": 12.4, "tmax": 15, "tmin": 6, "code": 2, "desc": "Algo nuboso",
                            "rain_prob": 20, "updated": int(time.time())} if STATE["settings"]["weather"]["enabled"] else None,
            })
        if p == "/api/settings":
            if m == "PUT":
                merge(STATE["settings"], b)
            return self._send(200, STATE["settings"])
        if p == "/api/tasks":
            if m == "POST":
                return self._send(200, task_json(add_task(b)))
            return self._send(200, [task_json(t) for t in STATE["tasks"]])
        if p.startswith("/api/tasks/"):
            parts = p.split("/")
            t = next((x for x in STATE["tasks"] if str(x["id"]) == parts[3]), None)
            if not t:
                return self._err(404, "no_task")
            if len(parts) > 4 and parts[4] == "done":
                t["done"] = t["type"] in ("todo", "once")
                t["pending"] = False
            elif len(parts) > 4 and parts[4] == "snooze":
                t["snooze"] = int(time.time()) + 60 * int(b.get("minutes", 10))
                t["pending"] = False
            elif m == "PUT":
                t.update({k: v for k, v in b.items() if k in ("title", "type", "date", "time", "days", "remind", "done")})
            elif m == "DELETE":
                STATE["tasks"].remove(t)
                return self._send(200, {"ok": True})
            return self._send(200, task_json(t))
        if p == "/api/pomodoro":
            a = b.get("action", "")
            P = STATE["pomo"]
            if a == "start" and P["state"] == "idle":
                pomo_start("work")
            elif a == "pause" and P["state"] == "running":
                P["remaining"] = max(0, int(P["end"] - time.time()))
                P["state"] = "paused"
            elif a == "resume" and P["state"] == "paused":
                P["end"] = time.time() + P["remaining"]
                P["state"] = "running"
            elif a == "stop":
                P.update(state="idle", phase="work", done=0)
            elif a in ("skip", "next"):
                if P["phase"] == "work":
                    P["done"] += 1
                    STATE["stats"]["today"] += 1
                pomo_start("work" if P["phase"] != "work" else "short_break")
            return self._send(200, pomo_json())
        if p == "/api/message":
            STATE["message"] = None if m == "DELETE" else b.get("text")
            if m == "POST":
                STATE["expression"] = b.get("expression", "love")
            return self._send(200, {"ok": True})
        if p == "/api/expression":
            STATE["expression"] = b.get("expression", "neutral")
            return self._send(200, {"ok": True})
        if p == "/api/unpair":
            STATE["token"] = None
            return self._send(200, {"ok": True})
        if p in ("/api/time", "/api/identify", "/api/reboot", "/api/wifi/forget", "/api/factory_reset"):
            print("  (acción:", p, b, ")")
            return self._send(200, {"ok": True})
        self._err(404, "not_found")


if __name__ == "__main__":
    port = int(sys.argv[1]) if len(sys.argv) > 1 else 8080
    host = sys.argv[2] if len(sys.argv) > 2 else "0.0.0.0"  # "127.0.0.1" para solo el emulador
    print(f"Robot falso escuchando en {host}:{port}. Ctrl+C para salir.", flush=True)
    ThreadingHTTPServer((host, port), H).serve_forever()
