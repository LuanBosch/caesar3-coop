#include "orientation.h"

#include "city/view.h"
#include "city/warning.h"
#include "core/direction.h"
#include "map/orientation.h"
#include "multiplayer/command.h"
#include "multiplayer/session.h"
#include "widget/minimap.h"

static int warning_slot;

static void rotate_left(void)
{
    city_view_rotate_left();
    map_orientation_change(0);
    widget_minimap_invalidate();
    warning_slot = city_warning_show(WARNING_ORIENTATION, warning_slot);
}

static void rotate_right(void)
{
    city_view_rotate_right();
    map_orientation_change(1);
    widget_minimap_invalidate();
    warning_slot = city_warning_show(WARNING_ORIENTATION, warning_slot);
}

static void rotate_north(void)
{
    switch (city_view_orientation()) {
        case DIR_2_RIGHT:
            city_view_rotate_right();
            map_orientation_change(1);
            break;
        case DIR_4_BOTTOM:
            city_view_rotate_left();
            map_orientation_change(0);
            // fallthrough
        case DIR_6_LEFT:
            city_view_rotate_left();
            map_orientation_change(0);
            break;
        default: // already north
            return;
    }
    widget_minimap_invalidate();
    warning_slot = city_warning_show(WARNING_ORIENTATION, warning_slot);
}

void game_orientation_execute_rotation(int direction)
{
    switch (direction) {
        case GAME_ORIENTATION_ROTATE_LEFT:
            rotate_left();
            break;
        case GAME_ORIENTATION_ROTATE_RIGHT:
            rotate_right();
            break;
        case GAME_ORIENTATION_ROTATE_NORTH:
            rotate_north();
            break;
        default:
            break;
    }
}

static void request_rotation(int direction)
{
    if (multiplayer_session_is_active()) {
        // Co-op: the direction the map is turned to is part of the city that all players share
        int32_t param = direction;
        multiplayer_command_issue(MULTIPLAYER_COMMAND_ROTATE_MAP, 1, &param);
    } else {
        game_orientation_execute_rotation(direction);
    }
}

void game_orientation_rotate_left(void)
{
    request_rotation(GAME_ORIENTATION_ROTATE_LEFT);
}

void game_orientation_rotate_right(void)
{
    request_rotation(GAME_ORIENTATION_ROTATE_RIGHT);
}

void game_orientation_rotate_north(void)
{
    request_rotation(GAME_ORIENTATION_ROTATE_NORTH);
}
