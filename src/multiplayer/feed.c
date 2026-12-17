#include "feed.h"

#include "building/properties.h"
#include "building/type.h"
#include "core/lang.h"
#include "core/string.h"
#include "map/grid.h"
#include "multiplayer/players.h"
#include "translation/translation.h"

#include <stdio.h>
#include <string.h>

#define MARKER_FRESH_MS 15000
#define ALARM_FRESH_MS 45000
#define PLACE_REMEMBERED_MS 300000
#define SAME_BUILD_MS 6000
#define PULSE_MS 900

static const color_t PLAYER_COLORS[MULTIPLAYER_SEATS] = {
    0xff6aa8ff, // blue
    0xff5fdc8a, // green: red is kept for alarms
    0xffffd34d, // gold
    0xffcf8cff  // purple
};
// The same four for the roofs of a player's buildings: deeper, because a roof is a large area in sunlight
static const color_t ROOF_COLORS[MULTIPLAYER_SEATS] = {
    0xff3f7fe6, // blue
    0xff3fae5a, // green
    0xffe8bd30, // gold
    0xff9a5fd6  // purple
};
#define ALARM_COLOR 0xffff3b30
#define NOBODY_COLOR 0xffffffff

static struct {
    multiplayer_feed_line lines[MULTIPLAYER_FEED_MAX_LINES];
    int newest; // index of the newest line
    int count;
    unsigned int version;
    struct {
        int player;
        int building_type;
        int total;
        time_millis at;
    } last_build;
} data;

void multiplayer_feed_clear(void)
{
    memset(&data, 0, sizeof(data));
    data.last_build.player = -1;
}

static multiplayer_feed_line *new_line(void)
{
    data.newest = (data.newest + 1) % MULTIPLAYER_FEED_MAX_LINES;
    if (data.count < MULTIPLAYER_FEED_MAX_LINES) {
        data.count++;
    }
    data.version++;
    return &data.lines[data.newest];
}

void multiplayer_feed_add(multiplayer_feed_kind kind, int player, int grid_offset, const uint8_t *text)
{
    multiplayer_feed_line *line = new_line();
    line->kind = kind;
    line->player = player;
    line->grid_offset = grid_offset;
    line->added_at = time_get_millis();
    string_copy(text, line->text, MULTIPLAYER_FEED_TEXT_MAX);
    if (kind != MULTIPLAYER_FEED_NOTICE) {
        // The next build notice is not a continuation of the one before this line
        data.last_build.player = -1;
    }
}

static void built_text(uint8_t *text, int building_type, int count)
{
    // "built: Small temple" or "built: 12 x Vacant lot"
    uint8_t *end = string_copy(translation_for(TR_MULTIPLAYER_FEED_BUILT), text, 24);
    *end++ = ' ';
    if (count > 1) {
        char number[16];
        snprintf(number, sizeof(number), "%d x ", count);
        end = string_copy(string_from_ascii(number), end, 16);
    }
    string_copy(lang_get_building_type_string(building_type), end, MULTIPLAYER_FEED_TEXT_MAX - 48);
}

// Roads, walls, gardens, statues and the like are built all the time: a line for each of them would
// bury what the players say to each other. Worth a line is what takes workers, housing, and what is costly.
static int is_worth_a_line(int building_type)
{
    if (building_type == BUILDING_HOUSE_VACANT_LOT ||
        (building_type >= BUILDING_FORT_LEGIONARIES && building_type <= BUILDING_FORT_MOUNTED)) {
        return 1;
    }
    const model_building *model = model_get_building(building_type);
    return model && (model->laborers > 0 || model->cost >= 400);
}

void multiplayer_feed_note_built(int player, int building_type, int count)
{
    if (!is_worth_a_line(building_type)) {
        return;
    }
    time_millis now = time_get_millis();
    uint8_t text[MULTIPLAYER_FEED_TEXT_MAX];
    if (data.count && data.last_build.player == player && data.last_build.building_type == building_type &&
        now - data.last_build.at < SAME_BUILD_MS) {
        // Still the same job: houses and roads are laid out with many orders in a row
        data.last_build.total += count;
        data.last_build.at = now;
        built_text(text, building_type, data.last_build.total);
        multiplayer_feed_line *line = &data.lines[data.newest];
        string_copy(text, line->text, MULTIPLAYER_FEED_TEXT_MAX);
        line->added_at = now;
        data.version++;
        return;
    }
    built_text(text, building_type, count);
    multiplayer_feed_add(MULTIPLAYER_FEED_NOTICE, player, 0, text);
    data.last_build.player = player;
    data.last_build.building_type = building_type;
    data.last_build.total = count;
    data.last_build.at = now;
}

