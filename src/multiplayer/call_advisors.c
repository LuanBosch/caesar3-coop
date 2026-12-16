#include "call_advisors.h"

#include "multiplayer/players.h"

#include "building/building.h"
#include "building/count.h"
#include "building/menu.h"
#include "building/monument.h"
#include "city/constants.h"
#include "city/data_private.h"
#include "city/emperor.h"
#include "city/festival.h"
#include "city/finance.h"
#include "city/games.h"
#include "city/gods.h"
#include "city/labor.h"
#include "city/race_bet.h"
#include "city/ratings.h"
#include "city/resource.h"
#include "city/trade_policy.h"
#include "city/victory.h"
#include "core/calc.h"
#include "empire/city.h"
#include "empire/object.h"
#include "empire/trade_route.h"
#include "game/resource.h"
#include "graphics/window.h"
#include "sound/speech.h"
#include "window/trade_opened.h"

#define LABOR_CATEGORIES 9
#define HIGHEST_SALARY_RANK 10
#define PENDING_SETTLE_MS 300
#define PENDING_GIVE_UP_MS 2000

static int is_resource(int resource)
{
    return resource >= RESOURCE_MIN && resource < RESOURCE_MAX;
}

// --- trade ---

static void open_trade_route(int route_id)
{
    if (route_id <= 0 || !trade_route_is_valid(route_id)) {
        return;
    }
    int city_id = empire_city_get_for_trade_route(route_id);
    if (!city_id) {
        return;
    }
    const empire_city *city = empire_city_get(city_id);
    // Two players may open the same route in the same moment: only the first one pays for it
    if (!city->in_use || city->type != EMPIRE_CITY_TRADE || city->is_open ||
        city->empire_object_id < 0 || city->empire_object_id >= empire_object_count()) {
        return;
    }
    // Some routes cost goods as well, which may have left the warehouses since the player clicked.
    // Money is not checked: a route can be opened on credit, as in a game for one.
    const full_empire_object *full = empire_object_get_full(city->empire_object_id);
    for (resource_type r = RESOURCE_MIN; r < RESOURCE_MAX; r++) {
        int amount_stored = city_resource_count_warehouses_amount(r);
        if (resource_is_food(r)) {
            amount_stored += city_resource_count_food_on_granaries(r) / RESOURCE_ONE_LOAD;
        }
        if (amount_stored < full->route_resource_cost[r]) {
            return;
        }
    }
    empire_city_open_trade(city_id, 1);
    // What can be built depends on what can be imported: on every computer
    building_menu_update();
    // The news is for the player who opened the route, and only while that player is still looking
    // at the empire: in a co-op game it arrives a moment after the click
    if (multiplayer_call_is_mine() && window_is(WINDOW_EMPIRE)) {
        window_trade_opened_show(city_id);
    }
}

static void set_import_over(int resource, int amount)
{
    if (!is_resource(resource) || !resource_is_storable(resource) ||
        !(city_resource_trade_status(resource) & TRADE_STATUS_IMPORT)) {
        return;
    }
    amount = calc_bound(amount, 0, 100);
    city_resource_change_import_over(resource, amount - city_resource_import_over(resource));
}

static void set_export_over(int resource, int amount)
{
    if (!is_resource(resource) || !resource_is_storable(resource) ||
        !(city_resource_trade_status(resource) & TRADE_STATUS_EXPORT)) {
        return;
    }
    amount = calc_bound(amount, 0, 100);
    city_resource_change_export_over(resource, amount - city_resource_export_over(resource));
}

static void set_resource_mothballed(int resource, int mothball)
{
    if (!is_resource(resource) || building_count_total(resource_get_data(resource)->industry) <= 0) {
        return;
    }
    if ((city_resource_is_mothballed(resource) ? 1 : 0) != (mothball ? 1 : 0)) {
        city_resource_toggle_mothballed(resource);
    }
}

static void set_trade_status(int resource, int status, int trade)
{
    if (!is_resource(resource) || !resource_is_storable(resource) ||
        (status != TRADE_STATUS_IMPORT && status != TRADE_STATUS_EXPORT)) {
        return;
    }
    // Changed by the game's own function, which refuses when no open route trades the good
    // and ends stockpiling when exports start
    if (((city_resource_trade_status(resource) & status) ? 1 : 0) != (trade ? 1 : 0)) {
        city_resource_cycle_trade_status(resource, status);
    }
}

