#ifndef MULTIPLAYER_EXTRA_STATE_H
#define MULTIPLAYER_EXTRA_STATE_H

#include <stdint.h>

/**
 * @file
 * Things about a city that matter to the players but that a saved game does not hold,
 * such as games that are being held in the Colosseum.
 *
 * A player who joins a co-op game receives the city as a saved game, and so does everyone when the
 * cities are brought back in line. These values travel next to it so that nothing is lost on the way.
 */

#define MULTIPLAYER_EXTRA_STATE_VALUES 11

/**
 * Reads the values from the running game
 */
void multiplayer_extra_state_capture(int32_t *values);

/**
 * Puts the values back into the running game, after the city was loaded
 */
void multiplayer_extra_state_apply(const int32_t *values);

#endif // MULTIPLAYER_EXTRA_STATE_H
