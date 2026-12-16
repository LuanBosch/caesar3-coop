#ifndef MULTIPLAYER_COMMAND_H
#define MULTIPLAYER_COMMAND_H

#include "building/construction.h"

#include <stdint.h>

/**
 * @file
 * Player actions that change the city.
 *
 * In multiplayer the user interface must never change the simulation directly.
 * Instead it issues a command. The host gives every command a place in the shared
 * timeline and all computers execute it at exactly the same simulation tick.
 * Outside multiplayer a command is simply executed on the spot.
 */

#define MULTIPLAYER_COMMAND_MAX_PARAMS 16

typedef enum {
    MULTIPLAYER_COMMAND_NONE = 0,
    MULTIPLAYER_COMMAND_ADD_MONEY = 1, /**< params: amount. Used by the money cheat and by tests */
    MULTIPLAYER_COMMAND_BUILD = 2, /**< params: a build order, see multiplayer_command_issue_build */
    MULTIPLAYER_COMMAND_ROTATE_MAP = 3, /**< params: direction, see game_orientation_execute_rotation */
    MULTIPLAYER_COMMAND_NUDGE_ANIMAL = 4, /**< params: see multiplayer_command_issue_animal_nudge */
    MULTIPLAYER_COMMAND_CALL = 5, /**< params: number of the action, then its values, see multiplayer/call.h */
    MULTIPLAYER_COMMAND_TEST_SPLIT_CITY = 6, /**< params: player. Tests only: the east half of the city becomes that player's town */
    MULTIPLAYER_COMMAND_TYPE_MAX
} multiplayer_command_type;

typedef struct {
    int type;
    int player; /**< Player that issued the command: 0 is the host */
    int num_params;
    int32_t params[MULTIPLAYER_COMMAND_MAX_PARAMS];
} multiplayer_command;

/**
 * Issues a command on behalf of the local player.
 * @param type Command type
 * @param num_params Number of parameters
 * @param params Parameters, may be 0 when num_params is 0
 */
void multiplayer_command_issue(multiplayer_command_type type, int num_params, const int32_t *params);

/**
 * Issues a build order (construction, clear land, repair land) on behalf of the local player
 */
void multiplayer_command_issue_build(const building_construction_order *order);

/**
 * Asks for a resting sheep or zebra to step aside, because the local player holds a building over it.
 * The same animal is asked at most once a second.
 * @param building_grid_offset Grid offset of the building that is being placed
 * @param animal_grid_offset Grid offset of the tile the animal stands on
 * @param building_size Size of the building in tiles
 */
void multiplayer_command_issue_animal_nudge(int building_grid_offset, int animal_grid_offset, int building_size);

/**
 * Whether the host passes on a command that another player sent. A command that fails this cannot come
 * from the game itself: it is damaged, or made by a changed copy of the game.
 * Decided from the contents of the command alone, never from the city, so the answer is the same
 * whatever the state of the host's own simulation.
 * @param command Command as received
 * @param allow_test_commands 1 while the automated tests are running: they send money orders
 * @return 1 if the command may be given its place in the timeline
 */
int multiplayer_command_is_acceptable_from_player(const multiplayer_command *command, int allow_test_commands);

/**
 * Counts of build orders since the program started, for tests
 * @param executed Receives the number of build orders that were executed here, from all players
 * @param completed Receives how many of those could be carried out
 */
void multiplayer_command_get_build_counts(int *executed, int *completed);

/**
 * Applies a command to the simulation. Only the session code and
 * multiplayer_command_issue (outside multiplayer) may call this.
 */
void multiplayer_command_execute(const multiplayer_command *command);

/**
 * Player whose command is being executed right now, or -1 when no command is being executed
 */
int multiplayer_command_current_player(void);

#endif // MULTIPLAYER_COMMAND_H
