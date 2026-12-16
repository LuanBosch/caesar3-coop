#include "multiplayer_update.h"

#include "core/image_group.h"
#include "core/string.h"
#include "game/system.h"
#include "graphics/generic_button.h"
#include "graphics/graphics.h"
#include "graphics/image.h"
#include "graphics/lang_text.h"
#include "graphics/panel.h"
#include "graphics/screenshot.h"
#include "graphics/text.h"
#include "graphics/window.h"
#include "input/input.h"
#include "multiplayer/update.h"
#include "translation/translation.h"
#include "window/main_menu.h"

#include <stdio.h>
#include <string.h>

// All positions are inside the 640x480 dialog area
#define PANEL_X 64
#define PANEL_Y 104
#define PANEL_WIDTH_BLOCKS 32
#define PANEL_HEIGHT_BLOCKS 17
#define PANEL_WIDTH (PANEL_WIDTH_BLOCKS * BLOCK_SIZE)
#define TEXT_X 96
#define TEXT_WIDTH 448
#define TEXT_Y 164
#define BAR_X 128
#define BAR_Y 262
#define BAR_WIDTH 384
#define BAR_HEIGHT 18

#define BUTTON_WIDTH 200
#define BUTTON_HEIGHT 26
#define BUTTON_LEFT_X 104
#define BUTTON_RIGHT_X 336
#define BUTTON_CENTER_X 220
#define BUTTON_Y 326

#define TEXT_MAX 400
// The picture of "the game closes now" has to reach the screen before the game closes
#define FRAMES_BEFORE_INSTALL 20
// An automatic run stays in every view long enough for its picture to get a file name of its own
#define AUTOMATIC_FRAMES_IN_VIEW 150

typedef enum {
    VIEW_OFFER,           // a newer release exists and can be installed from here
    VIEW_OFFER_BY_HAND,   // it exists, but this program cannot replace itself where it is
    VIEW_DOWNLOADING,
    VIEW_INSTALLING,
    VIEW_DOWNLOAD_FAILED,
    VIEW_INSTALL_FAILED
} update_view;

static void button_update(const generic_button *button);
static void button_later(const generic_button *button);
static void button_cancel(const generic_button *button);
static void button_download_page(const generic_button *button);

static generic_button offer_buttons[] = {
    {BUTTON_LEFT_X, BUTTON_Y, BUTTON_WIDTH, BUTTON_HEIGHT, button_update, 0, TR_MULTIPLAYER_UPDATE_BUTTON_NOW},
    {BUTTON_RIGHT_X, BUTTON_Y, BUTTON_WIDTH, BUTTON_HEIGHT, button_later, 0, TR_MULTIPLAYER_UPDATE_BUTTON_LATER},
};

static generic_button by_hand_buttons[] = {
    {BUTTON_LEFT_X, BUTTON_Y, BUTTON_WIDTH, BUTTON_HEIGHT, button_download_page, 0,
        TR_MULTIPLAYER_UPDATE_BUTTON_PAGE},
    {BUTTON_RIGHT_X, BUTTON_Y, BUTTON_WIDTH, BUTTON_HEIGHT, button_later, 0, TR_MULTIPLAYER_UPDATE_BUTTON_LATER},
};

static generic_button downloading_buttons[] = {
    {BUTTON_CENTER_X, BUTTON_Y, BUTTON_WIDTH, BUTTON_HEIGHT, button_cancel, 0, TR_MULTIPLAYER_UPDATE_BUTTON_CANCEL},
};

static generic_button failed_buttons[] = {
    {BUTTON_LEFT_X, BUTTON_Y, BUTTON_WIDTH, BUTTON_HEIGHT, button_update, 0, TR_MULTIPLAYER_UPDATE_BUTTON_AGAIN},
    {BUTTON_RIGHT_X, BUTTON_Y, BUTTON_WIDTH, BUTTON_HEIGHT, button_later, 0, TR_MULTIPLAYER_UPDATE_BUTTON_LATER},
};

static struct {
    update_view view;
    unsigned int focus_button_id;
    int frames_in_view;
    int progress_drawn_kb;
    int automatic;
    int pictures_taken;
} data;

static void enter_view(update_view view)
{
    data.view = view;
    data.focus_button_id = 0;
    data.frames_in_view = 0;
    data.progress_drawn_kb = -1;
    window_request_refresh();
}

static void close_window(void)
{
    window_main_menu_show(0);
}

static void button_update(const generic_button *button)
{
    multiplayer_update_start_download();
    enter_view(multiplayer_update_get_state() == MULTIPLAYER_UPDATE_DOWNLOADING ?
        VIEW_DOWNLOADING : VIEW_DOWNLOAD_FAILED);
}

static void button_later(const generic_button *button)
{
    close_window();
}

