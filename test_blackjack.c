/*
 * test_blackjack.c - the C tests for blackjack.c
 *
 * Run it (Mac, Linux or WSL):
 *     gcc -o test_blackjack test_blackjack.c && ./test_blackjack
 *
 * The Dockerfile also runs this file while it builds the image, so a
 * broken calculation means NO image gets built at all.
 *
 * Two kinds of tests live here:
 *   PART A - unit tests: I call the small functions of blackjack.c directly
 *            (parse_card, hand_total, bust_chance, advise...). No program runs.
 *   PART B - program tests: I compile blackjack.c into a real program and
 *            run it like a user would, then read what it prints and its exit code.
 *
 * Inside the parts I also sort the tests by the test types from class
 * (smoke, regression, validation, acceptance, security, performance),
 * so the output reads like a small revision sheet for the exam.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <sys/wait.h>

/* Pull in blackjack.c WITHOUT its main(), so I can call its functions here */
#define BLACKJACK_NO_MAIN
#include "blackjack.c"

static int passed = 0, failed = 0;

/* ---------------- tiny test helpers ---------------- */

static void section(const char *title) {
    printf("\n--- %s ---\n", title);
}

/* expect: the main helper. ok is true or false, the name says what I checked. */
static void expect(int ok, const char *name) {
    printf("%s  %s\n", ok ? "PASS" : "FAIL", name);
    if (ok) passed++; else failed++;
}

/* Builds a hand from text, e.g. hand_of("A 7", h) -> h = {1, 7}, returns 2 */
static int hand_of(const char *text, int *hand) {
    char copy[100];
    int n = 0;
    snprintf(copy, sizeof copy, "%s", text);
    for (char *w = strtok(copy, " "); w && n < MAX_HAND; w = strtok(NULL, " ")) {
        parse_card(w, &hand[n++]);
    }
    return n;
}

/* Is the advice for this dealer card and hand what I expect? */
static void expect_advice(const char *dealer_text, const char *hand_text, Advice want) {
    int dealer, hand[MAX_HAND];
    parse_card(dealer_text, &dealer);
    int n = hand_of(hand_text, hand);
    Advice got = advise(dealer, hand, n);
    char name[120];
    snprintf(name, sizeof name, "%-6s vs %-2s -> %s", hand_text, dealer_text, ADVICE_TEXT[want]);
    if (got != want) {
        snprintf(name + strlen(name), sizeof name - strlen(name), " (got %s)", ADVICE_TEXT[got]);
    }
    expect(got == want, name);
}

/* Runs a shell command, saves what it printed (also errors) and returns the exit code */
static int run(const char *command, char *out, size_t size) {
    char full[2400];
    snprintf(full, sizeof full, "%s 2>&1", command);
    FILE *p = popen(full, "r");
    if (!p) { out[0] = '\0'; return -1; }
    size_t n = fread(out, 1, size - 1, p);
    out[n] = '\0';
    int status = pclose(p);
    return WIFEXITED(status) ? WEXITSTATUS(status) : -1;
}

/* Runs ./bj_under_test with arguments, e.g. coach_says("9 A 7", out) */
static int coach_says(const char *args, char *out, size_t size) {
    char command[300];
    snprintf(command, sizeof command, "./bj_under_test %s", args);
    return run(command, out, size);
}

/* ===================================================================
 * PART A - UNIT TESTS (the functions on their own)
 * =================================================================== */

static void unit_parse_card(void) {
    section("UNIT: parse_card turns text into a card");
    int r = 0;
    expect(parse_card("A", &r) && r == ACE, "'A' is an ace");
    expect(parse_card("q", &r) && r == QUEEN, "'q' (lower case) is a queen");
    expect(parse_card("10", &r) && r == 10 && parse_card("T", &r) && r == 10, "'10' and 'T' are both ten");
    expect(!parse_card("11", &r), "'11' is refused (no such card)");
    expect(!parse_card("", &r) && !parse_card("AA", &r) && !parse_card("1", &r), "'', 'AA' and '1' are refused");
}

static void unit_hand_total(void) {
    section("UNIT: hand_total adds the hand and knows soft from hard");
    int h[MAX_HAND], soft, n;

    n = hand_of("A 7", h);
    expect(hand_total(h, n, &soft) == 18 && soft, "A 7 is soft 18");

    n = hand_of("A 7 9", h);
    expect(hand_total(h, n, &soft) == 17 && !soft, "A 7 9 drops the ace to 1: hard 17");

    n = hand_of("A A", h);
    expect(hand_total(h, n, &soft) == 12 && soft, "A A is soft 12 (only one ace can be 11)");

    n = hand_of("K Q J", h);
    expect(hand_total(h, n, &soft) == 30 && !soft, "K Q J is 30 (face cards are 10)");

    n = hand_of("A A A A 2 2 2 2 3 3 3", h);
    expect(hand_total(h, n, &soft) == 21, "the longest possible hand (11 cards) is exactly 21");
}

