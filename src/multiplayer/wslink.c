#include "wslink.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <winhttp.h>
typedef SOCKET socket_handle;
#define INVALID_HANDLE INVALID_SOCKET
#define close_handle closesocket
#define last_error() WSAGetLastError()
#define IS_WOULD_BLOCK(error) ((error) == WSAEWOULDBLOCK || (error) == WSAEINPROGRESS || (error) == WSAEINTR)
#define SEND_FLAGS 0
typedef CRITICAL_SECTION lock_type;
#define lock_init(lock) InitializeCriticalSection(lock)
#define lock_enter(lock) EnterCriticalSection(lock)
#define lock_leave(lock) LeaveCriticalSection(lock)
#define lock_free(lock) DeleteCriticalSection(lock)
typedef HANDLE thread_type;
#define THREAD_FUNCTION(name) static DWORD WINAPI name(LPVOID argument)
#define THREAD_END return 0
static int thread_start(thread_type *thread, LPTHREAD_START_ROUTINE function, void *argument)
{
    *thread = CreateThread(NULL, 0, function, argument, 0, NULL);
    return *thread != NULL;
}
static void thread_join(thread_type thread)
{
    WaitForSingleObject(thread, INFINITE);
    CloseHandle(thread);
}
static void thread_forget(thread_type thread)
{
    CloseHandle(thread); // it runs on and tidies up after itself
}
static void sleep_ms(int ms)
{
    Sleep((DWORD) ms);
}
#else
#include <errno.h>
#include <fcntl.h>
#include <netdb.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <pthread.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <sys/types.h>
#include <unistd.h>
typedef int socket_handle;
#define INVALID_HANDLE (-1)
#define close_handle close
#define last_error() errno
#define IS_WOULD_BLOCK(error) ((error) == EWOULDBLOCK || (error) == EAGAIN || (error) == EINPROGRESS || (error) == EINTR)
#ifdef MSG_NOSIGNAL
#define SEND_FLAGS MSG_NOSIGNAL
#else
#define SEND_FLAGS 0
#endif
typedef pthread_mutex_t lock_type;
#define lock_init(lock) pthread_mutex_init(lock, 0)
#define lock_enter(lock) pthread_mutex_lock(lock)
#define lock_leave(lock) pthread_mutex_unlock(lock)
#define lock_free(lock) pthread_mutex_destroy(lock)
typedef pthread_t thread_type;
#define THREAD_FUNCTION(name) static void *name(void *argument)
#define THREAD_END return 0
static int thread_start(thread_type *thread, void *(*function)(void *), void *argument)
{
    return pthread_create(thread, 0, function, argument) == 0;
}
static void thread_join(thread_type thread)
{
    pthread_join(thread, 0);
}
static void thread_forget(thread_type thread)
{
    pthread_detach(thread); // it runs on and tidies up after itself
}
static void sleep_ms(int ms)
{
    usleep((useconds_t) ms * 1000);
}
#endif

#ifdef __APPLE__
// The TLS of macOS that works on a socket of our own. Apple calls it deprecated in favour of a
// framework that wants to own the whole connection; it is still part of every macOS.
#include <Security/SecureTransport.h>
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#endif

#define MAX_MESSAGE_SIZE (4 * 1024 * 1024)
#define READ_CHUNK 65536

// A connection can die somewhere on the way without either end being told: a home router or a provider
// drops it, on a quiet connection and now and then on a busy one. So the game asks "PING" every few
// seconds and the server answers "PONG". The game hears nothing of these. When no answer (and nothing
// else) has come for the time of three questions, the connection is dead, whatever the system says about
// it, and is reported as closed: its owner then opens a new one.
#define PING_INTERVAL_MS 3000
#define SILENCE_LIMIT_MS 10000
#define PING_TEXT "PING"
#define PONG_TEXT "PONG"

#define OPCODE_CONTINUATION 0x0
#define OPCODE_TEXT 0x1
#define OPCODE_BINARY 0x2
#define OPCODE_CLOSE 0x8
#define OPCODE_PING 0x9
#define OPCODE_PONG 0xa

typedef struct message {
    struct message *next;
    int is_text;
    size_t size;
    uint8_t data[1]; // size bytes and a zero byte
} message;

typedef struct {
    message *first;
    message *last;
    size_t bytes;
} message_queue;

typedef struct {
    uint8_t *data;
    size_t size;
    size_t capacity;
} byte_buffer;

struct multiplayer_wslink {
    lock_type lock;
    message_queue outbox;
    message_queue inbox;
    message *handed_out;
    volatile int open;
    volatile int stop;
    volatile uint64_t last_heard_ms; // when the server last said anything
    volatile unsigned pongs_heard;   // how many of our questions the server has answered
    volatile int is_cut_off;         // for the tests: nothing gets through any more, and nobody is told
    char end_reason[64];             // why the connection ended, for the log

    // the game's own websocket code
    socket_handle socket;
    thread_type io_thread;
    int io_thread_started;
    byte_buffer raw;     // bytes that arrived and are not split into frames yet
    byte_buffer partial; // a message that arrives in several frames
    int partial_in_progress;
    int partial_is_text;
#ifdef __APPLE__
    SSLContextRef tls;
#endif

#ifdef _WIN32
    // the websocket of Windows
    int uses_winhttp;
    HINTERNET http_session;
    HINTERNET http_connection;
    HINTERNET http_socket;
    HANDLE wake;
    thread_type reader;
    thread_type writer;
    int reader_started;
    int writer_started;
#endif
};

static int use_own_code;

void multiplayer_wslink_use_own_code(int use)
{
    use_own_code = use;
}

