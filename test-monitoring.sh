#!/bin/sh
# test-monitoring.sh - checks that the numbers really flow:
#   server.py /metrics  ->  Prometheus  ->  Grafana
#
# Two things must already run:
#   1. the website:     HOST=0.0.0.0 python3 server.py
#   2. the monitoring:  docker compose up -d
# then:  sh test-monitoring.sh

SITE="http://localhost:8000"
PROM="http://localhost:9090"
GRAFANA="http://localhost:3000"
FAILS=0

# expect "<what>" "<address>" "<text that must be in the answer>"
expect() {
  if curl -s "$2" | grep -qF -- "$3"; then
    echo "ok   $1"
  else
    echo "FAIL $1 (no '$3' at $2)"
    FAILS=$((FAILS + 1))
  fi
}

# wait_for "<address>" "<text>": tries for 60 s. Grafana needs a while to start.
wait_for() {
  for _ in $(seq 1 60); do
    curl -s "$1" | grep -qF -- "$2" && return 0
    sleep 1
  done
  return 1
}

# count "<label>": reads one number from /metrics, e.g. count 'advice="SPLIT"'
count() {
  curl -s "$SITE/metrics" | grep -F "$1" | cut -d' ' -f2
}

# goes_up "<what>" "<label>" "<request>": the number must grow by exactly 1
goes_up() {
  before=$(count "$2")
  curl -s "$SITE$3" > /dev/null
  after=$(count "$2")
  if [ "$after" -eq $((before + 1)) ]; then
    echo "ok   $1 ($before -> $after)"
  else
    echo "FAIL $1 (was $before, now $after, expected +1)"
    FAILS=$((FAILS + 1))
  fi
}

echo "== 1. The website's own numbers =="
expect "metrics page has the hand counter"  "$SITE/metrics"  "blackjack_hands_total"
expect "metrics page has the timing"        "$SITE/metrics"  "blackjack_hand_seconds_sum"
goes_up "a good hand counts as ok"     'result="ok"'      "/coach?dealer=9&cards=A+7"
goes_up "a bad hand counts as error"   'result="error"'   "/coach?dealer=9&cards=A+Z"
goes_up "a pair of 8s counts a SPLIT"  'advice="SPLIT"'   "/coach?dealer=5&cards=8+8"

echo "== 2. Prometheus =="
wait_for "$PROM/-/ready" "Ready"
expect "Prometheus is ready"  "$PROM/-/ready"  "Ready"
# The first scrape can take a few seconds: try for 30 s until up = 1
for _ in $(seq 1 30); do
  reply=$(curl -s -G "$PROM/api/v1/query" --data-urlencode 'query=up{job="blackjack-website"}')
  echo "$reply" | grep -qF '"1"]' && break
  sleep 1
done
if echo "$reply" | grep -qF '"1"]'; then
  echo "ok   Prometheus reaches the website (up = 1)"
else
  echo "FAIL Prometheus cannot reach the website: $reply"
  FAILS=$((FAILS + 1))
fi
expect "my 3 alert rules are loaded"  "$PROM/api/v1/rules"  "PlayersKeepBusting"

echo "== 3. Grafana =="
wait_for "$GRAFANA/api/search?query=Blackjack" "Blackjack Coach"
expect "Grafana is healthy"        "$GRAFANA/api/health"                  '"ok"'
expect "Grafana knows Prometheus"  "$GRAFANA/api/datasources"             "prometheus"
expect "my dashboard is loaded"    "$GRAFANA/api/search?query=Blackjack"  "Blackjack Coach"

echo
if [ "$FAILS" -eq 0 ]; then
  echo "All monitoring tests passed"
else
  echo "$FAILS monitoring tests FAILED"
fi
[ "$FAILS" -eq 0 ]
