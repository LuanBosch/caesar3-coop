#include "multiplayer_lobby.h"

#include "core/config.h"
#include "core/image.h"
#include "core/image_group.h"
#include "core/string.h"
#include "core/time.h"
#include "graphics/generic_button.h"
#include "graphics/graphics.h"
#include "graphics/image.h"
#include "graphics/lang_text.h"
#include "graphics/panel.h"
#include "graphics/text.h"
#include "graphics/window.h"
#include "input/input.h"
#include "multiplayer/players.h"
#include "multiplayer/relay.h"
#include "multiplayer/session.h"
#include "multiplayer/socket.h"
#include "translation/translation.h"
#include "widget/input_box.h"
#include "window/main_menu.h"

#include <stdio.h>
#include <string.h>

// All positions are inside the 640x480 dialog area
#define PANEL_X 64
#define PANEL_Y 24
#define PANEL_WIDTH_BLOCKS 32
#define PANEL_HEIGHT_BLOCKS 27
#define PANEL_WIDTH (PANEL_WIDTH_BLOCKS * BLOCK_SIZE)
#define TEXT_X 88
#define TEXT_WIDTH 464

#define FIELD_X 248
#define FIELD_WIDTH_BLOCKS 19
#define FIELD_HEIGHT_BLOCKS 2
#define INTRO_Y 70
#define NAME_FIELD_Y 110
#define HOST_SECTION_Y 152
#define JOIN_SECTION_Y 222
#define ADDRESS_FIELD_Y 268

#define BUTTON_WIDTH 200
#define BUTTON_HEIGHT 26
#define BUTTON_CENTER_X 220
#define BUTTON_LEFT_X 104
#define BUTTON_RIGHT_X 336
#define BUTTON_HOST_Y 184
#define BUTTON_JOIN_Y 310
#define BUTTON_BOTTOM_Y 414
#define MESSAGE_Y 348

#define ADDRESS_REFRESH_MS 3000
#define MAX_ADDRESS_TEXT 200

// Names are shown on every computer in the plain game font; addresses are numbers or computer names
#define NAME_CHARS "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789 -_.'"
#define ADDRESS_CHARS "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789.-_"

typedef enum {
    VIEW_SETUP,   // not in a session: host or join
    VIEW_HOSTING, // this computer hosts
    VIEW_WAITING  // joined, the host's city has not arrived yet
} lobby_view;

typedef enum {
    FIELD_NAME,
    FIELD_ADDRESS
} lobby_field;

static void button_host(const generic_button *button);
static void button_join(const generic_button *button);
static void button_back(const generic_button *button);
static void button_stop(const generic_button *button);

static generic_button setup_buttons[] = {
    {BUTTON_CENTER_X, BUTTON_HOST_Y, BUTTON_WIDTH, BUTTON_HEIGHT, button_host, 0, TR_MULTIPLAYER_LOBBY_BUTTON_HOST},
    {BUTTON_CENTER_X, BUTTON_JOIN_Y, BUTTON_WIDTH, BUTTON_HEIGHT, button_join, 0, TR_MULTIPLAYER_LOBBY_BUTTON_JOIN},
    {BUTTON_CENTER_X, BUTTON_BOTTOM_Y, BUTTON_WIDTH, BUTTON_HEIGHT, button_back, 0, TR_MULTIPLAYER_LOBBY_BUTTON_BACK},
};

static generic_button hosting_buttons[] = {
    {BUTTON_LEFT_X, BUTTON_BOTTOM_Y, BUTTON_WIDTH, BUTTON_HEIGHT, button_back, 0, TR_MULTIPLAYER_LOBBY_BUTTON_BACK},
    {BUTTON_RIGHT_X, BUTTON_BOTTOM_Y, BUTTON_WIDTH, BUTTON_HEIGHT, button_stop, 0,
        TR_MULTIPLAYER_LOBBY_BUTTON_STOP_HOSTING},
};

static generic_button waiting_buttons[] = {
    {BUTTON_LEFT_X, BUTTON_BOTTOM_Y, BUTTON_WIDTH, BUTTON_HEIGHT, button_back, 0, TR_MULTIPLAYER_LOBBY_BUTTON_BACK},
    {BUTTON_RIGHT_X, BUTTON_BOTTOM_Y, BUTTON_WIDTH, BUTTON_HEIGHT, button_stop, 0, TR_MULTIPLAYER_LOBBY_BUTTON_LEAVE},
};

