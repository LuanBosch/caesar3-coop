#ifndef MULTIPLAYER_SESSION_H
#define MULTIPLAYER_SESSION_H

#include "multiplayer/command.h"
#include "multiplayer/relay.h"

#include <stdint.h>

/**
 * @file
 * Co-op multiplayer session.
 *
 * One player hosts, up to three others join. Every computer runs the full simulation.
 * The host decides how far the simulation may run and in which order player commands
 * are applied; all computers then compute exactly the same city. Checksums of the city
 * are compared once per game day. If a computer ever differs from the host, everybody
 * reloads a snapshot of the host's city and play continues.
 */

#define MULTIPLAYER_DEFAULT_PORT 28280
#define MULTIPLAYER_MAX_PLAYERS 4
#define MULTIPLAYER_PLAYER_NAME_MAX 32

typedef enum {
    MULTIPLAYER_ROLE_NONE,
    MULTIPLAYER_ROLE_HOST,
    MULTIPLAYER_ROLE_CLIENT
} multiplayer_role;

typedef enum {
    MULTIPLAYER_STATUS_OFFLINE,
    MULTIPLAYER_STATUS_WAITING_FOR_HOST, /**< Joined, but the host's city has not arrived yet */
    MULTIPLAYER_STATUS_PLAYING,
    MULTIPLAYER_STATUS_CATCHING_UP       /**< Running the simulation fast to get level with the host */
} multiplayer_status;

/**
 * Options for automated tests. All zero for normal play.
 */
typedef struct {
    const char *log_file;        /**< Writes checksums and session events to this file */
    int exit_after_seconds;      /**< Closes the game after this many seconds in a session */
    int command_interval_frames; /**< Issues a harmless command every so many frames */
    int desync_after_seconds;    /**< Corrupts the local city once, to exercise the re-sync */
    int drop_after_seconds;      /**< Breaks this player's connection to the host once, to exercise rejoining */
    int talk;                    /**< Sends a chat line and a map marker now and then */
    int split_city_after_seconds; /**< Host: gives the east half of the city to player 1 after this many seconds */
    int split_city_bands;        /**< With split_city_after_seconds: bands of this many tiles, a player each */
    int drop_room_after_seconds; /**< Host: breaks its connection to the relay for room codes once */
    int cut_room_after_seconds;  /**< Host: its connection to the relay dies silently once, nobody is told */
    int rates_after_seconds;     /**< Sets the tax rate and wages of the own town: generous for players 0 and 2,
                                      harsh for players 1 and 3 */
    const char *dump_dir;        /**< Writes the whole city state to sub folders of this folder, see below */
    int dump_from_tick;          /**< First checksum tick to write the city state at */
    int dump_count;              /**< Number of checksum ticks to write the city state at */
    int game_speed;              /**< Host: runs the game at this speed, in percent */
    int close_windows_after_ms;  /**< Returns to the city this long after a message or other window opened */
    int verify_commands;         /**< Writes a checksum of the whole city to the log after every command */
    int mouse_builds;            /**< The test players build with mouse moves and clicks, through the real input code */
    int ui_clicks;               /**< The test players open advisors and building windows and click around in them */
    int shots;                   /**< Opens the co-op screens one after the other and saves a picture of each */
    const char *load_file;       /**< Saved game for load_after_seconds */
    int load_after_seconds;      /**< The host opens load_file this long after starting, as if from the menu */
    int win_at_tick;             /**< Every player: the mission is won at this tick */
    int lose_at_tick;            /**< Every player: the mission is lost at this tick */
    int after_mission_end;       /**< Host: 1 accepts the end of the mission and opens next_file, 2 governs on,
                                      3 accepts it and goes through the game's own screens to the next mission */
    const char *next_file;       /**< Saved game that stands in for the next mission */
    int map_shot;                /**< Host: saves a picture of the mini map once the city is open, 2: and of the
                                      whole map; 3: pictures of the houses that have no fountain water;
                                      4: the end of test lines draw the land around every reservoir */
    int build_barracks;          /**< Every player with this orders a barracks this many times, one player after
                                      the other, on free land beside the city's roads: the map takes one for
                                      every player */
    int build_fort;              /**< Host: orders a fort for javelin throwers (they need no weapons) once the
                                      city has run a while, so that the barracks have soldiers to train */
    int clear_x;                 /**< Host: orders the land at this place cleared once the city runs, as a player */
    int clear_y;                 /**< would who takes a piece of an aqueduct away (0, 0: nothing) */
} multiplayer_session_test_options;

void multiplayer_session_set_test_options(const multiplayer_session_test_options *options);

/**
 * For automated tests: opens a city as the host would from the menu.
 * @param file A saved game, or "mission:12" for a mission of the original campaign by its number in the list
 * @return 1 if the city is open
 */
