#ifndef GAME_ORIENTATION_H
#define GAME_ORIENTATION_H

void game_orientation_rotate_left(void);

void game_orientation_rotate_right(void);

void game_orientation_rotate_north(void);

enum {
    GAME_ORIENTATION_ROTATE_LEFT = 0,
    GAME_ORIENTATION_ROTATE_RIGHT = 1,
    GAME_ORIENTATION_ROTATE_NORTH = 2
};

/**
 * Turns the map at once. In a co-op game only the command code may call this:
 * the rotate functions above send the rotation to all players instead.
 * @param direction One of the GAME_ORIENTATION_ROTATE_ values
 */
void game_orientation_execute_rotation(int direction);

#endif // GAME_ORIENTATION_H
