#ifndef MULTIPLAYER_CALL_ADVISORS_H
#define MULTIPLAYER_CALL_ADVISORS_H

#include "core/time.h"
#include "multiplayer/call.h"

/**
 * @file
 * Actions a player gives from the advisors, the empire map and the dialogs that belong to them.
 * See call.h for how actions work. The values each action takes are listed behind it.
 *
 * Legion orders, Caesar's requests, the distant battle and stockpiling are shared with other screens:
 * those actions are in call.h.
 */
typedef enum {
    MP_CALL_OPEN_TRADE_ROUTE = MULTIPLAYER_CALL_ADVISORS_FIRST, /**< trade route id */
    MP_CALL_RESOURCE_SET_IMPORT_OVER = 101,  /**< resource, 0 to 100: stop importing above this many loads */
    MP_CALL_RESOURCE_SET_EXPORT_OVER = 102,  /**< resource, 0 to 100: export what is stored above this many loads */
    MP_CALL_RESOURCE_SET_MOTHBALLED = 103,   /**< resource, 1 = mothball the industry, 0 = let it work */
    MP_CALL_RESOURCE_SET_TRADE_STATUS = 104, /**< resource, TRADE_STATUS_IMPORT or TRADE_STATUS_EXPORT, 1 = on, 0 = off */
    MP_CALL_SET_TRADE_POLICY = 105,          /**< LAND_TRADE_POLICY or SEA_TRADE_POLICY, policy (TRADE_POLICY_1 to 3) */
    MP_CALL_SET_TAX_RATE = 106,              /**< percentage, 0 to 25 */
    MP_CALL_SET_WAGES = 107,                 /**< wages, 0 to 100 */
    MP_CALL_SET_LABOR_PRIORITY = 108,        /**< labor category (0 to 8), priority (0 = none) */
    MP_CALL_HOLD_FESTIVAL = 109,             /**< god (0 to 4), size (FESTIVAL_SMALL, _LARGE or _GRAND) */
    MP_CALL_HOLD_GAMES = 110,                /**< games id (1 to MAX_GAMES) */
    MP_CALL_RACE_BET = 111,                  /**< horse (BLUE_HORSE to GREEN_HORSE), amount in denarii */
    MP_CALL_SET_SALARY = 112,                /**< rank whose salary the governor takes, 0 to 10 */
    MP_CALL_DONATE_TO_CITY = 113,            /**< amount in denarii, personal savings as the player saw them */
    MP_CALL_GIFT_TO_EMPEROR = 114,           /**< size (GIFT_MODEST to GIFT_LAVISH), months since the last gift as
                                                  the player saw them */
    MP_CALL_ADVISORS_MAX
} multiplayer_advisors_call;

/**
 * For screens, not for the code that carries actions out.
 *
 * A number the local player is changing with an arrow button, such as the tax rate. The button repeats
 * faster than an action comes back from the host, so the screen cannot count on from what the city says:
 * it would ask for the same number again and again. It counts on from what the player asked for last.
 */
typedef struct {
    int is_waiting;
    int value;
    time_millis asked_at;
} multiplayer_call_pending;

/**
 * Notes what the local player has just asked for
 * @param pending The screen's memory for this number
 * @param value What it is to become
 */
void multiplayer_call_pending_set(multiplayer_call_pending *pending, int value);

/**
 * The number to show and to count on from: what the player asked for while that is still on its way,
 * otherwise what the city says. Outside a co-op game the two are the same, as the action is carried out at once.
 * @param pending The screen's memory for this number
 * @param city_value What the city says right now
 */
int multiplayer_call_pending_value(multiplayer_call_pending *pending, int city_value);

#endif // MULTIPLAYER_CALL_ADVISORS_H
