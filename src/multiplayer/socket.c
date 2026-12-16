#include "socket.h"

#include "core/log.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
typedef SOCKET socket_handle;
#define INVALID_HANDLE INVALID_SOCKET
#define close_handle closesocket
#define last_error() WSAGetLastError()
#define ERROR_WOULD_BLOCK WSAEWOULDBLOCK
#define ERROR_IN_PROGRESS WSAEWOULDBLOCK
#define ERROR_INTERRUPTED WSAEINTR
typedef int socket_size;
#else
#include <errno.h>
#include <fcntl.h>
#include <netdb.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <arpa/inet.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <sys/types.h>
#include <unistd.h>
#if (defined(__linux__) && !defined(__ANDROID__)) || defined(__APPLE__) || defined(__FreeBSD__) || \
    defined(__OpenBSD__) || defined(__NetBSD__)
#define HAS_GETIFADDRS
#include <ifaddrs.h>
#include <net/if.h>
#endif
typedef int socket_handle;
#define INVALID_HANDLE (-1)
#define close_handle close
#define last_error() errno
#define ERROR_WOULD_BLOCK EWOULDBLOCK
#define ERROR_IN_PROGRESS EINPROGRESS
#define ERROR_INTERRUPTED EINTR
typedef size_t socket_size;
#endif

// Sending to a player whose connection is gone has to fail with an error code. Outside Windows the
// default is a signal that ends the whole program.
#ifndef _WIN32
#include <signal.h>
#endif

#if !defined(_WIN32) && defined(MSG_NOSIGNAL)
#define SEND_FLAGS MSG_NOSIGNAL
#else
#define SEND_FLAGS 0
#endif

#define HEADER_SIZE 5
#define INITIAL_BUFFER_SIZE 16384
#define MAX_RECEIVE_PER_UPDATE (8 * 1024 * 1024)

struct multiplayer_listener {
    socket_handle handle;
};

struct multiplayer_connection {
    socket_handle handle;
    // Set when the bytes travel some other way than by a socket of this connection
    const multiplayer_transport *transport;
    void *transport_context;
    int open;
    char remote[80];
    struct {
        uint8_t *data;
        size_t size;     // bytes in the buffer
        size_t offset;   // bytes already sent / consumed
        size_t capacity;
    } out, in;
};

static int initialized;

int multiplayer_socket_init(void)
{
    if (initialized) {
        return 1;
    }
#if !defined(_WIN32) && defined(SIGPIPE)
    // Sending to a player who has just gone must give an error, not end the program
    signal(SIGPIPE, SIG_IGN);
#endif
#ifdef _WIN32
    WSADATA wsa_data;
    if (WSAStartup(MAKEWORD(2, 2), &wsa_data) != 0) {
        log_error("Multiplayer: unable to start Winsock", 0, 0);
        return 0;
    }
#endif
    initialized = 1;
    return 1;
}

static int set_non_blocking(socket_handle handle)
{
#ifdef _WIN32
    u_long mode = 1;
    return ioctlsocket(handle, FIONBIO, &mode) == 0;
#else
    int flags = fcntl(handle, F_GETFL, 0);
    return flags != -1 && fcntl(handle, F_SETFL, flags | O_NONBLOCK) != -1;
#endif
}

static void set_no_delay(socket_handle handle)
{
    int enabled = 1;
    setsockopt(handle, IPPROTO_TCP, TCP_NODELAY, (const char *) &enabled, sizeof(enabled));
}

static int would_block(int error)
{
#ifdef _WIN32
    return error == WSAEWOULDBLOCK;
#else
    return error == EWOULDBLOCK || error == EAGAIN;
#endif
}

static multiplayer_connection *create_connection(socket_handle handle, const char *remote)
{
    multiplayer_connection *connection = calloc(1, sizeof(multiplayer_connection));
    if (!connection) {
        close_handle(handle);
        return 0;
    }
    connection->handle = handle;
    connection->open = 1;
    snprintf(connection->remote, sizeof(connection->remote), "%s", remote);
    set_non_blocking(handle);
    set_no_delay(handle);
    return connection;
}

multiplayer_connection *multiplayer_socket_from_transport(const multiplayer_transport *transport, void *context,
    const char *remote)
{
    multiplayer_connection *connection = calloc(1, sizeof(multiplayer_connection));
    if (!connection) {
        transport->close(context);
        return 0;
    }
    connection->handle = INVALID_HANDLE;
    connection->transport = transport;
    connection->transport_context = context;
    connection->open = 1;
    snprintf(connection->remote, sizeof(connection->remote), "%s", remote);
    return connection;
}

