#include "main_menu.h"

#include "assets/assets.h"
#include "core/calc.h"
#include "core/config.h"
#include "core/string.h"
#include "editor/editor.h"
#include "game/campaign.h"
#include "game/game.h"
#include "game/system.h"
#include "graphics/generic_button.h"
#include "graphics/graphics.h"
#include "graphics/image.h"
#include "graphics/image_button.h"
#include "graphics/lang_text.h"
#include "graphics/panel.h"
#include "graphics/screenshot.h"
#include "graphics/text.h"
#include "graphics/screen.h"
#include "graphics/weather.h"
#include "graphics/window.h"
#include "multiplayer/session.h"
#include "multiplayer/update.h"
#include "sound/music.h"
#include "window/cck_selection.h"
#include "window/config.h"
#include "window/editor/map.h"
#include "window/file_dialog.h"
#include "window/multiplayer_lobby.h"
#include "window/multiplayer_update.h"
#include "window/plain_message_dialog.h"
#include "window/popup_dialog.h"
#include "window/select_campaign.h"
#include "window/video.h"

#include <stdio.h>

#define MAX_BUTTONS 7

#define PANEL_HEIGHT_BLOCKS 23
#define COOP_STATUS_Y 382

enum {
    BUTTON_NEW_CAREER = 1,
    BUTTON_LOAD_GAME = 2,
    BUTTON_CITY_CONSTRUCTION_KIT = 3,
    BUTTON_EDITOR = 4,
    BUTTON_OPTIONS = 5,
    BUTTON_EXIT = 6,
    BUTTON_COOP = 7
};

static void button_click(const generic_button *button);

static struct {
    unsigned int focus_button_id;
    int logo_image_id;
    int coop_status_drawn;
    int update_offered;
    int automatic_update;
} data;

static generic_button buttons[] = {
    {192, 130, 256, 25, button_click, 0, BUTTON_NEW_CAREER},
    {192, 166, 256, 25, button_click, 0, BUTTON_LOAD_GAME},
    {192, 202, 256, 25, button_click, 0, BUTTON_CITY_CONSTRUCTION_KIT},
    {192, 238, 256, 25, button_click, 0, BUTTON_COOP},
    {192, 274, 256, 25, button_click, 0, BUTTON_EDITOR},
    {192, 310, 256, 25, button_click, 0, BUTTON_OPTIONS},
    {192, 346, 256, 25, button_click, 0, BUTTON_EXIT},
};

// Text of each button, in the order of the buttons above
static const struct {
    int group;
    int number;
} button_texts[MAX_BUTTONS] = {
    {CUSTOM_TRANSLATION, TR_MAIN_MENU_SELECT_CAMPAIGN},
    {30, 2},
    {30, 3},
    {CUSTOM_TRANSLATION, TR_MULTIPLAYER_MAIN_MENU_BUTTON},
    {9, 8},
    {2, 0},
    {30, 5},
};

// What the co-op game is doing, as one number: 0 when there is none. The menu shows a line about it.
static int coop_status(void)
{
    if (!multiplayer_session_is_active()) {
        return 0;
    }
    if (multiplayer_session_role() == MULTIPLAYER_ROLE_HOST) {
        return multiplayer_session_num_players();
    }
    return -1;
}

static void draw_coop_status(int status)
{
    if (status > 1) {
        text_draw_label_and_number_centered(translation_for(TR_MULTIPLAYER_MAIN_MENU_HOSTING), status, "",
            162, COOP_STATUS_Y, 320, FONT_NORMAL_BLACK, 0);
    } else {
        lang_text_draw_centered(CUSTOM_TRANSLATION,
            status == 1 ? TR_MULTIPLAYER_MAIN_MENU_HOSTING_ALONE : TR_MULTIPLAYER_MAIN_MENU_WAITING,
            162, COOP_STATUS_Y, 320, FONT_NORMAL_BLACK);
    }
}

static void draw_version_string(void)
{
    // "Co-op version 2 - Augustus v4.0.0...": the first number is what the players compare
    uint8_t version_string[160];
    uint8_t *end = string_copy(translation_for(TR_MULTIPLAYER_MAIN_MENU_VERSION), version_string, 60);
    char numbers[100];
    snprintf(numbers, sizeof(numbers), " %d - Augustus v%.70s", multiplayer_update_this_release(), system_version());
    string_copy(string_from_ascii(numbers), end, 99);
    int text_y = screen_height() - 54;

    int text_width = text_get_width(version_string, FONT_NORMAL_GREEN);
    int width = calc_value_in_step(text_width + 20, 16);

    inner_panel_draw(20, text_y, width / 16, 2);
    text_draw_centered(version_string, 20, text_y + 11, width, FONT_NORMAL_GREEN, 0);
}

