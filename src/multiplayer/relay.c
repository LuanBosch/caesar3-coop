#include "relay.h"

#include "multiplayer/wslink.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#include <windows.h>
#define sleep_ms(ms) Sleep(ms)
#else
#include <unistd.h>
#define sleep_ms(ms) usleep((ms) * 1000)
#endif

// The relay that the game uses unless it is told otherwise: a Cloudflare Worker, see the folder "relay"
#define DEFAULT_RELAY_URL "wss://caesar3-coop-relay.luanbosch123.workers.dev"

// The same letters and digits as the relay uses: no I, O, 0 or 1
#define CODE_CHARS "ABCDEFGHJKLMNPQRSTUVWXYZ23456789"

#define MAX_ROOM_PEERS 16
#define CHUNK_SIZE 30000
// When this much waits to be sent, nothing more is taken until some of it has left
#define SEND_QUEUE_LIMIT (8 * 1024 * 1024)

typedef struct {
    uint8_t *data;
    size_t size;
    size_t offset;
    size_t capacity;
} byte_queue;

typedef struct {
    multiplayer_relay_room *room;
    int id;       // the number the relay gave this player, 0 if the slot is free
    int gone;     // the player left, or the room lost its connection to the relay
    int accepted; // the session has a connection for this player
    byte_queue in;
} room_peer;

struct multiplayer_relay_room {
    multiplayer_wslink *link;
    char code[MULTIPLAYER_ROOM_CODE_LENGTH + 1];
    char token[64];
    room_peer peers[MAX_ROOM_PEERS];
    // A try to get the room back. It runs beside the game: over a line that does not answer it takes
    // seconds, and the game, with players who are connected directly, must not stand still that long.
    struct {
        multiplayer_wslink_task *task;
        char url[400];
        int timeout_ms;
        multiplayer_wslink *link;
        int status;
    } resume;
};

typedef struct {
    multiplayer_wslink *link;
    byte_queue in;
} room_client;

static char relay_url[256];     // set by whoever started the game
static char announced_url[256]; // announced with the newest release

static void keep_url(char *target, size_t size, const char *url)
{
    snprintf(target, size, "%s", url ? url : "");
    // No slash at the end: the paths are added with one
    size_t length = strlen(target);
    while (length > 0 && target[length - 1] == '/') {
        target[--length] = 0;
    }
}

void multiplayer_relay_set_url(const char *url)
{
    keep_url(relay_url, sizeof(relay_url), url);
}

void multiplayer_relay_set_announced_url(const char *url)
{
    // Only an encrypted address with nothing odd in it is taken from the internet
    if (!url || strncmp(url, "wss://", 6) != 0 || strlen(url) >= sizeof(announced_url) || strlen(url) < 10) {
        return;
    }
    for (const char *c = url + 6; *c; c++) {
        if (!isalnum((unsigned char) *c) && !strchr(".-:/_", *c)) {
            return;
        }
    }
    keep_url(announced_url, sizeof(announced_url), url);
}

const char *multiplayer_relay_url(void)
{
    if (relay_url[0]) {
        return relay_url;
    }
    return announced_url[0] ? announced_url : DEFAULT_RELAY_URL;
}

int multiplayer_relay_is_code(const char *text, char *code)
{
    if (!text) {
        return 0;
    }
    while (*text == ' ') {
        text++;
    }
    size_t length = strlen(text);
    while (length > 0 && text[length - 1] == ' ') {
        length--;
    }
    if (length != MULTIPLAYER_ROOM_CODE_LENGTH) {
        return 0;
    }
    char tidy[MULTIPLAYER_ROOM_CODE_LENGTH + 1];
    for (size_t i = 0; i < length; i++) {
        tidy[i] = (char) toupper((unsigned char) text[i]);
        if (!strchr(CODE_CHARS, tidy[i])) {
            return 0;
        }
    }
    tidy[length] = 0;
    if (code) {
        memcpy(code, tidy, sizeof(tidy));
    }
    return 1;
}

static int queue_append(byte_queue *queue, const uint8_t *data, size_t size)
{
    if (queue->offset > 0 && queue->offset == queue->size) {
        queue->offset = 0;
        queue->size = 0;
    }
    if (queue->size + size > queue->capacity) {
        size_t capacity = queue->capacity ? queue->capacity : 16384;
        while (capacity < queue->size + size) {
            capacity *= 2;
        }
        uint8_t *grown = realloc(queue->data, capacity);
        if (!grown) {
            return 0;
        }
        queue->data = grown;
        queue->capacity = capacity;
    }
    memcpy(queue->data + queue->size, data, size);
    queue->size += size;
    return 1;
}

