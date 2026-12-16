#ifndef MULTIPLAYER_WSLINK_H
#define MULTIPLAYER_WSLINK_H

#include <stddef.h>
#include <stdint.h>

/**
 * @file
 * A websocket connection from the game to a server on the internet, used to reach the relay for room
 * codes (see relay.h). Both ws:// and wss:// (encrypted) addresses work.
 *
 * The connection does its sending and receiving on threads of its own: the game queues messages and
 * picks up the ones that arrived without ever waiting for the network, except while the connection is
 * being opened.
 *
 * On Windows the system's own websocket support (WinHTTP) does the work. Elsewhere the game speaks the
 * websocket protocol itself over a socket, encrypted on macOS with the system's TLS. That own code also
 * builds on Windows, without encryption, so that it can be tested there.
 */

typedef struct multiplayer_wslink multiplayer_wslink;

/**
 * Opens a connection. Waits until it is open or has failed.
 * @param url ws://host[:port]/path or wss://host[:port]/path
 * @param timeout_ms The longest to wait
 * @param status Receives the HTTP status with which the server refused the connection (404, 409 and so on),
 *        or 0 if the server could not be reached at all. May be 0.
 * @return The connection, or 0 if it could not be opened
 */
multiplayer_wslink *multiplayer_wslink_open(const char *url, int timeout_ms, int *status);

/**
 * Queues a message for sending. Never waits.
 * @return 1 if queued, 0 if the connection is closed or memory ran out
 */
int multiplayer_wslink_send(multiplayer_wslink *link, int is_text, const void *data, size_t size);

/**
 * Gets the next message that arrived, if any. The data stays valid until the next call for the same
 * connection. A text message is followed by a zero byte that is not counted in its size.
 * @return 1 if a message was returned, 0 if none is waiting
 */
int multiplayer_wslink_receive(multiplayer_wslink *link, int *is_text, const uint8_t **data, size_t *size);

/**
 * @return 1 while the connection is up. After it has gone, messages that arrived before can still be received.
 */
int multiplayer_wslink_is_open(const multiplayer_wslink *link);

/**
 * @return Why the connection ended, in a few words for the log
 */
const char *multiplayer_wslink_end_reason(const multiplayer_wslink *link);

/**
 * @return Bytes that are queued and not sent yet
 */
size_t multiplayer_wslink_pending_send_size(multiplayer_wslink *link);

/**
 * Closes the connection and frees it. Messages that are still queued get a short while to leave.
 */
void multiplayer_wslink_close(multiplayer_wslink *link);

/**
 * For the tests: ends the connection as if the network had dropped it. It stays there to be closed.
 */
void multiplayer_wslink_break(multiplayer_wslink *link);

/**
 * For the tests: from now on nothing gets through in either direction, and neither end is told, as when
 * a connection dies somewhere on the way. The game has to find out by itself.
 */
void multiplayer_wslink_cut_off(multiplayer_wslink *link);

/**
 * Work that would hold the game up, such as opening a connection over a line that does not answer,
 * done on a thread of its own.
 */
typedef struct multiplayer_wslink_task multiplayer_wslink_task;

/**
 * Starts the work
 * @return The task, or 0 if it could not be started
 */
multiplayer_wslink_task *multiplayer_wslink_task_start(void (*work)(void *argument), void *argument);

/**
 * @return 1 once the work is done
 */
int multiplayer_wslink_task_is_done(const multiplayer_wslink_task *task);

/**
 * Ends the task: waits for the work if it is still going on
 */
void multiplayer_wslink_task_end(multiplayer_wslink_task *task);

/**
 * For the tests: makes Windows use the game's own websocket code as well, which cannot encrypt there
 */
void multiplayer_wslink_use_own_code(int use);

#endif // MULTIPLAYER_WSLINK_H