multiplayer_listener *multiplayer_socket_listen(int port)
{
    if (!multiplayer_socket_init()) {
        return 0;
    }
    socket_handle handle = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (handle == INVALID_HANDLE) {
        log_error("Multiplayer: unable to create listening socket", 0, last_error());
        return 0;
    }
#ifndef _WIN32
    int reuse = 1;
    setsockopt(handle, SOL_SOCKET, SO_REUSEADDR, (const char *) &reuse, sizeof(reuse));
#endif
    struct sockaddr_in address;
    memset(&address, 0, sizeof(address));
    address.sin_family = AF_INET;
    address.sin_addr.s_addr = htonl(INADDR_ANY);
    address.sin_port = htons((unsigned short) port);
    if (bind(handle, (struct sockaddr *) &address, sizeof(address)) != 0 || listen(handle, 8) != 0) {
        log_error("Multiplayer: unable to listen on port", 0, port);
        close_handle(handle);
        return 0;
    }
    set_non_blocking(handle);
    multiplayer_listener *listener = calloc(1, sizeof(multiplayer_listener));
    if (!listener) {
        close_handle(handle);
        return 0;
    }
    listener->handle = handle;
    return listener;
}

multiplayer_connection *multiplayer_socket_accept(multiplayer_listener *listener)
{
    if (!listener) {
        return 0;
    }
    struct sockaddr_in address;
    socklen_t length = sizeof(address);
    socket_handle handle = accept(listener->handle, (struct sockaddr *) &address, &length);
    if (handle == INVALID_HANDLE) {
        return 0;
    }
    char remote[80];
    const unsigned char *ip = (const unsigned char *) &address.sin_addr;
    snprintf(remote, sizeof(remote), "%u.%u.%u.%u:%u", ip[0], ip[1], ip[2], ip[3], ntohs(address.sin_port));
    return create_connection(handle, remote);
}

void multiplayer_socket_close_listener(multiplayer_listener *listener)
{
    if (listener) {
        close_handle(listener->handle);
        free(listener);
    }
}

static int wait_for_connect(socket_handle handle, int timeout_ms)
{
    fd_set write_set;
    fd_set error_set;
    FD_ZERO(&write_set);
    FD_ZERO(&error_set);
    FD_SET(handle, &write_set);
    FD_SET(handle, &error_set);
    struct timeval timeout;
    timeout.tv_sec = timeout_ms / 1000;
    timeout.tv_usec = (timeout_ms % 1000) * 1000;
    if (select((int) handle + 1, 0, &write_set, &error_set, &timeout) <= 0) {
        return 0;
    }
    int error = 0;
    socklen_t length = sizeof(error);
    if (getsockopt(handle, SOL_SOCKET, SO_ERROR, (char *) &error, &length) != 0 || error != 0) {
        return 0;
    }
    return FD_ISSET(handle, &write_set) ? 1 : 0;
}

multiplayer_connection *multiplayer_socket_connect(const char *address, int port, int timeout_ms)
{
    if (!multiplayer_socket_init()) {
        return 0;
    }
    char port_text[16];
    snprintf(port_text, sizeof(port_text), "%d", port);
    struct addrinfo hints;
    memset(&hints, 0, sizeof(hints));
    hints.ai_family = AF_INET;
    hints.ai_socktype = SOCK_STREAM;
    hints.ai_protocol = IPPROTO_TCP;
    struct addrinfo *results = 0;
    if (getaddrinfo(address, port_text, &hints, &results) != 0 || !results) {
        log_error("Multiplayer: unable to find host", address, 0);
        return 0;
    }
    multiplayer_connection *connection = 0;
    for (struct addrinfo *info = results; info && !connection; info = info->ai_next) {
        socket_handle handle = socket(info->ai_family, info->ai_socktype, info->ai_protocol);
        if (handle == INVALID_HANDLE) {
            continue;
        }
        set_non_blocking(handle);
        int result = connect(handle, info->ai_addr, (int) info->ai_addrlen);
        if (result != 0) {
            int error = last_error();
            if ((error != ERROR_IN_PROGRESS && !would_block(error)) || !wait_for_connect(handle, timeout_ms)) {
                close_handle(handle);
                continue;
            }
        }
        char remote[80];
        snprintf(remote, sizeof(remote), "%.60s:%d", address, port);
        connection = create_connection(handle, remote);
    }
    freeaddrinfo(results);
    if (!connection) {
        log_error("Multiplayer: unable to connect to", address, port);
    }
    return connection;
}

static int reserve(uint8_t **data, size_t *capacity, size_t needed)
{
    if (needed <= *capacity) {
        return 1;
    }
    size_t new_capacity = *capacity ? *capacity : INITIAL_BUFFER_SIZE;
    while (new_capacity < needed) {
        new_capacity *= 2;
    }
    uint8_t *new_data = realloc(*data, new_capacity);
    if (!new_data) {
        return 0;
    }
    *data = new_data;
    *capacity = new_capacity;
    return 1;
}