int multiplayer_session_test_open(const char *file);

/**
 * Starts hosting. Other players can join as soon as a city is open.
 * @return 1 on success, 0 if the port could not be opened
 */
int multiplayer_session_host(int port, const char *player_name);

/**
 * Starts hosting, and if asked also opens a room on the relay, so that players can join over the internet
 * with a room code instead of an address. Hosting works without the room if the relay cannot be reached.
 * @param with_room_code 1 to ask the relay for a room code
 * @param test_room_code For the tests: the code to ask for, 0 otherwise
 * @return 1 on success, 0 if the port could not be opened
 */
int multiplayer_session_host_game(int port, const char *player_name, int with_room_code, const char *test_room_code);

/**
 * @return The room code players can join this host with, empty if there is none
 */
const char *multiplayer_session_room_code(void);

/**
 * @return 1 if the host has a room but has lost the connection to the relay for now
 */
int multiplayer_session_room_is_waiting(void);

/**
 * @return Why the last attempt to join with a room code failed
 */
multiplayer_relay_error multiplayer_session_join_error(void);

/**
 * Joins a hosted game. The host's city is loaded as soon as it arrives.
 * @param address The address of the host, or "room:" followed by a room code to go through the relay
 * @return 1 if the connection was made, 0 otherwise
 */
int multiplayer_session_join(const char *address, int port, const char *player_name);

/**
 * Leaves the session. The city stays open and can be played on alone.
 */
void multiplayer_session_stop(void);

int multiplayer_session_is_active(void);

/**
 * Whether a tick of the simulation is being run right now, as opposed to a screen or a player's order
 */
int multiplayer_session_is_running_tick(void);

multiplayer_role multiplayer_session_role(void);

multiplayer_status multiplayer_session_status(void);

/**
 * Id of the local player: 0 for the host and outside multiplayer
 */
int multiplayer_session_local_player(void);

/**
 * Number of players in the session, including the local player
 */
int multiplayer_session_num_players(void);

/**
 * Runs the session for one frame: network traffic, and as many simulation ticks as are due.
 * Replaces the single-player tick loop while a session is active.
 */
void multiplayer_session_update(void);

/**
 * Hands a command of the local player to the session. Use multiplayer_command_issue instead.
 */
void multiplayer_session_submit_command(const multiplayer_command *command);

/**
 * To be called when the local player returns to the main menu
 */
void multiplayer_session_on_main_menu(void);

/**
 * To be called by the simulation when the mission has ended: it was won, or it was lost and the player
 * has been told. From that tick on no computer runs the city until the host has decided what comes next:
 * govern on, the next mission, or the same mission again.
 * @param won 1 if the mission was won, 0 if it was lost
 * @return 1 if this computer shows the end of mission screens (outside multiplayer, and the host),
 *         0 if it waits for the host (the players who joined)
 */
int multiplayer_session_on_mission_end(int won);

/**
 * To be called when the local player has chosen to govern on after a victory.
 * The choice is the host's: everybody continues from the host's city.
 */
void multiplayer_session_on_continue_governing(void);

/**
 * To be called when the local player has changed game options. If this is the host, everybody gets
 * the host's city again and with it the options that count for the whole group.
 */
void multiplayer_session_on_options_changed(void);

/**
 * Tells the player that hosting or joining did not work, in a message that has to be clicked away
 * @param was_joining 1 if the player tried to join a game, 0 if the player tried to host one
 */
void multiplayer_session_report_start_failure(int was_joining);

/**
 * The host started a campaign mission from its briefing: the first tick of the co-op game
 * writes the saved game of the start of the mission, as a game for one does.
 */
void multiplayer_session_on_mission_start(void);

/**
 * Shows a message about the co-op game that is waiting to be shown, once the player is on
 * the main menu or in the city. Called every frame, also when no session is active.
 */
void multiplayer_session_show_pending_notice(void);

/**
 * Shows a line at the top of the city screen to the player at this computer. The game wipes such
 * lines in most windows, so the line waits until the city or the window of a building is showing.
 */
void multiplayer_session_show_city_notice(const char *text);

/**
 * Says something to the other players: a chat line that every player sees in the co-op log
 * @param text The line, plain letters, digits and punctuation
 */
void multiplayer_session_say(const uint8_t *text);

/**
 * Points every player at a place on the map: the tile lights up for a while and the log says who points
 */
void multiplayer_session_mark_place(int grid_offset);

/**
 * @return 1 while this computer lost the connection to the host and is trying to get back into the game
 */
int multiplayer_session_is_rejoining(void);

/**
 * Gives up trying to get back into the game, and leaves it
 */
void multiplayer_session_stop_rejoining(void);

#endif // MULTIPLAYER_SESSION_H