static struct {
    lobby_view view;
    lobby_field field;       // the text field the keyboard types into
    int typing;              // that field has the keyboard
    int has_message;
    translation_key message; // the line under the buttons of the host / join view
    int message_is_error;
    int connecting_frames;   // not 0: "Connecting..." is on its way to the screen, then the game joins
    int ignore_input_frames; // clicks made while the game was busy connecting are dropped
    int stopped_by_player;   // the session ended because the player said so on this screen
    unsigned int focus_button_id;
    int players_drawn;
    time_millis addresses_checked_at;
    char addresses[MAX_ADDRESS_TEXT];
    uint8_t name[MULTIPLAYER_SEAT_NAME_MAX];
    uint8_t address[CONFIG_STRING_VALUE_MAX];
} data;

static input_box name_input = {
    .x = FIELD_X,
    .y = NAME_FIELD_Y,
    .width_blocks = FIELD_WIDTH_BLOCKS,
    .height_blocks = FIELD_HEIGHT_BLOCKS,
    .font = FONT_NORMAL_WHITE,
    .text = data.name,
    .text_length = MULTIPLAYER_SEAT_NAME_MAX,
    .allowed_chars = NAME_CHARS
};

static input_box address_input = {
    .x = FIELD_X,
    .y = ADDRESS_FIELD_Y,
    .width_blocks = FIELD_WIDTH_BLOCKS,
    .height_blocks = FIELD_HEIGHT_BLOCKS,
    .font = FONT_NORMAL_WHITE,
    .text = data.address,
    .text_length = CONFIG_STRING_VALUE_MAX,
    .allowed_chars = ADDRESS_CHARS
};

static input_box *field_box(lobby_field field)
{
    return field == FIELD_NAME ? &name_input : &address_input;
}

// --- the two text fields: only one of them has the keyboard at a time ---

static void stop_typing(void)
{
    if (data.typing) {
        input_box_stop(field_box(data.field));
        data.typing = 0;
    }
}

static void type_in_field(lobby_field field)
{
    stop_typing();
    data.field = field;
    input_box_start(field_box(field));
    data.typing = 1;
}

static void draw_field(const input_box *box, int has_keyboard)
{
    if (has_keyboard) {
        input_box_draw(box);
        return;
    }
    int text_x = box->x + 16;
    int text_y = box->y + 10;
    int width = box->width_blocks * BLOCK_SIZE - 32;
    inner_panel_draw(box->x, box->y, box->width_blocks, box->height_blocks);
    if (*box->text) {
        text_draw_ellipsized(box->text, text_x, text_y, width, box->font, 0);
    } else if (box->placeholder) {
        text_draw_ellipsized(box->placeholder, text_x, text_y, width, FONT_NORMAL_PLAIN, COLOR_FONT_LIGHT_GRAY);
    }
}

static int is_inside_field(const mouse *m, const input_box *box)
{
    return m->x >= box->x && m->x < box->x + box->width_blocks * BLOCK_SIZE &&
        m->y >= box->y && m->y < box->y + box->height_blocks * BLOCK_SIZE;
}

// What the player typed as plain text, without spaces before and after it
static void read_field(const uint8_t *typed, char *text, size_t size)
{
    while (*typed == ' ') {
        typed++;
    }
    size_t length = 0;
    while (*typed && length + 1 < size) {
        text[length++] = (char) *typed++;
    }
    while (length > 0 && text[length - 1] == ' ') {
        length--;
    }
    text[length] = 0;
}

// What was typed last time. The file can be edited by hand: only characters that can be typed are taken over.
static void load_field(config_string_key key, uint8_t *typed, size_t size, const char *allowed_chars)
{
    const char *saved = config_get_string(key);
    size_t length = 0;
    for (; *saved && length + 1 < size; saved++) {
        if (strchr(allowed_chars, *saved)) {
            typed[length++] = (uint8_t) *saved;
        }
    }
    typed[length] = 0;
}