static void mark_closed(multiplayer_connection *connection)
{
    if (connection->open) {
        connection->open = 0;
        if (connection->transport) {
            connection->transport->close(connection->transport_context);
            connection->transport_context = 0;
        } else {
            close_handle(connection->handle);
            connection->handle = INVALID_HANDLE;
        }
    }
}

int multiplayer_socket_send(multiplayer_connection *connection, uint8_t type, const void *payload, size_t size)
{
    if (!connection || !connection->open || size > MULTIPLAYER_SOCKET_MAX_MESSAGE_SIZE) {
        return 0;
    }
    if (!reserve(&connection->out.data, &connection->out.capacity, connection->out.size + HEADER_SIZE + size)) {
        return 0;
    }
    uint8_t *target = connection->out.data + connection->out.size;
    target[0] = (uint8_t) (size & 0xff);
    target[1] = (uint8_t) ((size >> 8) & 0xff);
    target[2] = (uint8_t) ((size >> 16) & 0xff);
    target[3] = (uint8_t) ((size >> 24) & 0xff);
    target[4] = type;
    if (size) {
        memcpy(target + HEADER_SIZE, payload, size);
    }
    connection->out.size += HEADER_SIZE + size;
    return 1;
}

static void flush_outgoing(multiplayer_connection *connection)
{
    while (connection->open && connection->out.offset < connection->out.size) {
        size_t remaining = connection->out.size - connection->out.offset;
        int chunk = remaining > 1024 * 1024 ? 1024 * 1024 : (int) remaining;
        if (connection->transport) {
            int taken = connection->transport->send(connection->transport_context,
                connection->out.data + connection->out.offset, chunk);
            if (taken > 0) {
                connection->out.offset += (size_t) taken;
                continue;
            }
            if (taken < 0) {
                mark_closed(connection);
            }
            break;
        }
        int sent = (int) send(connection->handle, (const char *) connection->out.data + connection->out.offset,
            (socket_size) chunk, SEND_FLAGS);
        if (sent > 0) {
            connection->out.offset += (size_t) sent;
        } else {
            int error = last_error();
            if (sent < 0 && (would_block(error) || error == ERROR_INTERRUPTED)) {
                break;
            }
            mark_closed(connection);
        }
    }
    if (connection->out.offset == connection->out.size) {
        connection->out.offset = 0;
        connection->out.size = 0;
    }
}

static void read_incoming(multiplayer_connection *connection)
{
    // Drop what was already handed out
    if (connection->in.offset > 0) {
        size_t remaining = connection->in.size - connection->in.offset;
        if (remaining) {
            memmove(connection->in.data, connection->in.data + connection->in.offset, remaining);
        }
        connection->in.size = remaining;
        connection->in.offset = 0;
    }
    size_t received_total = 0;
    while (connection->open && received_total < MAX_RECEIVE_PER_UPDATE) {
        if (!reserve(&connection->in.data, &connection->in.capacity, connection->in.size + INITIAL_BUFFER_SIZE)) {
            mark_closed(connection);
            break;
        }
        size_t space = connection->in.capacity - connection->in.size;
        if (connection->transport) {
            int arrived = connection->transport->receive(connection->transport_context,
                connection->in.data + connection->in.size, (int) (space > 1024 * 1024 ? 1024 * 1024 : space));
            if (arrived > 0) {
                connection->in.size += (size_t) arrived;
                received_total += (size_t) arrived;
                continue;
            }
            if (arrived < 0) {
                mark_closed(connection);
            }
            break;
        }
        int received = (int) recv(connection->handle, (char *) connection->in.data + connection->in.size,
            (socket_size) (space > 1024 * 1024 ? 1024 * 1024 : space), 0);
        if (received > 0) {
            connection->in.size += (size_t) received;
            received_total += (size_t) received;
        } else if (received == 0) {
            mark_closed(connection); // the other side closed the connection
        } else {
            int error = last_error();
            if (!would_block(error) && error != ERROR_INTERRUPTED) {
                mark_closed(connection);
            }
            break;
        }
    }
}

int multiplayer_socket_update(multiplayer_connection *connection)
{
    if (!connection) {
        return 0;
    }
    if (connection->open) {
        flush_outgoing(connection);
    }
    if (connection->open) {
        read_incoming(connection);
    }
    return connection->open;
}

