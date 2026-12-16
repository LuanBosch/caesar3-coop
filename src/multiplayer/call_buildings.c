#include "call_buildings.h"

#include "multiplayer/session.h"

#include "building/barracks.h"
#include "building/building.h"
#include "building/distribution.h"
#include "building/dock.h"
#include "building/monument.h"
#include "building/roadblock.h"
#include "building/storage.h"
#include "city/finance.h"
#include "city/trade_policy.h"
#include "city/warning.h"
#include "empire/object.h"
#include "empire/trade_route.h"
#include "figure/figure.h"
#include "figuretype/depot.h"
#include "game/resource.h"
#include "multiplayer/players.h"
#include "scenario/allowed_building.h"
#include "sound/speech.h"

#define STORAGE_PERMISSIONS_ALL ((1 << (BUILDING_STORAGE_PERMISSION_CAESAR + 1)) - 1)
#define DOCK_MAX_ROUTES 32
#define DEPOT_MAX_CARTS 3
#define DEPOT_MAX_THRESHOLD 32

// A building a player points at, or 0 if it is gone or has become something else since the player looked at it
static building *building_seen(int building_id, int type_seen)
{
    if (building_id <= 0 || building_id >= building_count()) {
        return 0;
    }
    building *b = building_get(building_id);
    if (b->state != BUILDING_STATE_IN_USE && b->state != BUILDING_STATE_MOTHBALLED &&
        b->state != BUILDING_STATE_CREATED) {
        return 0;
    }
    return (int) b->type == type_seen ? b : 0;
}

// The building an action is for: one that is still there and that the player may change, or 0.
// Every action that changes a building gets its building here, so this is where a player's town is protected.
static building *building_for_action(int building_id, int type_seen)
{
    building *b = building_seen(building_id, type_seen);
    if (b && !multiplayer_players_may_change(b)) {
        multiplayer_players_say_not_yours(multiplayer_players_owner_of(b), 0);
        return 0;
    }
    return b;
}

static int is_resource(int resource)
{
    return resource >= RESOURCE_MIN && resource < RESOURCE_MAX;
}

// --- granaries and warehouses ---

static building *storage_for_action(int building_id, int type_seen)
{
    building *b = building_for_action(building_id, type_seen);
    if (!b || !building_is_storage(b->type) ||
        b->storage_id <= 0 || b->storage_id >= building_storage_get_array_size() ||
        !building_storage_get_array_entry(b->storage_id)->in_use) {
        return 0;
    }
    return b;
}

static void storage_set_resource_state(building *b, int resource, int state)
{
    if (!is_resource(resource) || state < BUILDING_STORAGE_STATE_NOT_ACCEPTING || state >= BUILDING_STORAGE_STATE_MAX) {
        return;
    }
    building_storage orders = *building_storage_get(b->storage_id);
    orders.resource_state[resource].state = state;
    building_storage_set_data(b->storage_id, orders);
}

static void storage_set_resource_quantity(building *b, int resource, int quantity)
{
    if (!is_resource(resource) || quantity < BUILDING_STORAGE_QUANTITY_4 || quantity > BUILDING_STORAGE_QUANTITY_MAX ||
        quantity % 4) {
        return;
    }
    building_storage orders = *building_storage_get(b->storage_id);
    // A resource that is not accepted has no quantity to choose
    if (orders.resource_state[resource].state == BUILDING_STORAGE_STATE_NOT_ACCEPTING) {
        return;
    }
    orders.resource_state[resource].quantity = quantity;
    building_storage_set_data(b->storage_id, orders);
}

static void storage_set_empty_all(building *b, int empty_all)
{
    building_storage orders = *building_storage_get(b->storage_id);
    orders.empty_all = empty_all ? 1 : 0;
    building_storage_set_data(b->storage_id, orders);
}

