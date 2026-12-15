#ifndef MULTIPLAYER_CALL_BUILDINGS_H
#define MULTIPLAYER_CALL_BUILDINGS_H

#include "multiplayer/call.h"

/**
 * @file
 * Actions a player gives from the windows of buildings and legions.
 * See call.h for how actions work. The values each action takes are listed behind it.
 *
 * Every action for a building starts with the id of the building and the type the building had when the
 * player looked at it. Nothing happens if the building is gone or has become something else since.
 * Orders for legions, the stockpiling of a resource in the whole city and mothballing are in call.h.
 * The repair button of a ruin sends a build order for the repair tool, see multiplayer/command.h.
 */
typedef enum {
    MP_CALL_BUILDINGS_NONE = MULTIPLAYER_CALL_BUILDINGS_FIRST,

    // Granaries and warehouses
    MP_CALL_STORAGE_SET_RESOURCE_STATE = 201,     /**< building id, type, resource, state (BUILDING_STORAGE_STATE_...) */
    MP_CALL_STORAGE_SET_RESOURCE_QUANTITY = 202,  /**< building id, type, resource, most to store: 4 to 32, in fours */
    MP_CALL_STORAGE_SET_ALL_RESOURCES = 203,      /**< building id, type, 1 = accept every resource, 0 = accept none */
    MP_CALL_STORAGE_SET_EMPTY_ALL = 204,          /**< building id, type, 1 = empty the building, 0 = stop emptying */
    MP_CALL_STORAGE_SET_PERMISSIONS = 205,        /**< building id, type, walkers (one bit for each
                                                       BUILDING_STORAGE_PERMISSION_...), 1 = they may use the
                                                       building, 0 = they may not */

    // Markets, taverns, mess halls, temples that hand out goods, caravanserais and docks
    MP_CALL_DISTRIBUTOR_SET_GOOD = 206,           /**< building id, type, resource, 1 = accept, 0 = do not */
    MP_CALL_DISTRIBUTOR_SET_ALL_GOODS = 207,      /**< building id, type, 1 = accept every good, 0 = accept none */
    MP_CALL_DOCK_SET_ROUTE = 208,                 /**< building id, type, trade route, 1 = serve its ships, 0 = do not */

    // Roadblocks, gates, bridges and the roadblock of a granary or warehouse
    MP_CALL_ROADBLOCK_SET_PERMISSIONS = 209,      /**< building id, type, walkers (one bit for each
                                                       roadblock_permission), 1 = they may pass, 0 = they may not */

    // Barracks and the grand temple of Mars
    MP_CALL_BARRACKS_SET_PRIORITY = 210,          /**< building id, type, priority (barracks_priority) */
    MP_CALL_BARRACKS_SET_WEAPONS_DELIVERY = 211,  /**< building id, type, 1 = accept weapons, 0 = do not */

    MP_CALL_MONUMENT_SET_HALTED = 212,            /**< building id, type, 1 = halt the construction, 0 = go on */
    MP_CALL_INDUSTRY_SET_STOCKPILING = 213,       /**< building id, type, 1 = keep what it produces, 0 = do not */
    MP_CALL_MINT_SET_OUTPUT = 214,                /**< building id, type, RESOURCE_DENARII or RESOURCE_GOLD */

    // Cart depots
    MP_CALL_DEPOT_SET_RESOURCE = 215,             /**< building id, type, resource */
    MP_CALL_DEPOT_SET_SOURCE = 216,               /**< building id, type, building id of the granary or warehouse
                                                       (0 = none), type of that building as the player saw it */
    MP_CALL_DEPOT_SET_DESTINATION = 217,          /**< the same values as MP_CALL_DEPOT_SET_SOURCE */
    MP_CALL_DEPOT_SET_CONDITION_TYPE = 218,       /**< building id, type, condition (order_condition_type) */
    MP_CALL_DEPOT_SET_CONDITION_THRESHOLD = 219,  /**< building id, type, threshold: 0 to 32 */
    MP_CALL_DEPOT_RECALL_CARTS = 220,             /**< building id, type, figure id of one cart, or 0 for all */

    // Caravanserai, lighthouse and grand temples
    MP_CALL_MONUMENT_SET_TRADE_POLICY = 221,               /**< LAND_TRADE_POLICY or SEA_TRADE_POLICY, policy (trade_policy) */
    MP_CALL_GRAND_TEMPLE_ADD_MODULE = 222,        /**< building id, type, module: 1 or 2 */

    MP_CALL_BUILDINGS_MAX
} multiplayer_buildings_call;

// What the player who chooses a module for a grand temple pays for it
#define MULTIPLAYER_CALL_GRAND_TEMPLE_MODULE_COST 1000

#endif // MULTIPLAYER_CALL_BUILDINGS_H
