#!/bin/sh
# test-web.sh - tests the WEBSITE, the whole chain at once:
#   curl -> server.py -> docker run blackjack:1.0 -> C program -> JSON -> curl
#
# Usage: the server must already be running in another terminal:
#   python3 server.py
# then:
#   sh test-web.sh
#
# I act like the web page: ask a question, read the JSON answer.
# If any link of the chain breaks, a test here fails.

URL="http://localhost:8000"
FAILS=0
COUNT=0

# expect "<what I test>" "<path>" "<text that must be in the answer>"
expect() {
  COUNT=$((COUNT + 1))
  answer=$(curl -s "$URL$2")
  # grep -F = plain text, not a pattern, so | and % are just characters
  if echo "$answer" | grep -qF -- "$3"; then
    echo "ok   $1"
  else
    echo "FAIL $1"
    echo "     got:      $answer"
    echo "     expected: ...$3..."
    FAILS=$((FAILS + 1))
  fi
}

echo "== The page =="
expect "home page loads"            "/"   "<title>Blackjack Coach</title>"
expect "page has the dealer picker" "/"   'id="dealer-picker"'
expect "page has the ask button"    "/"   "Ask the coach"

echo "== The /coach endpoint (spaces are written as + or %20 in a URL) =="
expect "soft 18 vs 9: hit"          "/coach?dealer=9&cards=A+7"     "Advice: HIT"
expect "16 vs 6: stand, 59.2% risk" "/coach?dealer=6&cards=10%206"  "Advice: STAND | Bust risk: 59.2%"
expect "commas work too"            "/coach?dealer=5&cards=8,8"     "Advice: SPLIT"
expect "a bust is reported"         "/coach?dealer=6&cards=K+9+5"   "BUST, this hand is lost"
expect "good answer is ok: true"    "/coach?dealer=9&cards=A+7"     '"ok": true'

echo "== Bad input must come back as ok: false =="
expect "a fake card"                "/coach?dealer=9&cards=A+Z"     '"ok": false'
expect "the error names the card"   "/coach?dealer=9&cards=A+Z"     "'Z' is not a card"
expect "no cards at all"            "/coach?dealer=9"               '"ok": false'
expect "a shell trick is just text" "/coach?dealer=9&cards=A+%3B+ls" '"ok": false'

echo "== Monitoring =="
expect "/metrics counts the hands"  "/metrics"  'blackjack_hands_total{result="ok"}'

echo
if [ "$FAILS" -eq 0 ]; then
  echo "All $COUNT website tests passed"
else
  echo "$FAILS of $COUNT website tests FAILED"
fi
[ "$FAILS" -eq 0 ]
