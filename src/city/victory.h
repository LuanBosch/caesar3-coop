#ifndef CITY_VICTORY_H
#define CITY_VICTORY_H

enum {
    VICTORY_STATE_LOST = -1,
    VICTORY_STATE_NONE = 0,
    VICTORY_STATE_WON = 1
};

void city_victory_reset(void);

void city_victory_force_win(void);

void city_victory_force_lose(void);

int city_victory_state(void);

void city_victory_check(void);

void city_victory_update_months_to_govern(void);

void city_victory_continue_governing(int months);

void city_victory_stop_governing(void);

/**
 * Co-op: the victory was noted on this computer but its dialog was left to the host.
 * For a player who is on their own again the next tick shows the dialog after all.
 */
void city_victory_show_dialog_again(void);

int city_victory_has_won(void);

/**
 * Puts back what this file keeps between ticks without saving it. Called when a city is loaded, so that
 * every computer in a co-op game continues from the same values.
 */
void city_victory_reset_unsaved_state(void);

#endif // CITY_VICTORY_H
