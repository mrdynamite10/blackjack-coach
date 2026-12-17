# Blackjack Coach

*Software Development and Operation, project 2026. Made by: Seif Mohamed*

You sit at a blackjack table. The dealer shows a 6, you hold a 10 and a 6. Do you take another card?

This little C program answers that. You give it the dealer's card and your cards, and it prints one line:

```
$ ./blackjack 6 10 6
You: 10 6 = hard 16 | Dealer: 6 | Advice: STAND | Bust risk: 59.2%
```

It's the same program five ways: straight in C, inside a Docker image, as Kubernetes Jobs, tested by GitHub Actions, and behind a small website. The idea came from the exponential example from class. I swapped `pow()` for something with more moving parts.

\---

## Contents

1. [What the program calculates](#1-what-the-program-calculates)
2. [The files](#2-the-files)
3. [The big picture: why all these tools?](#3-the-big-picture-why-all-these-tools)
4. [Install the tools](#4-install-the-tools)
5. [Level 0: Git](#level-0-git)
6. [Level 1: Run the C program](#level-1-run-the-c-program)
7. [Level 2: Docker](#level-2-docker)
8. [Level 3: Kubernetes](#level-3-kubernetes)
9. [Level 4: GitHub Actions](#level-4-github-actions)
10. [Level 5: The website](#level-5-the-website)
11. [Level 6 (extra): Monitoring](#level-6-extra-monitoring)
12. [Testing](#testing)
13. [Things that went wrong](#things-that-went-wrong-and-what-i-learned)
14. [Words for the exam](#words-for-the-exam)

\---

## 1\. What the program calculates

Three inputs go in: the dealer's face-up card, and two or more of my cards. Three things come out:

**1. My total, soft or hard.** An ace is worth 1 or 11. If one ace can count as 11 without going over 21, the hand is *soft* (A 7 = soft 18). Otherwise it's *hard*. Only one ace can ever be 11, because two would already be 22.

**2. The advice: HIT, STAND, DOUBLE or SPLIT.** This is "basic strategy", the chart people print on little cards and take to casinos. In `advise()` it's just a lot of `if`s: pairs first, then soft hands, then hard hands. DOUBLE only works on the first two cards. With three cards the program falls back to hit or stand.

**3. The bust risk.** This is the part I like most. The chance that the next card puts me over 21, counting only the cards still left in one 52-card deck. The cards on the table are gone, so they can't come again.

Example: `10 6` against a dealer `6`. I bust on any 6, 7, 8, 9, 10, J, Q or K, which is 8 ranks × 4 = 32 cards. But one 10 and two 6s are already on the table, so 29 bust cards are left out of 49. 29 / 49 = **59.2%**.

Because of this, two hands with the same total can have different odds. `10 6` busts 59.2% of the time, `10 4 2` busts 62.5%, because the small cards I'm holding were "safe" cards that can't come anymore.

**Exit codes.** These matter, because Docker, Kubernetes and GitHub Actions only look at this number:

|Code|Meaning|Example|
|-|-|-|
|0|all good (a bust is still a correct answer)|`9 A 7`|
|1|something isn't a card|`9 Z 7`|
|2|wrong number of cards|`9 A`|
|3|impossible with one deck|`A A A A A` (five aces)|

Rules I assume: dealer stands on soft 17, double on any first two cards, splitting allowed.

## 2\. The files

|File|What it does|
|-|-|
|`blackjack.c`|The program. All the maths is here.|
|`test\_blackjack.c`|54 C tests: unit tests on the functions and tests that run the real program.|
|`Dockerfile`|Builds the image. It **runs the C tests during the build**, so a broken coach never becomes an image.|
|`test.sh`|14 tests on the Docker image, from the outside, with `docker run`.|
|`Job.yaml`|Kubernetes: one Pod, one hand. Must succeed.|
|`Job-bad.yaml`|Kubernetes: five aces. Must **fail**.|
|`Job-table.yaml`|Kubernetes: one Job, **five Pods**, each one a seat at the table with its own hand.|
|`CronJob.yaml`|Kubernetes: replays a hand every 10 minutes.|
|`server.py`|Tiny web server: page in, `docker run` out, JSON back.|
|`index.html`|The page: a green card table where you click cards.|
|`test-web.sh`|13 tests on the website with `curl`.|
|`.github/workflows/ci.yml`|Pipeline 1: lint → C tests → Docker → Kubernetes → publish. No interface.|
|`.github/workflows/ci-website.yml`|Pipeline 2: the same program through the website.|
|`.github/workflows/ci-monitoring.yml`|Pipeline 3 (extra): Prometheus and Grafana.|
|`prometheus.yml`, `alerts.yml`, `docker-compose.yml`, `grafana/`|Monitoring setup (extra).|
|`test-monitoring.sh`|Tests that the numbers reach Prometheus and Grafana.|
|`.gitignore`|Files git should not keep (compiled programs, test reports, saved images).|

## 3\. The big picture: why all these tools?

```mermaid
flowchart LR
    code\["blackjack.c"] -->|docker build<br/>runs the C tests| image\["Docker image<br/>blackjack:1.0"]
    image -->|docker run| cli\["one answer<br/>in the terminal"]
    image -->|minikube image load| k8s\["Kubernetes<br/>Job / 5-Pod Job / CronJob"]
    image --> server\["server.py"]
    browser\["index.html<br/>in the browser"] -->|/coach?dealer=6\&cards=10+6| server
    server -->|JSON| browser
    server -->|/metrics| prom\["Prometheus"] --> graf\["Grafana"]
    push\["git push"] --> gha\["GitHub Actions<br/>tests everything"] -->|all green on main| ghcr\["ghcr.io package"]
```

My own one-line reason for each tool:

* **Git**: so I can go back in time, and so my teacher can see how the project grew, commit by commit.
* **Docker**: "it works on my machine" is not good enough. The image carries the program *and* everything it needs, so anyone can run exactly the same thing at home or on any other computer with one command. My image is only about 1 MB because it holds nothing except the program.
* **Kubernetes**: Docker runs one container on one computer. Kubernetes decides *where* and *how many*, restarts or retries things, and runs them on a schedule. I use it to run one hand, a table of five hands at once, and a timed drill.
* **GitHub Actions**: every push gets checked by a clean machine I don't control. If I break something, the pipeline turns red before anyone else sees it.
* **Website**: a person shouldn't need a terminal to ask "should I hit?".
* **Prometheus/Grafana**: once something runs, you want to *see* it running: how many hands, how many errors, how fast.

## 4\. Install the tools

|Tool|For|Check that it works|
|-|-|-|
|gcc|Level 1|`gcc --version`|
|Docker Desktop|Levels 2, 5, 6|`docker run --rm hello-world`|
|kubectl + minikube|Level 3|`kubectl version --client`, `minikube version`|
|Python 3 + curl|Level 5|`python3 --version`|

* Mac: `brew install gcc kubectl minikube` and `brew install --cask docker`
* Windows: use WSL (Ubuntu) for gcc, plus `winget install Docker.DockerDesktop Kubernetes.kubectl Kubernetes.minikube`
* Linux: `sudo apt install gcc curl python3`, then Docker, kubectl and minikube from their websites

After installing, open a **new** terminal so it finds the new commands.

\---

## Level 0: Git

```bash
git clone https://github.com/<your-user>/blackjack-coach.git
cd blackjack-coach
```

How I worked:

* `main` is the branch that must always be green. Only `main` publishes the image.
* `broken` is where I break things on purpose to watch the pipeline catch it (see Level 4).
* Small commits with messages that say *what* changed, like "add bust risk" rather than "update".

Commands I used the most: `git status`, `git add <file>`, `git commit -m "..."`, `git push`, `git log --oneline`, `git checkout -b broken`.

## Level 1: Run the C program

```bash
gcc -Wall -Wextra -o blackjack blackjack.c

./blackjack 9 A 7          # dealer 9, me: ace + 7
./blackjack 5 8 8          # pair of 8s -> SPLIT
./blackjack 6 K 9 5        # 24 -> BUST
./blackjack                # no arguments: it asks me for the cards
./blackjack --seat 2       # one of the 5 ready-made hands (used by Kubernetes)
./blackjack 9 Z 7; echo $? # bad card -> prints the error, exit code 1
```

Cards: `A 2 3 4 5 6 7 8 9 10 J Q K`. `T` also means 10, and lower case is fine.

Run the C tests:

```bash
gcc -Wall -Wextra -o test\_blackjack test\_blackjack.c \&\& ./test\_blackjack
```

The last line should say `54 passed, 0 failed`.

How the test file reaches the private (`static`) functions: it does `#include "blackjack.c"`. But both files have a `main()`, and a program can only have one. So the test file first sets `#define BLACKJACK\_NO\_MAIN`, and `blackjack.c` puts `#ifndef BLACKJACK\_NO\_MAIN` around its `main()`. The test file gets the maths without the main.

## Level 2: Docker

```bash
docker build -t blackjack:1.0 .           # build (the C tests run in here!)
docker run --rm blackjack:1.0 9 A 7       # run one hand
docker run --rm blackjack:1.0 A A A A A   # five aces -> error, exit code 3
docker images blackjack:1.0               # size: about 1 MB
docker build --build-arg VERSION=1.1 -t blackjack:1.1 .
docker inspect blackjack:1.1 --format '{{.Config.Labels.version}}'   # -> 1.1
sh test.sh                                # 14 tests on the image
```

**Image vs container:** the image is the recipe plus the ingredients, frozen. A container is one running copy of it. `--rm` deletes the container when it stops, so they don't pile up.

**How my Dockerfile works (multi-stage):**

1. **Stage `build`** starts from `gcc:14.2`, a big image with the compiler. A fixed version, so it builds the same way next year.

   * It copies only `blackjack.c` and `test\_blackjack.c`, not the whole folder.
   * It **compiles and runs the tests**. If one test fails, `RUN` fails, and the build stops. No image.
   * It compiles the real program with `-static`, which puts all libraries *inside* the program.
2. **Stage 2** starts `FROM scratch`, a completely empty image. It copies in only the finished program. No shell, no tools, nothing an attacker could use. That's why `-static` was needed: there are no libraries in `scratch`.
3. `USER 65534:65534` means the program runs as "nobody", not root.
4. `ENTRYPOINT \["/blackjack"]`: whatever comes after the image name in `docker run` becomes the program's arguments.

## Level 3: Kubernetes

```bash
docker build -t blackjack:1.0 .
minikube start --driver=docker
minikube image load blackjack:1.0      # copy my image INTO minikube
kubectl get nodes                      # must say Ready
```

> If minikube gives you trouble: Docker Desktop → Settings → Kubernetes → Enable, then `kubectl config use-context docker-desktop` (no image loading needed).

**One Pod:**

```bash
kubectl apply -f Job.yaml
kubectl logs job/blackjack-job         # You: A 7 = soft 18 | Dealer: 9 | Advice: HIT | ...
```

**A Job that must fail:**

```bash
kubectl apply -f Job-bad.yaml
kubectl get jobs                       # blackjack-bad-job shows Failed
kubectl logs job/blackjack-bad-job     # Error: one deck has only 4 of each card...
```

`backoffLimit: 0` means no retries. Without it, Kubernetes would try again six times. A wrong hand doesn't get right on the second try.

**Many Pods, one Job (a full table):**

```bash
kubectl apply -f Job-table.yaml
kubectl get pods -l job-name=blackjack-table             # 5 Pods
kubectl logs -l job-name=blackjack-table --prefix        # 5 different answers
```

`completions: 5` means the Job is done after 5 Pods succeed. `parallelism: 3` means at most 3 run at the same time. `completionMode: Indexed` makes Kubernetes number the Pods 0 to 4 and give each one its number in the variable `JOB\_COMPLETION\_INDEX`. My program reads that variable when it gets `--seat` with no number, so every Pod plays a different seat, from STAND to SPLIT to blackjack. Try changing `parallelism` to 1 and run `kubectl get pods -w` to watch them go one by one.

**On a timer:**

```bash
kubectl apply -f CronJob.yaml
kubectl get cronjob                                         # schedule \*/10 \* \* \* \*
kubectl create job drill-now --from=cronjob/blackjack-drill # don't wait 10 minutes
kubectl logs job/drill-now
```

A CronJob makes a *new Job* on every tick of the schedule, and that Job makes a Pod. `concurrencyPolicy: Forbid` means that if the last drill is still running, the next one is skipped.

**Job vs CronJob in one sentence:** a Job runs once; a CronJob is a Job with an alarm clock.

**Clean up:**

```bash
kubectl delete -f Job.yaml -f Job-bad.yaml -f Job-table.yaml -f CronJob.yaml
kubectl delete job drill-now
```

Every Pod also has `resources` (requests = what the scheduler keeps free, limits = the hard ceiling) and `runAsNonRoot: true`, matching the `USER` in the Dockerfile.

## Level 4: GitHub Actions

Every push to `main` or `broken` and every pull request starts the pipelines. Open the **Actions** tab to watch them.

**`ci.yml` (the program without an interface):**

```
lint ──> c-tests ──> docker ──> kubernetes ──> publish (main only)
```

|Job|What it does|
|-|-|
|`lint`|hadolint reads the Dockerfile, shellcheck reads my `.sh` files. Nothing runs yet.|
|`c-tests`|compiles and runs `test\_blackjack.c` straight on the machine.|
|`docker`|builds the image (the C tests run *again*, inside), runs `test.sh`, saves the image as a `.tar` file.|
|`kubernetes`|starts minikube, loads the `.tar`, runs all four YAML files and checks the **answers**, not only "it finished". It also counts that the table Job really made 5 Pods.|
|`publish`|only on `main` and only if everything passed: pushes the image to `ghcr.io/<your-user>/blackjack` with three tags: `1.0`, `latest` and the commit hash.|

Why the order? Cheap checks first. If the Dockerfile has a typo, there's no point booting a Kubernetes cluster for a minute.

Why save the image as a file? Every job gets a **new, empty** machine. The `kubernetes` job can't see the image the `docker` job built unless I hand it over as an *artifact*. Artifacts are also where the test reports end up. You can download them from the run page.

**`ci-website.yml` (the program with the interface):** builds the image, starts `server.py` in the background, waits until it answers, and runs `test-web.sh`.

**Try breaking it:**

```bash
git checkout -b broken
# in blackjack.c, inside bust\_chance(), change  > 21  to  >= 21
git commit -am "break the bust maths on purpose"
git push -u origin broken
```

The `c-tests` job turns red and everything after it is skipped. `publish` would never run here anyway, because this isn't `main`.

## Level 5: The website

```bash
docker build -t blackjack:1.0 .
python3 server.py
# open http://localhost:8000
```

Click the dealer's card, click your cards (click a card in your hand to take it back), then **Ask the coach**. You get a coloured advice badge, your total, and a bar for the bust risk.

What happens on one click:

1. `index.html` calls `/coach?dealer=6\&cards=10+6`
2. `server.py` runs `docker run --rm blackjack:1.0 6 10 6`
3. the C program prints its one line
4. `server.py` sends back `{"ok": true, "output": "You: 10 6 = hard 16 | ..."}`
5. the page cuts the line at `|` and puts each piece in its place

Security detail: `server.py` passes the cards to Docker as a **list of arguments**, never as one shell command. If someone types `; rm -rf /` as a card, it's just a strange card, and the C program says "is not a card". `test-web.sh` checks exactly this.

Website tests (with the server running in another terminal):

```bash
sh test-web.sh
```

## Level 6 (extra): Monitoring

`server.py` counts what it does and shows the numbers at `http://localhost:8000/metrics`: hands ok/error, how often each advice was given, and the time per hand.

```bash
HOST=0.0.0.0 python3 server.py     # 0.0.0.0 so the Prometheus container can reach it
docker compose up -d               # starts Prometheus and Grafana
```

|Tool|Address|What I look at|
|-|-|-|
|Prometheus|http://localhost:9090|Status → Targets: `blackjack-website` must be UP|
|Prometheus alerts|http://localhost:9090/alerts|my 3 alerts|
|Grafana|http://localhost:3000|Dashboards → **Blackjack Coach**|

Queries to try in Prometheus:

* `up`: 1 = the site answers, 0 = it doesn't
* `rate(blackjack\_hands\_total\[1m])`: hands per second
* `blackjack\_advice\_total`: which advice the coach gives most
* `blackjack\_hand\_seconds\_sum / blackjack\_hand\_seconds\_count`: average time per hand

Alerts: `CoachWebsiteDown` (the site doesn't answer for 15 s), `CoachManyErrors` (lots of bad input), and my own, `PlayersKeepBusting`. That one fires on more than 10 bust hands in 5 minutes. It's not a server problem, but it hints that people don't understand the page.

Test it with `sh test-monitoring.sh`, and stop everything with Ctrl+C and `docker compose down`.

\---

## Testing

There are three layers. Each one looks at the program from further away:

|File|Looks at|How many|Where it runs|
|-|-|-|-|
|`test\_blackjack.c`|the C functions and the compiled program|54|my computer, **inside the Docker build**, and the `c-tests` job|
|`test.sh`|the Docker image, only through `docker run`|14|`docker` job|
|`test-web.sh`|the whole chain: curl → server → Docker → C|13|`ci-website.yml`|

The C tests are grouped by the test types from class, so the output doubles as revision:

|Type|Question it answers|Example from my tests|
|-|-|-|
|**Unit**|does one small function work alone?|`hand\_total("A 7 9")` is hard 17, not soft 27|
|**Smoke**|does it even compile and start?|compiles with `-Wall -Wextra` and **zero** warnings|
|**Regression**|does what worked before still give the exact same line?|6 known hands, compared character by character|
|**Validation**|are the input rules enforced?|`11` is not a card, five aces → exit 3|
|**Acceptance**|can a player actually use it?|typing cards when asked gives advice; a typo is named in the error|
|**Security**|can it be tricked?|`$(touch bj\_hacked)` as a card is refused and the file is never created; a 1500-letter card doesn't crash it|
|**Performance**|is it fast enough?|50 hands in under 3 seconds|

The strategy tests also check the famous tricky spots: 12 against a 2 is HIT, never split 10s or 5s, and 9 9 against a 7 is STAND, because 18 already beats the dealer's likely 17.

## Things that went wrong (and what I learned)

* **My own test was wrong, not the program.** I expected `10 Q` against a dealer ace to bust 91.8% of the time. The program said 93.9%. I recounted: the dealer's ace is a card that's *gone*, so only 3 "safe" aces are left. The program was right. Lesson: a failing test means "look closer", not "the code is broken".
* **Two hands I thought were different had the same odds.** I wanted to show that two hard 16s can bust differently, and I picked `10 6` and `9 7`. The test failed, because both use up exactly one 10-ish card and one 6-or-higher card. `10 4 2` vs `10 6` does show the difference (62.5% vs 59.2%).
* **A long input printed a huge error.** The security test with a 1500-letter "card" worked, but the error message repeated all 1500 letters. Now it uses `%.10s` and prints only the first 10.
* **shellcheck complained about `$1` without quotes** in `test.sh`. There I *want* the splitting (`"9 A 7"` → three arguments), so I marked those two lines with a `shellcheck disable` comment instead of "fixing" them.
* **ghcr.io wants lower case names,** but GitHub user names can have capitals. The publish job lower-cases the owner with `${GITHUB\_REPOSITORY\_OWNER,,}`.

## Words for the exam

* **Image / container**: the frozen recipe / one running copy of it.
* **Multi-stage build**: a big stage to compile, a tiny stage to ship. Only the result is copied over.
* **scratch**: an empty base image. A static program runs in it alone.
* **Pod**: the smallest thing Kubernetes runs, one or more containers together.
* **Job / CronJob**: run until done / run until done, on a schedule.
* **Indexed Job**: a Job whose Pods get the numbers 0..n-1 (`JOB\_COMPLETION\_INDEX`).
* **backoffLimit**: how many retries before a Job is marked Failed.
* **requests / limits**: what is reserved / the hard ceiling for CPU and memory.
* **CI / CD**: test every change automatically / deliver it automatically when green.
* **Workflow → job → step**: a file → a machine → one command on that machine.
* **Artifact**: a file a pipeline keeps after it ends (test reports, my saved image).
* **Exit code**: 0 = success, anything else = failure. Every tool in this project decides based on it.
* **Lint**: checking code without running it.
* **Counter (Prometheus)**: a number that only goes up; `rate()` turns it into "per second".