int multiplayer_socket_receive(multiplayer_connection *connection, uint8_t *type,
    const uint8_t **payload, size_t *size)
{
    if (!connection) {
        return 0;
    }
    size_t available = connection->in.size - connection->in.offset;
    if (available < HEADER_SIZE) {
        return 0;
    }
    const uint8_t *header = connection->in.data + connection->in.offset;
    size_t message_size = (size_t) header[0] | ((size_t) header[1] << 8) |
        ((size_t) header[2] << 16) | ((size_t) header[3] << 24);
    if (message_size > MULTIPLAYER_SOCKET_MAX_MESSAGE_SIZE) {
        log_error("Multiplayer: received a message that is too large, closing connection", 0, (int) message_size);
        mark_closed(connection);
        connection->in.size = 0;
        connection->in.offset = 0;
        return 0;
    }
    if (available < HEADER_SIZE + message_size) {
        return 0;
    }
    *type = header[4];
    *payload = header + HEADER_SIZE;
    *size = message_size;
    connection->in.offset += HEADER_SIZE + message_size;
    return 1;
}

int multiplayer_socket_is_open(const multiplayer_connection *connection)
{
    return connection && connection->open;
}

const char *multiplayer_socket_remote_address(const multiplayer_connection *connection)
{
    return connection ? connection->remote : "";
}

size_t multiplayer_socket_pending_send_size(const multiplayer_connection *connection)
{
    return connection ? connection->out.size - connection->out.offset : 0;
}

void multiplayer_socket_close(multiplayer_connection *connection)
{
    if (!connection) {
        return;
    }
    if (connection->open) {
        // Give queued data one last chance to leave
        flush_outgoing(connection);
    }
    mark_closed(connection);
    free(connection->out.data);
    free(connection->in.data);
    free(connection);
}

// --- addresses of this computer ---

#define MAX_LOCAL_ADDRESSES 16

typedef struct {
    unsigned char ip[MAX_LOCAL_ADDRESSES][4];
    int count;
} local_address_list;

#if defined(_WIN32) || defined(HAS_GETIFADDRS)
static void add_local_address(local_address_list *list, const struct sockaddr *address)
{
    if (!address || address->sa_family != AF_INET) {
        return;
    }
    const unsigned char *ip = (const unsigned char *) &((const struct sockaddr_in *) address)->sin_addr;
    if (ip[0] == 0 || ip[0] == 127 || (ip[0] == 169 && ip[1] == 254)) {
        return; // not set, this computer only, or no network
    }
    for (int i = 0; i < list->count; i++) {
        if (memcmp(list->ip[i], ip, 4) == 0) {
            return;
        }
    }
    if (list->count < MAX_LOCAL_ADDRESSES) {
        memcpy(list->ip[list->count++], ip, 4);
    }
}
#endif

// Lower comes first: the addresses the other players are most likely to need
static int local_address_rank(const unsigned char *ip)
{
    if (ip[0] == 192 && ip[1] == 168) {
        return 0;
    }
    if (ip[0] == 10) {
        return 1;
    }
    if (ip[0] == 100 && ip[1] >= 64 && ip[1] <= 127) {
        return 2; // the range Tailscale hands out
    }
    return 3;
}

int multiplayer_socket_local_addresses(char *text, size_t size)
{
    if (!text || !size) {
        return 0;
    }
    text[0] = 0;
    if (!multiplayer_socket_init()) {
        return 0;
    }
    local_address_list list;
    list.count = 0;
#if defined(_WIN32)
    char name[256];
    struct addrinfo hints;
    struct addrinfo *results = 0;
    memset(&hints, 0, sizeof(hints));
    hints.ai_family = AF_INET;
    hints.ai_socktype = SOCK_STREAM;
    if (gethostname(name, sizeof(name)) == 0 && getaddrinfo(name, 0, &hints, &results) == 0) {
        for (struct addrinfo *info = results; info; info = info->ai_next) {
            add_local_address(&list, info->ai_addr);
        }
        freeaddrinfo(results);
    }
#elif defined(HAS_GETIFADDRS)
    struct ifaddrs *interfaces = 0;
    if (getifaddrs(&interfaces) == 0) {
        for (struct ifaddrs *item = interfaces; item; item = item->ifa_next) {
            if (item->ifa_flags & IFF_UP) {
                add_local_address(&list, item->ifa_addr);
            }
        }
        freeifaddrs(interfaces);
    }
#endif
    int written = 0;
    size_t length = 0;
    for (int rank = 0; rank <= 3; rank++) {
        for (int i = 0; i < list.count; i++) {
            const unsigned char *ip = list.ip[i];
            if (local_address_rank(ip) != rank) {
                continue;
            }
            char entry[24];
            int entry_length = snprintf(entry, sizeof(entry), "%s%u.%u.%u.%u", written ? ", " : "",
                ip[0], ip[1], ip[2], ip[3]);
            if (entry_length <= 0 || length + (size_t) entry_length >= size) {
                continue; // no room for this one
            }
            memcpy(text + length, entry, (size_t) entry_length + 1);
            length += (size_t) entry_length;
            written++;
        }
    }
    return written;
}
