#ifndef MULTIPLAYER_CALL_H
#define MULTIPLAYER_CALL_H

#include <stdint.h>

/**
 * @file
 * Player actions that change the city, other than building.
 *
 * A screen of the game must never change the city itself: in a co-op game the change would exist
 * on one computer only. Instead the screen calls multiplayer_call() with the number of the action
 * and its values. Outside a co-op game the action is carried out on the spot. In a co-op game it is
 * sent to the host, given its place in the shared timeline and carried out on every computer at the
 * same tick, a few frames later. The city keeps running while windows are open, and every window is
 * redrawn after an action was carried out, so the screen that asked shows the result when it arrives.
 *
 * The code that carries an action out lives in one of the call_*.c files. It runs on every computer:
 * - it may only look at the city and at the values that came with the action, never at what this
 *   computer happens to show (window data, mouse, camera, local settings, the local player);
 * - it has to check everything again (does the building still exist, is it still of that type, is
 *   there still enough money), because the city has moved on since the player clicked and another
 *   player may have done the same thing in the same moment;
 * - what only the player who gave the order should notice (a sound, a warning, a window that
 *   opens) goes inside "if (multiplayer_call_is_mine())".
 * Values are absolute wherever a click can repeat: "tax rate becomes 9", not "one more".
 */

#define MULTIPLAYER_CALL_MAX_ARGS 15

// Every file that carries actions out has its own range of numbers
#define MULTIPLAYER_CALL_RANGE 100
#define MULTIPLAYER_CALL_CORE_FIRST 1        // call_core.c: this enum
#define MULTIPLAYER_CALL_ADVISORS_FIRST 100  // call_advisors.c: enum in call_advisors.h
#define MULTIPLAYER_CALL_BUILDINGS_FIRST 200 // call_buildings.c: enum in call_buildings.h
#define MULTIPLAYER_CALL_END 300

/**
 * Actions that several screens share. The values each one takes are listed behind it.
 */
typedef enum {
    MP_CALL_LEGION_MOVE_TO = 1,                 /**< formation id, x, y: march to that tile */
    MP_CALL_LEGION_RETURN_HOME = 2,             /**< formation id: go back to the fort */
    MP_CALL_LEGION_RETURN_TO_POSITION = 3,      /**< formation id: leave the fort for the last position */
    MP_CALL_ALL_LEGIONS_RETURN_HOME = 4,        /**< no values */
    MP_CALL_ALL_LEGIONS_RETURN_TO_POSITION = 5, /**< no values */
    MP_CALL_LEGION_SET_LAYOUT = 6,              /**< formation id, layout (FORMATION_...) */
    MP_CALL_LEGION_SET_EMPIRE_SERVICE = 7,      /**< formation id, 1 = available to Caesar, 0 = not */
    MP_CALL_DISPATCH_TO_DISTANT_BATTLE = 8,     /**< no values: sends the legions that are on empire service */
    MP_CALL_REQUEST_DISPATCH = 9,               /**< request id, 1 = keep stockpiling the goods afterwards */
    MP_CALL_RESOURCE_SET_STOCKPILED = 10,       /**< resource, 1 = stockpile, 0 = do not */
    MP_CALL_BUILDING_SET_MOTHBALLED = 11,       /**< building id, building type as the player saw it, 1 = mothball */
    MP_CALL_GIVE_MONEY = 12,                    /**< player who receives it, amount in denarii */
    MP_CALL_PLAYER_LEFT = 13,                   /**< player: sent by the host when a player has gone */
    MP_CALL_PASTE_BUILDING_SETTINGS_UNUSED = 14,
    MP_CALL_LEGION_LEND = 15,                   /**< formation id, player who may command it too, -1 to take it back */
    MP_CALL_CORE_MAX
} multiplayer_core_call;

/**
 * Carries out an action of the local player
 * @param call Number of the action
 * @param num_args Number of values that follow, at most MULTIPLAYER_CALL_MAX_ARGS
 * @param ... The values, all of type int
 */
void multiplayer_call(int call, int num_args, ...);

/**
 * The player whose action is being carried out: 0 is the host, 1 to 3 the players who joined.
 * Only has a meaning inside the code that carries an action out.
 */
int multiplayer_call_player(void);

/**
 * Whether the action that is being carried out was given at this computer.
 * Always 1 outside a co-op game.
 */
int multiplayer_call_is_mine(void);

/**
 * To be called by the code that carries an action out, when the money the action takes from or adds
 * to the treasury should be shared by all players. Without it, the player who gave the order pays.
 */
void multiplayer_call_share_money(void);

/**
 * Whether the action that was carried out last asked for its money to be shared. For command.c only.
 */
int multiplayer_call_money_is_shared(void);

/**
 * Carries out an action on this computer. For command.c only.
 * @param params Number of the action, followed by its values
 * @param num_params Number of entries in params
 */
void multiplayer_call_execute(const int32_t *params, int num_params);

/**
 * Whether these could be the number and values of an action, judged without looking at the city
 */
int multiplayer_call_is_well_formed(const int32_t *params, int num_params);

// The code that carries the actions out, one function per file.
// args always has MULTIPLAYER_CALL_MAX_ARGS entries: values that were not sent are 0.
void multiplayer_call_core_execute(int call, const int32_t *args, int num_args);
void multiplayer_call_advisors_execute(int call, const int32_t *args, int num_args);
void multiplayer_call_buildings_execute(int call, const int32_t *args, int num_args);

#endif // MULTIPLAYER_CALL_H
