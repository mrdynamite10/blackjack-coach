#!/bin/sh
# test.sh - tests the Docker IMAGE from the outside.
#
# Usage:  sh test.sh                 (tests blackjack:1.0)
#         sh test.sh blackjack:1.1   (tests another tag)
#
# test_blackjack.c already checks the maths inside C. This script checks
# something different: that the PACKAGED program behaves the same.
# I only use "docker run" here, like someone who downloaded my image
# and never saw the code.

# The image to test: the first word after the script name, or blackjack:1.0
IMAGE="${1:-blackjack:1.0}"
FAILS=0
COUNT=0

# says "<cards>" "<exact line it must print>"
# for hands that must WORK. $1 has no quotes on purpose, so "9 A 7" is
# split into three separate arguments: 9, A and 7.
says() {
  COUNT=$((COUNT + 1))
  # shellcheck disable=SC2086  # (splitting $1 into words is what I want here)
  got=$(docker run --rm "$IMAGE" $1 2>&1)
  if [ "$got" = "$2" ]; then
    echo "ok   $1"
  else
    echo "FAIL $1"
    echo "     got:      $got"
    echo "     expected: $2"
    FAILS=$((FAILS + 1))
  fi
}

# refuses "<cards>" <exit code>
# for input that must be REFUSED with one exact exit code.
# $? holds the exit code of the last command that ran.
refuses() {
  COUNT=$((COUNT + 1))
  # shellcheck disable=SC2086
  docker run --rm "$IMAGE" $1 > /dev/null 2>&1
  code=$?
  if [ "$code" -eq "$2" ]; then
    echo "ok   '$1' refused with exit code $code"
  else
    echo "FAIL '$1' gave exit code $code, expected $2"
    FAILS=$((FAILS + 1))
  fi
}

echo "Testing image $IMAGE"
echo

echo "== Hands the coach must get right =="
says "9 A 7"     "You: A 7 = soft 18 | Dealer: 9 | Advice: HIT | Bust risk: 0.0%"
says "6 10 6"    "You: 10 6 = hard 16 | Dealer: 6 | Advice: STAND | Bust risk: 59.2%"
says "10 10 6"   "You: 10 6 = hard 16 | Dealer: 10 | Advice: HIT | Bust risk: 59.2%"
says "5 8 8"     "You: 8 8 = hard 16 | Dealer: 5 | Advice: SPLIT | Bust risk: 61.2%"
says "9 6 5"     "You: 6 5 = hard 11 | Dealer: 9 | Advice: DOUBLE | Bust risk: 0.0%"
says "7 A K"     "You: A K = blackjack 21 | Dealer: 7 | Advice: STAND | Bust risk: 0.0%"
says "6 K 9 5"   "You: K 9 5 = hard 24 | Dealer: 6 | BUST, this hand is lost"
# lower case and T must be read as normal cards
says "a t q"     "You: 10 Q = hard 20 | Dealer: A | Advice: STAND | Bust risk: 93.9%"

echo
echo "== Input the coach must refuse =="
refuses "9 Z 7"       1     # not a card
refuses "9 A"         2     # only one card of mine
refuses "A A A A A"   3     # five aces do not exist in one deck

echo
echo "== The Kubernetes seat mode =="
says "--seat 2"  "Seat 2: You: 8 8 = hard 16 | Dealer: 5 | Advice: SPLIT | Bust risk: 61.2%"
refuses "--seat 5"    2     # only seats 0 to 4 exist

echo
echo "== The image itself =="
# The Dockerfile says USER 65534. If someone deletes that line, this catches it.
COUNT=$((COUNT + 1))
user=$(docker image inspect "$IMAGE" --format '{{.Config.User}}')
if [ "$user" = "65534:65534" ]; then
  echo "ok   the container does not run as root (user $user)"
else
  echo "FAIL the container runs as '$user', expected 65534:65534"
  FAILS=$((FAILS + 1))
fi

echo
if [ "$FAILS" -eq 0 ]; then
  echo "All $COUNT image tests passed"
else
  echo "$FAILS of $COUNT image tests FAILED"
fi
# 0 = green pipeline, anything else = red pipeline
[ "$FAILS" -eq 0 ]
