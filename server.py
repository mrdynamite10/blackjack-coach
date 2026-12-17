# server.py - the small web server between the page and the Docker image.
#
#   browser  --(/coach?dealer=9&cards=A+7)-->  server.py
#   server.py --(docker run --rm blackjack:1.0 9 A 7)--> the C program
#   the C program prints one line --> server.py wraps it in JSON --> browser
#
# Start:  python3 server.py
# Open:   http://localhost:8000
#
# It also counts what happens and shows the numbers at /metrics,
# so Prometheus can collect them and Grafana can draw them (Level 5).
# Only the Python standard library is used, nothing to pip install.

import json
import os
import re
import subprocess
import time
from http.server import BaseHTTPRequestHandler, HTTPServer
from urllib.parse import urlparse, parse_qs

IMAGE = "blackjack:1.0"
PORT = 8000

# "localhost" = only my own computer can open the site (safe default).
# For monitoring, Prometheus runs inside Docker and needs HOST=0.0.0.0.
HOST = os.environ.get("HOST", "localhost")

# A hand has at most 11 cards. I let 12 through, so the C program
# itself says "too many cards" instead of the server hiding it.
MAX_WORDS = 12

# The numbers I keep for /metrics. They reset when the server restarts.
stats = {"ok": 0, "error": 0, "seconds": 0.0}
advice_seen = {"HIT": 0, "STAND": 0, "DOUBLE": 0, "SPLIT": 0, "BUST": 0}


def ask_the_coach(dealer, cards_text):
    """Runs the container and returns (ok, line printed by the C program)."""
    # "A 7" or "A,7" -> ["A", "7"]
    cards = [c for c in re.split(r"[\s,]+", cards_text) if c][:MAX_WORDS]

    # The arguments go as a LIST, not as one shell command. So even if
    # someone types "; rm -rf /" as a card, it is just a strange card
    # and the C program answers "is not a card".
    run = subprocess.run(
        ["docker", "run", "--rm", IMAGE, dealer] + cards,
        capture_output=True, text=True, timeout=20,
    )
    if run.returncode == 0:
        return True, run.stdout.strip()
    return False, run.stderr.strip() or "Something went wrong."


class Handler(BaseHTTPRequestHandler):

    def do_GET(self):
        url = urlparse(self.path)
        if url.path == "/":
            self.send_page()
        elif url.path == "/coach":
            self.coach(parse_qs(url.query))
        elif url.path == "/metrics":
            self.send_metrics()
        else:
            self.send_error(404)

    def send_page(self):
        with open("index.html", "rb") as f:
            self.reply(200, "text/html; charset=utf-8", f.read())

    # /coach?dealer=9&cards=A+7  ->  {"ok": true, "output": "You: A 7 = soft 18 | ..."}
    def coach(self, query):
        dealer = query.get("dealer", [""])[0]
        cards = query.get("cards", [""])[0]

        start = time.time()
        ok, line = ask_the_coach(dealer, cards)
        stats["seconds"] += time.time() - start
        stats["ok" if ok else "error"] += 1

        # Count which advice was given, e.g. "Advice: HIT" -> HIT
        if ok:
            found = re.search(r"Advice: (\w+)", line)
            advice_seen["BUST" if "BUST" in line else found.group(1)] += 1

        body = json.dumps({"ok": ok, "output": line}).encode()
        self.reply(200, "application/json", body)

    # The text format Prometheus reads: "name{label="x"} number", one per line.
    # counter = a number that only goes up; Prometheus works out "per second" itself.
    def send_metrics(self):
        lines = [
            "# HELP blackjack_hands_total Hands checked by the coach, by result.",
            "# TYPE blackjack_hands_total counter",
            'blackjack_hands_total{result="ok"} %d' % stats["ok"],
            'blackjack_hands_total{result="error"} %d' % stats["error"],
            "# HELP blackjack_advice_total How often each advice was given.",
            "# TYPE blackjack_advice_total counter",
        ]
        for advice, count in advice_seen.items():
            lines.append('blackjack_advice_total{advice="%s"} %d' % (advice, count))
        lines += [
            "# HELP blackjack_hand_seconds Time to answer one hand (docker run included).",
            "# TYPE blackjack_hand_seconds summary",
            "blackjack_hand_seconds_sum %f" % stats["seconds"],
            "blackjack_hand_seconds_count %d" % (stats["ok"] + stats["error"]),
        ]
        self.reply(200, "text/plain; version=0.0.4", ("\n".join(lines) + "\n").encode())

    def reply(self, status, content_type, body):
        self.send_response(status)
        self.send_header("Content-Type", content_type)
        self.end_headers()
        self.wfile.write(body)


if __name__ == "__main__":
    print("Blackjack coach on http://localhost:%d  (Ctrl+C to stop)" % PORT)
    HTTPServer((HOST, PORT), Handler).serve_forever()
