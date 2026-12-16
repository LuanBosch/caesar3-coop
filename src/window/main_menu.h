#ifndef WINDOW_MAIN_MENU_H
#define WINDOW_MAIN_MENU_H

void window_main_menu_show(int restart_music);

/**
 * For tests of the updater: the main menu accepts an offered update of the co-op version by itself
 */
void window_main_menu_set_automatic_update(int automatic);

#endif // WINDOW_MAIN_MENU_H