static int queue_take(byte_queue *queue, uint8_t *data, int size)
{
    size_t waiting = queue->size - queue->offset;
    size_t taken = waiting < (size_t) size ? waiting : (size_t) size;
    if (taken) {
        memcpy(data, queue->data + queue->offset, taken);
        queue->offset += taken;
        if (queue->offset == queue->size) {
            queue->offset = 0;
            queue->size = 0;
        }
    }
    return (int) taken;
}

static void queue_free(byte_queue *queue)
{
    free(queue->data);
    memset(queue, 0, sizeof(*queue));
}

// --- the host's side ---

static room_peer *peer_with_id(multiplayer_relay_room *room, int id)
{
    for (int i = 0; i < MAX_ROOM_PEERS; i++) {
        if (id > 0 && room->peers[i].id == id) {
            return &room->peers[i];
        }
    }
    return 0;
}

static void send_drop(multiplayer_relay_room *room, int id)
{
    char text[24];
    int length = snprintf(text, sizeof(text), "DROP %d", id);
    multiplayer_wslink_send(room->link, 1, text, (size_t) length);
}

// Takes in what the relay sent: players who came and went, and the bytes of the players
static void pump_room(multiplayer_relay_room *room)
{
    int is_text;
    const uint8_t *data;
    size_t size;
    while (multiplayer_wslink_receive(room->link, &is_text, &data, &size)) {
        if (is_text) {
            int id = 0;
            if (sscanf((const char *) data, "JOIN %d", &id) == 1 && id > 0) {
                room_peer *peer = 0;
                for (int i = 0; i < MAX_ROOM_PEERS && !peer; i++) {
                    if (!room->peers[i].id) {
                        peer = &room->peers[i];
                    }
                }
                if (peer) {
                    queue_free(&peer->in);
                    peer->room = room;
                    peer->id = id;
                    peer->gone = 0;
                    peer->accepted = 0;
                } else {
                    send_drop(room, id);
                }
            } else if (sscanf((const char *) data, "LEFT %d", &id) == 1) {
                room_peer *peer = peer_with_id(room, id);
                if (peer) {
                    peer->gone = 1;
                }
            }
        } else if (size >= 2) {
            room_peer *peer = peer_with_id(room, data[0]);
            if (peer && !peer->gone && !queue_append(&peer->in, data + 1, size - 1)) {
                peer->gone = 1;
            }
        }
    }
    if (!multiplayer_wslink_is_open(room->link)) {
        for (int i = 0; i < MAX_ROOM_PEERS; i++) {
            room->peers[i].gone = 1;
        }
    }
}

static int host_send(void *context, const uint8_t *data, int size)
{
    room_peer *peer = context;
    multiplayer_relay_room *room = peer->room;
    if (peer->gone || !multiplayer_wslink_is_open(room->link)) {
        return -1;
    }
    if (multiplayer_wslink_pending_send_size(room->link) > SEND_QUEUE_LIMIT) {
        return 0;
    }
    uint8_t message[CHUNK_SIZE + 1];
    int chunk = size > CHUNK_SIZE ? CHUNK_SIZE : size;
    message[0] = (uint8_t) peer->id;
    memcpy(message + 1, data, (size_t) chunk);
    return multiplayer_wslink_send(room->link, 0, message, (size_t) chunk + 1) ? chunk : -1;
}

static int host_receive(void *context, uint8_t *data, int size)
{
    room_peer *peer = context;
    pump_room(peer->room);
    int taken = queue_take(&peer->in, data, size);
    if (taken > 0) {
        return taken;
    }
    return peer->gone ? -1 : 0;
}

static void host_close(void *context)
{
    room_peer *peer = context;
    multiplayer_relay_room *room = peer->room;
    if (!peer->gone && multiplayer_wslink_is_open(room->link)) {
        send_drop(room, peer->id);
    }
    queue_free(&peer->in);
    peer->id = 0;
    peer->gone = 0;
    peer->accepted = 0;
}

static const multiplayer_transport host_transport = { host_send, host_receive, host_close };

static multiplayer_relay_error error_for_status(int status)
{
    switch (status) {
        case 404:
            return MULTIPLAYER_RELAY_NO_SUCH_ROOM;
        case 503:
            return MULTIPLAYER_RELAY_HOST_AWAY;
        case 409:
            return MULTIPLAYER_RELAY_FULL;
        default:
            return MULTIPLAYER_RELAY_UNREACHABLE;
    }
}

// Opens the host's connection and waits for the relay to name the room
static multiplayer_wslink *open_host_link(const char *url, int timeout_ms, char *code, char *token, int *status)
{
    multiplayer_wslink *link = multiplayer_wslink_open(url, timeout_ms, status);
    if (!link) {
        return 0;
    }
    for (int waited = 0; waited < timeout_ms; waited += 5) {
        int is_text;
        const uint8_t *data;
        size_t size;
        if (multiplayer_wslink_receive(link, &is_text, &data, &size)) {
            char format[32];
            snprintf(format, sizeof(format), "ROOM %%%ds %%63s", MULTIPLAYER_ROOM_CODE_LENGTH);
            if (is_text && sscanf((const char *) data, format, code, token) == 2) {
                return link;
            }
            break;
        }
        if (!multiplayer_wslink_is_open(link)) {
            break;
        }
        sleep_ms(5);
    }
    multiplayer_wslink_close(link);
    *status = 0;
    return 0;
}