static void storage_set_permissions(building *b, int walkers, int allowed)
{
    walkers &= STORAGE_PERMISSIONS_ALL;
    for (int permission = 0; permission <= BUILDING_STORAGE_PERMISSION_CAESAR; permission++) {
        if (walkers & (1 << permission)) {
            // The storage keeps a list of the walkers that are turned away
            building_storage_set_permission(permission, b, allowed ? 0 : 1);
        }
    }
}

// --- markets, taverns, mess halls, temples, caravanserais and docks ---

static building *distributor_for_action(int building_id, int type_seen)
{
    building *b = building_for_action(building_id, type_seen);
    return b && (building_has_supplier_inventory(b->type) || b->type == BUILDING_DOCK) ? b : 0;
}

static void distributor_set_good(building *b, int resource, int accept)
{
    if (!is_resource(resource) || !building_distribution_resource_is_handled(resource, b->type)) {
        return;
    }
    if (!accept) {
        b->accepted_goods[resource] = 0;
    } else if (!b->accepted_goods[resource]) {
        // A number above 1 means that the good is accepted and that houses are asking for it: that stays
        b->accepted_goods[resource] = 1;
    }
}

static void distributor_set_all_goods(building *b, int accept)
{
    for (int resource = 0; resource < RESOURCE_MAX; resource++) {
        if (!accept) {
            b->accepted_goods[resource] = 0;
        } else if (!b->accepted_goods[resource]) {
            b->accepted_goods[resource] = 1;
        }
    }
}

static void dock_set_route(int building_id, int type_seen, int route_id, int can_trade)
{
    building *b = building_for_action(building_id, type_seen);
    if (!b || b->type != BUILDING_DOCK ||
        route_id < 0 || route_id >= DOCK_MAX_ROUTES || route_id >= trade_route_count() ||
        !empire_object_is_sea_trade_route(route_id)) {
        return;
    }
    building_dock_set_can_trade_with_route(route_id, b->id, can_trade ? 1 : 0);
}

// --- roadblocks ---

static void roadblock_set_permissions(int building_id, int type_seen, int walkers, int allowed)
{
    building *b = building_for_action(building_id, type_seen);
    if (!b || !building_type_is_roadblock(b->type)) {
        return;
    }
    walkers &= ROADBLOCK_PERMISSION_ALL;
    if (allowed) {
        b->data.roadblock.exceptions |= walkers;
    } else {
        b->data.roadblock.exceptions &= ~walkers;
    }
}

// --- barracks, monuments, industry ---

static building *barracks_for_action(int building_id, int type_seen)
{
    building *b = building_for_action(building_id, type_seen);
    return b && (b->type == BUILDING_BARRACKS || b->type == BUILDING_GRAND_TEMPLE_MARS) ? b : 0;
}

static void monument_set_halted(int building_id, int type_seen, int halted)
{
    building *b = building_for_action(building_id, type_seen);
    if (!b || !building_monument_is_unfinished_monument(b)) {
        return;
    }
    if (halted) {
        b->state = BUILDING_STATE_MOTHBALLED;
    } else if (b->state == BUILDING_STATE_MOTHBALLED) {
        b->state = BUILDING_STATE_IN_USE;
    }
}

static void industry_set_stockpiling(int building_id, int type_seen, int stockpiling)
{
    building *b = building_for_action(building_id, type_seen);
    if (b && building_is_primary_product_producer(b->type)) {
        b->data.industry.is_stockpiling = stockpiling ? 1 : 0;
    }
}

static void mint_set_output(int building_id, int type_seen, int resource)
{
    building *b = building_for_action(building_id, type_seen);
    if (!b || b->type != BUILDING_CITY_MINT || b->monument.phase != MONUMENT_FINISHED ||
        (resource != RESOURCE_DENARII && resource != RESOURCE_GOLD) || b->output_resource_id == resource) {
        return;
    }
    // What was in the making is lost
    b->output_resource_id = resource;
    b->data.industry.progress = 0;
    b->data.industry.age_months = 0;
    b->data.industry.average_production_per_month = 0;
    b->data.industry.production_current_month = 0;
}

// --- cart depots ---

