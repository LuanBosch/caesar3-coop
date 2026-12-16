#ifndef MULTIPLAYER_SOCKET_H
#define MULTIPLAYER_SOCKET_H

#include <stddef.h>
#include <stdint.h>

/**
 * @file
 * Small TCP layer for multiplayer: non-blocking connections that exchange
 * length-prefixed messages. Works with Winsock and with BSD sockets.
 */

#define MULTIPLAYER_SOCKET_MAX_MESSAGE_SIZE (64 * 1024 * 1024)

typedef struct multiplayer_connection multiplayer_connection;
typedef struct multiplayer_listener multiplayer_listener;

/**
 * Starts the network subsystem. Safe to call more than once.
 * @return 1 on success, 0 on failure
 */
int multiplayer_socket_init(void);

/**
 * Starts listening for incoming connections
 * @param port TCP port
 * @return Listener or 0 on failure
 */
multiplayer_listener *multiplayer_socket_listen(int port);

/**
 * Accepts a waiting connection, if there is one
 * @return New connection or 0 if nobody is waiting
 */
multiplayer_connection *multiplayer_socket_accept(multiplayer_listener *listener);

void multiplayer_socket_close_listener(multiplayer_listener *listener);

/**
 * Connects to a host. Blocks until connected or until the timeout passes.
 * @param address Host name or IP address
 * @param port TCP port
 * @param timeout_ms Maximum time to wait
 * @return Connection or 0 on failure
 */
multiplayer_connection *multiplayer_socket_connect(const char *address, int port, int timeout_ms);

/**
 * Queues one message for sending
 * @param type Message type, chosen by the caller
 * @param payload Message contents, may be 0 if size is 0
 * @param size Size of the contents
 * @return 1 if queued, 0 if the connection is closed or out of memory
 */
int multiplayer_socket_send(multiplayer_connection *connection, uint8_t type, const void *payload, size_t size);

/**
 * Sends queued data and receives whatever has arrived. Call once per frame.
 * @return 1 if the connection is still open, 0 if it was closed or failed
 */
int multiplayer_socket_update(multiplayer_connection *connection);

/**
 * Gets the next complete message, if any. The payload pointer stays valid until the next call
 * to this function or to multiplayer_socket_update for the same connection.
 * @return 1 if a message was returned, 0 if none is available
 */
int multiplayer_socket_receive(multiplayer_connection *connection, uint8_t *type,
    const uint8_t **payload, size_t *size);

int multiplayer_socket_is_open(const multiplayer_connection *connection);

/**
 * Text form of the address of the other side, for display
 */
const char *multiplayer_socket_remote_address(const multiplayer_connection *connection);

/**
 * Number of bytes waiting to be sent
 */
size_t multiplayer_socket_pending_send_size(const multiplayer_connection *connection);

void multiplayer_socket_close(multiplayer_connection *connection);

/**
 * A way for bytes to travel that is not a TCP socket of the connection itself: through a relay, for example
 */
typedef struct {
    /** Takes bytes to send. Returns how many it took (0 if none right now), -1 if the connection is gone. */
    int (*send)(void *context, const uint8_t *data, int size);
    /** Gives bytes that arrived. Returns how many (0 if none right now), -1 if the connection is gone. */
    int (*receive)(void *context, uint8_t *data, int size);
    /** This side closes the connection. The context is not used after this call. */
    void (*close)(void *context);
} multiplayer_transport;

/**
 * Makes a connection whose bytes travel by the given transport. It exchanges the same messages as a
 * connection with a socket.
 * @param remote Text that names the other side, for display
 * @return Connection or 0 on failure; the transport is then closed
 */
multiplayer_connection *multiplayer_socket_from_transport(const multiplayer_transport *transport, void *context,
    const char *remote);

/**
 * Lists the IPv4 addresses of this computer, for the host to pass on to the other players.
 * Addresses that only work on this computer itself (127.x) or that mean "no network" (169.254.x)
 * are left out. Home network addresses (192.168.x, 10.x) come first, then 100.x addresses
 * (Tailscale and similar), then any others.
 * @param text Receives the addresses, separated by a comma and a space; empty if there are none
 * @param size Size of text
 * @return Number of addresses written
 */
int multiplayer_socket_local_addresses(char *text, size_t size);

#endif // MULTIPLAYER_SOCKET_H
