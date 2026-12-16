#include "multiplayer_players.h"

#include "city/finance.h"
#include "core/lang.h"
#include "core/locale.h"
#include "city/population.h"
#include "city/sentiment.h"
#include "core/string.h"
#include "graphics/button.h"
#include "graphics/generic_button.h"
#include "graphics/graphics.h"
#include "graphics/lang_text.h"
#include "graphics/panel.h"
#include "graphics/text.h"
#include "graphics/window.h"
#include "input/input.h"
#include "multiplayer/feed.h"
#include "multiplayer/players.h"
#include "multiplayer/session.h"
#include "translation/translation.h"

// All positions are inside the 640x480 dialog area
#define PANEL_X 16
#define PANEL_WIDTH_BLOCKS 38
#define PANEL_WIDTH (PANEL_WIDTH_BLOCKS * BLOCK_SIZE)
#define TEXT_X 40
#define TEXT_WIDTH 560

#define NAME_WIDTH 126
#define TAG_X 170
#define TAG_WIDTH 48
#define MONEY_X 216
#define MONEY_WIDTH 86
#define PEOPLE_X 306
#define PEOPLE_WIDTH 64
#define MOOD_X 374
#define MOOD_WIDTH 80
#define GIVE_X 470
#define GIVE_BUTTON_WIDTH 40
#define GIVE_BUTTON_HEIGHT 22
#define GIVE_BUTTON_SPACING 44
#define ROW_HEIGHT 30
#define GIVE_HINT_HEIGHT 22
#define TOWN_HINT_HEIGHT 122

#define CLOSE_BUTTON_WIDTH 160
#define CLOSE_BUTTON_HEIGHT 24

#define NUM_GIVE_AMOUNTS 3
#define MAX_GIVE_BUTTONS (MULTIPLAYER_SEATS * NUM_GIVE_AMOUNTS)

static const int GIVE_AMOUNTS[NUM_GIVE_AMOUNTS] = { 100, 500, 2000 };

static void button_give(const generic_button *button);
static void button_close(const generic_button *button);

static struct {
    // Where everything is: worked out again every frame, because players come and go while this is open
    int num_rows;
    int row_seat[MULTIPLAYER_SEATS];
    int panel_y;
    int panel_height_blocks;
    int rows_y;
    int treasury_y;
    int hint_y;
    int town_hint_y;
    int can_give_to_somebody;
    generic_button give_buttons[MAX_GIVE_BUTTONS];
    unsigned int num_give_buttons;
    generic_button close_button;
    unsigned int focus_give_button_id;
    unsigned int focus_close_button_id;
} data;

static int can_give_to(int seat)
{
    const multiplayer_player_info *player = multiplayer_players_get(seat);
    return seat != multiplayer_players_local() && player->in_use && player->present;
}

static void update_layout(void)
{
    data.num_rows = 0;
    data.num_give_buttons = 0;
    data.can_give_to_somebody = 0;
    for (int seat = 0; seat < MULTIPLAYER_SEATS; seat++) {
        if (multiplayer_players_get(seat)->in_use) {
            data.row_seat[data.num_rows++] = seat;
        }
    }
    for (int row = 0; row < data.num_rows; row++) {
        if (can_give_to(data.row_seat[row])) {
            data.can_give_to_somebody = 1;
        }
    }
    int rows_height = (data.num_rows ? data.num_rows : 1) * ROW_HEIGHT;
    int give_hint_height = data.can_give_to_somebody ? GIVE_HINT_HEIGHT : 0;
    // Title, column headings, the players, the treasury, the explanations and the button
    int height = 86 + rows_height + 40 + give_hint_height + TOWN_HINT_HEIGHT + 48;
    data.panel_height_blocks = (height + BLOCK_SIZE - 1) / BLOCK_SIZE;
    data.panel_y = (480 - data.panel_height_blocks * BLOCK_SIZE) / 2;
    data.rows_y = data.panel_y + 86;
    data.treasury_y = data.rows_y + rows_height + 14;
    data.hint_y = data.treasury_y + 30;
    data.town_hint_y = data.hint_y + give_hint_height;

    for (int row = 0; row < data.num_rows; row++) {
        int seat = data.row_seat[row];
        if (!can_give_to(seat)) {
            continue;
        }
        data.can_give_to_somebody = 1;
        for (int i = 0; i < NUM_GIVE_AMOUNTS; i++) {
            generic_button *button = &data.give_buttons[data.num_give_buttons++];
            button->x = GIVE_X + i * GIVE_BUTTON_SPACING;
            button->y = data.rows_y + row * ROW_HEIGHT + (ROW_HEIGHT - GIVE_BUTTON_HEIGHT) / 2;
            button->width = GIVE_BUTTON_WIDTH;
            button->height = GIVE_BUTTON_HEIGHT;
            button->left_click_handler = button_give;
            button->right_click_handler = 0;
            button->parameter1 = seat;
            button->parameter2 = GIVE_AMOUNTS[i];
        }
    }

    data.close_button.x = PANEL_X + (PANEL_WIDTH - CLOSE_BUTTON_WIDTH) / 2;
    data.close_button.y = data.panel_y + data.panel_height_blocks * BLOCK_SIZE - CLOSE_BUTTON_HEIGHT - 20;
    data.close_button.width = CLOSE_BUTTON_WIDTH;
    data.close_button.height = CLOSE_BUTTON_HEIGHT;
    data.close_button.left_click_handler = button_close;
    data.close_button.right_click_handler = 0;
}