static void set_trade_policy(int type, int policy)
{
    building_type monument;
    const char *sound;
    if (type == LAND_TRADE_POLICY) {
        monument = BUILDING_CARAVANSERAI;
        sound = "wavs/market4.wav";
    } else if (type == SEA_TRADE_POLICY) {
        monument = BUILDING_LIGHTHOUSE;
        sound = "wavs/dock1.wav";
    } else {
        return;
    }
    if (policy < TRADE_POLICY_1 || policy > TRADE_POLICY_3 || !building_monument_working(monument)) {
        return;
    }
    // A policy costs money every time it is chosen: not twice when two players choose the same one
    if ((int) city_trade_policy_get(type) == policy) {
        return;
    }
    city_trade_policy_set(type, policy);
    city_finance_process_sundry(TRADE_POLICY_COST);
    if (multiplayer_call_is_mine()) {
        sound_speech_play_file(sound);
    }
}

// --- money and workers ---

static void set_tax_rate(int percentage)
{
    percentage = calc_bound(percentage, 0, 25);
    if (multiplayer_players_enabled()) {
        // Co-op: a player sets the tax rate of their own town
        int town = multiplayer_call_player();
        if (percentage == city_finance_tax_percentage_of_town(town)) {
            return;
        }
        city_finance_set_town_tax_percentage(town, percentage);
    } else if (percentage == city_finance_tax_percentage()) {
        return;
    } else {
        city_finance_set_tax_percentage(percentage);
    }
    city_finance_estimate_taxes();
    city_finance_calculate_totals();
}

static void set_wages(int wages)
{
    wages = calc_bound(wages, 0, 100);
    if (multiplayer_players_enabled()) {
        // Co-op: a player sets the wages of their own town
        int town = multiplayer_call_player();
        if (wages == city_labor_wages_of_town(town)) {
            return;
        }
        city_labor_set_town_wages(town, wages);
    } else if (wages == city_labor_wages()) {
        return;
    } else {
        city_labor_change_wages(wages - city_labor_wages());
    }
    city_finance_estimate_wages();
    city_finance_calculate_totals();
}

static void set_labor_priority(int category, int priority)
{
    if (category < 0 || category >= LABOR_CATEGORIES || priority < 0) {
        return;
    }
    // Priorities are numbered without gaps. Another player may have taken one away since this player chose.
    int max_priority = city_labor_max_selectable_priority(category);
    if (priority > max_priority) {
        priority = max_priority;
    }
    city_labor_set_priority(category, priority);
}

// --- festivals and games ---

static void hold_festival(int god, int size)
{
    if (god < 0 || god >= MAX_GODS || size < FESTIVAL_SMALL || size > FESTIVAL_GRAND) {
        return;
    }
    // One festival at a time: another player may have planned one in the meantime
    if (city_festival_is_planned() || city_finance_out_of_money()) {
        return;
    }
    if (size == FESTIVAL_GRAND && city_festival_out_of_wine()) {
        return;
    }
    city_data.festival.selected.god = god;
    city_data.festival.selected.size = size;
    city_festival_schedule();
}

static void hold_games(int games_id)
{
    if (games_id < 1 || games_id > MAX_GAMES) {
        return;
    }
    const games_type *games = city_games_get_game_type(games_id);
    if (!games) {
        return;
    }
    // One at a time: these games would replace the ones that are planned or going on
    if (city_data.games.months_to_go || city_data.games.games_is_active || city_festival_games_cooldown()) {
        return;
    }
    // The same checks as the window, on the city as it is now
    if (!building_count_active(games->building_id_required) ||
        city_emperor_personal_savings() < city_games_money_cost(games_id)) {
        return;
    }
    for (resource_type r = RESOURCE_MIN; r < RESOURCE_MAX; r++) {
        int resource_cost = city_games_resource_cost(games_id, r);
        if (resource_cost && city_resource_get_amount_including_granaries(r, resource_cost, 0, 1) < resource_cost) {
            return;
        }
    }
    const building *venue = building_first_of_type(games->building_id_required);
    if (games->water_access_required && venue && !venue->has_water_access) {
        return;
    }
    city_data.games.selected_games_id = games_id;
    city_games_schedule(games_id);
}

static int has_finished_hippodrome(void)
{
    for (const building *b = building_first_of_type(BUILDING_HIPPODROME); b; b = b->next_of_type) {
        if ((b->state == BUILDING_STATE_IN_USE || b->state == BUILDING_STATE_MOTHBALLED) &&
            b->monument.phase == MONUMENT_FINISHED) {
            return 1;
        }
    }
    return 0;
}

static void place_race_bet(int horse, int amount)
{
    if (horse < BLUE_HORSE || horse > GREEN_HORSE || amount <= 0) {
        return;
    }
    // The savings are those of all players together, and so is the bet: one at a time
    if (city_data.games.chosen_horse != NO_BET || amount > city_emperor_personal_savings() ||
        !has_finished_hippodrome()) {
        return;
    }
    city_data.games.chosen_horse = (uint8_t) horse;
    city_data.games.bet_amount = amount;
}

// --- the governor's own money ---

