#include "call.h"

#include "multiplayer/session.h"

#include "building/building.h"
#include "building/properties.h"
#include "city/military.h"
#include "city/request.h"
#include "city/resource.h"
#include "city/warning.h"
#include "figure/formation.h"
#include "figure/formation_legion.h"
#include "game/resource.h"
#include "map/grid.h"
#include "multiplayer/players.h"
#include "scenario/request.h"

// A legion that can be given orders, or 0
static formation *legion_for_orders(int formation_id)
{
    if (formation_id <= 0 || formation_id >= formation_count()) {
        return 0;
    }
    formation *m = formation_get(formation_id);
    if (!m->in_use || !m->is_legion || m->in_distant_battle || m->cursed_by_mars) {
        return 0;
    }
    // A legion takes its orders from the player who built its fort
    if (!multiplayer_players_may_command(m)) {
        multiplayer_players_say_not_yours(multiplayer_players_owner_of_legion(m), 1);
        return 0;
    }
    return m;
}

// "All legions" are all legions of the player who says it
static void all_own_legions_return_home(void)
{
    for (int i = 1; i < formation_count(); i++) {
        formation *m = formation_get(i);
        if (m->in_use && m->is_legion && !m->is_at_fort && !m->in_distant_battle &&
            multiplayer_players_may_command(m)) {
            formation_legion_return_home(m);
        }
    }
}

static void all_own_legions_return_to_position(void)
{
    for (int i = 1; i < formation_count(); i++) {
        formation *m = formation_get(i);
        if (m->in_use && m->is_legion && multiplayer_players_may_command(m)) {
            formation_legion_return_to_position(m);
        }
    }
}

static int layout_fits_legion(const formation *m, int layout)
{
    switch (layout) {
        case FORMATION_COLUMN:
        case FORMATION_DOUBLE_LINE_1:
        case FORMATION_DOUBLE_LINE_2:
        case FORMATION_SINGLE_LINE_1:
        case FORMATION_SINGLE_LINE_2:
        case FORMATION_MOP_UP:
            return 1;
        case FORMATION_TORTOISE:
            return m->figure_type == FIGURE_FORT_LEGIONARY || m->figure_type == FIGURE_FORT_INFANTRY;
        default:
            return 0;
    }
}

static void request_dispatch(int request_id, int keep_stockpiling)
{
    // Two players may answer the same request in the same moment: only the first one counts
    if (request_id < 0 || !scenario_request_can_comply(request_id)) {
        return;
    }
    const scenario_request *request = scenario_request_get(request_id);
    resource_type resource = request->resource;
    scenario_request_dispatch(request_id);
    if (!keep_stockpiling && resource > RESOURCE_NONE && resource < RESOURCE_MAX &&
        city_resource_is_stockpiled(resource)) {
        city_resource_toggle_stockpiled(resource);
    }
}

static void set_mothballed(int building_id, int type_seen, int mothball)
{
    if (building_id <= 0 || building_id >= building_count()) {
        return;
    }
    building *b = building_main(building_get(building_id));
    if ((b->state != BUILDING_STATE_IN_USE && b->state != BUILDING_STATE_MOTHBALLED) || (int) b->type != type_seen ||
        !model_get_building(b->type)->laborers) {
        return;
    }
    if (!multiplayer_players_may_change(b)) {
        multiplayer_players_say_not_yours(multiplayer_players_owner_of(b), 0);
        return;
    }
    int was_mothballed = b->state == BUILDING_STATE_MOTHBALLED;
    building_mothball_set(b, mothball ? 1 : 0);
    if (multiplayer_call_is_mine() && was_mothballed != (b->state == BUILDING_STATE_MOTHBALLED)) {
        city_warning_show(mothball ? WARNING_DATA_MOTHBALL_ON : WARNING_DATA_MOTHBALL_OFF, NEW_WARNING_SLOT);
    }
}

void multiplayer_call_core_execute(int call, const int32_t *a, int num_args)
{
    formation *m;
    switch (call) {
        case MP_CALL_LEGION_MOVE_TO:
            m = legion_for_orders(a[0]);
            if (m && map_grid_is_inside(a[1], a[2], 1)) {
                map_tile tile;
                tile.x = a[1];
                tile.y = a[2];
                tile.grid_offset = map_grid_offset(a[1], a[2]);
                formation_legion_move_to(m, &tile);
            }
            break;
        case MP_CALL_LEGION_RETURN_HOME:
            m = legion_for_orders(a[0]);
            if (m) {
                formation_legion_return_home(m);
            }
            break;
        case MP_CALL_LEGION_RETURN_TO_POSITION:
            m = legion_for_orders(a[0]);
            if (m) {
                formation_legion_return_to_position(m);
            }
            break;
        case MP_CALL_ALL_LEGIONS_RETURN_HOME:
            all_own_legions_return_home();
            break;
        case MP_CALL_ALL_LEGIONS_RETURN_TO_POSITION:
            all_own_legions_return_to_position();
            break;
        case MP_CALL_LEGION_SET_LAYOUT:
            m = legion_for_orders(a[0]);
            if (m && layout_fits_legion(m, a[1])) {
                formation_legion_change_layout(m, a[1]);
            }
            break;
        case MP_CALL_LEGION_SET_EMPIRE_SERVICE:
            m = legion_for_orders(a[0]);
            if (m && (m->empire_service ? 1 : 0) != (a[1] ? 1 : 0)) {
                formation_toggle_empire_service(m->id);
                formation_calculate_figures();
            }
            break;
        case MP_CALL_DISPATCH_TO_DISTANT_BATTLE:
            if (city_request_has_troop_request() && city_military_empire_service_legions() > 0) {
                formation_legions_dispatch_to_distant_battle();
                city_military_clear_empire_service_legions();
            }
            break;
        case MP_CALL_REQUEST_DISPATCH:
            // What Caesar asks for is paid by the city, so by all players together
            multiplayer_call_share_money();
            {
                // The goods for Caesar come out of the warehouses of the player who sends them
                int could_send = a[0] >= 0 && scenario_request_can_comply(a[0]);
                multiplayer_players_set_goods_town(multiplayer_call_player());
                if (could_send && !scenario_request_can_comply(a[0]) && multiplayer_call_is_mine()) {
                    multiplayer_session_show_city_notice(
                        "Your own warehouses do not hold enough for this request.");
                }
                request_dispatch(a[0], a[1]);
                multiplayer_players_set_goods_town(-1);
            }
            break;
        case MP_CALL_RESOURCE_SET_STOCKPILED:
            if (a[0] > RESOURCE_NONE && a[0] < RESOURCE_MAX &&
                (city_resource_is_stockpiled(a[0]) ? 1 : 0) != (a[1] ? 1 : 0)) {
                city_resource_toggle_stockpiled(a[0]);
            }
            break;
        case MP_CALL_BUILDING_SET_MOTHBALLED:
            set_mothballed(a[0], a[1], a[2]);
            break;
        case MP_CALL_GIVE_MONEY:
            multiplayer_players_execute_give_money(multiplayer_call_player(), a[0], a[1]);
            break;
        case MP_CALL_PLAYER_LEFT:
            multiplayer_players_execute_player_left(a[0]);
            break;
        case MP_CALL_LEGION_LEND:
            multiplayer_players_execute_lend_legion(multiplayer_call_player(), a[0], a[1]);
            break;
        default:
            break;
    }
}