static building *depot_for_action(int building_id, int type_seen)
{
    building *b = building_for_action(building_id, type_seen);
    if (!b || b->type != BUILDING_DEPOT) {
        return 0;
    }
    // A depot from before the order had a resource from the start: its window shows the first food
    if (!b->data.depot.current_order.resource_type) {
        b->data.depot.current_order.resource_type = RESOURCE_MIN_FOOD;
    }
    return b;
}

// A cart of this depot that is on the road, or 0
static figure *depot_cart(const building *depot, int figure_id)
{
    if (figure_id <= 0 || (unsigned int) figure_id >= figure_count()) {
        return 0;
    }
    figure *f = figure_get(figure_id);
    if (f->type != FIGURE_DEPOT_CART_PUSHER || f->building_id != depot->id || figure_is_dead(f)) {
        return 0;
    }
    return f;
}

static int depot_has_carts(const building *depot)
{
    for (int i = 0; i < DEPOT_MAX_CARTS; i++) {
        if (depot_cart(depot, depot->data.distribution.cartpusher_ids[i])) {
            return 1;
        }
    }
    return 0;
}

// Whether a cart can take this resource to or from that building: the rule of the depot's window
static int depot_can_use_storage(int storage_building_id, int resource)
{
    if (!is_resource(resource) || storage_building_id <= 0 || storage_building_id >= building_count()) {
        return 0;
    }
    building *storage = building_get(storage_building_id);
    if (!building_is_storage(storage->type) || (storage->type == BUILDING_GRANARY && !resource_is_food(resource)) ||
        storage->storage_id <= 0 || storage->storage_id >= building_storage_get_array_size()) {
        return 0;
    }
    // Not for a building that is mothballed, in ruins or struck by the plague, nor for one that refuses the resource
    return building_storage_get_state(storage, resource, 0) != BUILDING_STORAGE_STATE_NOT_ACCEPTING;
}

static void depot_set_resource(building *depot, int resource)
{
    order *current = &depot->data.depot.current_order;
    if (!is_resource(resource) || !resource_is_storable(resource) || (int) current->resource_type == resource) {
        return;
    }
    if (depot_has_carts(depot)) {
        // The carts that are on the road carry the old resource
        city_warning_show(WARNING_DEPOT_RESOURCE_CHANGE, NEW_WARNING_SLOT);
        return;
    }
    current->resource_type = resource;
    // The old source and destination may not take the new resource
    if (!depot_can_use_storage((int) current->src_storage_id, resource)) {
        current->src_storage_id = 0;
    }
    if (!depot_can_use_storage((int) current->dst_storage_id, resource)) {
        current->dst_storage_id = 0;
    }
}

static void depot_set_storage(building *depot, int is_source, int storage_building_id, int storage_type_seen)
{
    order *current = &depot->data.depot.current_order;
    unsigned int *chosen = is_source ? &current->src_storage_id : &current->dst_storage_id;
    unsigned int *other = is_source ? &current->dst_storage_id : &current->src_storage_id;
    if (!storage_building_id) {
        *chosen = 0;
        return;
    }
    // With goods that each town keeps to itself, the carts of a depot may bring goods to the storage of
    // another player (that is how towns trade then), but not help themselves to another player's goods.
    // With shared goods a depot moves them between any two storage buildings.
    building *storage = building_seen(storage_building_id, storage_type_seen);
    if (!storage || !depot_can_use_storage(storage_building_id, current->resource_type)) {
        return;
    }
    if (!MULTIPLAYER_SHARED_GOODS && is_source && multiplayer_players_enabled() &&
        multiplayer_players_owner_of(storage) != multiplayer_players_owner_of(depot)) {
        if (multiplayer_call_is_mine()) {
            multiplayer_session_show_city_notice(
                "Carts fetch from your own storage only. They can bring goods to another player.");
        }
        return;
    }
    *chosen = storage->id;
    // Carts do not go from a building to that same building
    if (*other == storage->id) {
        *other = 0;
    }
}

