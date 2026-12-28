#!/usr/bin/env python3
"""A made-up server for the achievements, on this PC only. It has nothing to do with retroachievements.org: players, tokens and
achievements are invented here, and nobody's account is needed.

Usage: fake_server.py PORT FOLDER

It answers the requests rcheevos makes (dorequest.php) like the real one, as its documentation and the tests of rcheevos describe
them, and remembers for each player what he has earned, in FOLDER/state.json. For the test (scripts/core/tests/cheevo_tests.gd):
  /control?down=1            the server does not answer any more, down=0: it does again
  /control?refuse=1          the server does not accept the game file, as the real one does with the USA version (December 2026)
  /control?revoke=anna       the token of this player is not good any more
  /control?forget=1          an empty list of requests
  /log                       all requests so far, names of the fields only for password and token
"""
import json
import sys
import threading
import time
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
from urllib.parse import parse_qsl, urlparse

PLAYERS = {"anna": "first password", "ben": "p&ss=w%rd \u00fc", "cora": "third"}
SET = [(1, "On the Map", "Reach the world map", 1, "0x 03bd34=9"),
       (2, "Into the Level", "Play a level for one second", 2, "0x 03bd34=3_0xX088bd8>=60"),
       (3, "On the Way", "Walk to the right", 3, "I:0xW08b35c_0xX000060>450000_0x 03bd34=3"),
       (4, "Not Possible Here", "Needs a variable that has no name", 5, "0xH085ae4=1"),
       (5, "Patience", "Play a level for a long time", 10, "M:0xX088bd8>=100000_0x 03bd34=3"),
       (6, "Little Games", "Look at the minigames for five seconds", 2, "0x 03bd34=385_0xX08b668>=300"),
       # The opening of a new file is the same scene and takes 1660 steps
       (7, "The Beginning", "Look at the title of the DS game for half a minute", 1, "0x 03bd34=4_0xX08b668>=2000")]
lock = threading.Lock()
state = {"tokens": {}, "earned": {}, "count": 0, "requests": 0, "wrong": 0}
control = {"down": False, "refuse": False}
log = []


class Handler(BaseHTTPRequestHandler):
    protocol_version = "HTTP/1.1"

    def log_message(self, *args):
        pass

    def reply(self, data, status=200):
        body = json.dumps(data).encode()
        self.send_response(status)
        self.send_header("Content-Type", "application/json")
        self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        self.wfile.write(body)

    def do_GET(self):
        url = urlparse(self.path)
        q = dict(parse_qsl(url.query))
        with lock:
            if url.path == "/log":
                return self.reply(log)
            if "down" in q:
                control["down"] = q["down"] == "1"
            if "refuse" in q:
                control["refuse"] = q["refuse"] == "1"
            if "revoke" in q:
                state["tokens"].pop(q["revoke"], None)
            if "forget" in q:
                log.clear()
        self.reply({})

    def do_POST(self):
        body = self.rfile.read(int(self.headers.get("Content-Length", 0))).decode()
        q = dict(parse_qsl(body, keep_blank_values=True))
        with lock:
            seen = {k: "(there)" if k in ("p", "t") else v for k, v in q.items()}
            log.append({"path": self.path, "agent": self.headers.get("User-Agent", ""), "type": self.headers.get("Content-Type", ""), "down": control["down"], **seen})
            state["requests"] += 1
            state["wrong"] += q.get("h", "0") != "0" or self.path != "/dorequest.php" or not self.headers.get("User-Agent", "").startswith("VanillaDeluxe/") or q.get("r") == "submitlbentry"
            if control["down"]:
                self.close_connection = True
                self.connection.close()
                return
            answer, status = self.answer(q)
            Path(sys.argv[2], "state.json").write_text(json.dumps(state))
        self.reply(answer, status)

    def answer(self, q):
        user, what = q.get("u", "").lower(), q.get("r")
        if what == "gameid":            # nobody has to be signed in for this one
            return {"Success": True, "GameID": 1000000001 if control["refuse"] else 1}, 200
        if what == "login2":
            if "p" in q and PLAYERS.get(user) == q["p"]:
                state["count"] += 1
                state["tokens"][user] = f"token{state['count']}of{user}"
            elif "p" in q or not q.get("t") or state["tokens"].get(user) != q["t"]:
                return {"Success": False, "Status": 401, "Code": "invalid_credentials" if "p" in q else "expired_token", "Error": "Invalid user/password combination"}, 401
            earned = state["earned"].get(user, {})
            return {"Success": True, "User": user.capitalize(), "Token": state["tokens"][user], "Score": 0,
                    "SoftcoreScore": sum(a[3] for a in SET if str(a[0]) in earned), "Messages": 0}, 200
        if state["tokens"].get(user) != q.get("t"):
            return {"Success": False, "Status": 401, "Code": "expired_token", "Error": "The access token has expired"}, 401
        earned = state["earned"].setdefault(user, {})
        if what == "achievementsets" and control["refuse"]:
            return {"Success": True, "GameId": 1000000001, "Title": "Unsupported Game Version (Made-up Set)", "ConsoleId": 18, "ImageIconUrl": "", "RichPresenceGameId": 1000000001, "RichPresencePatch": "", "Sets": [{
                "AchievementSetId": 0, "GameId": 1000000001, "Title": None, "Type": "core", "ImageIconUrl": "", "Leaderboards": [],
                "Achievements": [{"ID": 101000001, "Title": "Unsupported Game Version", "Description": "This version of the game is known to not work with the defined achievements.", "Flags": 3, "Points": 0,
                                  "MemAddr": "1=1.300.", "Author": "", "BadgeName": "00000", "Created": 1, "Modified": 1}]}]}, 200
        if what == "achievementsets":
            return {"Success": True, "GameId": 1, "Title": "Made-up Set", "ConsoleId": 18, "ImageIconUrl": "", "RichPresenceGameId": 1, "RichPresencePatch": "Display:\nPlaying", "Sets": [{
                "AchievementSetId": 1, "GameId": 1, "Title": None, "Type": "core", "ImageIconUrl": "", "Leaderboards": [],
                "Achievements": [{"ID": a, "Title": t, "Description": d, "Flags": 3, "Points": p, "MemAddr": m, "Author": "nobody", "BadgeName": "0", "Created": 1, "Modified": 1} for a, t, d, p, m in SET]}]}, 200
        if what == "startsession":
            return {"Success": True, "HardcoreUnlocks": [], "Unlocks": [{"ID": int(a), "When": w} for a, w in earned.items()], "ServerNow": int(time.time())}, 200
        if what == "awardachievement":
            earned.setdefault(q["a"], int(time.time()))
            return {"Success": True, "Score": 0, "SoftcoreScore": sum(a[3] for a in SET if str(a[0]) in earned), "AchievementID": int(q["a"]), "AchievementsRemaining": len(SET) - len(earned)}, 200
        return {"Success": True}, 200


if __name__ == "__main__":
    kept = Path(sys.argv[2], "state.json")
    if kept.exists():
        state.update(json.loads(kept.read_text()))
    ThreadingHTTPServer(("127.0.0.1", int(sys.argv[1])), Handler).serve_forever()