static void save_fields(const char *name, const char *address)
{
    int changed = 0;
    if (strcmp(name, config_get_string(CONFIG_STRING_MP_PLAYER_NAME)) != 0) {
        config_set_string(CONFIG_STRING_MP_PLAYER_NAME, name);
        changed = 1;
    }
    if (address && strcmp(address, config_get_string(CONFIG_STRING_MP_HOST_ADDRESS)) != 0) {
        config_set_string(CONFIG_STRING_MP_HOST_ADDRESS, address);
        changed = 1;
    }
    if (changed) {
        config_save();
    }
}

// --- which of the three views is shown ---

static void show_message(translation_key message, int is_error)
{
    data.has_message = 1;
    data.message = message;
    data.message_is_error = is_error;
    window_request_refresh();
}

static void refresh_addresses(void)
{
    char addresses[MAX_ADDRESS_TEXT];
    multiplayer_socket_local_addresses(addresses, sizeof(addresses));
    data.addresses_checked_at = time_get_millis();
    if (strcmp(addresses, data.addresses) != 0) {
        memcpy(data.addresses, addresses, sizeof(data.addresses));
        window_request_refresh();
    }
}

static lobby_view view_of_session(void)
{
    if (!multiplayer_session_is_active()) {
        return VIEW_SETUP;
    }
    return multiplayer_session_role() == MULTIPLAYER_ROLE_HOST ? VIEW_HOSTING : VIEW_WAITING;
}

static void enter_view(lobby_view view)
{
    data.view = view;
    data.focus_button_id = 0;
    data.stopped_by_player = 0;
    if (view == VIEW_SETUP) {
        if (!data.typing && !data.connecting_frames) {
            // Most players only have to type their name once: after that the address is what changes
            type_in_field(*data.name ? FIELD_ADDRESS : FIELD_NAME);
        }
    } else {
        stop_typing();
        data.connecting_frames = 0;
        data.has_message = 0;
        if (view == VIEW_HOSTING) {
            refresh_addresses();
        }
    }
    window_request_refresh();
}

/**
 * Follows what the session does: it starts and ends from this screen, but it also ends by itself,
 * for example when the host refuses the player or the connection is lost.
 * @return 0 if the screen was left
 */
static int follow_session(void)
{
    lobby_view view = view_of_session();
    if (view == data.view) {
        return 1;
    }
    if (data.view == VIEW_WAITING && view == VIEW_SETUP && !data.stopped_by_player) {
        // The session code has a message waiting that says why: it is shown on the main menu
        window_main_menu_show(0);
        return 0;
    }
    enter_view(view);
    return 1;
}

// --- buttons ---

static void close_window(void)
{
    stop_typing();
    data.connecting_frames = 0;
    window_main_menu_show(0);
}

static void button_back(const generic_button *button)
{
    close_window();
}

static void button_stop(const generic_button *button)
{
    data.stopped_by_player = 1;
    multiplayer_session_stop();
    follow_session();
}

static int read_name(char *name, size_t size)
{
    read_field(data.name, name, size);
    if (*name) {
        return 1;
    }
    show_message(TR_MULTIPLAYER_LOBBY_NEED_NAME, 1);
    type_in_field(FIELD_NAME);
    return 0;
}

static void button_host(const generic_button *button)
{
    char name[MULTIPLAYER_SEAT_NAME_MAX];
    if (!read_name(name, sizeof(name))) {
        return;
    }
    save_fields(name, 0);
    // Also asks the relay for a room code, with which the others can join over the internet
    if (multiplayer_session_host_game(0, name, 1, 0)) {
        follow_session();
    } else {
        show_message(TR_MULTIPLAYER_LOBBY_HOST_FAILED, 1);
    }
}

static void button_join(const generic_button *button)
{
    char name[MULTIPLAYER_SEAT_NAME_MAX];
    char address[CONFIG_STRING_VALUE_MAX];
    if (!read_name(name, sizeof(name))) {
        return;
    }
    read_field(data.address, address, sizeof(address));
    if (!*address) {
        show_message(TR_MULTIPLAYER_LOBBY_NEED_ADDRESS, 1);
        type_in_field(FIELD_ADDRESS);
        return;
    }
    save_fields(name, address);
    // Connecting can take a few seconds in which nothing is drawn: the message has to be on screen first
    stop_typing();
    data.connecting_frames = 1;
    show_message(TR_MULTIPLAYER_LOBBY_CONNECTING, 0);
}