static void button_cancel(const generic_button *button)
{
    multiplayer_update_cancel_download();
    close_window();
}

static void button_download_page(const generic_button *button)
{
    multiplayer_update_open_download_page();
    close_window();
}

static generic_button *view_buttons(unsigned int *num_buttons)
{
    switch (data.view) {
        case VIEW_OFFER:
            *num_buttons = sizeof(offer_buttons) / sizeof(generic_button);
            return offer_buttons;
        case VIEW_OFFER_BY_HAND:
        case VIEW_INSTALL_FAILED:
            *num_buttons = sizeof(by_hand_buttons) / sizeof(generic_button);
            return by_hand_buttons;
        case VIEW_DOWNLOADING:
            *num_buttons = sizeof(downloading_buttons) / sizeof(generic_button);
            return downloading_buttons;
        case VIEW_DOWNLOAD_FAILED:
            *num_buttons = sizeof(failed_buttons) / sizeof(generic_button);
            return failed_buttons;
        case VIEW_INSTALLING:
        default:
            *num_buttons = 0;
            return offer_buttons;
    }
}

// The text of a key with %1 and %2 replaced by two numbers
static const uint8_t *text_with_numbers(translation_key key, int first, int second)
{
    static uint8_t text[TEXT_MAX];
    const uint8_t *source = translation_for(key);
    int length = 0;
    while (*source && length < TEXT_MAX - 12) {
        if (source[0] == '%' && (source[1] == '1' || source[1] == '2')) {
            char number[12];
            snprintf(number, sizeof(number), "%d", source[1] == '1' ? first : second);
            for (const char *c = number; *c; c++) {
                text[length++] = (uint8_t) *c;
            }
            source += 2;
        } else {
            text[length++] = *source++;
        }
    }
    text[length] = 0;
    return text;
}

static int draw_paragraph(const uint8_t *text, int y)
{
    return text_draw_multiline(text, TEXT_X, y, TEXT_WIDTH, 1, FONT_NORMAL_BLACK, 0) + 10;
}

static void draw_progress(void)
{
    int done_kb;
    int total_kb;
    multiplayer_update_get_progress(&done_kb, &total_kb);
    data.progress_drawn_kb = done_kb;
    // Megabytes, rounded; the bar is only drawn when the size of the download is known
    int done_mb = (done_kb + 512) / 1024;
    int total_mb = (total_kb + 512) / 1024;
    const uint8_t *line = total_kb > 0 ?
        text_with_numbers(TR_MULTIPLAYER_UPDATE_PROGRESS, done_mb, total_mb) :
        text_with_numbers(TR_MULTIPLAYER_UPDATE_PROGRESS_NO_TOTAL, done_mb, 0);
    text_draw_centered(line, TEXT_X, BAR_Y - 26, TEXT_WIDTH, FONT_NORMAL_BLACK, 0);
    if (total_kb > 0) {
        int filled = (int) ((long long) (BAR_WIDTH - 4) * (done_kb > total_kb ? total_kb : done_kb) / total_kb);
        graphics_draw_inset_rect(BAR_X, BAR_Y, BAR_WIDTH, BAR_HEIGHT, COLOR_INSET_DARK, COLOR_INSET_LIGHT);
        if (filled > 0) {
            graphics_fill_rect(BAR_X + 2, BAR_Y + 2, filled, BAR_HEIGHT - 4, COLOR_FONT_GREEN);
        }
    }
}

static void draw_background(void)
{
    graphics_reset_dialog();
    graphics_reset_clip_rectangle();
    image_draw_fullscreen_background(image_group(GROUP_INTERMEZZO_BACKGROUND));

    graphics_in_dialog();
    outer_panel_draw(PANEL_X, PANEL_Y, PANEL_WIDTH_BLOCKS, PANEL_HEIGHT_BLOCKS);
    lang_text_draw_centered(CUSTOM_TRANSLATION, TR_MULTIPLAYER_UPDATE_TITLE, PANEL_X, PANEL_Y + 16, PANEL_WIDTH,
        FONT_LARGE_BLACK);

    int newest = multiplayer_update_newest_release();
    int mine = multiplayer_update_this_release();
    int y = TEXT_Y;
    switch (data.view) {
        case VIEW_OFFER:
            y += draw_paragraph(text_with_numbers(TR_MULTIPLAYER_UPDATE_OFFER, newest, mine), y);
            y += draw_paragraph(translation_for(TR_MULTIPLAYER_UPDATE_OFFER_HOW), y);
            draw_paragraph(translation_for(TR_MULTIPLAYER_UPDATE_OFFER_EVERYBODY), y);
            break;
        case VIEW_OFFER_BY_HAND:
            y += draw_paragraph(text_with_numbers(TR_MULTIPLAYER_UPDATE_OFFER, newest, mine), y);
            draw_paragraph(translation_for(TR_MULTIPLAYER_UPDATE_BY_HAND), y);
            break;
        case VIEW_DOWNLOADING:
            draw_paragraph(text_with_numbers(TR_MULTIPLAYER_UPDATE_DOWNLOADING, newest, mine), y);
            draw_progress();
            break;
        case VIEW_INSTALLING:
            y += 24;
            draw_paragraph(translation_for(TR_MULTIPLAYER_UPDATE_INSTALLING), y);
            break;
        case VIEW_DOWNLOAD_FAILED:
            draw_paragraph(translation_for(TR_MULTIPLAYER_UPDATE_DOWNLOAD_FAILED), y);
            break;
        case VIEW_INSTALL_FAILED:
            draw_paragraph(translation_for(TR_MULTIPLAYER_UPDATE_INSTALL_FAILED), y);
            break;
    }
    graphics_reset_dialog();
}