// --- messages and buffers ---

static message *create_message(int is_text, const void *data, size_t size)
{
    message *m = malloc(sizeof(message) + size + 1);
    if (!m) {
        return 0;
    }
    m->next = 0;
    m->is_text = is_text;
    m->size = size;
    if (size) {
        memcpy(m->data, data, size);
    }
    m->data[size] = 0;
    return m;
}

static void push(message_queue *queue, message *m)
{
    if (queue->last) {
        queue->last->next = m;
    } else {
        queue->first = m;
    }
    queue->last = m;
    queue->bytes += m->size;
}

static message *pop(message_queue *queue)
{
    message *m = queue->first;
    if (m) {
        queue->first = m->next;
        if (!queue->first) {
            queue->last = 0;
        }
        queue->bytes -= m->size;
        m->next = 0;
    }
    return m;
}

static void clear(message_queue *queue)
{
    message *m;
    while ((m = pop(queue)) != 0) {
        free(m);
    }
}

static int append(byte_buffer *buffer, const uint8_t *data, size_t size)
{
    if (buffer->size + size > buffer->capacity) {
        size_t capacity = buffer->capacity ? buffer->capacity : 16384;
        while (capacity < buffer->size + size) {
            capacity *= 2;
        }
        uint8_t *grown = realloc(buffer->data, capacity);
        if (!grown) {
            return 0;
        }
        buffer->data = grown;
        buffer->capacity = capacity;
    }
    if (size) {
        memcpy(buffer->data + buffer->size, data, size);
    }
    buffer->size += size;
    return 1;
}

static uint64_t now_ms(void)
{
#ifdef _WIN32
    return GetTickCount64();
#else
    struct timespec now;
    clock_gettime(CLOCK_MONOTONIC, &now);
    return (uint64_t) now.tv_sec * 1000 + (uint64_t) now.tv_nsec / 1000000;
#endif
}

// Why the connection ended: the first reason given stays
static void note_end(multiplayer_wslink *link, const char *reason, unsigned long code)
{
    lock_enter(&link->lock);
    if (!link->end_reason[0]) {
        if (code) {
            snprintf(link->end_reason, sizeof(link->end_reason), "%s, error %lu", reason, code);
        } else {
            snprintf(link->end_reason, sizeof(link->end_reason), "%s", reason);
        }
    }
    lock_leave(&link->lock);
}

// Anything at all came from the server, a piece of a large message too: a city that takes long to
// arrive on a slow line is not silence
static void note_heard(multiplayer_wslink *link)
{
    if (!link->is_cut_off) {
        link->last_heard_ms = now_ms();
    }
}

// The silence that counts is that after a question: the question went out, and nothing has come since.
// A question waits its turn behind whatever went out before it. On a slow line a city of some hundred
// KB takes many seconds, so the wait for the answer is as much longer as what may still be on its way
// takes at the slowest speed a game can be played at. Only large messages count: the steady small ones
// of a running game fit through any line the game can be played on, and must not add up to patience
// without end. And the answers are counted: once the answer to a question has come that went out
// after the large messages, these are through, however slow the line was taken to be. Only the thread
// that sends looks after this.
#define SLOWEST_LINE_BYTES_PER_SECOND 8000
#define LARGE_MESSAGE_BYTES 8000
#define LONGEST_PATIENCE_MS 90000

typedef struct {
    uint64_t asked;       // when the oldest question without an answer went out, or 0
    uint64_t patience_ms; // how long to wait for that answer
    uint64_t backlog;     // bytes that went out lately and may still be on their way
    uint64_t backlog_at;  // when the backlog was last counted down
    unsigned questions;   // how many questions went out
    unsigned backlog_through_at; // the answer to the question with this number shows the backlog is through
} question_state;

static void count_backlog_down(question_state *question)
{
    uint64_t now = now_ms();
    if (question->backlog_at && now > question->backlog_at) {
        uint64_t through = (now - question->backlog_at) * SLOWEST_LINE_BYTES_PER_SECOND / 1000;
        question->backlog = question->backlog > through ? question->backlog - through : 0;
    }
    question->backlog_at = now;
}

static void note_sending(question_state *question, size_t size)
{
    if (size >= LARGE_MESSAGE_BYTES) {
        count_backlog_down(question);
        question->backlog += size;
        question->backlog_through_at = question->questions + 1; // the next question waits behind it
    }
}

// is_sent: the question really went out (in the tests a connection that is cut off only acts as if)
static void note_asked(const multiplayer_wslink *link, question_state *question, int is_sent)
{
    if (is_sent) {
        question->questions++;
    }
    if (question->backlog && link->pongs_heard >= question->backlog_through_at) {
        question->backlog = 0;
    }
    if (!question->asked) {
        count_backlog_down(question);
        question->asked = now_ms();
        question->patience_ms = SILENCE_LIMIT_MS + question->backlog * 1000 / SLOWEST_LINE_BYTES_PER_SECOND;
        if (question->patience_ms > LONGEST_PATIENCE_MS) {
            question->patience_ms = LONGEST_PATIENCE_MS;
        }
    }
}

static int is_silent_too_long(multiplayer_wslink *link, question_state *question)
{
    if (question->asked && link->last_heard_ms >= question->asked) {
        question->asked = 0; // answered
    }
    if (question->asked && now_ms() - question->asked > question->patience_ms) {
        char reason[48];
        snprintf(reason, sizeof(reason), "no answer for %d seconds", (int) (question->patience_ms / 1000));
        note_end(link, reason, 0);
        return 1;
    }
    return 0;
}