multiplayer_relay_room *multiplayer_relay_open_room(int timeout_ms, const char *wanted_code,
    multiplayer_relay_error *error)
{
    multiplayer_relay_room *room = calloc(1, sizeof(multiplayer_relay_room));
    char url[400];
    char code[MULTIPLAYER_ROOM_CODE_LENGTH + 1];
    if (multiplayer_relay_is_code(wanted_code, code)) {
        snprintf(url, sizeof(url), "%s/v1/host?code=%s", multiplayer_relay_url(), code);
    } else {
        snprintf(url, sizeof(url), "%s/v1/host", multiplayer_relay_url());
    }
    int status = 0;
    if (room) {
        room->link = open_host_link(url, timeout_ms, room->code, room->token, &status);
    }
    if (!room || !room->link) {
        if (error) {
            *error = status == 409 ? MULTIPLAYER_RELAY_FULL : MULTIPLAYER_RELAY_UNREACHABLE;
        }
        free(room);
        return 0;
    }
    if (error) {
        *error = MULTIPLAYER_RELAY_OK;
    }
    return room;
}

const char *multiplayer_relay_room_code(const multiplayer_relay_room *room)
{
    return room ? room->code : "";
}

int multiplayer_relay_room_is_open(multiplayer_relay_room *room)
{
    if (!room) {
        return 0;
    }
    pump_room(room);
    return multiplayer_wslink_is_open(room->link);
}

const char *multiplayer_relay_room_end_reason(multiplayer_relay_room *room)
{
    return multiplayer_wslink_end_reason(room ? room->link : 0);
}

static void resume_work(void *argument)
{
    multiplayer_relay_room *room = argument;
    char code[MULTIPLAYER_ROOM_CODE_LENGTH + 1];
    char token[64];
    room->resume.link = open_host_link(room->resume.url, room->resume.timeout_ms, code, token, &room->resume.status);
}

int multiplayer_relay_resume_room(multiplayer_relay_room *room, int timeout_ms)
{
    if (!room) {
        return -1;
    }
    if (!room->resume.task) {
        snprintf(room->resume.url, sizeof(room->resume.url), "%s/v1/host/%s?token=%s", multiplayer_relay_url(),
            room->code, room->token);
        room->resume.timeout_ms = timeout_ms;
        room->resume.link = 0;
        room->resume.status = 0;
        room->resume.task = multiplayer_wslink_task_start(resume_work, room);
        return room->resume.task ? 2 : 0;
    }
    if (!multiplayer_wslink_task_is_done(room->resume.task)) {
        return 2;
    }
    multiplayer_wslink_task_end(room->resume.task);
    room->resume.task = 0;
    multiplayer_wslink *link = room->resume.link;
    room->resume.link = 0;
    if (!link) {
        return room->resume.status == 404 ? -1 : 0;
    }
    multiplayer_wslink_close(room->link);
    room->link = link;
    // Whoever was in the room lost the connection with it
    for (int i = 0; i < MAX_ROOM_PEERS; i++) {
        room->peers[i].gone = 1;
    }
    return 1;
}

multiplayer_connection *multiplayer_relay_accept(multiplayer_relay_room *room)
{
    if (!room) {
        return 0;
    }
    pump_room(room);
    for (int i = 0; i < MAX_ROOM_PEERS; i++) {
        room_peer *peer = &room->peers[i];
        if (peer->id && !peer->accepted) {
            peer->accepted = 1;
            char remote[80];
            snprintf(remote, sizeof(remote), "room %s, connection %d", room->code, peer->id);
            return multiplayer_socket_from_transport(&host_transport, peer, remote);
        }
    }
    return 0;
}

void multiplayer_relay_test_break_room(multiplayer_relay_room *room)
{
    if (room) {
        multiplayer_wslink_break(room->link);
    }
}

void multiplayer_relay_test_cut_room_off(multiplayer_relay_room *room)
{
    if (room) {
        multiplayer_wslink_cut_off(room->link);
    }
}

void multiplayer_relay_close_room(multiplayer_relay_room *room)
{
    if (!room) {
        return;
    }
    if (room->resume.task) {
        multiplayer_wslink_task_end(room->resume.task);
        multiplayer_wslink_close(room->resume.link);
    }
    for (int i = 0; i < MAX_ROOM_PEERS; i++) {
        queue_free(&room->peers[i].in);
    }
    multiplayer_wslink_close(room->link);
    free(room);
}

