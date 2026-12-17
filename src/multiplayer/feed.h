#ifndef MULTIPLAYER_FEED_H
#define MULTIPLAYER_FEED_H

#include "core/time.h"
#include "graphics/color.h"

#include <stdint.h>

/**
 * @file
 * What the players of a co-op game tell and show each other, and what the game tells all of them:
 * chat lines, "look here" markers on the map, notices about what another player did, and alarms.
 *
 * None of this is part of the city: it is kept on each computer and is not saved. Chat lines and
 * markers travel between the computers through the session; notices and alarms are made on every
 * computer by itself, from the same orders and the same city.
 */

#define MULTIPLAYER_FEED_TEXT_MAX 96
#define MULTIPLAYER_FEED_MAX_LINES 48

typedef enum {
    MULTIPLAYER_FEED_CHAT = 1,   /**< A player typed this */
    MULTIPLAYER_FEED_MARKER = 2, /**< A player points at a place on the map */
    MULTIPLAYER_FEED_NOTICE = 3, /**< What another player did */
    MULTIPLAYER_FEED_ALARM = 4   /**< Enemies: the place is where they are */
} multiplayer_feed_kind;

typedef struct {
    multiplayer_feed_kind kind;
    int player;           /**< Who it is from or about, -1 for the game itself */
    int grid_offset;      /**< The place it is about, 0 if none */
    time_millis added_at;
    uint8_t text[MULTIPLAYER_FEED_TEXT_MAX];
} multiplayer_feed_line;

void multiplayer_feed_clear(void);

/**
 * Adds a line
 * @param kind What kind of line
 * @param player The player it is from or about, -1 for none
 * @param grid_offset The place on the map it is about, 0 for none
 * @param text The text without the name of the player, in the encoding of the game
 */
void multiplayer_feed_add(multiplayer_feed_kind kind, int player, int grid_offset, const uint8_t *text);

/**
 * Notes that a player had something built. Several orders for the same kind of building in a row become one line.
 * @param player The player who gave the order
 * @param building_type What was built
 * @param count How many buildings the order created, 0 if that cannot be counted (roads, walls)
 */
void multiplayer_feed_note_built(int player, int building_type, int count);

/**
 * Notes that enemies have appeared
 * @param grid_offset Where
 */
void multiplayer_feed_note_enemies(int grid_offset);

/**
 * Notes that a reservoir which had water has none any more: its aqueduct was broken by enemies or
 * cleared away. Its fountains stop and the houses around them lose their water, which is hard to
 * see on the map. Shown like an alarm, so the key for going to the newest alarm leads there.
 * @param grid_offset Where the reservoir is
 */
void multiplayer_feed_note_dry_reservoir(int grid_offset);

/**
 * Notes that the people of a player's town have turned angry
 * @param town The player whose town it is
 */
void multiplayer_feed_note_mood(int town);

int multiplayer_feed_num_lines(void);

/**
 * @param index 0 is the newest line
 */
const multiplayer_feed_line *multiplayer_feed_line_at(int index);

/**
 * Changes whenever a line is added or changed, for screens that draw the lines
 */
unsigned int multiplayer_feed_version(void);

/**
 * The place of the newest marker or alarm that is still fresh
 * @return Grid offset, 0 if there is none
 */
int multiplayer_feed_newest_place(void);

/**
 * The colour to light a map tile with because a fresh marker or alarm is on it
 * @return 0 if there is nothing on the tile
 */
color_t multiplayer_feed_marker_color_at(int grid_offset);

/**
 * @return 1 if any marker or alarm is fresh: only then the map has to ask about tiles
 */
int multiplayer_feed_has_markers(void);

/**
 * The colour of a player for names, markers and the tint of that player's buildings
 */
color_t multiplayer_feed_player_color(int player);

/**
 * The colour of the roofs of a player's buildings on the map, 0 if the player has none
 */
color_t multiplayer_feed_roof_color(int player);

#endif // MULTIPLAYER_FEED_H