static int deliver(multiplayer_wslink *link, int is_text, const uint8_t *data, size_t size)
{
    if (link->is_cut_off) {
        return 1; // lost on the way
    }
    if (is_text && size == sizeof(PONG_TEXT) - 1 && memcmp(data, PONG_TEXT, size) == 0) {
        link->pongs_heard++;
        return 1; // the answer to our own question: not for the game
    }
    message *m = create_message(is_text, data, size);
    if (!m) {
        return 0;
    }
    lock_enter(&link->lock);
    push(&link->inbox, m);
    lock_leave(&link->lock);
    return 1;
}

static uint32_t random_number(void)
{
    static uint32_t state;
    if (!state) {
        state = (uint32_t) time(0) ^ (uint32_t) (uintptr_t) &state ^ 0x9e3779b9u;
    }
    state ^= state << 13;
    state ^= state >> 17;
    state ^= state << 5;
    return state;
}

// --- the address ---

typedef struct {
    int encrypted;
    char host[256];
    int port;
    char path[512];
} link_address;

static int parse_address(const char *url, link_address *address)
{
    memset(address, 0, sizeof(*address));
    if (strncmp(url, "wss://", 6) == 0) {
        address->encrypted = 1;
        url += 6;
    } else if (strncmp(url, "ws://", 5) == 0) {
        url += 5;
    } else {
        return 0;
    }
    address->port = address->encrypted ? 443 : 80;
    const char *path = strchr(url, '/');
    size_t host_length = path ? (size_t) (path - url) : strlen(url);
    if (!host_length || host_length >= sizeof(address->host)) {
        return 0;
    }
    memcpy(address->host, url, host_length);
    char *colon = strrchr(address->host, ':');
    if (colon) {
        *colon = 0;
        address->port = atoi(colon + 1);
        if (address->port <= 0 || address->port > 65535) {
            return 0;
        }
    }
    snprintf(address->path, sizeof(address->path), "%s", path ? path : "/");
    return address->host[0] != 0;
}

// --- the game's own websocket code: a socket, encrypted on macOS ---

static void set_non_blocking(socket_handle handle)
{
#ifdef _WIN32
    u_long mode = 1;
    ioctlsocket(handle, FIONBIO, &mode);
#else
    int flags = fcntl(handle, F_GETFL, 0);
    if (flags >= 0) {
        fcntl(handle, F_SETFL, flags | O_NONBLOCK);
    }
#endif
}

// Waits until the socket can be read or written. Returns 1 if it can, 0 if the time passed.
static int wait_socket(socket_handle handle, int for_writing, int timeout_ms)
{
    fd_set set;
    FD_ZERO(&set);
    FD_SET(handle, &set);
    struct timeval timeout;
    timeout.tv_sec = timeout_ms / 1000;
    timeout.tv_usec = (timeout_ms % 1000) * 1000;
    int ready = select((int) handle + 1, for_writing ? 0 : &set, for_writing ? &set : 0, 0, &timeout);
    return ready > 0;
}

static socket_handle connect_socket(const char *host, int port, int timeout_ms)
{
#ifdef _WIN32
    WSADATA wsa_data;
    WSAStartup(MAKEWORD(2, 2), &wsa_data);
#endif
    char port_text[16];
    snprintf(port_text, sizeof(port_text), "%d", port);
    struct addrinfo hints;
    memset(&hints, 0, sizeof(hints));
    hints.ai_family = AF_UNSPEC;
    hints.ai_socktype = SOCK_STREAM;
    struct addrinfo *found = 0;
    if (getaddrinfo(host, port_text, &hints, &found) != 0 || !found) {
        return INVALID_HANDLE;
    }
    socket_handle handle = INVALID_HANDLE;
    for (struct addrinfo *entry = found; entry && handle == INVALID_HANDLE; entry = entry->ai_next) {
        socket_handle candidate = socket(entry->ai_family, entry->ai_socktype, entry->ai_protocol);
        if (candidate == INVALID_HANDLE) {
            continue;
        }
#ifdef SO_NOSIGPIPE
        int no_signal = 1;
        setsockopt(candidate, SOL_SOCKET, SO_NOSIGPIPE, (const char *) &no_signal, sizeof(no_signal));
#endif
        set_non_blocking(candidate);
        int connected = connect(candidate, entry->ai_addr, (int) entry->ai_addrlen) == 0;
        if (!connected && IS_WOULD_BLOCK(last_error()) && wait_socket(candidate, 1, timeout_ms)) {
            int error = 0;
            socklen_t length = sizeof(error);
            connected = getsockopt(candidate, SOL_SOCKET, SO_ERROR, (char *) &error, &length) == 0 && error == 0;
        }
        if (connected) {
            int no_delay = 1;
            setsockopt(candidate, IPPROTO_TCP, TCP_NODELAY, (const char *) &no_delay, sizeof(no_delay));
            handle = candidate;
        } else {
            close_handle(candidate);
        }
    }
    freeaddrinfo(found);
    return handle;
}

#ifdef __APPLE__
static OSStatus tls_read(SSLConnectionRef connection, void *data, size_t *length)
{
    int handle = (int) (intptr_t) connection;
    size_t wanted = *length;
    size_t done = 0;
    while (done < wanted) {
        ssize_t received = recv(handle, (char *) data + done, wanted - done, 0);
        if (received > 0) {
            done += (size_t) received;
        } else if (received == 0) {
            *length = done;
            return errSSLClosedGraceful;
        } else if (errno == EINTR) {
            continue;
        } else if (errno == EAGAIN || errno == EWOULDBLOCK) {
            *length = done;
            return errSSLWouldBlock;
        } else {
            *length = done;
            return errSSLClosedAbort;
        }
    }
    *length = done;
    return noErr;
}