static void unit_bust_chance(void) {
    section("UNIT: bust_chance counts what is left in the deck");
    int h[MAX_HAND], n;

    /* 10 6 vs dealer 6: I bust on 6,7,8,9,10,J,Q,K = 32 cards,
       but one 10 and two 6s are on the table -> 29 of the 49 left */
    n = hand_of("10 6", h);
    double diff = bust_chance(6, h, n) - 100.0 * 29 / 49;
    expect(diff > -0.001 && diff < 0.001, "10 6 vs 6: 29 of 49 cards bust me (59.2%)");

    n = hand_of("A 7", h);
    expect(bust_chance(9, h, n) == 0.0, "a soft hand can never bust on one card");

    n = hand_of("5 6", h);
    expect(bust_chance(9, h, n) == 0.0, "hard 11 can never bust");

    n = hand_of("7 7 7", h);
    expect(bust_chance(10, h, n) == 100.0, "hard 21: every card busts me, even an ace");

    /* Same hard 16, but different cards seen: the odds must move.
       10 6 uses up two "bust" cards, 10 4 2 only one. (My first try was
       10 6 against 9 7, and the test failed: both use up the same number
       of bust cards, so the odds really are equal. Good lesson.) */
    int a[MAX_HAND], b[MAX_HAND];
    int na = hand_of("10 6", a);
    int nb = hand_of("10 4 2", b);
    expect(bust_chance(10, a, na) < bust_chance(10, b, nb), "10 6 busts less often than 10 4 2 (59.2% vs 62.5%)");
}

static void unit_one_deck(void) {
    section("UNIT: fits_one_deck catches impossible hands");
    int h[MAX_HAND], n;
    n = hand_of("A A A", h);
    expect(fits_one_deck(ACE, h, n), "three aces + dealer ace = 4 aces: fine");
    n = hand_of("A A A A", h);
    expect(!fits_one_deck(ACE, h, n), "four aces + dealer ace = 5 aces: impossible");
}

static void unit_strategy(void) {
    section("UNIT: advise follows the basic strategy chart");
    /* hard hands */
    expect_advice("6",  "10 6",  STAND);    /* dealer 6 is weak, let him bust */
    expect_advice("10", "10 6",  HIT);      /* dealer 10 is strong, 16 is not enough */
    expect_advice("4",  "10 2",  STAND);
    expect_advice("2",  "10 2",  HIT);      /* the famous 12 vs 2: hit */
    expect_advice("9",  "6 5",   DOUBLE);
    expect_advice("A",  "6 5",   HIT);      /* 11 vs ace: only hit */
    expect_advice("9",  "4 3 4", HIT);      /* 11 with three cards: no more doubling */
    /* soft hands */
    expect_advice("9",  "A 7",   HIT);
    expect_advice("7",  "A 7",   STAND);
    expect_advice("5",  "A 7",   DOUBLE);
    expect_advice("5",  "A 2 5", STAND);    /* soft 18, three cards: cannot double, so stand */
    expect_advice("6",  "A 8",   STAND);
    /* pairs */
    expect_advice("10", "8 8",   SPLIT);    /* always split 8s */
    expect_advice("A",  "A A",   SPLIT);    /* always split aces */
    expect_advice("6",  "K J",   STAND);    /* never split tens */
    expect_advice("6",  "5 5",   DOUBLE);   /* never split fives: it is a hard 10 */
    expect_advice("7",  "9 9",   STAND);    /* 9s vs 7: 18 already beats the dealer's 17 */
}

/* ===================================================================
 * PART B - PROGRAM TESTS (the real program, from the outside)
 * =================================================================== */

static void smoke(int build_code, const char *build_out) {
    section("SMOKE: does it compile and start at all?");
    char out[400];
    expect(build_code == 0 && build_out[0] == '\0', "blackjack.c compiles with -Wall -Wextra and no warnings");
    expect(coach_says("9 A 7", out, sizeof out) == 0, "the program runs and exits with 0");
}

static void regression(void) {
    section("REGRESSION: exact lines that worked before must still be the same");
    struct { const char *args, *line; } known[] = {
        {"9 A 7",    "You: A 7 = soft 18 | Dealer: 9 | Advice: HIT | Bust risk: 0.0%\n"},
        {"6 10 6",   "You: 10 6 = hard 16 | Dealer: 6 | Advice: STAND | Bust risk: 59.2%\n"},
        {"5 8 8",    "You: 8 8 = hard 16 | Dealer: 5 | Advice: SPLIT | Bust risk: 61.2%\n"},
        {"7 A K",    "You: A K = blackjack 21 | Dealer: 7 | Advice: STAND | Bust risk: 0.0%\n"},
        {"6 K 9 5",  "You: K 9 5 = hard 24 | Dealer: 6 | BUST, this hand is lost\n"},
        /* lower case + T; the dealer holds an ace, so only 3 safe aces are left: 46 of 49 bust */
        {"a t q",    "You: 10 Q = hard 20 | Dealer: A | Advice: STAND | Bust risk: 93.9%\n"},
    };
    char out[400];
    for (size_t i = 0; i < sizeof known / sizeof known[0]; i++) {
        coach_says(known[i].args, out, sizeof out);
        char name[80];
        snprintf(name, sizeof name, "'%s' prints the expected line", known[i].args);
        expect(strcmp(out, known[i].line) == 0, name);
        if (strcmp(out, known[i].line) != 0) printf("        got:  %s        want: %s", out, known[i].line);
    }
}

