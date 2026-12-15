// Test of the network layer of the co-op game (src/multiplayer/socket.c) on the computer it runs on.
// It needs no game files: a host and a joining player talk to each other on this one computer.
//
//   cc -std=c99 -Isrc .ci_scripts/coop_socket_test.c src/multiplayer/socket.c -o socket_test      (Mac, Linux)
//   gcc -std=c99 -Isrc .ci_scripts/coop_socket_test.c src/multiplayer/socket.c -lws2_32 -o socket_test.exe (Windows)
//
// Exit code 0 and a last line "SOCKET TEST PASSED" mean that everything worked.

#include "multiplayer/socket.h"

#include "core/log.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#include <windows.h>
static void wait_ms(int ms)
{
    Sleep((DWORD) ms);
}
#else
#include <time.h>
static void wait_ms(int ms)
{
    struct timespec t;
    t.tv_sec = ms / 1000;
    t.tv_nsec = (long) (ms % 1000) * 1000000L;
    nanosleep(&t, 0);
}
#endif

void log_info(const char *msg, const char *param_str, int param_int)
{
    printf("  info: %s %s %d\n", msg, param_str ? param_str : "", param_int);
}

void log_error(const char *msg, const char *param_str, int param_int)
{
    printf("  error: %s %s %d\n", msg, param_str ? param_str : "", param_int);
}

#define BIG_SIZE (5 * 1024 * 1024)
#define SMALL_COUNT 300

static int failures;

static void check(int ok, const char *what)
{
    printf("%s  %s\n", ok ? "ok    " : "FAILED", what);
    fflush(stdout);
    if (!ok) {
        failures++;
    }
}

static uint8_t pattern(size_t i)
{
    return (uint8_t) ((i * 31u + (i >> 8) * 7u + 3u) & 0xff);
}

// Lets both sides send and receive for a moment, as the game does once per frame
static void pump(multiplayer_connection *a, multiplayer_connection *b)
{
    multiplayer_socket_update(a);
    multiplayer_socket_update(b);
    wait_ms(2);
}