// Writes everything, and waits while the socket is full: the TLS code then never has to keep a
// half-sent record for a later call
static OSStatus tls_write(SSLConnectionRef connection, const void *data, size_t *length)
{
    int handle = (int) (intptr_t) connection;
    size_t wanted = *length;
    size_t done = 0;
    int waits = 0;
    while (done < wanted) {
        ssize_t sent = send(handle, (const char *) data + done, wanted - done, SEND_FLAGS);
        if (sent > 0) {
            done += (size_t) sent;
        } else if (sent < 0 && errno == EINTR) {
            continue;
        } else if (sent < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) {
            if (++waits > 30) {
                *length = done;
                return errSSLClosedAbort;
            }
            wait_socket(handle, 1, 1000);
        } else {
            *length = done;
            return errSSLClosedAbort;
        }
    }
    *length = done;
    return noErr;
}

static int tls_start(multiplayer_wslink *link, const char *host, int timeout_ms)
{
    link->tls = SSLCreateContext(kCFAllocatorDefault, kSSLClientSide, kSSLStreamType);
    if (!link->tls) {
        return 0;
    }
    if (SSLSetIOFuncs(link->tls, tls_read, tls_write) != noErr ||
        SSLSetConnection(link->tls, (SSLConnectionRef) (intptr_t) link->socket) != noErr ||
        SSLSetPeerDomainName(link->tls, host, strlen(host)) != noErr) {
        return 0;
    }
    SSLSetProtocolVersionMin(link->tls, kTLSProtocol12);
    int waited = 0;
    for (;;) {
        OSStatus status = SSLHandshake(link->tls);
        if (status == noErr) {
            return 1;
        }
        if (status != errSSLWouldBlock || waited >= timeout_ms) {
            return 0;
        }
        wait_socket(link->socket, 0, 50);
        waited += 50;
    }
}
#endif

// Returns the number of bytes read, 0 if none are waiting, -1 if the connection is gone
static int stream_read(multiplayer_wslink *link, uint8_t *buffer, int size)
{
#ifdef __APPLE__
    if (link->tls) {
        size_t done = 0;
        OSStatus status = SSLRead(link->tls, buffer, (size_t) size, &done);
        if (done > 0) {
            return (int) done;
        }
        return status == errSSLWouldBlock ? 0 : -1;
    }
#endif
    int received = (int) recv(link->socket, (char *) buffer, size, 0);
    if (received > 0) {
        return received;
    }
    if (received == 0) {
        return -1;
    }
    return IS_WOULD_BLOCK(last_error()) ? 0 : -1;
}

// Writes everything, waiting while the socket is full. Returns 1 if all of it left.
static int stream_write(multiplayer_wslink *link, const uint8_t *data, size_t size)
{
    size_t done = 0;
    int waits = 0;
    while (done < size) {
#ifdef __APPLE__
        if (link->tls) {
            size_t written = 0;
            if (SSLWrite(link->tls, data + done, size - done, &written) != noErr) {
                return 0;
            }
            done += written;
            continue;
        }
#endif
        size_t chunk = size - done > READ_CHUNK ? READ_CHUNK : size - done;
        int sent = (int) send(link->socket, (const char *) data + done, (int) chunk, SEND_FLAGS);
        if (sent > 0) {
            done += (size_t) sent;
        } else if (sent < 0 && IS_WOULD_BLOCK(last_error())) {
            if (++waits > 30) {
                return 0;
            }
            wait_socket(link->socket, 1, 1000);
        } else {
            return 0;
        }
    }
    return 1;
}