static void join_now(void)
{
    char name[MULTIPLAYER_SEAT_NAME_MAX];
    char address[CONFIG_STRING_VALUE_MAX];
    read_field(data.name, name, sizeof(name));
    read_field(data.address, address, sizeof(address));
    data.connecting_frames = 0;
    data.ignore_input_frames = 2;
    // Five letters and digits are a room code: the host is then reached through the relay
    char code[MULTIPLAYER_ROOM_CODE_LENGTH + 1];
    char room_address[32];
    int is_code = multiplayer_relay_is_code(address, code);
    if (is_code) {
        snprintf(room_address, sizeof(room_address), "room:%s", code);
    }
    if (multiplayer_session_join(is_code ? room_address : address, 0, name)) {
        follow_session();
    } else {
        translation_key message = TR_MULTIPLAYER_LOBBY_JOIN_FAILED;
        if (is_code) {
            switch (multiplayer_session_join_error()) {
                case MULTIPLAYER_RELAY_NO_SUCH_ROOM:
                    message = TR_MULTIPLAYER_LOBBY_CODE_NOT_FOUND;
                    break;
                case MULTIPLAYER_RELAY_HOST_AWAY:
                    message = TR_MULTIPLAYER_LOBBY_CODE_HOST_AWAY;
                    break;
                case MULTIPLAYER_RELAY_FULL:
                    message = TR_MULTIPLAYER_LOBBY_CODE_FULL;
                    break;
                default:
                    message = TR_MULTIPLAYER_LOBBY_CODE_NO_RELAY;
                    break;
            }
        }
        show_message(message, 1);
        type_in_field(FIELD_ADDRESS);
    }
}

// --- drawing ---

static int draw_centered_text(translation_key key, int y, font_t font)
{
    return text_draw_multiline(translation_for(key), TEXT_X, y, TEXT_WIDTH, 1, font, 0);
}

static void draw_setup_background(void)
{
    draw_centered_text(TR_MULTIPLAYER_LOBBY_INTRO, INTRO_Y, FONT_NORMAL_BLACK);

    lang_text_draw(CUSTOM_TRANSLATION, TR_MULTIPLAYER_LOBBY_YOUR_NAME, TEXT_X, NAME_FIELD_Y + 10, FONT_NORMAL_BLACK);

    graphics_draw_inset_rect(TEXT_X, HOST_SECTION_Y, TEXT_WIDTH, 2, COLOR_INSET_DARK, COLOR_INSET_LIGHT);
    draw_centered_text(TR_MULTIPLAYER_LOBBY_HOST_TEXT, HOST_SECTION_Y + 10, FONT_NORMAL_BLACK);

    graphics_draw_inset_rect(TEXT_X, JOIN_SECTION_Y, TEXT_WIDTH, 2, COLOR_INSET_DARK, COLOR_INSET_LIGHT);
    draw_centered_text(TR_MULTIPLAYER_LOBBY_JOIN_TEXT, JOIN_SECTION_Y + 10, FONT_NORMAL_BLACK);
    lang_text_draw(CUSTOM_TRANSLATION, TR_MULTIPLAYER_LOBBY_HOST_ADDRESS, TEXT_X, ADDRESS_FIELD_Y + 10,
        FONT_NORMAL_BLACK);

    if (data.has_message) {
        draw_centered_text(data.message, MESSAGE_Y, data.message_is_error ? FONT_NORMAL_RED : FONT_NORMAL_BLACK);
    }
}

