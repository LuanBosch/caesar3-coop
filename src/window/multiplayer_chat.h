#ifndef WINDOW_MULTIPLAYER_CHAT_H
#define WINDOW_MULTIPLAYER_CHAT_H

/**
 * @file
 * The co-op log on the city screen (chat lines, markers, notices about the other players, alarms)
 * and the line a player types a chat message into.
 */

/**
 * Draws the recent lines of the co-op log over the map. Called by the city screen every frame.
 */
void widget_multiplayer_feed_draw(void);

/**
 * Opens the line for typing a chat message over the city screen
 */
void window_multiplayer_chat_show(void);

/**
 * Moves the map to the place of the newest marker or alarm
 * @return 1 if there was such a place
 */
int window_multiplayer_chat_go_to_newest_place(void);

#endif // WINDOW_MULTIPLAYER_CHAT_H