static void draw_background(void)
{
    graphics_reset_dialog();
    graphics_reset_clip_rectangle();
    image_draw_fullscreen_background(image_group(GROUP_INTERMEZZO_BACKGROUND));

    if (!window_is(WINDOW_FILE_DIALOG)) {
        graphics_in_dialog();
        // A line about the co-op game goes under the buttons while there is one
        data.coop_status_drawn = coop_status();
        outer_panel_draw(162, 32, 20, PANEL_HEIGHT_BLOCKS + (data.coop_status_drawn ? 1 : 0));
        if (!data.logo_image_id) {
            data.logo_image_id = assets_get_image_id("UI", "Main Menu Banner");
        }
        image_draw(data.logo_image_id, 176, 50, COLOR_MASK_NONE, SCALE_NONE);
        if (data.coop_status_drawn) {
            draw_coop_status(data.coop_status_drawn);
        }
        graphics_reset_dialog();
        draw_version_string();
    }
}

static void draw_foreground(void)
{
    graphics_in_dialog();

    for (unsigned int i = 0; i < MAX_BUTTONS; i++) {
        large_label_draw_custom_size(buttons[i].x, buttons[i].y, buttons[i].width, buttons[i].height);
        if (data.focus_button_id == i + 1) {
            graphics_shade_rect(buttons[i].x, buttons[i].y, buttons[i].width, buttons[i].height, 2);
            // if buttons are replaced with complex_button structures, the shading should be drawn there
        }
    }

    for (unsigned int i = 0; i < MAX_BUTTONS; i++) {
        lang_text_draw_centered(button_texts[i].group, button_texts[i].number,
            buttons[i].x, buttons[i].y + 7, buttons[i].width, FONT_NORMAL_GREEN);
    }

    graphics_reset_dialog();

    if (data.coop_status_drawn != coop_status()) {
        // Somebody joined or left, or the co-op game ended
        window_request_refresh();
    }
}

// A newer release of the co-op version is offered once per run, and never in the middle of a co-op game
static int offer_update(void)
{
    if (data.update_offered || multiplayer_session_is_active() || !window_is(WINDOW_MAIN_MENU)) {
        return 0;
    }
    if (multiplayer_update_poll() != MULTIPLAYER_UPDATE_AVAILABLE) {
        return 0;
    }
    data.update_offered = 1;
    if (data.automatic_update) {
        // A picture of the main menu as it is just before the offer, for checking the version line
        graphics_save_screenshot(SCREENSHOT_DISPLAY);
    }
    window_multiplayer_update_show(data.automatic_update);
    return 1;
}

static void handle_input(const mouse *m, const hotkeys *h)
{
    if (offer_update()) {
        return;
    }
    const mouse *m_dialog = mouse_in_dialog(m);
    if (generic_buttons_handle_mouse(m_dialog, 0, 0, buttons, MAX_BUTTONS, &data.focus_button_id)) {
        return;
    }
    if (h->close_pressed) {
        hotkey_handle_escape();
    }
    if (h->load_file) {
        window_file_dialog_show(FILE_TYPE_SAVED_GAME, FILE_DIALOG_LOAD);
    }
}

static void confirm_exit(int accepted, int checked)
{
    if (accepted) {
        system_exit();
    }
}

static void button_click(const generic_button *button)
{
    int type = button->parameter1;

    if (type == BUTTON_NEW_CAREER) {
        window_select_campaign_show();
    } else if (type == BUTTON_LOAD_GAME) {
        window_file_dialog_show(FILE_TYPE_SAVED_GAME, FILE_DIALOG_LOAD);
    } else if (type == BUTTON_CITY_CONSTRUCTION_KIT) {
        window_cck_selection_show();
    } else if (type == BUTTON_COOP) {
        window_multiplayer_lobby_show();
    } else if (type == BUTTON_EDITOR) {
        if (!editor_is_present() || !game_init_editor()) {
            window_plain_message_dialog_show(
                TR_NO_EDITOR_TITLE, TR_NO_EDITOR_MESSAGE, 1);
        } else {
            if (config_get(CONFIG_UI_SHOW_INTRO_VIDEO)) window_video_show("map_intro.smk", window_editor_map_show);
            sound_music_play_editor();
        }
    } else if (type == BUTTON_OPTIONS) {
        window_config_show(CONFIG_FIRST_PAGE, 0, 1);
    } else if (type == BUTTON_EXIT) {
        window_popup_dialog_show(POPUP_DIALOG_QUIT, confirm_exit, 1);
    }
}

void window_main_menu_set_automatic_update(int automatic)
{
    data.automatic_update = automatic;
}

void window_main_menu_show(int restart_music)
{
    multiplayer_session_on_main_menu();
    if (restart_music) {
        sound_music_play_intro();
    }
    weather_reset();
    game_campaign_clear();
    window_type window = {
        WINDOW_MAIN_MENU,
        draw_background,
        draw_foreground,
        handle_input
    };
    window_show(&window);
}