static void draw_hosting_background(void)
{
    int y = 76;
    y += draw_centered_text(TR_MULTIPLAYER_LOBBY_HOSTING, y, FONT_NORMAL_BLACK);
    data.players_drawn = multiplayer_session_num_players();
    if (data.players_drawn > 1) {
        text_draw_label_and_number_centered(translation_for(TR_MULTIPLAYER_LOBBY_HOSTING_PLAYERS),
            data.players_drawn, "", TEXT_X, y, TEXT_WIDTH, FONT_NORMAL_BLACK, 0);
    } else {
        draw_centered_text(TR_MULTIPLAYER_LOBBY_HOSTING_ALONE, y, FONT_NORMAL_BLACK);
    }
    y += 30;

    // The room code: for players anywhere on the internet
    const char *room_code = multiplayer_session_room_code();
    if (*room_code) {
        int width = lang_text_get_width(CUSTOM_TRANSLATION, TR_MULTIPLAYER_LOBBY_ROOM_CODE, FONT_NORMAL_BLACK) +
            text_get_width(string_from_ascii(room_code), FONT_LARGE_BLACK);
        int x = PANEL_X + (PANEL_WIDTH - width) / 2;
        x += lang_text_draw(CUSTOM_TRANSLATION, TR_MULTIPLAYER_LOBBY_ROOM_CODE, x, y + 8, FONT_NORMAL_BLACK);
        text_draw(string_from_ascii(room_code), x, y, FONT_LARGE_BLACK, 0);
        y += 30;
        y += draw_centered_text(multiplayer_session_room_is_waiting() ?
            TR_MULTIPLAYER_LOBBY_ROOM_CODE_WAITING : TR_MULTIPLAYER_LOBBY_ROOM_CODE_HELP, y, FONT_NORMAL_BLACK);
    } else {
        y += draw_centered_text(TR_MULTIPLAYER_LOBBY_NO_ROOM_CODE, y, FONT_NORMAL_BLACK);
    }
    y += 10;

    if (*data.addresses) {
        const uint8_t *addresses = string_from_ascii(data.addresses);
        int lines = text_measure_multiline(addresses, TEXT_WIDTH - 32, FONT_NORMAL_WHITE, 0);
        int height_blocks = (lines * 16 + 16 + BLOCK_SIZE - 1) / BLOCK_SIZE;
        y += draw_centered_text(TR_MULTIPLAYER_LOBBY_ADDRESSES, y, FONT_NORMAL_BLACK) + 2;
        inner_panel_draw(TEXT_X, y, TEXT_WIDTH / BLOCK_SIZE, height_blocks);
        text_draw_multiline(addresses, TEXT_X + 16, y + 9, TEXT_WIDTH - 32, 1, FONT_NORMAL_WHITE, 0);
        y += height_blocks * BLOCK_SIZE + 12;
        y += draw_centered_text(TR_MULTIPLAYER_LOBBY_ADDRESS_HELP, y, FONT_NORMAL_BLACK);
    } else {
        y += draw_centered_text(TR_MULTIPLAYER_LOBBY_NO_ADDRESSES, y, FONT_NORMAL_RED);
    }
    y += 12;
    graphics_draw_inset_rect(TEXT_X, y, TEXT_WIDTH, 2, COLOR_INSET_DARK, COLOR_INSET_LIGHT);
    y += 16;
    draw_centered_text(TR_MULTIPLAYER_LOBBY_HOST_NEXT_STEP, y, FONT_NORMAL_BLACK);
}

static void draw_waiting_background(void)
{
    int y = 168;
    y += draw_centered_text(TR_MULTIPLAYER_LOBBY_WAITING, y, FONT_NORMAL_BLACK) + 12;
    draw_centered_text(TR_MULTIPLAYER_LOBBY_WAITING_HINT, y, FONT_NORMAL_BLACK);
}

static void draw_background(void)
{
    graphics_reset_dialog();
    graphics_reset_clip_rectangle();
    image_draw_fullscreen_background(image_group(GROUP_INTERMEZZO_BACKGROUND));

    graphics_in_dialog();
    outer_panel_draw(PANEL_X, PANEL_Y, PANEL_WIDTH_BLOCKS, PANEL_HEIGHT_BLOCKS);
    lang_text_draw_centered(CUSTOM_TRANSLATION, TR_MULTIPLAYER_LOBBY_TITLE, PANEL_X, PANEL_Y + 12, PANEL_WIDTH,
        FONT_LARGE_BLACK);
    switch (data.view) {
        case VIEW_SETUP:
            draw_setup_background();
            break;
        case VIEW_HOSTING:
            draw_hosting_background();
            break;
        case VIEW_WAITING:
            draw_waiting_background();
            break;
    }
    graphics_reset_dialog();
}

