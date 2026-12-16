// Checks the websocket connection of the game against a relay for room codes:
//   coop_relay_test ws://127.0.0.1:8787 [--own]
// Opens a room as the host, joins it as a second player, and passes messages both ways.
#include "multiplayer/wslink.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#ifdef _WIN32
#include <windows.h>
#define sleep_ms(ms) Sleep(ms)
static double now_ms(void) { return (double) GetTickCount64(); }
#else
#include <sys/time.h>
#include <unistd.h>
#define sleep_ms(ms) usleep((ms) * 1000)
static double now_ms(void) { struct timeval t; gettimeofday(&t, 0); return t.tv_sec * 1000.0 + t.tv_usec / 1000.0; }
#endif

static int failures;

static void check(const char *what, int ok)
{
    printf("%s %s\n", ok ? "ok  " : "FAIL", what);
    fflush(stdout);
    if (!ok) {
        failures++;
    }
}

// Waits for the next message, at most a few seconds
static int next(multiplayer_wslink *link, int *is_text, const uint8_t **data, size_t *size)
{
    for (int waited = 0; waited < 8000; waited += 5) {
        if (multiplayer_wslink_receive(link, is_text, data, size)) {
            return 1;
        }
        if (!multiplayer_wslink_is_open(link)) {
            return multiplayer_wslink_receive(link, is_text, data, size);
        }
        sleep_ms(5);
    }
    return 0;
}

// A host that stays for a while and sends back whatever a joiner sends: the other end for a joiner on
// another computer (coop_relay_test URL --host-echo SECONDS)
static int host_echo(const char *base, int seconds)
{
    char url[512];
    int status = 0;
    int is_text;
    const uint8_t *data;
    size_t size;
    snprintf(url, sizeof(url), "%s/v1/host", base);
    multiplayer_wslink *host = multiplayer_wslink_open(url, 10000, &status);
    char code[16] = "";
    if (!host || !next(host, &is_text, &data, &size) || sscanf((const char *) data, "ROOM %15s", code) != 1) {
        printf("could not open a room (status %d)\n", status);
        return 1;
    }
    printf("ROOM %s\n", code);
    fflush(stdout);
    int echoed = 0;
    double end = now_ms() + seconds * 1000.0;
    while (now_ms() < end && multiplayer_wslink_is_open(host)) {
        if (!multiplayer_wslink_receive(host, &is_text, &data, &size)) {
            sleep_ms(5);
            continue;
        }
        if (is_text) {
            printf("%.0f s: the relay says %s\n", (now_ms() - (end - seconds * 1000.0)) / 1000, (const char *) data);
        } else {
            multiplayer_wslink_send(host, 0, data, size);
            echoed++;
        }
        fflush(stdout);
    }
    printf("the host %s; it sent back %d messages\n", multiplayer_wslink_is_open(host) ? "stayed connected" : "LOST its connection", echoed);
    multiplayer_wslink_close(host);
    return 0;
}

// Joins a room that a host on another computer keeps open with --host-echo, after waiting a while in
// silence as a player does who waits for the host's city (coop_relay_test URL --join CODE [QUIET_SECONDS])
static int join_and_talk(const char *base, const char *code, int quiet_seconds)
{
    char url[512];
    int status = 0;
    int is_text;
    const uint8_t *data;
    size_t size;
    snprintf(url, sizeof(url), "%s/v1/join/%s", base, code);
    multiplayer_wslink *joiner = multiplayer_wslink_open(url, 10000, &status);
    check("the joiner gets into the room of the other computer", joiner != 0);
    if (!joiner) {
        printf("     (status %d)\n", status);
        return 1;
    }
    check("it is told it is in", next(joiner, &is_text, &data, &size) && is_text && strcmp((const char *) data, "OK") == 0);
    for (int round = 0; round < 2; round++) {
        double total = 0;
        int passed = 1;
        for (int i = 0; i < 30 && passed; i++) {
            uint8_t out[700];
            size_t length = 20 + (size_t) i * 20;
            memset(out, i + round, length);
            double sent = now_ms();
            multiplayer_wslink_send(joiner, 0, out, length);
            passed = next(joiner, &is_text, &data, &size) && !is_text && size == length && data[0] == i + round &&
                data[length - 1] == i + round;
            total += now_ms() - sent;
        }
        check(round ? "and again after the quiet wait" : "30 messages go to the host on the other computer and come back", passed);
        printf("     (there and back: %.0f ms on average)\n", total / 30);
        if (!round) {
            printf("     (now %d s of saying nothing)\n", quiet_seconds);
            fflush(stdout);
            sleep_ms(quiet_seconds * 1000);
            check("the connection is still there after the quiet wait", multiplayer_wslink_is_open(joiner));
        }
    }
    multiplayer_wslink_close(joiner);
    printf(failures ? "%d checks FAILED\n" : "all checks passed\n", failures);
    return failures ? 1 : 0;
}