static void base64(const uint8_t *data, size_t size, char *text)
{
    static const char digits[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    size_t out = 0;
    for (size_t i = 0; i < size; i += 3) {
        uint32_t group = (uint32_t) data[i] << 16;
        if (i + 1 < size) {
            group |= (uint32_t) data[i + 1] << 8;
        }
        if (i + 2 < size) {
            group |= data[i + 2];
        }
        text[out++] = digits[(group >> 18) & 63];
        text[out++] = digits[(group >> 12) & 63];
        text[out++] = i + 1 < size ? digits[(group >> 6) & 63] : '=';
        text[out++] = i + 2 < size ? digits[group & 63] : '=';
    }
    text[out] = 0;
}

// Asks the server to turn the connection into a websocket. Returns 1 if it did.
static int upgrade(multiplayer_wslink *link, const link_address *address, int timeout_ms, int *status)
{
    uint8_t key_bytes[16];
    for (int i = 0; i < 16; i++) {
        key_bytes[i] = (uint8_t) (random_number() >> 8);
    }
    char key[32];
    base64(key_bytes, sizeof(key_bytes), key);
    char host[300];
    if (address->port == (address->encrypted ? 443 : 80)) {
        snprintf(host, sizeof(host), "%s", address->host);
    } else {
        snprintf(host, sizeof(host), "%s:%d", address->host, address->port);
    }
    char request[1200];
    int length = snprintf(request, sizeof(request),
        "GET %s HTTP/1.1\r\n"
        "Host: %s\r\n"
        "Upgrade: websocket\r\n"
        "Connection: Upgrade\r\n"
        "Sec-WebSocket-Key: %s\r\n"
        "Sec-WebSocket-Version: 13\r\n"
        "User-Agent: Caesar3-Coop\r\n"
        "\r\n", address->path, host, key);
    if (length <= 0 || length >= (int) sizeof(request) || !stream_write(link, (const uint8_t *) request, (size_t) length)) {
        return 0;
    }
    char answer[4096];
    size_t have = 0;
    int waited = 0;
    for (;;) {
        int received = stream_read(link, (uint8_t *) answer + have, (int) (sizeof(answer) - 1 - have));
        if (received < 0) {
            return 0;
        }
        if (received == 0) {
            if (waited >= timeout_ms) {
                return 0;
            }
            wait_socket(link->socket, 0, 50);
            waited += 50;
            continue;
        }
        have += (size_t) received;
        answer[have] = 0;
        char *end = strstr(answer, "\r\n\r\n");
        if (end) {
            int code = 0;
            if (sscanf(answer, "HTTP/%*s %d", &code) != 1) {
                return 0;
            }
            if (status) {
                *status = code;
            }
            if (code != 101) {
                return 0;
            }
            // What came after the answer are the first frames already
            size_t header_size = (size_t) (end + 4 - answer);
            return append(&link->raw, (const uint8_t *) answer + header_size, have - header_size);
        }
        if (have >= sizeof(answer) - 1) {
            return 0;
        }
    }
}

static int write_frame(multiplayer_wslink *link, int opcode, const uint8_t *data, size_t size)
{
    uint8_t header[14];
    size_t header_size = 0;
    header[header_size++] = (uint8_t) (0x80 | opcode);
    if (size < 126) {
        header[header_size++] = (uint8_t) (0x80 | size);
    } else if (size < 65536) {
        header[header_size++] = 0x80 | 126;
        header[header_size++] = (uint8_t) (size >> 8);
        header[header_size++] = (uint8_t) (size & 0xff);
    } else {
        header[header_size++] = 0x80 | 127;
        for (int shift = 56; shift >= 0; shift -= 8) {
            header[header_size++] = (uint8_t) (((uint64_t) size >> shift) & 0xff);
        }
    }
    // What a client sends is masked: the protocol wants it so
    uint32_t mask_number = random_number();
    uint8_t mask[4] = {
        (uint8_t) (mask_number >> 24), (uint8_t) (mask_number >> 16), (uint8_t) (mask_number >> 8), (uint8_t) mask_number
    };
    uint8_t *frame = malloc(header_size + 4 + size);
    if (!frame) {
        return 0;
    }
    memcpy(frame, header, header_size);
    memcpy(frame + header_size, mask, 4);
    uint8_t *payload = frame + header_size + 4;
    for (size_t i = 0; i < size; i++) {
        payload[i] = data[i] ^ mask[i & 3];
    }
    int written = stream_write(link, frame, header_size + 4 + size);
    free(frame);
    return written;
}

// Splits what arrived into frames and hands over the messages. Returns 0 if the connection has to end.
static int handle_frames(multiplayer_wslink *link)
{
    size_t offset = 0;
    int alive = 1;
    while (alive) {
        size_t have = link->raw.size - offset;
        uint8_t *frame = link->raw.data + offset;
        if (have < 2) {
            break;
        }
        int is_last = frame[0] & 0x80;
        int opcode = frame[0] & 0x0f;
        int is_masked = frame[1] & 0x80;
        uint64_t length = frame[1] & 0x7f;
        size_t header_size = 2;
        if (length == 126) {
            if (have < 4) {
                break;
            }
            length = ((uint64_t) frame[2] << 8) | frame[3];
            header_size = 4;
        } else if (length == 127) {
            if (have < 10) {
                break;
            }
            length = 0;
            for (int i = 2; i < 10; i++) {
                length = (length << 8) | frame[i];
            }
            header_size = 10;
        }
        if (is_masked) {
            header_size += 4;
        }
        if (length > MAX_MESSAGE_SIZE) {
            return 0;
        }
        if (have < header_size + length) {
            break;
        }
        uint8_t *payload = frame + header_size;
        if (is_masked) {
            const uint8_t *mask = payload - 4;
            for (size_t i = 0; i < length; i++) {
                payload[i] ^= mask[i & 3];
            }
        }
        offset += header_size + (size_t) length;
        switch (opcode) {
            case OPCODE_TEXT:
            case OPCODE_BINARY:
                if (link->partial_in_progress) {
                    return 0;
                }
                if (is_last) {
                    alive = deliver(link, opcode == OPCODE_TEXT, payload, (size_t) length);
                } else {
                    link->partial.size = 0;
                    link->partial_in_progress = 1;
                    link->partial_is_text = opcode == OPCODE_TEXT;
                    alive = append(&link->partial, payload, (size_t) length);
                }
                break;
            case OPCODE_CONTINUATION:
                if (!link->partial_in_progress || link->partial.size + length > MAX_MESSAGE_SIZE) {
                    return 0;
                }
                alive = append(&link->partial, payload, (size_t) length);
                if (alive && is_last) {
                    alive = deliver(link, link->partial_is_text, link->partial.data, link->partial.size);
                    link->partial_in_progress = 0;
                    link->partial.size = 0;
                }
                break;
            case OPCODE_PING:
                alive = write_frame(link, OPCODE_PONG, payload, (size_t) length);
                break;
            case OPCODE_PONG:
                break;
            case OPCODE_CLOSE:
                // The server ends the connection: answer in kind and stop
                write_frame(link, OPCODE_CLOSE, payload, length >= 2 ? 2 : 0);
                return 0;
            default:
                return 0;
        }
    }
    if (offset > 0) {
        memmove(link->raw.data, link->raw.data + offset, link->raw.size - offset);
        link->raw.size -= offset;
    }
    return alive;
}

THREAD_FUNCTION(own_io_thread)
{
    multiplayer_wslink *link = argument;
    uint8_t *buffer = malloc(READ_CHUNK);
    int alive = buffer != 0;
    // Frames that came right behind the answer to the upgrade
    if (alive && link->raw.size) {
        alive = handle_frames(link);
    }
    uint64_t last_ping = now_ms();
    question_state question = { 0 };
    while (alive && !link->stop) {
        int busy = 0;
        for (;;) {
            lock_enter(&link->lock);
            message *m = pop(&link->outbox);
            lock_leave(&link->lock);
            if (!m) {
                break;
            }
            busy = 1;
            note_sending(&question, m->size);
            if (!link->is_cut_off) {
                alive = write_frame(link, m->is_text ? OPCODE_TEXT : OPCODE_BINARY, m->data, m->size);
            }
            free(m);
            if (!alive) {
                note_end(link, "sending failed", 0);
                break;
            }
        }
        if (alive && now_ms() - last_ping >= PING_INTERVAL_MS) {
            if (!link->is_cut_off) {
                alive = write_frame(link, OPCODE_TEXT, (const uint8_t *) PING_TEXT, sizeof(PING_TEXT) - 1);
                if (!alive) {
                    note_end(link, "sending failed", 0);
                }
            }
            last_ping = now_ms();
            note_asked(link, &question, !link->is_cut_off);
        }
        while (alive) {
            int received = stream_read(link, buffer, READ_CHUNK);
            if (received < 0) {
                note_end(link, "the connection broke", 0);
                alive = 0;
            } else if (received == 0) {
                break;
            } else {
                busy = 1;
                note_heard(link);
                alive = append(&link->raw, buffer, (size_t) received) && handle_frames(link);
                if (!alive) {
                    note_end(link, "the relay closed it", 0);
                }
            }
        }
        // Judged after reading: an answer that waited while something large was sent counts
        if (alive && is_silent_too_long(link, &question)) {
            alive = 0; // nobody is there any more
        }
        if (alive && !busy) {
            wait_socket(link->socket, 0, 5);
        }
    }
    if (alive) {
        // The game ends the connection
        static const uint8_t normal_closure[2] = { 0x03, 0xe8 };
        write_frame(link, OPCODE_CLOSE, normal_closure, 2);
    }
    link->open = 0;
    free(buffer);
    THREAD_END;
}

static int own_open(multiplayer_wslink *link, const link_address *address, int timeout_ms, int *status)
{
#ifndef __APPLE__
    if (address->encrypted) {
        return 0; // no TLS of our own on this system
    }
#endif
    link->socket = connect_socket(address->host, address->port, timeout_ms);
    if (link->socket == INVALID_HANDLE) {
        return 0;
    }
#ifdef __APPLE__
    if (address->encrypted && !tls_start(link, address->host, timeout_ms)) {
        return 0;
    }
#endif
    if (!upgrade(link, address, timeout_ms, status)) {
        return 0;
    }
    link->last_heard_ms = now_ms();
    link->open = 1;
    link->io_thread_started = thread_start(&link->io_thread, own_io_thread, link);
    if (!link->io_thread_started) {
        link->open = 0;
    }
    return link->io_thread_started;
}

static void own_close(multiplayer_wslink *link)
{
    if (link->io_thread_started) {
        thread_join(link->io_thread);
    }
#ifdef __APPLE__
    if (link->tls) {
        SSLClose(link->tls);
        CFRelease(link->tls);
        link->tls = 0;
    }
#endif
    if (link->socket != INVALID_HANDLE) {
        close_handle(link->socket);
        link->socket = INVALID_HANDLE;
    }
}

// --- the websocket of Windows ---

#ifdef _WIN32
static wchar_t *widen(const char *text)
{
    int length = MultiByteToWideChar(CP_UTF8, 0, text, -1, 0, 0);
    wchar_t *wide = calloc((size_t) (length > 0 ? length : 1), sizeof(wchar_t));
    if (wide && length > 0) {
        MultiByteToWideChar(CP_UTF8, 0, text, -1, wide, length);
    }
    return wide;
}

THREAD_FUNCTION(winhttp_reader)
{
    multiplayer_wslink *link = argument;
    uint8_t *buffer = malloc(READ_CHUNK);
    while (buffer && !link->stop) {
        DWORD received = 0;
        WINHTTP_WEB_SOCKET_BUFFER_TYPE type = WINHTTP_WEB_SOCKET_BINARY_MESSAGE_BUFFER_TYPE;
        DWORD error = WinHttpWebSocketReceive(link->http_socket, buffer, READ_CHUNK, &received, &type);
        // Every error ends the connection, a timeout too: Windows gives a websocket up when a read times
        // out, and every further read then fails at once. The owner opens a new connection.
        if (error != NO_ERROR || type == WINHTTP_WEB_SOCKET_CLOSE_BUFFER_TYPE) {
            if (!link->stop) {
                note_end(link, error != NO_ERROR ? "the connection broke" : "the relay closed it", error);
            }
            break;
        }
        note_heard(link);
        int is_text = type == WINHTTP_WEB_SOCKET_UTF8_MESSAGE_BUFFER_TYPE ||
            type == WINHTTP_WEB_SOCKET_UTF8_FRAGMENT_BUFFER_TYPE;
        int is_complete = type == WINHTTP_WEB_SOCKET_UTF8_MESSAGE_BUFFER_TYPE ||
            type == WINHTTP_WEB_SOCKET_BINARY_MESSAGE_BUFFER_TYPE;
        if (is_complete && !link->partial.size) {
            if (!deliver(link, is_text, buffer, received)) {
                break;
            }
        } else {
            if (link->partial.size + received > MAX_MESSAGE_SIZE || !append(&link->partial, buffer, received)) {
                break;
            }
            if (is_complete) {
                if (!deliver(link, is_text, link->partial.data, link->partial.size)) {
                    break;
                }
                link->partial.size = 0;
            }
        }
    }
    link->open = 0;
    free(buffer);
    THREAD_END;
}

THREAD_FUNCTION(winhttp_writer)
{
    multiplayer_wslink *link = argument;
    uint64_t last_ping = now_ms();
    question_state question = { 0 };
    while (link->open && !link->stop) {
        if (is_silent_too_long(link, &question)) {
            // Nobody is there any more, though Windows has not noticed: the reader may wait forever
            link->open = 0;
            break;
        }
        if (now_ms() - last_ping >= PING_INTERVAL_MS) {
            DWORD ping_error = link->is_cut_off ? NO_ERROR : WinHttpWebSocketSend(link->http_socket,
                WINHTTP_WEB_SOCKET_UTF8_MESSAGE_BUFFER_TYPE, (PVOID) PING_TEXT, sizeof(PING_TEXT) - 1);
            if (ping_error != NO_ERROR) {
                note_end(link, "sending failed", ping_error);
                link->open = 0;
                break;
            }
            last_ping = now_ms();
            note_asked(link, &question, !link->is_cut_off);
        }
        lock_enter(&link->lock);
        message *m = pop(&link->outbox);
        lock_leave(&link->lock);
        if (!m) {
            if (WaitForSingleObject(link->wake, 20) == WAIT_FAILED) {
                Sleep(20);
            }
            continue;
        }
        note_sending(&question, m->size);
        DWORD error = link->is_cut_off ? NO_ERROR : WinHttpWebSocketSend(link->http_socket,
            m->is_text ? WINHTTP_WEB_SOCKET_UTF8_MESSAGE_BUFFER_TYPE : WINHTTP_WEB_SOCKET_BINARY_MESSAGE_BUFFER_TYPE,
            m->size ? m->data : 0, (DWORD) m->size);
        free(m);
        if (error != NO_ERROR) {
            note_end(link, "sending failed", error);
            link->open = 0;
        }
    }
    THREAD_END;
}

static int winhttp_open(multiplayer_wslink *link, const link_address *address, int timeout_ms, int *status)
{
    wchar_t *host = widen(address->host);
    wchar_t *path = widen(address->path);
    int opened = 0;
    if (host && path) {
        link->http_session = WinHttpOpen(L"Caesar3-Coop", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY,
            WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
        if (!link->http_session) {
            link->http_session = WinHttpOpen(L"Caesar3-Coop", WINHTTP_ACCESS_TYPE_DEFAULT_PROXY,
                WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
        }
    }
    if (link->http_session) {
        WinHttpSetTimeouts(link->http_session, timeout_ms, timeout_ms, 30000, timeout_ms);
        link->http_connection = WinHttpConnect(link->http_session, host, (INTERNET_PORT) address->port, 0);
    }
    HINTERNET request = 0;
    if (link->http_connection) {
        request = WinHttpOpenRequest(link->http_connection, L"GET", path, NULL, WINHTTP_NO_REFERER,
            WINHTTP_DEFAULT_ACCEPT_TYPES, address->encrypted ? WINHTTP_FLAG_SECURE : 0);
    }
    if (request &&
        WinHttpSetOption(request, WINHTTP_OPTION_UPGRADE_TO_WEB_SOCKET, NULL, 0) &&
        WinHttpSendRequest(request, WINHTTP_NO_ADDITIONAL_HEADERS, 0, WINHTTP_NO_REQUEST_DATA, 0, 0, 0) &&
        WinHttpReceiveResponse(request, NULL)) {
        DWORD code = 0;
        DWORD size = sizeof(code);
        if (WinHttpQueryHeaders(request, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
            WINHTTP_HEADER_NAME_BY_INDEX, &code, &size, WINHTTP_NO_HEADER_INDEX)) {
            if (status) {
                *status = (int) code;
            }
            if (code == 101) {
                link->http_socket = WinHttpWebSocketCompleteUpgrade(request, 0);
            }
        }
    }
    if (request) {
        WinHttpCloseHandle(request);
    }
    if (link->http_socket) {
        // The server answers our question every few seconds: a read that waits a minute waits for nobody.
        // (That it ends then is the second net: the writer judges the silence before.)
        DWORD read_timeout = 60000;
        WinHttpSetOption(link->http_socket, WINHTTP_OPTION_RECEIVE_TIMEOUT, &read_timeout, sizeof(read_timeout));
        link->wake = CreateEvent(NULL, FALSE, FALSE, NULL);
        link->last_heard_ms = now_ms();
        link->open = 1;
        link->reader_started = thread_start(&link->reader, winhttp_reader, link);
        link->writer_started = thread_start(&link->writer, winhttp_writer, link);
        opened = link->reader_started && link->writer_started && link->wake;
        if (!opened) {
            link->open = 0;
        }
    }
    free(host);
    free(path);
    return opened;
}

static void winhttp_close(multiplayer_wslink *link)
{
    if (link->wake) {
        SetEvent(link->wake);
    }
    if (link->writer_started) {
        thread_join(link->writer);
    }
    if (link->http_socket) {
        // Says goodbye and makes a read that is still waiting return
        WinHttpWebSocketShutdown(link->http_socket, WINHTTP_WEB_SOCKET_SUCCESS_CLOSE_STATUS, NULL, 0);
        WinHttpCloseHandle(link->http_socket);
    }
    if (link->reader_started) {
        thread_join(link->reader);
    }
    if (link->http_connection) {
        WinHttpCloseHandle(link->http_connection);
    }
    if (link->http_session) {
        WinHttpCloseHandle(link->http_session);
    }
    if (link->wake) {
        CloseHandle(link->wake);
    }
}
#endif

// --- for the game ---

static void destroy(multiplayer_wslink *link)
{
    link->stop = 1;
#ifdef _WIN32
    if (link->uses_winhttp) {
        winhttp_close(link);
    } else {
        own_close(link);
    }
#else
    own_close(link);
#endif
    clear(&link->outbox);
    clear(&link->inbox);
    free(link->handed_out);
    free(link->raw.data);
    free(link->partial.data);
    lock_free(&link->lock);
    free(link);
}

multiplayer_wslink *multiplayer_wslink_open(const char *url, int timeout_ms, int *status)
{
    if (status) {
        *status = 0;
    }
    link_address address;
    if (!url || !parse_address(url, &address)) {
        return 0;
    }
    multiplayer_wslink *link = calloc(1, sizeof(multiplayer_wslink));
    if (!link) {
        return 0;
    }
    lock_init(&link->lock);
    link->socket = INVALID_HANDLE;
    int opened;
#ifdef _WIN32
    link->uses_winhttp = !use_own_code;
    if (link->uses_winhttp) {
        opened = winhttp_open(link, &address, timeout_ms, status);
    } else {
        opened = own_open(link, &address, timeout_ms, status);
    }
#else
    opened = own_open(link, &address, timeout_ms, status);
#endif
    if (!opened) {
        destroy(link);
        return 0;
    }
    return link;
}

int multiplayer_wslink_send(multiplayer_wslink *link, int is_text, const void *data, size_t size)
{
    if (!link || !link->open || link->stop || size > MAX_MESSAGE_SIZE) {
        return 0;
    }
    message *m = create_message(is_text, data, size);
    if (!m) {
        return 0;
    }
    lock_enter(&link->lock);
    push(&link->outbox, m);
    lock_leave(&link->lock);
#ifdef _WIN32
    if (link->wake) {
        SetEvent(link->wake);
    }
#endif
    return 1;
}

int multiplayer_wslink_receive(multiplayer_wslink *link, int *is_text, const uint8_t **data, size_t *size)
{
    if (!link) {
        return 0;
    }
    lock_enter(&link->lock);
    message *m = pop(&link->inbox);
    lock_leave(&link->lock);
    if (!m) {
        return 0;
    }
    free(link->handed_out);
    link->handed_out = m;
    if (is_text) {
        *is_text = m->is_text;
    }
    *data = m->data;
    *size = m->size;
    return 1;
}

int multiplayer_wslink_is_open(const multiplayer_wslink *link)
{
    return link && link->open;
}

const char *multiplayer_wslink_end_reason(const multiplayer_wslink *link)
{
    return link && link->end_reason[0] ? link->end_reason : "it ended";
}

size_t multiplayer_wslink_pending_send_size(multiplayer_wslink *link)
{
    if (!link) {
        return 0;
    }
    lock_enter(&link->lock);
    size_t bytes = link->outbox.bytes;
    lock_leave(&link->lock);
    return bytes;
}

void multiplayer_wslink_break(multiplayer_wslink *link)
{
    if (!link) {
        return;
    }
    link->stop = 1;
#ifdef _WIN32
    if (link->uses_winhttp && link->http_socket) {
        WinHttpWebSocketShutdown(link->http_socket, WINHTTP_WEB_SOCKET_SUCCESS_CLOSE_STATUS, NULL, 0);
    }
#endif
    link->open = 0;
}

void multiplayer_wslink_cut_off(multiplayer_wslink *link)
{
    if (link) {
        link->is_cut_off = 1;
    }
}

THREAD_FUNCTION(destroy_thread)
{
    destroy(argument);
    THREAD_END;
}

void multiplayer_wslink_close(multiplayer_wslink *link)
{
    if (!link) {
        return;
    }
    if (!link->open) {
        // A dead connection can take its time to let go: a send that hangs runs into its time limit
        // first. That happens beside the game, which goes on.
        link->stop = 1;
        thread_type thread;
        if (thread_start(&thread, destroy_thread, link)) {
            thread_forget(thread);
            return;
        }
    }
    // What is queued gets a short while to leave
    for (int waited = 0; waited < 1000 && link->open && multiplayer_wslink_pending_send_size(link) > 0; waited += 10) {
        sleep_ms(10);
    }
    destroy(link);
}

struct multiplayer_wslink_task {
    thread_type thread;
    void (*work)(void *argument);
    void *argument;
    volatile int done;
};

THREAD_FUNCTION(task_thread)
{
    multiplayer_wslink_task *task = argument;
    task->work(task->argument);
    task->done = 1;
    THREAD_END;
}

multiplayer_wslink_task *multiplayer_wslink_task_start(void (*work)(void *argument), void *argument)
{
    multiplayer_wslink_task *task = calloc(1, sizeof(multiplayer_wslink_task));
    if (!task) {
        return 0;
    }
    task->work = work;
    task->argument = argument;
    if (!thread_start(&task->thread, task_thread, task)) {
        free(task);
        return 0;
    }
    return task;
}

int multiplayer_wslink_task_is_done(const multiplayer_wslink_task *task)
{
    return !task || task->done;
}

void multiplayer_wslink_task_end(multiplayer_wslink_task *task)
{
    if (task) {
        thread_join(task->thread);
        free(task);
    }
}