static void set_salary(int rank)
{
    if (rank < 0 || rank > HIGHEST_SALARY_RANK || city_victory_has_won()) {
        return;
    }
    city_emperor_set_salary_rank(rank);
    city_finance_update_salary();
    city_ratings_update_favor_explanation();
}

static void donate_to_city(int amount, int savings_seen)
{
    // Two players may give in the same moment: the second one chose with savings that are no longer there
    if (amount <= 0 || city_emperor_personal_savings() < savings_seen ||
        amount > city_emperor_personal_savings() - city_data.games.bet_amount) {
        return;
    }
    city_data.emperor.donate_amount = amount;
    city_emperor_donate_savings_to_city();
}

static void send_gift_to_emperor(int size, int months_since_gift_seen)
{
    if (size < GIFT_MODEST || size > GIFT_LAVISH) {
        return;
    }
    // Two players may send a gift in the same moment: Caesar gets one, from the savings they share.
    // A gift that follows one the player knew about counts.
    if (city_emperor_months_since_gift() < months_since_gift_seen) {
        return;
    }
    // What a gift costs depends on the savings. A game for one works it out whenever the advisor is drawn,
    // a co-op game once a day: here it is worked out from the savings as they are now, on every computer.
    city_emperor_calculate_gift_costs();
    if (!city_emperor_can_send_gift(size)) {
        return;
    }
    city_data.emperor.selected_gift_size = size;
    city_emperor_send_gift();
    // The savings went down, and with them what the next gift costs
    city_emperor_calculate_gift_costs();
}

void multiplayer_call_advisors_execute(int call, const int32_t *a, int num_args)
{
    switch (call) {
        case MP_CALL_OPEN_TRADE_ROUTE:
            if (MULTIPLAYER_SHARED_TRADE) {
                // Every town trades over the route: they pay for it together
                multiplayer_call_share_money();
            }
            open_trade_route(a[0]);
            break;
        case MP_CALL_RESOURCE_SET_IMPORT_OVER:
            set_import_over(a[0], a[1]);
            break;
        case MP_CALL_RESOURCE_SET_EXPORT_OVER:
            set_export_over(a[0], a[1]);
            break;
        case MP_CALL_RESOURCE_SET_MOTHBALLED:
            set_resource_mothballed(a[0], a[1]);
            break;
        case MP_CALL_RESOURCE_SET_TRADE_STATUS:
            set_trade_status(a[0], a[1], a[2]);
            break;
        case MP_CALL_SET_TRADE_POLICY:
            set_trade_policy(a[0], a[1]);
            break;
        case MP_CALL_SET_TAX_RATE:
            set_tax_rate(a[0]);
            break;
        case MP_CALL_SET_WAGES:
            set_wages(a[0]);
            break;
        case MP_CALL_SET_LABOR_PRIORITY:
            set_labor_priority(a[0], a[1]);
            break;
        case MP_CALL_HOLD_FESTIVAL:
            // The wine and the other goods come out of the storage of the player who gives the order
            multiplayer_players_set_goods_town(multiplayer_call_player());
            hold_festival(a[0], a[1]);
            multiplayer_players_set_goods_town(-1);
            break;
        case MP_CALL_HOLD_GAMES:
            multiplayer_players_set_goods_town(multiplayer_call_player());
            hold_games(a[0]);
            multiplayer_players_set_goods_town(-1);
            break;
        case MP_CALL_RACE_BET:
            place_race_bet(a[0], a[1]);
            break;
        case MP_CALL_SET_SALARY:
            set_salary(a[0]);
            break;
        case MP_CALL_DONATE_TO_CITY:
            // What comes out of the savings all players share goes to all of them, not to the purse
            // of the player who clicked
            multiplayer_call_share_money();
            donate_to_city(a[0], a[1]);
            break;
        case MP_CALL_GIFT_TO_EMPEROR:
            send_gift_to_emperor(a[0], a[1]);
            break;
        default:
            break;
    }
}

// --- for screens ---

void multiplayer_call_pending_set(multiplayer_call_pending *pending, int value)
{
    pending->is_waiting = 1;
    pending->value = value;
    pending->asked_at = time_get_millis();
}

int multiplayer_call_pending_value(multiplayer_call_pending *pending, int city_value)
{
    if (pending->is_waiting) {
        time_millis waited = time_get_millis() - pending->asked_at;
        // It has arrived, or it never will: another player decided otherwise, or the order was refused.
        // Right after a click the city may say the same number while earlier clicks are still on their way.
        if ((city_value == pending->value && waited >= PENDING_SETTLE_MS) || waited >= PENDING_GIVE_UP_MS) {
            pending->is_waiting = 0;
        }
    }
    return pending->is_waiting ? pending->value : city_value;
}
