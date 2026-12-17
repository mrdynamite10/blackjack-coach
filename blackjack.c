/*
 * blackjack.c - a pocket blackjack coach
 *
 * You tell it the dealer's face-up card and the cards in your hand.
 * It tells you three things:
 *   1. your total, and if it is "soft" (an ace that still counts as 11)
 *   2. what basic strategy says you should do: HIT, STAND, DOUBLE or SPLIT
 *   3. your chance to bust if you take one more card, counting only the
 *      cards that are still left in ONE 52-card deck (the ones on the
 *      table are already gone, so they cannot come again)
 *
 * How to use it:
 *   ./blackjack 9 A 7       dealer shows a 9, I hold an ace and a 7
 *   ./blackjack             no arguments: it asks me for the cards
 *   ./blackjack --seat 2    plays a ready-made hand (Kubernetes uses this)
 *
 * Cards: A 2 3 4 5 6 7 8 9 10 J Q K   (T also means 10, lower case is fine)
 *
 * Exit codes (GitHub Actions and Kubernetes only look at this number):
 *   0 = all good
 *   1 = something is not a card, for example "Z" or "11"
 *   2 = wrong number of cards (dealer card + at least 2 of mine, max 11)
 *   3 = impossible with one deck, for example five aces
 *
 * Rules I assume: dealer stands on soft 17, double on any first two cards,
 * split allowed. These are the most common casino rules.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>

#define MAX_HAND 11        /* A A A A 2 2 2 2 3 3 3 = 21, the longest real hand */
#define LINE_SIZE 256

/* I store a card as its rank: 1 = ace, 2..10 = the number, 11 = J, 12 = Q, 13 = K */
enum { ACE = 1, JACK = 11, QUEEN = 12, KING = 13 };

/* The four things the coach can tell you */
typedef enum { HIT, STAND, DOUBLE, SPLIT } Advice;

static const char *ADVICE_TEXT[] = { "HIT", "STAND", "DOUBLE", "SPLIT" };

/* ------------------------------------------------------------------
 * Reading and printing cards
 * ------------------------------------------------------------------ */

/* Turns text like "A", "q" or "10" into a rank.
   Returns 1 if it is a real card, 0 if not. */
static int parse_card(const char *text, int *rank) {
    if (text == NULL || text[0] == '\0') return 0;

    if (strcmp(text, "10") == 0) { *rank = 10; return 1; }
    if (text[1] != '\0') return 0;          /* every other card is ONE character */

    char c = (char)toupper((unsigned char)text[0]);
    if (c >= '2' && c <= '9') { *rank = c - '0'; return 1; }
    switch (c) {
        case 'A': *rank = ACE;   return 1;
        case 'T': *rank = 10;    return 1;
        case 'J': *rank = JACK;  return 1;
        case 'Q': *rank = QUEEN; return 1;
        case 'K': *rank = KING;  return 1;
        default:  return 0;
    }
}

/* The short name I print for a rank, so "t" or "q" come out as "10" and "Q" */
static const char *card_name(int rank) {
    static const char *names[] = { "?", "A", "2", "3", "4", "5", "6", "7",
                                   "8", "9", "10", "J", "Q", "K" };
    return (rank >= 1 && rank <= 13) ? names[rank] : "?";
}

/* ------------------------------------------------------------------
 * The maths
 * ------------------------------------------------------------------ */

/* Points of one card. An ace gives 1 here; hand_total decides if it can be 11. */
static int card_points(int rank) {
    return rank >= 10 ? 10 : rank;
}

/* Best total of a hand. Every ace starts as 1. If there is an ace and adding
   10 more does not go over 21, one ace becomes 11 and the hand is "soft".
   (Only one ace can ever be 11: two of them would already be 22.) */
static int hand_total(const int *hand, int count, int *soft) {
    int total = 0, has_ace = 0;
    for (int i = 0; i < count; i++) {
        total += card_points(hand[i]);
        if (hand[i] == ACE) has_ace = 1;
    }
    *soft = 0;
    if (has_ace && total + 10 <= 21) {
        total += 10;
        *soft = 1;
    }
    return total;
}

/* One deck has 4 of every rank. Returns 0 if any rank shows up 5+ times. */
static int fits_one_deck(int dealer, const int *hand, int count) {
    int seen[14] = {0};
    seen[dealer]++;
    for (int i = 0; i < count; i++) seen[hand[i]]++;
    for (int r = 1; r <= 13; r++) {
        if (seen[r] > 4) return 0;
    }
    return 1;
}

