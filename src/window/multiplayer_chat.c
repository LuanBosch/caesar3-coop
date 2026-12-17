#include "multiplayer_chat.h"

#include "city/view.h"
#include "core/hotkey_config.h"
#include "core/string.h"
#include "graphics/graphics.h"
#include "graphics/panel.h"
#include "graphics/text.h"
#include "graphics/window.h"
#include "input/input.h"
#include "multiplayer/feed.h"
#include "multiplayer/players.h"
#include "multiplayer/session.h"
#include "translation/translation.h"
#include "widget/input_box.h"
#include "window/city.h"

// On the plain city screen a line stays for a while and then goes: what a player says stays longer
// than a notice about what somebody built, and an alarm longest
#define NOTICE_SHOWN_MS 9000
#define LINE_SHOWN_MS 22000
#define ALARM_SHOWN_MS 45000
#define MAX_LINES_ON_CITY 6
#define MAX_LINES_WHILE_TYPING 14
#define LINE_HEIGHT 18
#define LEFT_MARGIN 12
#define BOTTOM_MARGIN 46
#define INPUT_WIDTH_BLOCKS 34
#define MIN_INPUT_WIDTH_BLOCKS 12
#define INPUT_HEIGHT_BLOCKS 2

// What can be typed is what every computer can show, whatever language the game runs in
#define CHAT_CHARS "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789 .,!?'-_:;()+/%&=@#*\""

static struct {
    uint8_t text[MULTIPLAYER_FEED_TEXT_MAX];
    int typing;
} data;

static input_box chat_input = {
    .x = LEFT_MARGIN,
    .y = 0,
    .width_blocks = INPUT_WIDTH_BLOCKS,
    .height_blocks = INPUT_HEIGHT_BLOCKS,
    .font = FONT_NORMAL_WHITE,
    .allow_punctuation = 1,
    .text = data.text,
    .text_length = MULTIPLAYER_FEED_TEXT_MAX - 30,
    .allowed_chars = CHAT_CHARS
};

static time_millis shown_time(const multiplayer_feed_line *line)
{
    if (line->kind == MULTIPLAYER_FEED_ALARM) {
        return ALARM_SHOWN_MS;
    }
    return line->kind == MULTIPLAYER_FEED_NOTICE ? NOTICE_SHOWN_MS : LINE_SHOWN_MS;
}

static const uint8_t *name_of(int player)
{
    const multiplayer_player_info *info = multiplayer_players_get(player);
    return info && info->name[0] ? string_from_ascii(info->name) : translation_for(TR_MULTIPLAYER_FEED_SOMEBODY);
}

// An alarm or a marker says which key takes the player there: the key the player has set for it, so the
// words are put together here and not kept in the line
static const uint8_t *text_of(const multiplayer_feed_line *line)
{
    static uint8_t text[MULTIPLAYER_FEED_TEXT_MAX + 80];
    if ((line->kind != MULTIPLAYER_FEED_ALARM && line->kind != MULTIPLAYER_FEED_MARKER) || line->grid_offset <= 0) {
        return line->text;
    }
    const hotkey_mapping *key = hotkey_for_action(HOTKEY_COOP_GO_TO_PLACE, 0);
    if (!key || !key->key) {
        return line->text;
    }
    const uint8_t *end = text + sizeof(text) - 1;
    uint8_t *at = string_copy(line->text, text, MULTIPLAYER_FEED_TEXT_MAX);
    const uint8_t *parts[] = {
        translation_for(TR_MULTIPLAYER_FEED_LOOK_HINT_BEFORE),
        key_combination_display_name(key->key, key->modifiers),
        translation_for(TR_MULTIPLAYER_FEED_LOOK_HINT_AFTER)
    };
    for (int i = 0; i < 3 && at < end; i++) {
        *at++ = ' ';
        at = string_copy(parts[i], at, (int) (end - at) + 1);
    }
    *at = 0;
    return text;
}

// One line: a dark strip with the name in the colour of the player and the text in white
static void draw_line(const multiplayer_feed_line *line, int x, int y, int max_width)
{
    const uint8_t *text = text_of(line);
    uint8_t name[MULTIPLAYER_SEAT_NAME_MAX + 4];
    int name_width = 0;
    if (line->player >= 0) {
        uint8_t *end = string_copy(name_of(line->player), name, MULTIPLAYER_SEAT_NAME_MAX);
        if (line->kind == MULTIPLAYER_FEED_CHAT) {
            *end++ = ':';
        }
        *end = 0;
        name_width = text_get_width(name, FONT_NORMAL_PLAIN) + 6;
    }
    int text_width = text_get_width(text, FONT_NORMAL_PLAIN);
    int width = name_width + text_width + 12;
    if (width > max_width) {
        width = max_width;
    }
    graphics_fill_rect(x, y - 3, width, LINE_HEIGHT - 1, 0xa0000000);
    color_t color = line->kind == MULTIPLAYER_FEED_ALARM ? 0xffff5a4d : multiplayer_feed_player_color(line->player);
    if (name_width) {
        text_draw(name, x + 6, y, FONT_NORMAL_PLAIN, color);
    }
    text_draw_ellipsized(text, x + 6 + name_width, y, max_width - name_width - 12, FONT_NORMAL_PLAIN,
        line->kind == MULTIPLAYER_FEED_ALARM ? color : COLOR_WHITE);
}