static void draw_money(int amount, int x, int y, int width, font_t font)
{
    uint8_t text[40];
    int length = string_from_int(text, amount, 0);
    text[length++] = ' ';
    string_copy(locale_translate_money_dn() ? lang_get_string(6, 0) : string_from_ascii("Dn"),
        &text[length], sizeof(text) - length);
    text_draw_right_aligned(text, x, y, width, font, 0);
}

static void draw_count(int value, int x, int y, int width)
{
    uint8_t text[20];
    string_from_int(text, value, 0);
    text_draw_right_aligned(text, x, y, width, FONT_NORMAL_BLACK, 0);
}

static void draw_row(int row)
{
    int seat = data.row_seat[row];
    const multiplayer_player_info *player = multiplayer_players_get(seat);
    int y = data.rows_y + row * ROW_HEIGHT + 8;

    // The colour this player has on the map and in the co-op log
    graphics_fill_rect(TEXT_X - 14, y + 1, 10, 10, COLOR_BLACK);
    graphics_fill_rect(TEXT_X - 13, y + 2, 8, 8, multiplayer_feed_player_color(seat));
    text_draw_ellipsized(string_from_ascii(player->name), TEXT_X, y, NAME_WIDTH, FONT_NORMAL_BLACK, 0);
    if (seat == multiplayer_players_local()) {
        lang_text_draw(CUSTOM_TRANSLATION, TR_MULTIPLAYER_PLAYERS_YOU, TAG_X, y, FONT_NORMAL_BLACK);
    } else if (!player->present) {
        lang_text_draw_colored(CUSTOM_TRANSLATION, TR_MULTIPLAYER_PLAYERS_AWAY, TAG_X, y, FONT_NORMAL_PLAIN,
            COLOR_FONT_GRAY);
    }
    draw_money(player->purse, MONEY_X, y, MONEY_WIDTH, player->purse < 0 ? FONT_NORMAL_RED : FONT_NORMAL_BLACK);
    // The player's own town
    int people, buildings;
    multiplayer_players_count_town(seat, &people, &buildings);
    draw_count(people, PEOPLE_X, y, PEOPLE_WIDTH);
    // The mood of its people: red when they think of leaving
    uint8_t mood[20];
    string_from_int(mood, city_sentiment_of_town(seat), 0);
    text_draw_right_aligned(mood, MOOD_X, y, MOOD_WIDTH,
        people && city_sentiment_of_town(seat) <= 40 ? FONT_NORMAL_RED : FONT_NORMAL_BLACK, 0);
}

static void draw_give_buttons(void)
{
    int own_money = multiplayer_players_local_money();
    for (unsigned int i = 0; i < data.num_give_buttons; i++) {
        const generic_button *button = &data.give_buttons[i];
        int amount = button->parameter2;
        int affordable = own_money >= amount;
        button_border_draw(button->x, button->y, button->width, button->height,
            affordable && data.focus_give_button_id == i + 1);
        if (affordable) {
            text_draw_number_centered(amount, button->x, button->y + 6, button->width, FONT_NORMAL_BLACK);
        } else {
            // More than the player has: shown, so the row does not jump about, but it cannot be clicked
            text_draw_number_centered_colored(amount, button->x, button->y + 6, button->width, FONT_NORMAL_PLAIN,
                COLOR_FONT_GRAY);
        }
    }
}

static void draw_background(void)
{
    window_draw_underlying_window();
}

