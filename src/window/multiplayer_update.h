#ifndef WINDOW_MULTIPLAYER_UPDATE_H
#define WINDOW_MULTIPLAYER_UPDATE_H

/**
 * @file
 * The window that offers a newer release of the co-op version, shows the download and hands over to the installer.
 */

/**
 * Shows the window on top of the main menu. Only useful while multiplayer_update reports an available update.
 * @param automatic 1 chooses "Update now" by itself and saves pictures of the window on the way (tests)
 */
void window_multiplayer_update_show(int automatic);

#endif // WINDOW_MULTIPLAYER_UPDATE_H