static void depot_recall_carts(building *depot, int figure_id)
{
    if (figure_id) {
        figure *cart = depot_cart(depot, figure_id);
        if (cart && cart->action_state != FIGURE_ACTION_243_DEPOT_CART_PUSHER_RETURNING) {
            figure_depot_recall(cart);
        }
        return;
    }
    int recalled = 0;
    for (int i = 0; i < DEPOT_MAX_CARTS; i++) {
        figure *cart = depot_cart(depot, depot->data.distribution.cartpusher_ids[i]);
        if (cart) {
            figure_depot_recall(cart);
            recalled++;
        }
    }
    if (recalled) {
        city_warning_show(WARNING_DEPOT_CART_PUSHER_RECALL_ALL, NEW_WARNING_SLOT);
    }
}

// --- things that cost money ---

static void set_trade_policy(int type, int policy)
{
    building_type monument;
    if (type == LAND_TRADE_POLICY) {
        monument = BUILDING_CARAVANSERAI;
    } else if (type == SEA_TRADE_POLICY) {
        monument = BUILDING_LIGHTHOUSE;
    } else {
        return;
    }
    // Two players may choose a policy in the same moment: the second one only pays if it is another policy
    if (policy < TRADE_POLICY_1 || policy > TRADE_POLICY_3 || (int) city_trade_policy_get(type) == policy ||
        !building_monument_working(monument)) {
        return;
    }
    if (city_finance_out_of_money()) {
        city_warning_show(WARNING_OUT_OF_MONEY, NEW_WARNING_SLOT);
        return;
    }
    city_trade_policy_set(type, policy);
    city_finance_process_sundry(TRADE_POLICY_COST);
    if (multiplayer_call_is_mine()) {
        sound_speech_play_file(type == LAND_TRADE_POLICY ? "wavs/market4.wav" : "wavs/dock1.wav");
    }
}

static int grand_temple_module_is_allowed(building_type temple, int module)
{
    if (module == 1) {
        // These modules are about a building that not every scenario has
        if (temple == BUILDING_GRAND_TEMPLE_NEPTUNE) {
            return scenario_allowed_building(BUILDING_HIPPODROME);
        }
        if (temple == BUILDING_GRAND_TEMPLE_MERCURY || temple == BUILDING_GRAND_TEMPLE_MARS) {
            return scenario_allowed_building(BUILDING_FORT_GROUND);
        }
    }
    return module == 1 || module == 2;
}

static void grand_temple_add_module(int building_id, int type_seen, int module)
{
    building *b = building_for_action(building_id, type_seen);
    // A temple gets one module and keeps it: the second player to choose one does nothing and pays nothing
    if (!b || !building_is_grand_temple(b->type) || b->monument.phase != MONUMENT_FINISHED || b->monument.upgrades ||
        !grand_temple_module_is_allowed(b->type, module)) {
        return;
    }
    if (city_finance_out_of_money()) {
        city_warning_show(WARNING_OUT_OF_MONEY, NEW_WARNING_SLOT);
        return;
    }
    if (!building_monument_add_module(b, module)) {
        return;
    }
    city_finance_process_construction(MULTIPLAYER_CALL_GRAND_TEMPLE_MODULE_COST);
    if (multiplayer_call_is_mine()) {
        sound_speech_play_file("wavs/oracle.wav");
    }
}