/* Chance (0 to 100) that the NEXT card makes me go over 21.
   I count what is left in the deck: 52 cards minus the ones I can see. */
static double bust_chance(int dealer, const int *hand, int count) {
    int soft;
    int total = hand_total(hand, count, &soft);
    if (soft) return 0.0;              /* the ace can drop back to 1, so no card busts me */

    int left[14];
    for (int r = 1; r <= 13; r++) left[r] = 4;
    left[dealer]--;
    for (int i = 0; i < count; i++) left[hand[i]]--;

    int cards_left = 0, bad_cards = 0;
    for (int r = 1; r <= 13; r++) {
        cards_left += left[r];
        if (total + card_points(r) > 21) bad_cards += left[r];
    }
    return 100.0 * bad_cards / cards_left;
}

/* Is the dealer's up card (2..11, ace = 11) between low and high? */
static int shows(int up, int low, int high) {
    return up >= low && up <= high;
}

/* Basic strategy. This is the chart people print on little cards and take
   to the casino, written as if-statements. Pairs first, then soft hands,
   then hard hands. DOUBLE is only allowed with the first two cards. */
static Advice advise(int dealer, const int *hand, int count) {
    int up = (dealer == ACE) ? 11 : card_points(dealer);
    int soft;
    int total = hand_total(hand, count, &soft);
    int can_double = (count == 2);

    /* --- Pairs: two cards with the same value (J and K count as a pair of tens) --- */
    if (count == 2 && card_points(hand[0]) == card_points(hand[1])) {
        int v = (hand[0] == ACE) ? 11 : card_points(hand[0]);
        if (v == 11 || v == 8) return SPLIT;                      /* always split aces and eights */
        if (v == 9 && (shows(up, 2, 6) || up == 8 || up == 9)) return SPLIT;
        if ((v == 7 || v == 3 || v == 2) && shows(up, 2, 7)) return SPLIT;
        if (v == 6 && shows(up, 2, 6)) return SPLIT;
        if (v == 4 && shows(up, 5, 6)) return SPLIT;
        /* tens and fives are never split: they fall through to the normal rules */
    }

    /* --- Soft hands: an ace counting as 11 --- */
    if (soft) {
        if (total >= 19) return STAND;
        if (total == 18) {
            if (shows(up, 3, 6)) return can_double ? DOUBLE : STAND;
            if (shows(up, 2, 8)) return STAND;               /* 2, 7 or 8 */
            return HIT;                                      /* 9, 10 or ace */
        }
        if (total == 17 && shows(up, 3, 6)) return can_double ? DOUBLE : HIT;
        if ((total == 15 || total == 16) && shows(up, 4, 6)) return can_double ? DOUBLE : HIT;
        if ((total == 13 || total == 14) && shows(up, 5, 6)) return can_double ? DOUBLE : HIT;
        return HIT;
    }

    /* --- Hard hands --- */
    if (total >= 17) return STAND;
    if (total >= 13) return shows(up, 2, 6) ? STAND : HIT;
    if (total == 12) return shows(up, 4, 6) ? STAND : HIT;
    if (total == 11) return (up != 11 && can_double) ? DOUBLE : HIT;
    if (total == 10) return (shows(up, 2, 9) && can_double) ? DOUBLE : HIT;
    if (total == 9)  return (shows(up, 3, 6) && can_double) ? DOUBLE : HIT;
    return HIT;                                              /* 8 or less: always hit */
}

/* ------------------------------------------------------------------
 * Putting it together
 * ------------------------------------------------------------------ */

/* Checks the texts, does the maths, prints ONE line. Returns the exit code.
   Example line:
   You: A 7 = soft 18 | Dealer: 9 | Advice: HIT | Bust risk: 0.0% */
