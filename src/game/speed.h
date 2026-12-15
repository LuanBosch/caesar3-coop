#ifndef GAME_SPEED_H
#define GAME_SPEED_H

#define TOTAL_GAME_SPEEDS 13  
int game_speed_get_index(int speed);
int game_speed_get_speed(int index);
int game_speed_get_elapsed_ticks(void);

/**
 * Time one simulation tick takes at the current game speed, in milliseconds.
 * Returns 0 for the unlimited speeds below 10%, which callers must handle.
 */
int game_speed_get_millis_per_tick(void);

#endif // GAME_SPEED_H
