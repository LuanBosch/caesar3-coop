#include "command.h"

#include "building/building.h"
#include "building/count.h"
#include "building/type.h"
#include "city/finance.h"
#include "city/resource.h"
#include "core/log.h"
#include "core/string.h"
#include "core/time.h"
#include "multiplayer/feed.h"
#include "figuretype/animal.h"
#include "game/orientation.h"
#include "graphics/window.h"
#include "city/warning.h"
#include "map/grid.h"
#include "multiplayer/call.h"
#include "multiplayer/players.h"
#include "multiplayer/session.h"
#include "widget/minimap.h"

#include <stdio.h>
#include <string.h>

#define BUILD_ORDER_PARAMS 12
#define NUDGE_MEMORY 16
#define NUDGE_REPEAT_MS 1000
#define NUDGE_MAX_BUILDING_SIZE 7

static int current_player = -1;
static int builds_executed;
static int builds_completed;

void multiplayer_command_issue_animal_nudge(int building_grid_offset, int animal_grid_offset, int building_size)
{
    // The screen asks again on every frame for as long as the animal stands there
    static struct {
        int animal_grid_offset;
        time_millis asked_at;
    } recent[NUDGE_MEMORY];
    static int next;

    time_millis now = time_get_millis();
    for (int i = 0; i < NUDGE_MEMORY; i++) {
        if (recent[i].asked_at && recent[i].animal_grid_offset == animal_grid_offset &&
            now - recent[i].asked_at < NUDGE_REPEAT_MS) {
            return;
        }
    }
    recent[next].animal_grid_offset = animal_grid_offset;
    recent[next].asked_at = now ? now : 1;
    next = (next + 1) % NUDGE_MEMORY;

    int32_t params[3];
    params[0] = building_grid_offset;
    params[1] = animal_grid_offset;
    params[2] = building_size;
    multiplayer_command_issue(MULTIPLAYER_COMMAND_NUDGE_ANIMAL, 3, params);
}

void multiplayer_command_issue_build(const building_construction_order *order)
{
    int32_t params[BUILD_ORDER_PARAMS];
    params[0] = order->type;
    params[1] = order->x_start;
    params[2] = order->y_start;
    params[3] = order->x_end;
    params[4] = order->y_end;
    params[5] = order->rotation;
    params[6] = order->extra_rotation;
    params[7] = order->road_orientation;
    params[8] = order->view_orientation;
    params[9] = order->confirm_fort;
    params[10] = order->confirm_bridge;
    params[11] = order->confirm_monument;
    multiplayer_command_issue(MULTIPLAYER_COMMAND_BUILD, BUILD_ORDER_PARAMS, params);
}

static void order_from_params(building_construction_order *order, const int32_t *p)
{
    order->type = p[0];
    order->x_start = p[1];
    order->y_start = p[2];
    order->x_end = p[3];
    order->y_end = p[4];
    order->rotation = p[5];
    order->extra_rotation = p[6];
    order->road_orientation = p[7];
    order->view_orientation = p[8];
    order->confirm_fort = p[9];
    order->confirm_bridge = p[10];
    order->confirm_monument = p[11];
}

static void execute_build(const multiplayer_command *command)
{
    if (command->num_params < BUILD_ORDER_PARAMS) {
        return;
    }
    building_construction_order order;
    order_from_params(&order, command->params);
    builds_executed++;
    // Whether a monument can be built depends on a list of resources that is otherwise only refreshed
    // by windows a player opens. Every computer has to reach the same answer, so it is refreshed here.
    city_resource_determine_available(1);
    int by_another_player = multiplayer_session_is_active() && command->player != multiplayer_session_local_player();
    int is_building = order.type != BUILDING_CLEAR_LAND && order.type != BUILDING_REPAIR_LAND;
    int before = by_another_player && is_building ? building_count_total(order.type) : 0;
    if (building_construction_execute_order(&order, command->player == multiplayer_session_local_player())) {
        builds_completed++;
        if (by_another_player && is_building) {
            // The other players read what this one built. Roads, walls and the like are no buildings
            // that can be counted: for those the line only names them.
            int made = building_count_total(order.type) - before;
            multiplayer_feed_note_built(command->player, order.type, made > 0 ? made : 0);
        }
    }
    widget_minimap_invalidate();
}