static void draw_foreground(void)
{
    update_layout();
    graphics_in_dialog();

    outer_panel_draw(PANEL_X, data.panel_y, PANEL_WIDTH_BLOCKS, data.panel_height_blocks);
    lang_text_draw_centered(CUSTOM_TRANSLATION, TR_MULTIPLAYER_PLAYERS_TITLE, PANEL_X, data.panel_y + 16,
        PANEL_WIDTH, FONT_LARGE_BLACK);
    // The room code, for the host to tell a player who wants to join
    const char *room_code = multiplayer_session_room_code();
    if (*room_code) {
        int width = lang_text_draw(CUSTOM_TRANSLATION, TR_MULTIPLAYER_PLAYERS_ROOM_CODE, TEXT_X, data.panel_y + 22,
            FONT_NORMAL_BLACK);
        text_draw(string_from_ascii(room_code), TEXT_X + width, data.panel_y + 22, FONT_NORMAL_BLACK, 0);
    }

    int header_y = data.panel_y + 60;
    lang_text_draw(CUSTOM_TRANSLATION, TR_MULTIPLAYER_PLAYERS_HEADER_PLAYER, TEXT_X, header_y, FONT_NORMAL_BLACK);
    lang_text_draw_right_aligned(CUSTOM_TRANSLATION, TR_MULTIPLAYER_PLAYERS_HEADER_MONEY, MONEY_X, header_y,
        MONEY_WIDTH, FONT_NORMAL_BLACK);
    lang_text_draw_right_aligned(CUSTOM_TRANSLATION, TR_MULTIPLAYER_PLAYERS_HEADER_PEOPLE, PEOPLE_X, header_y,
        PEOPLE_WIDTH, FONT_NORMAL_BLACK);
    lang_text_draw_right_aligned(CUSTOM_TRANSLATION, TR_MULTIPLAYER_PLAYERS_HEADER_MOOD, MOOD_X, header_y,
        MOOD_WIDTH, FONT_NORMAL_BLACK);
    if (data.can_give_to_somebody) {
        lang_text_draw_centered(CUSTOM_TRANSLATION, TR_MULTIPLAYER_PLAYERS_HEADER_GIVE, GIVE_X, header_y,
            TEXT_X + TEXT_WIDTH - GIVE_X, FONT_NORMAL_BLACK);
    }
    graphics_draw_inset_rect(TEXT_X, header_y + 18, TEXT_WIDTH, 2, COLOR_INSET_DARK, COLOR_INSET_LIGHT);

    if (data.num_rows) {
        for (int row = 0; row < data.num_rows; row++) {
            draw_row(row);
        }
        draw_give_buttons();
    } else {
        lang_text_draw_centered(CUSTOM_TRANSLATION, TR_MULTIPLAYER_PLAYERS_NONE, TEXT_X, data.rows_y + 8,
            TEXT_WIDTH, FONT_NORMAL_BLACK);
    }

    graphics_draw_inset_rect(TEXT_X, data.treasury_y - 10, TEXT_WIDTH, 2, COLOR_INSET_DARK, COLOR_INSET_LIGHT);
    int treasury = city_finance_treasury();
    lang_text_draw(CUSTOM_TRANSLATION, TR_MULTIPLAYER_PLAYERS_TREASURY, TEXT_X, data.treasury_y, FONT_NORMAL_BLACK);
    draw_money(treasury, MONEY_X, data.treasury_y, MONEY_WIDTH, treasury < 0 ? FONT_NORMAL_RED : FONT_NORMAL_BLACK);
    // All towns together: the people who count for the population goal of the mission
    draw_count(city_population(), PEOPLE_X, data.treasury_y, PEOPLE_WIDTH);

    if (data.can_give_to_somebody) {
        text_draw_multiline(translation_for(TR_MULTIPLAYER_PLAYERS_HINT), TEXT_X, data.hint_y, TEXT_WIDTH, 0,
            FONT_NORMAL_BLACK, 0);
    }
    text_draw_multiline(translation_for(TR_MULTIPLAYER_PLAYERS_TOWN_HINT), TEXT_X, data.town_hint_y, TEXT_WIDTH, 0,
        FONT_NORMAL_BLACK, 0);

    button_border_draw(data.close_button.x, data.close_button.y, data.close_button.width, data.close_button.height,
        data.focus_close_button_id == 1);
    lang_text_draw_centered(CUSTOM_TRANSLATION, TR_MULTIPLAYER_PLAYERS_BUTTON_CLOSE, data.close_button.x,
        data.close_button.y + 7, data.close_button.width, FONT_NORMAL_BLACK);

    graphics_reset_dialog();

    if (multiplayer_session_is_active()) {
        // The city behind this window keeps running in a co-op game: keep showing it
        window_request_refresh();
    }
}

static void handle_input(const mouse *m, const hotkeys *h)
{
    if (!multiplayer_players_enabled()) {
        // The co-op game ended while this was open: there is nobody to show any more
        window_go_back();
        return;
    }
    update_layout();
    const mouse *m_dialog = mouse_in_dialog(m);
    if (generic_buttons_handle_mouse(m_dialog, 0, 0, data.give_buttons, data.num_give_buttons,
        &data.focus_give_button_id)) {
        return;
    }
    if (generic_buttons_handle_mouse(m_dialog, 0, 0, &data.close_button, 1, &data.focus_close_button_id)) {
        return;
    }
    if (input_go_back_requested(m, h)) {
        window_go_back();
    }
}

static void button_give(const generic_button *button)
{
    int seat = button->parameter1;
    int amount = button->parameter2;
    if (can_give_to(seat) && multiplayer_players_local_money() >= amount) {
        multiplayer_players_give_money(seat, amount);
    }
}

static void button_close(const generic_button *button)
{
    window_go_back();
}

void window_multiplayer_players_show(void)
{
    window_type window = {
        WINDOW_MULTIPLAYER_PLAYERS,
        draw_background,
        draw_foreground,
        handle_input
    };
    data.focus_give_button_id = 0;
    data.focus_close_button_id = 0;
    window_show(&window);
}
