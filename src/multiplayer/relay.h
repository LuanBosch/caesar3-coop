#ifndef MULTIPLAYER_RELAY_H
#define MULTIPLAYER_RELAY_H

#include "multiplayer/socket.h"

/**
 * @file
 * Room codes: playing over the internet without knowing each other's address.
 *
 * A home router does not let other players connect to the computer that hosts a game. With a room code
 * the host and the joiners all connect outwards to a small relay on the internet (the folder "relay" of
 * the source). The relay gives the host a code of five letters and digits, the joiners type that code,
 * and the relay passes the bytes of the game between them. The session sees ordinary connections.
 */

#define MULTIPLAYER_ROOM_CODE_LENGTH 5

typedef enum {
    MULTIPLAYER_RELAY_OK = 0,
    MULTIPLAYER_RELAY_UNREACHABLE = 1,  /**< The relay did not answer: no internet, or the relay is down */
    MULTIPLAYER_RELAY_NO_SUCH_ROOM = 2, /**< Nobody hosts a game with this code */
    MULTIPLAYER_RELAY_HOST_AWAY = 3,    /**< The room is there, its host has lost the connection for now */
    MULTIPLAYER_RELAY_FULL = 4          /**< No more connections fit in the room */
} multiplayer_relay_error;

typedef struct multiplayer_relay_room multiplayer_relay_room;

/**
 * Sets where the relay is, for tests and for a relay that has moved
 * @param url ws://... or wss://... without a path, or 0 for the address built into the game
 */
void multiplayer_relay_set_url(const char *url);

/**
 * Takes the address of the relay that the newest release of the game announces (version.txt, see
 * update.h). That is how the relay can move without a new version of the game. An address set with
 * multiplayer_relay_set_url goes first.
 * @param url wss://... without a path; anything else is ignored
 */
void multiplayer_relay_set_announced_url(const char *url);

const char *multiplayer_relay_url(void);

/**
 * Checks whether a text is a room code, and gives its tidy form (capital letters)
 * @param text What a player typed
 * @param code Receives the code, at least MULTIPLAYER_ROOM_CODE_LENGTH + 1 bytes; may be 0
 * @return 1 if the text is a room code
 */
int multiplayer_relay_is_code(const char *text, char *code);

/**
 * Opens a room on the relay, as the host. Waits for the relay to answer.
 * @param timeout_ms The longest to wait
 * @param wanted_code For the tests, with a relay that allows it: the code the room is to get. Normally 0.
 * @param error Receives what went wrong; may be 0
 * @return The room, or 0 if it could not be opened
 */
multiplayer_relay_room *multiplayer_relay_open_room(int timeout_ms, const char *wanted_code,
    multiplayer_relay_error *error);

const char *multiplayer_relay_room_code(const multiplayer_relay_room *room);

/**
 * @return 1 while the host is connected to the relay
 */
int multiplayer_relay_room_is_open(multiplayer_relay_room *room);

/**
 * @return Why the host's connection to the relay ended, in a few words for the log
 */
const char *multiplayer_relay_room_end_reason(multiplayer_relay_room *room);

/**
 * Brings a host whose connection to the relay dropped back to its room, with the same code.
 * The connections of the players who were in the room are gone: they join again by themselves.
 * The try runs beside the game, which is not held up: call this in every frame while it returns 2.
 * @return 2 while the try is under way, 1 if the host is back, 0 if the relay could not be reached
 *         (try again later), -1 if the relay has given up the room (open a new one)
 */
int multiplayer_relay_resume_room(multiplayer_relay_room *room, int timeout_ms);

/**
 * Gets the connection of a player who came into the room, if there is one
 * @return New connection or 0 if nobody is waiting
 */
multiplayer_connection *multiplayer_relay_accept(multiplayer_relay_room *room);

/**
 * For the tests: breaks the host's connection to the relay, as a network that drops out would
 */
void multiplayer_relay_test_break_room(multiplayer_relay_room *room);

/**
 * For the tests: the host's connection to the relay dies silently: nothing gets through and nobody is told
 */
void multiplayer_relay_test_cut_room_off(multiplayer_relay_room *room);

/**
 * Closes the room. Connections of players in it that are still open must be closed first.
 */
void multiplayer_relay_close_room(multiplayer_relay_room *room);

/**
 * Joins the room with the given code. Waits for the relay to answer.
 * @param code The room code
 * @param timeout_ms The longest to wait
 * @param error Receives what went wrong; may be 0
 * @return Connection to the host, or 0
 */
multiplayer_connection *multiplayer_relay_join(const char *code, int timeout_ms, multiplayer_relay_error *error);

/**
 * Joins a room like multiplayer_relay_join, without holding the game up: the try runs beside the game.
 * Call it in every frame until it returns 1.
 * @param connection The connection once the try is over, or 0 if it failed
 * @param error Why it failed
 * @return 0 while the try is under way, 1 when it is over
 */
int multiplayer_relay_join_beside_game(const char *code, int timeout_ms, multiplayer_connection **connection,
    multiplayer_relay_error *error);

/**
 * Gives up a try of multiplayer_relay_join_beside_game that is under way
 */
void multiplayer_relay_forget_join_beside_game(void);

#endif // MULTIPLAYER_RELAY_H