int main(int argc, char **argv)
{
    const char *base = argc > 1 ? argv[1] : "ws://127.0.0.1:8787";
    if (argc > 3 && strcmp(argv[2], "--host-echo") == 0) {
        return host_echo(base, atoi(argv[3]));
    }
    if (argc > 3 && strcmp(argv[2], "--join") == 0) {
        return join_and_talk(base, argv[3], argc > 4 ? atoi(argv[4]) : 45);
    }
    if (argc > 2 && strcmp(argv[2], "--own") == 0) {
        multiplayer_wslink_use_own_code(1);
    }
    char url[512];
    int status = 0;
    int is_text;
    const uint8_t *data;
    size_t size;

    snprintf(url, sizeof(url), "%s/v1/join/ZZZZ9", base);
    multiplayer_wslink *nobody = multiplayer_wslink_open(url, 10000, &status);
    check("a wrong code is refused with 'not found'", !nobody && status == 404);
    printf("     (status %d)\n", status);

    snprintf(url, sizeof(url), "%s/v1/host", base);
    double started = now_ms();
    multiplayer_wslink *host = multiplayer_wslink_open(url, 10000, &status);
    check("the host connects", host != 0);
    if (!host) {
        printf("     (status %d)\n", status);
        return 1;
    }
    printf("     (connected in %.0f ms)\n", now_ms() - started);
    char code[16] = "";
    char token[64] = "";
    int got = next(host, &is_text, &data, &size);
    check("the host gets a room code", got && is_text && sscanf((const char *) data, "ROOM %15s %63s", code, token) == 2);

    snprintf(url, sizeof(url), "%s/v1/join/%s", base, code);
    multiplayer_wslink *joiner = multiplayer_wslink_open(url, 10000, &status);
    check("a player joins with the code", joiner != 0);
    if (!joiner) {
        return 1;
    }
    got = next(joiner, &is_text, &data, &size);
    check("the joiner is told it is in", got && is_text && strcmp((const char *) data, "OK") == 0);
    int id = 0;
    got = next(host, &is_text, &data, &size);
    check("the host hears of the joiner", got && is_text && sscanf((const char *) data, "JOIN %d", &id) == 1);

    // Small messages both ways, and how long they take
    double total = 0;
    int passed = 1;
    for (int i = 0; i < 40 && passed; i++) {
        uint8_t out[9];
        out[0] = (uint8_t) id;
        memset(out + 1, i, 8);
        double sent = now_ms();
        multiplayer_wslink_send(host, 0, out, sizeof(out));
        passed = next(joiner, &is_text, &data, &size) && !is_text && size == 8 && data[0] == i && data[7] == i;
        if (passed) {
            multiplayer_wslink_send(joiner, 0, data, size);
            passed = next(host, &is_text, &data, &size) && !is_text && size == 9 && data[0] == id && data[8] == i;
        }
        total += now_ms() - sent;
    }
    check("40 small messages go to the joiner and back", passed);
    printf("     (there and back: %.0f ms on average)\n", total / 40);

    // A stream of large messages, like a city sent to a player who joins
    enum { BIG = 30000, COUNT = 40 };
    uint8_t *big = malloc(BIG + 1);
    for (int i = 0; i < COUNT; i++) {
        big[0] = (uint8_t) id;
        for (int b = 0; b < BIG; b++) {
            big[1 + b] = (uint8_t) (b * 7 + i);
        }
        multiplayer_wslink_send(host, 0, big, BIG + 1);
    }
    passed = 1;
    for (int i = 0; i < COUNT && passed; i++) {
        passed = next(joiner, &is_text, &data, &size) && !is_text && size == BIG;
        for (int b = 0; b < BIG && passed; b += 997) {
            passed = data[b] == (uint8_t) (b * 7 + i);
        }
    }
    check("40 messages of 30 KB arrive whole and in order", passed);
    free(big);

    // Sending and receiving at the same time, both ways
    for (int i = 0; i < 300; i++) {
        uint8_t out[200];
        memset(out, i, sizeof(out));
        out[0] = (uint8_t) id;
        multiplayer_wslink_send(host, 0, out, sizeof(out));
        multiplayer_wslink_send(joiner, 0, out + 1, sizeof(out) - 1);
    }
    int to_joiner = 0;
    int to_host = 0;
    for (int waited = 0; waited < 10000 && (to_joiner < 300 || to_host < 300); waited += 2) {
        while (multiplayer_wslink_receive(joiner, &is_text, &data, &size)) {
            to_joiner += size == 199 && data[0] == (uint8_t) to_joiner;
        }
        while (multiplayer_wslink_receive(host, &is_text, &data, &size)) {
            to_host += size == 200 && data[1] == (uint8_t) to_host;
        }
        sleep_ms(2);
    }
    check("300 messages each way at the same time", to_joiner == 300 && to_host == 300);
    printf("     (%d and %d arrived)\n", to_joiner, to_host);

    multiplayer_wslink_close(joiner);
    got = next(host, &is_text, &data, &size);
    check("the host hears that the joiner left", got && is_text && strncmp((const char *) data, "LEFT ", 5) == 0);

    // The host goes away and comes back to the same room
    multiplayer_wslink_close(host);
    snprintf(url, sizeof(url), "%s/v1/join/%s", base, code);
    nobody = 0;
    for (int attempt = 0; attempt < 10; attempt++) {
        // The relay needs a moment to notice that the host is gone
        sleep_ms(500);
        if (nobody) {
            multiplayer_wslink_close(nobody);
        }
        nobody = multiplayer_wslink_open(url, 10000, &status);
        if (!nobody && status == 503) {
            break;
        }
    }
    check("joining while the host is away is refused with 'try again'", !nobody && status == 503);
    printf("     (status %d%s)\n", status, nobody ? ", and it got in" : "");
    if (nobody) {
        multiplayer_wslink_close(nobody);
    }
    status = 0;
    snprintf(url, sizeof(url), "%s/v1/host/%s?token=%s", base, code, token);
    host = multiplayer_wslink_open(url, 10000, &status);
    char code_again[16] = "";
    got = host && next(host, &is_text, &data, &size);
    check("the host comes back to the same room", got && is_text && sscanf((const char *) data, "ROOM %15s", code_again) == 1 &&
        strcmp(code, code_again) == 0);
    printf("     (status %d, room '%s' then '%s')\n", status, code, code_again);
    multiplayer_wslink_close(host);

    printf(failures ? "%d checks FAILED\n" : "all checks passed\n", failures);
    return failures ? 1 : 0;
}