void multiplayer_feed_note_enemies(int grid_offset)
{
    // One invasion can announce itself more than once
    for (int i = 0; i < data.count && i < 4; i++) {
        const multiplayer_feed_line *line = multiplayer_feed_line_at(i);
        if (line->kind == MULTIPLAYER_FEED_ALARM && line->grid_offset == grid_offset &&
            time_get_millis() - line->added_at < ALARM_FRESH_MS) {
            return;
        }
    }
    multiplayer_feed_add(MULTIPLAYER_FEED_ALARM, -1, grid_offset, translation_for(TR_MULTIPLAYER_FEED_ENEMIES));
}

void multiplayer_feed_note_dry_reservoir(int grid_offset)
{
    multiplayer_feed_add(MULTIPLAYER_FEED_ALARM, -1, grid_offset, translation_for(TR_MULTIPLAYER_FEED_DRY_RESERVOIR));
}

void multiplayer_feed_note_mood(int town)
{
    multiplayer_feed_add(MULTIPLAYER_FEED_NOTICE, town, 0, translation_for(TR_MULTIPLAYER_FEED_ANGRY_TOWN));
}

int multiplayer_feed_num_lines(void)
{
    return data.count;
}

const multiplayer_feed_line *multiplayer_feed_line_at(int index)
{
    if (index < 0 || index >= data.count) {
        return 0;
    }
    return &data.lines[(data.newest - index + MULTIPLAYER_FEED_MAX_LINES) % MULTIPLAYER_FEED_MAX_LINES];
}

unsigned int multiplayer_feed_version(void)
{
    return data.version;
}

int multiplayer_feed_newest_place(void)
{
    time_millis now = time_get_millis();
    for (int i = 0; i < data.count; i++) {
        const multiplayer_feed_line *line = multiplayer_feed_line_at(i);
        if (now - line->added_at > PLACE_REMEMBERED_MS) {
            break;
        }
        if (line->grid_offset > 0) {
            return line->grid_offset;
        }
    }
    return 0;
}

static time_millis fresh_time(const multiplayer_feed_line *line)
{
    return line->kind == MULTIPLAYER_FEED_ALARM ? ALARM_FRESH_MS : MARKER_FRESH_MS;
}

int multiplayer_feed_has_markers(void)
{
    time_millis now = time_get_millis();
    for (int i = 0; i < data.count; i++) {
        const multiplayer_feed_line *line = multiplayer_feed_line_at(i);
        if (now - line->added_at > ALARM_FRESH_MS) {
            break;
        }
        if (line->grid_offset > 0 && now - line->added_at < fresh_time(line)) {
            return 1;
        }
    }
    return 0;
}

color_t multiplayer_feed_marker_color_at(int grid_offset)
{
    time_millis now = time_get_millis();
    for (int i = 0; i < data.count; i++) {
        const multiplayer_feed_line *line = multiplayer_feed_line_at(i);
        if (now - line->added_at > ALARM_FRESH_MS) {
            break;
        }
        if (line->grid_offset <= 0 || now - line->added_at >= fresh_time(line)) {
            continue;
        }
        // The tile itself and the ring of tiles around it, so that it also shows under a large building
        int dx = map_grid_offset_to_x(grid_offset) - map_grid_offset_to_x(line->grid_offset);
        int dy = map_grid_offset_to_y(grid_offset) - map_grid_offset_to_y(line->grid_offset);
        if (dx >= -1 && dx <= 1 && dy >= -1 && dy <= 1) {
            // The tiles pulse between faint and strong
            int phase = (int) (now % PULSE_MS);
            int half = PULSE_MS / 2;
            int strength = phase < half ? phase : PULSE_MS - phase;
            color_t alpha = (color_t) (0x48 + 0xa0 * strength / half);
            if (dx || dy) {
                alpha = alpha / 2;
            }
            color_t base = line->kind == MULTIPLAYER_FEED_ALARM ? ALARM_COLOR : multiplayer_feed_player_color(line->player);
            return (alpha << 24) | (base & 0x00ffffff);
        }
    }
    return 0;
}

color_t multiplayer_feed_roof_color(int player)
{
    if (player < 0 || player >= MULTIPLAYER_SEATS) {
        return 0;
    }
    return ROOF_COLORS[player];
}

color_t multiplayer_feed_player_color(int player)
{
    if (player < 0 || player >= MULTIPLAYER_SEATS) {
        return NOBODY_COLOR;
    }
    return PLAYER_COLORS[player];
}