static void draw_foreground(void)
{
    graphics_in_dialog();
    unsigned int num_buttons;
    const generic_button *buttons = view_buttons(&num_buttons);
    for (unsigned int i = 0; i < num_buttons; i++) {
        const generic_button *button = &buttons[i];
        large_label_draw_custom_size(button->x, button->y, button->width, button->height);
        if (data.focus_button_id == i + 1) {
            graphics_shade_rect(button->x, button->y, button->width, button->height, 2);
        }
        lang_text_draw_centered(CUSTOM_TRANSLATION, button->parameter1, button->x, button->y + 8, button->width,
            FONT_NORMAL_GREEN);
    }
    graphics_reset_dialog();
}

static void take_picture(int number)
{
    if (data.automatic && data.pictures_taken < number) {
        data.pictures_taken = number;
        graphics_save_screenshot(SCREENSHOT_DISPLAY);
    }
}

static void handle_input(const mouse *m, const hotkeys *h)
{
    data.frames_in_view++;
    multiplayer_update_state state = multiplayer_update_poll();

    if (data.view == VIEW_DOWNLOADING) {
        if (state == MULTIPLAYER_UPDATE_READY && (!data.automatic || data.frames_in_view >= AUTOMATIC_FRAMES_IN_VIEW)) {
            enter_view(VIEW_INSTALLING);
            return;
        }
        if (state == MULTIPLAYER_UPDATE_READY) {
            if (data.frames_in_view == AUTOMATIC_FRAMES_IN_VIEW / 2) {
                window_request_refresh();
            }
            if (data.frames_in_view == AUTOMATIC_FRAMES_IN_VIEW / 2 + 5) {
                take_picture(2);
            }
            return;
        }
        if (state != MULTIPLAYER_UPDATE_DOWNLOADING) {
            enter_view(VIEW_DOWNLOAD_FAILED);
            return;
        }
        int done_kb;
        int total_kb;
        multiplayer_update_get_progress(&done_kb, &total_kb);
        if (done_kb != data.progress_drawn_kb) {
            window_request_refresh();
        }
        if (done_kb > 0 && data.frames_in_view > AUTOMATIC_FRAMES_IN_VIEW / 2) {
            take_picture(2);
        }
    } else if (data.view == VIEW_INSTALLING) {
        if (data.frames_in_view == AUTOMATIC_FRAMES_IN_VIEW / 2) {
            take_picture(3);
        }
        if (data.frames_in_view == (data.automatic ? AUTOMATIC_FRAMES_IN_VIEW : FRAMES_BEFORE_INSTALL)) {
            if (multiplayer_update_install()) {
                system_exit();
            } else {
                enter_view(VIEW_INSTALL_FAILED);
            }
        }
        return;
    } else if (data.automatic && data.view == VIEW_OFFER) {
        if (data.frames_in_view == AUTOMATIC_FRAMES_IN_VIEW / 2) {
            take_picture(1);
        }
        if (data.frames_in_view == AUTOMATIC_FRAMES_IN_VIEW) {
            button_update(0);
            return;
        }
    }

    const mouse *m_dialog = mouse_in_dialog(m);
    unsigned int num_buttons;
    generic_button *buttons = view_buttons(&num_buttons);
    if (num_buttons && generic_buttons_handle_mouse(m_dialog, 0, 0, buttons, num_buttons, &data.focus_button_id)) {
        return;
    }
    if (input_go_back_requested(m, h)) {
        if (data.view == VIEW_DOWNLOADING) {
            button_cancel(0);
        } else {
            close_window();
        }
    }
}

void window_multiplayer_update_show(int automatic)
{
    window_type window = {
        WINDOW_MULTIPLAYER_UPDATE,
        draw_background,
        draw_foreground,
        handle_input
    };
    data.automatic = automatic;
    data.pictures_taken = 0;
    window_show(&window);
    enter_view(multiplayer_update_can_install_here() ? VIEW_OFFER : VIEW_OFFER_BY_HAND);
}