void multiplayer_call_buildings_execute(int call, const int32_t *a, int num_args)
{
    building *b;
    switch (call) {
        case MP_CALL_STORAGE_SET_RESOURCE_STATE:
            b = storage_for_action(a[0], a[1]);
            if (b) {
                storage_set_resource_state(b, a[2], a[3]);
            }
            break;
        case MP_CALL_STORAGE_SET_RESOURCE_QUANTITY:
            b = storage_for_action(a[0], a[1]);
            if (b) {
                storage_set_resource_quantity(b, a[2], a[3]);
            }
            break;
        case MP_CALL_STORAGE_SET_ALL_RESOURCES:
            b = storage_for_action(a[0], a[1]);
            if (b && a[2]) {
                building_storage_accept_all(b->storage_id);
            } else if (b) {
                building_storage_accept_none(b->storage_id);
            }
            break;
        case MP_CALL_STORAGE_SET_EMPTY_ALL:
            b = storage_for_action(a[0], a[1]);
            if (b) {
                storage_set_empty_all(b, a[2]);
            }
            break;
        case MP_CALL_STORAGE_SET_PERMISSIONS:
            b = storage_for_action(a[0], a[1]);
            if (b) {
                storage_set_permissions(b, a[2], a[3]);
            }
            break;
        case MP_CALL_DISTRIBUTOR_SET_GOOD:
            b = distributor_for_action(a[0], a[1]);
            if (b) {
                distributor_set_good(b, a[2], a[3]);
            }
            break;
        case MP_CALL_DISTRIBUTOR_SET_ALL_GOODS:
            b = distributor_for_action(a[0], a[1]);
            if (b) {
                distributor_set_all_goods(b, a[2]);
            }
            break;
        case MP_CALL_DOCK_SET_ROUTE:
            dock_set_route(a[0], a[1], a[2], a[3]);
            break;
        case MP_CALL_ROADBLOCK_SET_PERMISSIONS:
            roadblock_set_permissions(a[0], a[1], a[2], a[3]);
            break;
        case MP_CALL_BARRACKS_SET_PRIORITY:
            b = barracks_for_action(a[0], a[1]);
            if (b && a[2] >= PRIORITY_FORT && a[2] <= PRIORITY_WATCHTOWER) {
                building_barracks_set_priority(b, a[2]);
            }
            break;
        case MP_CALL_BARRACKS_SET_WEAPONS_DELIVERY:
            b = barracks_for_action(a[0], a[1]);
            if (b) {
                b->accepted_goods[RESOURCE_WEAPONS] = a[2] ? 1 : 0;
            }
            break;
        case MP_CALL_MONUMENT_SET_HALTED:
            monument_set_halted(a[0], a[1], a[2]);
            break;
        case MP_CALL_INDUSTRY_SET_STOCKPILING:
            industry_set_stockpiling(a[0], a[1], a[2]);
            break;
        case MP_CALL_MINT_SET_OUTPUT:
            mint_set_output(a[0], a[1], a[2]);
            break;
        case MP_CALL_DEPOT_SET_RESOURCE:
            b = depot_for_action(a[0], a[1]);
            if (b) {
                depot_set_resource(b, a[2]);
            }
            break;
        case MP_CALL_DEPOT_SET_SOURCE:
        case MP_CALL_DEPOT_SET_DESTINATION:
            b = depot_for_action(a[0], a[1]);
            if (b) {
                depot_set_storage(b, call == MP_CALL_DEPOT_SET_SOURCE, a[2], a[3]);
            }
            break;
        case MP_CALL_DEPOT_SET_CONDITION_TYPE:
            b = depot_for_action(a[0], a[1]);
            if (b && a[2] >= ORDER_CONDITION_NEVER && a[2] <= ORDER_CONDITION_DESTINATION_HAS_LESS_THAN) {
                b->data.depot.current_order.condition.condition_type = a[2];
            }
            break;
        case MP_CALL_DEPOT_SET_CONDITION_THRESHOLD:
            b = depot_for_action(a[0], a[1]);
            if (b && a[2] >= 0 && a[2] <= DEPOT_MAX_THRESHOLD) {
                b->data.depot.current_order.condition.threshold = a[2];
            }
            break;
        case MP_CALL_DEPOT_RECALL_CARTS:
            b = depot_for_action(a[0], a[1]);
            if (b) {
                depot_recall_carts(b, a[2]);
            }
            break;
        case MP_CALL_MONUMENT_SET_TRADE_POLICY:
            set_trade_policy(a[0], a[1]);
            break;
        case MP_CALL_GRAND_TEMPLE_ADD_MODULE:
            grand_temple_add_module(a[0], a[1], a[2]);
            break;
        default:
            break;
    }
}