static void validation(void) {
    section("VALIDATION: bad input gets the right exit code");
    struct { const char *args; int code; const char *why; } rules[] = {
        {"9 Z 7",       1, "'Z' is not a card"},
        {"11 A 7",      1, "'11' is not a card (the dealer card is checked too)"},
        {"9 A",         2, "only one card of mine"},
        {"9",           2, "no cards of mine at all"},
        {"A A A A A",   3, "five aces in one deck"},
        {"--seat 7",    2, "there is no seat 7"},
    };
    char out[400], name[120];
    for (size_t i = 0; i < sizeof rules / sizeof rules[0]; i++) {
        int code = coach_says(rules[i].args, out, sizeof out);
        snprintf(name, sizeof name, "exit %d: %s", rules[i].code, rules[i].why);
        expect(code == rules[i].code, name);
    }
}

static void acceptance(void) {
    section("ACCEPTANCE: can a player actually use it?");
    char out[400];
    /* Story: "As a player, I can just start the program and type my cards" */
    run("printf '10\\nA 7\\n' | ./bj_under_test", out, sizeof out);
    expect(strstr(out, "Dealer's face-up card:") && strstr(out, "Advice: HIT"),
           "typing the cards when asked gives advice");
    /* Story: "As a player, when I mistype a card, I am told what went wrong" */
    coach_says("9 A 77", out, sizeof out);
    expect(strstr(out, "'77' is not a card") != NULL, "a typo is named in the error message");
    /* Story: "Kubernetes can give each Pod its own seat number" */
    run("JOB_COMPLETION_INDEX=3 ./bj_under_test --seat", out, sizeof out);
    expect(strncmp(out, "Seat 3: You: 6 5", 16) == 0, "--seat reads JOB_COMPLETION_INDEX");
}

static void security(void) {
    section("SECURITY: can it be tricked?");
    char out[400];
    remove("bj_hacked");
    int a = coach_says("'9; touch bj_hacked' A 7", out, sizeof out);
    int b = coach_says("9 '$(touch bj_hacked)' 7", out, sizeof out);
    expect(a == 1 && b == 1 && access("bj_hacked", F_OK) != 0, "a shell command typed as a card is refused, never run");

    /* a very long "card" must not crash the program (no buffer overflow) */
    char cmd[2200] = "./bj_under_test 9 A ";
    memset(cmd + strlen(cmd), 'X', 1500);
    cmd[2100] = '\0';
    expect(run(cmd, out, sizeof out) == 1, "a 1500-letter card is refused, not a crash");
}

static void performance(void) {
    section("PERFORMANCE: is it quick?");
    char out[400];
    struct timespec t0, t1;
    clock_gettime(CLOCK_MONOTONIC, &t0);
    for (int i = 0; i < 50; i++) coach_says("6 10 6", out, sizeof out);
    clock_gettime(CLOCK_MONOTONIC, &t1);
    double secs = (t1.tv_sec - t0.tv_sec) + (t1.tv_nsec - t0.tv_nsec) / 1e9;
    char name[80];
    snprintf(name, sizeof name, "50 hands in under 3 seconds (took %.2f s)", secs);
    expect(secs < 3.0, name);
}

int main(void) {
    /* coach() prints to the screen, so I test it from the outside in Part B.
       This line just tells the compiler "I know, I am not calling it here". */
    (void)coach;

    printf("Blackjack coach - C tests\n");

    unit_parse_card();
    unit_hand_total();
    unit_bust_chance();
    unit_one_deck();
    unit_strategy();

    char build_out[1000];
    int build_code = run("cc -Wall -Wextra -o bj_under_test blackjack.c", build_out, sizeof build_out);
    smoke(build_code, build_out);
    if (build_code == 0) {
        regression();
        validation();
        acceptance();
        security();
        performance();
    } else {
        printf("The program did not compile, so Part B stopped here:\n%s", build_out);
    }
    remove("bj_under_test");
    remove("bj_hacked");

    printf("\n%d passed, %d failed\n", passed, failed);
    printf(failed ? "SOME TESTS FAILED\n" : "ALL TESTS PASSED\n");
    return failed ? 1 : 0;     /* not 0 = the Docker build and GitHub Actions stop here */
}