static generic_button *view_buttons(unsigned int *num_buttons)
{
    switch (data.view) {
        case VIEW_HOSTING:
            *num_buttons = sizeof(hosting_buttons) / sizeof(generic_button);
            return hosting_buttons;
        case VIEW_WAITING:
            *num_buttons = sizeof(waiting_buttons) / sizeof(generic_button);
            return waiting_buttons;
        case VIEW_SETUP:
        default:
            *num_buttons = sizeof(setup_buttons) / sizeof(generic_button);
            return setup_buttons;
    }
}

static void draw_foreground(void)
{
    graphics_in_dialog();

    if (data.view == VIEW_SETUP) {
        draw_field(&name_input, data.typing && data.field == FIELD_NAME);
        draw_field(&address_input, data.typing && data.field == FIELD_ADDRESS);
    }

    unsigned int num_buttons;
    const generic_button *buttons = view_buttons(&num_buttons);
    for (unsigned int i = 0; i < num_buttons; i++) {
        const generic_button *button = &buttons[i];
        large_label_draw_custom_size(button->x, button->y, button->width, button->height);
        if (data.focus_button_id == i + 1 && !data.connecting_frames) {
            graphics_shade_rect(button->x, button->y, button->width, button->height, 2);
        }
        lang_text_draw_centered(CUSTOM_TRANSLATION, button->parameter1, button->x, button->y + 8, button->width,
            FONT_NORMAL_GREEN);
    }

    graphics_reset_dialog();

    if (data.view == VIEW_HOSTING) {
        // Somebody joined or left, or the network of this computer changed
        if (data.players_drawn != multiplayer_session_num_players()) {
            window_request_refresh();
        }
        if (time_get_millis() - data.addresses_checked_at > ADDRESS_REFRESH_MS) {
            refresh_addresses();
        }
    }
}

static void handle_input(const mouse *m, const hotkeys *h)
{
    if (!follow_session()) {
        return;
    }
    if (data.connecting_frames) {
        // The frame that says "Connecting..." has to be on screen before the game stops to connect
        if (++data.connecting_frames > 2) {
            join_now();
        }
        return;
    }
    int accepted = data.typing && input_box_is_accepted();
    if (data.ignore_input_frames) {
        data.ignore_input_frames--;
        return;
    }
    const mouse *m_dialog = mouse_in_dialog(m);
    if (data.view == VIEW_SETUP) {
        if (data.typing && input_box_handle_mouse(m_dialog, field_box(data.field))) {
            return;
        }
        lobby_field other = data.field == FIELD_NAME ? FIELD_ADDRESS : FIELD_NAME;
        if (m_dialog->left.went_up && is_inside_field(m_dialog, field_box(other))) {
            type_in_field(other);
            return;
        }
    }
    unsigned int num_buttons;
    generic_button *buttons = view_buttons(&num_buttons);
    if (generic_buttons_handle_mouse(m_dialog, 0, 0, buttons, num_buttons, &data.focus_button_id)) {
        return;
    }
    if (input_go_back_requested(m, h)) {
        close_window();
        return;
    }
    if (accepted && data.view == VIEW_SETUP) {
        // Enter in the name field moves on to the address, Enter in the address field joins
        if (data.field == FIELD_NAME) {
            type_in_field(FIELD_ADDRESS);
        } else {
            button_join(0);
        }
    }
}

void window_multiplayer_lobby_show(void)
{
    window_type window = {
        WINDOW_MULTIPLAYER_LOBBY,
        draw_background,
        draw_foreground,
        handle_input
    };
    stop_typing();
    data.has_message = 0;
    data.connecting_frames = 0;
    data.ignore_input_frames = 0;
    data.addresses[0] = 0;
    load_field(CONFIG_STRING_MP_PLAYER_NAME, data.name, sizeof(data.name), NAME_CHARS);
    load_field(CONFIG_STRING_MP_HOST_ADDRESS, data.address, sizeof(data.address), ADDRESS_CHARS);
    address_input.placeholder = translation_for(TR_MULTIPLAYER_LOBBY_ADDRESS_EXAMPLE);
    window_show(&window);
    enter_view(view_of_session());
}
