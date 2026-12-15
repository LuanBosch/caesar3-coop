#ifndef WINDOW_VICTORY_DIALOG_H
#define WINDOW_VICTORY_DIALOG_H

void window_victory_dialog_show(void);

/**
 * Makes the choice of the victory dialog
 * @param months 0 to accept the promotion, otherwise the number of months to govern on (24 or 60)
 */
void window_victory_dialog_choose(int months);

#endif // WINDOW_VICTORY_DIALOG_H