static int coach(const char *dealer_text, int count, char **card_texts) {
    int dealer, hand[MAX_HAND];

    if (count < 2 || count > MAX_HAND) {
        fprintf(stderr, "Error: give the dealer's card and 2 to %d cards of yours "
                        "(you gave %d).\n", MAX_HAND, count);
        return 2;
    }
    if (!parse_card(dealer_text, &dealer)) {
        fprintf(stderr, "Error: '%.10s' is not a card. Use A 2-10 J Q K.\n", dealer_text);
        return 1;
    }
    for (int i = 0; i < count; i++) {
        if (!parse_card(card_texts[i], &hand[i])) {
            /* %.10s prints at most 10 letters, so a huge input gives a short message */
            fprintf(stderr, "Error: '%.10s' is not a card. Use A 2-10 J Q K.\n", card_texts[i]);
            return 1;
        }
    }
    if (!fits_one_deck(dealer, hand, count)) {
        fprintf(stderr, "Error: one deck has only 4 of each card. Check your cards.\n");
        return 3;
    }

    int soft;
    int total = hand_total(hand, count, &soft);

    printf("You:");
    for (int i = 0; i < count; i++) printf(" %s", card_name(hand[i]));

    if (total > 21) {
        printf(" = hard %d | Dealer: %s | BUST, this hand is lost\n", total, card_name(dealer));
        return 0;      /* a bust is a sad answer, but still a correct one */
    }

    const char *kind = (count == 2 && total == 21) ? "blackjack" : (soft ? "soft" : "hard");
    printf(" = %s %d | Dealer: %s | Advice: %s | Bust risk: %.1f%%\n",
           kind, total, card_name(dealer),
           ADVICE_TEXT[advise(dealer, hand, count)],
           bust_chance(dealer, hand, count));
    return 0;
}

/* Everything from here on talks to the user (seats, questions, main).
   The test file includes this whole file to reach the small functions above,
   and it brings its own main(), so it switches this part off. */
#ifndef BLACKJACK_NO_MAIN

/* Five ready-made hands, one for each seat at the table.
   The Kubernetes Job "Job-table.yaml" starts one Pod per seat. */
static int play_seat(const char *seat_text) {
    static char *seats[][4] = {
        { "6",  "10", "6", NULL },     /* seat 0: hard 16 vs 6  -> STAND  */
        { "10", "A",  "7", NULL },     /* seat 1: soft 18 vs 10 -> HIT    */
        { "5",  "8",  "8", NULL },     /* seat 2: pair of 8s    -> SPLIT  */
        { "9",  "6",  "5", NULL },     /* seat 3: hard 11 vs 9  -> DOUBLE */
        { "7",  "A",  "K", NULL },     /* seat 4: blackjack              */
    };
    if (seat_text == NULL) {
        fprintf(stderr, "Error: which seat? Use --seat 0 to 4.\n");
        return 2;
    }
    char *end;
    long seat = strtol(seat_text, &end, 10);
    if (end == seat_text || *end != '\0' || seat < 0 || seat > 4) {
        fprintf(stderr, "Error: seat must be a number from 0 to 4, not '%.10s'.\n", seat_text);
        return 2;
    }
    printf("Seat %ld: ", seat);
    fflush(stdout);
    return coach(seats[seat][0], 2, &seats[seat][1]);
}

/* No arguments: ask for the cards, like a little game */
static int ask_for_cards(void) {
    char dealer_line[LINE_SIZE], hand_line[LINE_SIZE];
    char *cards[MAX_HAND + 1];
    int count = 0;

    printf("Dealer's face-up card: ");
    fflush(stdout);
    if (!fgets(dealer_line, sizeof dealer_line, stdin)) {
        fprintf(stderr, "Error: no card given.\n");
        return 2;
    }
    dealer_line[strcspn(dealer_line, " \t\r\n")] = '\0';   /* keep only the first word */

    printf("Your cards (with spaces, e.g. A 7): ");
    fflush(stdout);
    if (!fgets(hand_line, sizeof hand_line, stdin)) {
        fprintf(stderr, "Error: no cards given.\n");
        return 2;
    }
    /* strtok cuts the line into words. I keep one extra slot so that a
       12th card still counts and the "too many cards" message appears. */
    for (char *word = strtok(hand_line, " ,\t\r\n");
         word != NULL && count <= MAX_HAND;
         word = strtok(NULL, " ,\t\r\n")) {
        cards[count++] = word;
    }
    return coach(dealer_line, count, cards);
}

int main(int argc, char *argv[]) {
    if (argc == 1) return ask_for_cards();

    if (strcmp(argv[1], "--seat") == 0) {
        /* No number after --seat? Kubernetes gives every Pod of an "Indexed"
           Job its own number in the variable JOB_COMPLETION_INDEX. */
        return play_seat(argc > 2 ? argv[2] : getenv("JOB_COMPLETION_INDEX"));
    }

    /* argv[1] = dealer, argv[2..] = my cards */
    return coach(argv[1], argc - 2, &argv[2]);
}
#endif