int multiplayer_command_is_acceptable_from_player(const multiplayer_command *command, int allow_test_commands)
{
    const int32_t *p = command->params;
    switch (command->type) {
        case MULTIPLAYER_COMMAND_ADD_MONEY:
            // Nothing a player can do in a co-op game sends this: it exists for the tests
            return allow_test_commands && command->num_params == 1 && p[0] >= -10000 && p[0] <= 10000;
        case MULTIPLAYER_COMMAND_TEST_SPLIT_CITY:
            return allow_test_commands && (command->num_params == 1 || command->num_params == 2) &&
                p[0] >= 1 && p[0] < MULTIPLAYER_SEATS;
        case MULTIPLAYER_COMMAND_BUILD: {
            if (command->num_params != BUILD_ORDER_PARAMS) {
                return 0;
            }
            building_construction_order order;
            order_from_params(&order, p);
            return building_construction_order_is_well_formed(&order);
        }
        case MULTIPLAYER_COMMAND_ROTATE_MAP:
            return command->num_params == 1 && p[0] >= GAME_ORIENTATION_ROTATE_LEFT &&
                p[0] <= GAME_ORIENTATION_ROTATE_NORTH;
        case MULTIPLAYER_COMMAND_NUDGE_ANIMAL:
            return command->num_params == 3 && p[2] >= 1 && p[2] <= NUDGE_MAX_BUILDING_SIZE;
        case MULTIPLAYER_COMMAND_CALL:
            return multiplayer_call_is_well_formed(p, command->num_params);
        default:
            return 0;
    }
}

void multiplayer_command_get_build_counts(int *executed, int *completed)
{
    *executed = builds_executed;
    *completed = builds_completed;
}

int multiplayer_command_current_player(void)
{
    return current_player;
}

void multiplayer_command_issue(multiplayer_command_type type, int num_params, const int32_t *params)
{
    multiplayer_command command;
    memset(&command, 0, sizeof(command));
    command.type = type;
    command.player = multiplayer_session_local_player();
    if (num_params > MULTIPLAYER_COMMAND_MAX_PARAMS) {
        num_params = MULTIPLAYER_COMMAND_MAX_PARAMS;
    }
    command.num_params = num_params;
    for (int i = 0; i < num_params; i++) {
        command.params[i] = params[i];
    }
    if (multiplayer_session_is_active()) {
        multiplayer_session_submit_command(&command);
    } else {
        multiplayer_command_execute(&command);
    }
}

void multiplayer_command_execute(const multiplayer_command *command)
{
    const int32_t *p = command->params;
    current_player = command->player;
    int money_is_shared = 0;
    // Warnings are for the player who gave the order
    int by_local_player = command->player == multiplayer_session_local_player();
    city_warning_set_suppressed(!by_local_player);
    switch (command->type) {
        case MULTIPLAYER_COMMAND_ADD_MONEY:
            if (command->num_params >= 1) {
                city_finance_process_console(p[0]);
            }
            break;
        case MULTIPLAYER_COMMAND_TEST_SPLIT_CITY:
            // Tests: two grown towns side by side. Everything east of the middle of the map changes hands.
            if (command->num_params >= 2 && p[1] > 0) {
                // In bands of p[1] tiles, one player after the other: every part of the map shows every colour
                int players = 0;
                for (int i = 0; i < MULTIPLAYER_SEATS; i++) {
                    players += multiplayer_players_get(i)->in_use ? 1 : 0;
                }
                for (int i = 1; players > 0 && i < building_count(); i++) {
                    building *b = building_get(i);
                    if (b->state != BUILDING_STATE_UNUSED) {
                        building *main = building_main(b);
                        b->faction_id = (unsigned char) (((main->x + main->y) / p[1]) % players + 1);
                    }
                }
            } else if (command->num_params >= 1 && p[0] >= 1 && p[0] < MULTIPLAYER_SEATS &&
                multiplayer_players_get(p[0])->in_use) {
                int middle = map_grid_width() / 2;
                for (int i = 1; i < building_count(); i++) {
                    building *b = building_get(i);
                    if (b->state != BUILDING_STATE_UNUSED && building_main(b)->x >= middle) {
                        b->faction_id = (unsigned char) (p[0] + 1);
                    }
                }
            }
            break;
        case MULTIPLAYER_COMMAND_CALL:
            multiplayer_call_execute(p, command->num_params);
            money_is_shared = multiplayer_call_money_is_shared();
            break;
        case MULTIPLAYER_COMMAND_BUILD:
            execute_build(command);
            break;
        case MULTIPLAYER_COMMAND_ROTATE_MAP:
            if (command->num_params >= 1) {
                game_orientation_execute_rotation(p[0]);
                if (!by_local_player && multiplayer_players_get(command->player)->in_use) {
                    // The map turns for everybody: say who did it
                    char text[80];
                    snprintf(text, sizeof(text), "%s turned the map", multiplayer_players_get(command->player)->name);
                    multiplayer_session_show_city_notice(text);
                }
            }
            break;
        case MULTIPLAYER_COMMAND_NUDGE_ANIMAL:
            if (command->num_params >= 3 && map_grid_is_valid_offset(p[0]) && map_grid_is_valid_offset(p[1]) &&
                p[2] >= 1 && p[2] <= NUDGE_MAX_BUILDING_SIZE) {
                figure_animal_try_nudge_at(p[0], p[1], p[2]);
            }
            break;
        default:
            log_error("Multiplayer: unknown command type", 0, command->type);
            break;
    }
    city_warning_set_suppressed(0);
    // What the order cost or earned goes to the purse of the player who gave it
    multiplayer_players_settle_order(command->player, money_is_shared);
    current_player = -1;
    window_invalidate();
}