int main(int argc, char **argv)
{
    int port = argc > 1 ? atoi(argv[1]) : 28377;
    uint8_t type = 0;
    const uint8_t *payload = 0;
    size_t size = 0;

    check(multiplayer_socket_init(), "network starts");

    char addresses[200];
    int num_addresses = multiplayer_socket_local_addresses(addresses, sizeof(addresses));
    printf("        addresses of this computer (%d): %s\n", num_addresses, addresses);

    // Nobody is hosting yet: joining has to fail, not hang
    multiplayer_connection *nobody = multiplayer_socket_connect("127.0.0.1", port, 2000);
    check(nobody == 0, "joining fails while nobody is hosting");
    if (nobody) {
        multiplayer_socket_close(nobody);
    }

    multiplayer_listener *listener = multiplayer_socket_listen(port);
    check(listener != 0, "host listens");
    if (!listener) {
        printf("SOCKET TEST FAILED\n");
        return 1;
    }
    check(multiplayer_socket_accept(listener) == 0, "nobody is waiting yet");

    multiplayer_connection *joiner = multiplayer_socket_connect("127.0.0.1", port, 3000);
    check(joiner != 0, "player joins");
    multiplayer_connection *host = 0;
    for (int i = 0; i < 1500 && !host; i++) {
        host = multiplayer_socket_accept(listener);
        if (!host) {
            wait_ms(2);
        }
    }
    check(host != 0, "host accepts the player");
    if (!joiner || !host) {
        printf("SOCKET TEST FAILED\n");
        return 1;
    }
    printf("        host sees the player as %s\n", multiplayer_socket_remote_address(host));

    // A small message from the player to the host
    check(multiplayer_socket_send(joiner, 7, "hello", 5), "player queues a small message");
    int got = 0;
    for (int i = 0; i < 1500 && !got; i++) {
        pump(joiner, host);
        got = multiplayer_socket_receive(host, &type, &payload, &size);
    }
    check(got && type == 7 && size == 5 && memcmp(payload, "hello", 5) == 0, "host receives it unchanged");

    // An empty message
    check(multiplayer_socket_send(host, 9, 0, 0), "host queues an empty message");
    got = 0;
    for (int i = 0; i < 1500 && !got; i++) {
        pump(joiner, host);
        got = multiplayer_socket_receive(joiner, &type, &payload, &size);
    }
    check(got && type == 9 && size == 0, "player receives the empty message");

    // A whole city at once: 5 MB from the host to the player
    uint8_t *big = malloc(BIG_SIZE);
    check(big != 0, "memory for the large message");
    if (big) {
        for (size_t i = 0; i < BIG_SIZE; i++) {
            big[i] = pattern(i);
        }
        check(multiplayer_socket_send(host, 4, big, BIG_SIZE), "host queues a 5 MB message");
        got = 0;
        for (int i = 0; i < 15000 && !got; i++) {
            pump(joiner, host);
            got = multiplayer_socket_receive(joiner, &type, &payload, &size);
        }
        int same = got && type == 4 && size == BIG_SIZE;
        for (size_t i = 0; same && i < BIG_SIZE; i++) {
            if (payload[i] != pattern(i)) {
                same = 0;
            }
        }
        check(same, "player receives the 5 MB message unchanged");
        check(multiplayer_socket_pending_send_size(host) == 0, "nothing is left waiting at the host");
        free(big);
    }

    // Many small messages both ways at the same time, in order
    for (int i = 0; i < SMALL_COUNT; i++) {
        uint8_t text[4] = { (uint8_t) (i & 0xff), (uint8_t) (i >> 8), 0xaa, 0x55 };
        multiplayer_socket_send(host, 1, text, sizeof(text));
        multiplayer_socket_send(joiner, 2, text, sizeof(text));
    }
    int from_host = 0;
    int from_joiner = 0;
    int in_order = 1;
    for (int i = 0; i < 3000 && (from_host < SMALL_COUNT || from_joiner < SMALL_COUNT); i++) {
        pump(joiner, host);
        while (multiplayer_socket_receive(joiner, &type, &payload, &size)) {
            if (type != 1 || size != 4 || payload[0] + payload[1] * 256 != from_host) {
                in_order = 0;
            }
            from_host++;
        }
        while (multiplayer_socket_receive(host, &type, &payload, &size)) {
            if (type != 2 || size != 4 || payload[0] + payload[1] * 256 != from_joiner) {
                in_order = 0;
            }
            from_joiner++;
        }
    }
    check(from_host == SMALL_COUNT && from_joiner == SMALL_COUNT && in_order,
        "300 messages each way arrive complete and in order");

    // The player leaves. The host has to notice, and sending to the player who is gone must not end the program.
    multiplayer_socket_close(joiner);
    int noticed = 0;
    for (int i = 0; i < 300 && !noticed; i++) {
        multiplayer_socket_send(host, 3, "still there?", 12);
        if (!multiplayer_socket_update(host)) {
            noticed = 1;
        }
        wait_ms(10);
    }
    check(noticed, "host notices that the player left, and keeps running");
    check(!multiplayer_socket_is_open(host), "the connection counts as closed");
    multiplayer_socket_close(host);

    // A second player can join after the first one left
    multiplayer_connection *second = multiplayer_socket_connect("127.0.0.1", port, 3000);
    check(second != 0, "another player joins afterwards");
    multiplayer_connection *host2 = 0;
    for (int i = 0; i < 1500 && !host2; i++) {
        host2 = multiplayer_socket_accept(listener);
        if (!host2) {
            wait_ms(2);
        }
    }
    check(host2 != 0, "host accepts that player");
    if (second) {
        multiplayer_socket_close(second);
    }
    if (host2) {
        multiplayer_socket_close(host2);
    }
    multiplayer_socket_close_listener(listener);

    // The port is free again once the host stops
    multiplayer_listener *again = multiplayer_socket_listen(port);
    check(again != 0, "hosting again on the same port works");
    if (again) {
        multiplayer_socket_close_listener(again);
    }

    printf(failures ? "SOCKET TEST FAILED (%d)\n" : "SOCKET TEST PASSED\n", failures);
    return failures ? 1 : 0;
}