// Draws the newest lines upwards from bottom_y. Returns how many were drawn.
static int draw_lines(int bottom_y, int max_lines, int also_old_ones)
{
    int view_x, view_y, view_width, view_height;
    city_view_get_viewport(&view_x, &view_y, &view_width, &view_height);
    int max_width = view_width - 2 * LEFT_MARGIN;
    if (max_width > 620) {
        max_width = 620;
    }
    time_millis now = time_get_millis();
    int drawn = 0;
    for (int i = 0; i < multiplayer_feed_num_lines() && drawn < max_lines; i++) {
        const multiplayer_feed_line *line = multiplayer_feed_line_at(i);
        if (!also_old_ones && now - line->added_at > shown_time(line)) {
            // An older chat line can still be due while a newer notice has gone already
            if (now - line->added_at > ALARM_SHOWN_MS) {
                break;
            }
            continue;
        }
        int y = bottom_y - drawn * LINE_HEIGHT;
        if (y < view_y + 40) {
            break;
        }
        draw_line(line, view_x + LEFT_MARGIN, y, max_width);
        drawn++;
    }
    return drawn;
}

static int bottom_of_map(void)
{
    int view_x, view_y, view_width, view_height;
    city_view_get_viewport(&view_x, &view_y, &view_width, &view_height);
    return view_y + view_height - BOTTOM_MARGIN;
}

void widget_multiplayer_feed_draw(void)
{
    if (!multiplayer_session_is_active() || data.typing) {
        return;
    }
    if (draw_lines(bottom_of_map(), MAX_LINES_ON_CITY, 0)) {
        // The lines go away by themselves: the map under them has to be drawn again all the time
        window_request_refresh();
    }
}

int window_multiplayer_chat_go_to_newest_place(void)
{
    int grid_offset = multiplayer_feed_newest_place();
    if (!grid_offset) {
        return 0;
    }
    city_view_go_to_grid_offset(grid_offset);
    window_invalidate();
    return 1;
}

// --- the line for typing ---

static void close_window(void)
{
    if (data.typing) {
        input_box_stop(&chat_input);
        data.typing = 0;
    }
    window_city_show();
}

static void draw_background(void)
{
    window_draw_underlying_window();
}

// The line sits at the lower left of the map, wherever the map is on this screen. Returns whether it moved.
static int place_input(void)
{
    int view_x, view_y, view_width, view_height;
    city_view_get_viewport(&view_x, &view_y, &view_width, &view_height);
    int x = view_x + LEFT_MARGIN;
    int y = bottom_of_map() - INPUT_HEIGHT_BLOCKS * BLOCK_SIZE + 12;
    // On a narrow screen the line is as wide as the map, so that it does not run on over the side bar
    int width_blocks = (view_width - 2 * LEFT_MARGIN) / BLOCK_SIZE;
    if (width_blocks > INPUT_WIDTH_BLOCKS) {
        width_blocks = INPUT_WIDTH_BLOCKS;
    } else if (width_blocks < MIN_INPUT_WIDTH_BLOCKS) {
        width_blocks = MIN_INPUT_WIDTH_BLOCKS;
    }
    if (x == chat_input.x && y == chat_input.y && width_blocks == chat_input.width_blocks) {
        return 0;
    }
    chat_input.x = x;
    chat_input.y = y;
    chat_input.width_blocks = width_blocks;
    return 1;
}

static void draw_foreground(void)
{
    if (place_input() && data.typing) {
        // The size of the screen changed under the open line: its button for wiping the text is placed
        // when the line starts, so it has to move along
        input_box_start(&chat_input);
    }
    draw_lines(chat_input.y - LINE_HEIGHT - 2, MAX_LINES_WHILE_TYPING, 1);
    input_box_draw(&chat_input);
    // On a dark strip like the lines above: white letters straight on the map cannot be read over sand
    const uint8_t *hint = translation_for(TR_MULTIPLAYER_FEED_TYPE_HINT);
    int hint_y = chat_input.y + INPUT_HEIGHT_BLOCKS * BLOCK_SIZE + 4;
    int hint_width = text_get_width(hint, FONT_NORMAL_PLAIN) + 16;
    int max_hint_width = chat_input.width_blocks * BLOCK_SIZE;
    if (hint_width > max_hint_width) {
        hint_width = max_hint_width;
    }
    graphics_fill_rect(chat_input.x, hint_y - 3, hint_width, LINE_HEIGHT - 1, 0xa0000000);
    text_draw_ellipsized(hint, chat_input.x + 8, hint_y, hint_width - 16, FONT_NORMAL_PLAIN, COLOR_WHITE);
}

static void handle_input(const mouse *m, const hotkeys *h)
{
    if (!multiplayer_session_is_active()) {
        close_window();
        return;
    }
    if (input_box_is_accepted()) {
        if (data.text[0]) {
            multiplayer_session_say(data.text);
        }
        close_window();
        return;
    }
    if (input_box_handle_mouse(m, &chat_input)) {
        return;
    }
    if (input_go_back_requested(m, h)) {
        close_window();
    }
}

void window_multiplayer_chat_show(void)
{
    if (!multiplayer_session_is_active()) {
        return;
    }
    window_type window = {
        WINDOW_MULTIPLAYER_CHAT,
        draw_background,
        draw_foreground,
        handle_input
    };
    data.text[0] = 0;
    data.typing = 1;
    // Before the line starts: its button for wiping the text is placed by where the line is at that moment.
    // Left for the first drawing, that button showed up in the top bar the first time the line was opened.
    place_input();
    window_show(&window);
    input_box_start(&chat_input);
}