// --- a joiner's side ---

static int client_send(void *context, const uint8_t *data, int size)
{
    room_client *client = context;
    if (!multiplayer_wslink_is_open(client->link)) {
        return -1;
    }
    if (multiplayer_wslink_pending_send_size(client->link) > SEND_QUEUE_LIMIT) {
        return 0;
    }
    int chunk = size > CHUNK_SIZE ? CHUNK_SIZE : size;
    return multiplayer_wslink_send(client->link, 0, data, (size_t) chunk) ? chunk : -1;
}

static int client_receive(void *context, uint8_t *data, int size)
{
    room_client *client = context;
    int is_text;
    const uint8_t *message;
    size_t message_size;
    int failed = 0;
    while (!failed && multiplayer_wslink_receive(client->link, &is_text, &message, &message_size)) {
        if (!is_text && message_size) {
            failed = !queue_append(&client->in, message, message_size);
        }
    }
    int taken = queue_take(&client->in, data, size);
    if (taken > 0) {
        return taken;
    }
    return failed || !multiplayer_wslink_is_open(client->link) ? -1 : 0;
}

static void client_close(void *context)
{
    room_client *client = context;
    multiplayer_wslink_close(client->link);
    queue_free(&client->in);
    free(client);
}

static const multiplayer_transport client_transport = { client_send, client_receive, client_close };

// Makes the game's connection out of a link to the relay that has just been opened, or says why there is none
static multiplayer_connection *connection_for_link(multiplayer_wslink *link, int status, const char *code,
    multiplayer_relay_error *error)
{
    room_client *client = link ? calloc(1, sizeof(room_client)) : 0;
    if (!client) {
        if (error) {
            *error = link ? MULTIPLAYER_RELAY_UNREACHABLE : error_for_status(status);
        }
        multiplayer_wslink_close(link);
        return 0;
    }
    client->link = link;
    if (error) {
        *error = MULTIPLAYER_RELAY_OK;
    }
    char remote[80];
    snprintf(remote, sizeof(remote), "room %s", code);
    return multiplayer_socket_from_transport(&client_transport, client, remote);
}

multiplayer_connection *multiplayer_relay_join(const char *code, int timeout_ms, multiplayer_relay_error *error)
{
    char tidy[MULTIPLAYER_ROOM_CODE_LENGTH + 1];
    if (!multiplayer_relay_is_code(code, tidy)) {
        if (error) {
            *error = MULTIPLAYER_RELAY_NO_SUCH_ROOM;
        }
        return 0;
    }
    char url[400];
    snprintf(url, sizeof(url), "%s/v1/join/%s", multiplayer_relay_url(), tidy);
    int status = 0;
    multiplayer_wslink *link = multiplayer_wslink_open(url, timeout_ms, &status);
    return connection_for_link(link, status, tidy, error);
}

// A joiner's try to get back into its room, beside the game
static struct {
    multiplayer_wslink_task *task;
    char url[400];
    char code[MULTIPLAYER_ROOM_CODE_LENGTH + 1];
    int timeout_ms;
    multiplayer_wslink *link;
    int status;
} join_try;

static void join_work(void *argument)
{
    (void) argument;
    join_try.link = multiplayer_wslink_open(join_try.url, join_try.timeout_ms, &join_try.status);
}

int multiplayer_relay_join_beside_game(const char *code, int timeout_ms, multiplayer_connection **connection,
    multiplayer_relay_error *error)
{
    *connection = 0;
    if (!join_try.task) {
        if (!multiplayer_relay_is_code(code, join_try.code)) {
            *error = MULTIPLAYER_RELAY_NO_SUCH_ROOM;
            return 1;
        }
        snprintf(join_try.url, sizeof(join_try.url), "%s/v1/join/%s", multiplayer_relay_url(), join_try.code);
        join_try.timeout_ms = timeout_ms;
        join_try.link = 0;
        join_try.status = 0;
        join_try.task = multiplayer_wslink_task_start(join_work, 0);
        if (!join_try.task) {
            *error = MULTIPLAYER_RELAY_UNREACHABLE;
            return 1;
        }
        return 0;
    }
    if (!multiplayer_wslink_task_is_done(join_try.task)) {
        return 0;
    }
    multiplayer_wslink_task_end(join_try.task);
    join_try.task = 0;
    multiplayer_wslink *link = join_try.link;
    join_try.link = 0;
    *connection = connection_for_link(link, join_try.status, join_try.code, error);
    return 1;
}

void multiplayer_relay_forget_join_beside_game(void)
{
    if (join_try.task) {
        multiplayer_wslink_task_end(join_try.task);
        join_try.task = 0;
        multiplayer_wslink_close(join_try.link);
        join_try.link = 0;
    }
}
