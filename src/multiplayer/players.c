#include "players.h"

#include "city/labor.h"

#include "building/properties.h"
#include "city/finance.h"
#include "city/migration.h"
#include "city/population.h"
#include "city/ratings.h"
#include "city/sentiment.h"
#include "city/warning.h"
#include "core/log.h"
#include "core/string.h"
#include "multiplayer/call.h"
#include "multiplayer/command.h"
#include "multiplayer/session.h"

#include <stdio.h>
#include <string.h>

#define SAVED_SIZE 284 // the unused space at the end of a saved game
#define SAVED_MAGIC 0x504f4f43u // "COOP"
// 2 added the legions that are lent, 3 the labour priorities of every town,
// 4 the tax rate, wages, mood and migration of every town, 5 the ratings of every town
#define SAVED_VERSION 5
#define MAX_LENT_LEGIONS 8
#define DEBT_LIMIT 5000
#define MAX_GIFT 1000000

static struct {
    multiplayer_player_info seats[MULTIPLAYER_SEATS];
    int next_odd_denarius; // seat that gets the next denarius that cannot be shared equally
    struct {
        int fort_building_id; // 0: unused entry
        int lender;           // the owner at the time: a fort that later reuses the number is not meant
        int to_player;
    } lent[MAX_LENT_LEGIONS];
} data;

static const multiplayer_player_info empty_seat;

// Money of the tick that is running which belongs to one player. Empty between ticks, so not saved.
static int earmarked[MULTIPLAYER_SEATS];
static int refusals;

// What went to single players and what was shared by all since the program started, for tests
static struct {
    int own_in;
    int own_out;
    int shared_in;
    int shared_out;
} test_totals;

static int is_seat(int player)
{
    return player >= 0 && player < MULTIPLAYER_SEATS;
}

int multiplayer_players_enabled(void)
{
    return multiplayer_session_is_active();
}

const multiplayer_player_info *multiplayer_players_get(int player)
{
    return is_seat(player) ? &data.seats[player] : &empty_seat;
}

int multiplayer_players_local(void)
{
    return multiplayer_session_local_player();
}

int multiplayer_players_local_money(void)
{
    if (!multiplayer_players_enabled()) {
        return city_finance_treasury();
    }
    return multiplayer_players_get(multiplayer_players_local())->purse;
}

int multiplayer_players_num_present(void)
{
    int present = 0;
    for (int i = 0; i < MULTIPLAYER_SEATS; i++) {
        if (data.seats[i].present) {
            present++;
        }
    }
    return present;
}

void multiplayer_players_give_money(int to_player, int amount)
{
    multiplayer_call(MP_CALL_GIVE_MONEY, 2, to_player, amount);
}

static int sum_of_purses(void)
{
    int sum = 0;
    for (int i = 0; i < MULTIPLAYER_SEATS; i++) {
        sum += data.seats[i].purse;
    }
    return sum;
}

// Shares an amount, which may be negative, between the players who are in the game
static void share(int amount)
{
    int present = multiplayer_players_num_present();
    if (!amount || !present) {
        return;
    }
    int each = amount / present;
    int left = amount - each * present;
    for (int i = 0; i < MULTIPLAYER_SEATS; i++) {
        if (data.seats[i].present) {
            data.seats[i].purse += each;
        }
    }
    // What is left goes round one denarius at a time, so nobody is favoured in the long run
    int step = left > 0 ? 1 : -1;
    while (left) {
        data.next_odd_denarius = (data.next_odd_denarius + 1) % MULTIPLAYER_SEATS;
        if (data.seats[data.next_odd_denarius].present) {
            data.seats[data.next_odd_denarius].purse += step;
            left -= step;
        }
    }
}

static int is_out_of_money(int player)
{
    if (!is_seat(player)) {
        return 0;
    }
    // Together the players can go as far into debt as a single governor can
    int present = multiplayer_players_num_present();
    return data.seats[player].purse <= -(DEBT_LIMIT / (present ? present : 1));
}

int multiplayer_players_current_is_out_of_money(void)
{
    if (!multiplayer_players_enabled()) {
        return 0;
    }
    int player = multiplayer_command_current_player();
    if (player < 0) {
        if (multiplayer_session_is_running_tick()) {
            return 0;
        }
        player = multiplayer_players_local();
    }
    return is_out_of_money(player);
}

void multiplayer_players_settle_order(int player, int shared)
{
    if (!multiplayer_players_enabled()) {
        return;
    }
    int change = city_finance_treasury() - sum_of_purses();
    if (shared || !is_seat(player)) {
        share(change);
    } else {
        data.seats[player].purse += change;
    }
}

void multiplayer_players_earmark(int player, int amount)
{
    // Between ticks nothing is waiting to be settled: money of an order goes to the player who gave it
    if (multiplayer_players_enabled() && is_seat(player) && multiplayer_session_is_running_tick()) {
        earmarked[player] += amount;
    }
}

static int goods_town = -1;

void multiplayer_players_set_goods_town(int town)
{
    if (MULTIPLAYER_SHARED_GOODS) {
        goods_town = -1; // no town keeps its goods to itself
        return;
    }
    goods_town = is_seat(town) && multiplayer_players_enabled() ? town : -1;
}

int multiplayer_players_goods_reach(building *b)
{
    if (goods_town < 0) {
        return 1;
    }
    return multiplayer_players_owner_of(b) == goods_town;
}

int multiplayer_players_begin_goods_of(building *b)
{
    int town_before = goods_town;
    if (!MULTIPLAYER_SHARED_GOODS && goods_town < 0 && b && multiplayer_players_enabled() &&
        multiplayer_players_has_owner(b)) {
        goods_town = multiplayer_players_owner_of(b);
    }
    return town_before;
}

void multiplayer_players_end_goods(int town_before)
{
    goods_town = town_before;
}

int multiplayer_players_town_on_screen(void)
{
    if (!multiplayer_players_enabled() || multiplayer_session_is_running_tick() ||
        multiplayer_command_current_player() >= 0) {
        return -1;
    }
    return multiplayer_players_local();
}

static struct {
    int paid;
    int earned;
} trade_split_evenly;

void multiplayer_players_earmark_trade_for_owner(building *b, int amount)
{
    if (!MULTIPLAYER_SHARED_TRADE) {
        multiplayer_players_earmark_for_owner(b, amount);
    } else if (multiplayer_players_enabled()) {
        // Stays with the city, and so is split evenly. Counted for the tests.
        if (amount < 0) {
            trade_split_evenly.paid -= amount;
        } else {
            trade_split_evenly.earned += amount;
        }
    }
}

void multiplayer_players_get_trade_split_evenly(int *paid, int *earned)
{
    *paid = trade_split_evenly.paid;
    *earned = trade_split_evenly.earned;
}

void multiplayer_players_earmark_for_owner(building *b, int amount)
{
    if (!amount || !b || !multiplayer_players_enabled() || !multiplayer_players_has_owner(b)) {
        return;
    }
    multiplayer_players_earmark(multiplayer_players_owner_of(b), amount);
}

// Splits an amount by weights. What rounding leaves over stays with the city, and so is shared equally.
static void earmark_by_weights(int amount, const int *weights)
{
    int64_t total = 0;
    for (int i = 0; i < MULTIPLAYER_SEATS; i++) {
        total += weights[i];
    }
    if (total <= 0) {
        return;
    }
    for (int i = 0; i < MULTIPLAYER_SEATS; i++) {
        if (weights[i] > 0) {
            multiplayer_players_earmark(i, (int) ((int64_t) amount * weights[i] / total));
        }
    }
}

void multiplayer_players_earmark_by_people(int amount)
{
    if (!amount || !multiplayer_players_enabled()) {
        return;
    }
    int people[MULTIPLAYER_SEATS];
    for (int i = 0; i < MULTIPLAYER_SEATS; i++) {
        int buildings;
        multiplayer_players_count_town(i, &people[i], &buildings);
    }
    earmark_by_weights(amount, people);
}

int multiplayer_players_local_people(void)
{
    if (!multiplayer_players_enabled()) {
        return city_population();
    }
    int people = 0;
    for (building_type type = BUILDING_HOUSE_SMALL_TENT; type <= BUILDING_HOUSE_LUXURY_PALACE; type++) {
        for (building *b = building_first_of_type(type); b; b = b->next_of_type) {
            if (b->state == BUILDING_STATE_IN_USE && b->house_size &&
                multiplayer_players_owner_of(b) == multiplayer_players_local()) {
                people += b->house_population;
            }
        }
    }
    return people;
}

void multiplayer_players_count_workers(int workers[MULTIPLAYER_SEATS])
{
    memset(workers, 0, sizeof(int) * MULTIPLAYER_SEATS);
    for (int i = 1; i < building_count(); i++) {
        building *b = building_get(i);
        if (b->state == BUILDING_STATE_IN_USE && b->num_workers > 0 && multiplayer_players_has_owner(b)) {
            workers[multiplayer_players_owner_of(b)] += b->num_workers;
        }
    }
}

int multiplayer_players_charge_interest(void)
{
    int total = 0;
    for (int i = 0; i < MULTIPLAYER_SEATS; i++) {
        if (data.seats[i].in_use && data.seats[i].purse < 0) {
            // Ten percent a year, like the city pays on its debt in a game for one
            int interest = (int) ((int64_t) -data.seats[i].purse * 10 / 100 / 12);
            multiplayer_players_earmark(i, -interest);
            total += interest;
        }
    }
    return total;
}

void multiplayer_players_settle_tick(void)
{
    if (!multiplayer_players_enabled()) {
        return;
    }
    int change = city_finance_treasury() - sum_of_purses();
    for (int i = 0; i < MULTIPLAYER_SEATS; i++) {
        if (earmarked[i] && data.seats[i].present) {
            data.seats[i].purse += earmarked[i];
            change -= earmarked[i];
            test_totals.own_in += earmarked[i] > 0 ? earmarked[i] : 0;
            test_totals.own_out += earmarked[i] < 0 ? -earmarked[i] : 0;
        }
        earmarked[i] = 0;
    }
    test_totals.shared_in += change > 0 ? change : 0;
    test_totals.shared_out += change < 0 ? -change : 0;
    share(change);
}

// --- the players' own towns ---

// The player who is deciding right now, or -1 inside a tick of the simulation
static int deciding_player(void)
{
    int player = multiplayer_command_current_player();
    if (player < 0 && !multiplayer_session_is_running_tick()) {
        player = multiplayer_players_local();
    }
    return player;
}

int multiplayer_players_owner_of(building *b)
{
    int owner = (int) building_main(b)->faction_id - 1;
    return is_seat(owner) ? owner : 0;
}

static int may_decide_for(int owner)
{
    if (!multiplayer_players_enabled()) {
        return 1;
    }
    int player = deciding_player();
    // A player who is away cannot look after a town: the others do
    return player < 0 || player == owner || !data.seats[owner].present;
}

static int belongs_to_nobody(const building *b)
{
    switch (b->type) {
        case BUILDING_BURNING_RUIN:
        case BUILDING_NATIVE_CROPS:
        case BUILDING_NATIVE_HUT:
        case BUILDING_NATIVE_HUT_ALT:
        case BUILDING_NATIVE_HUT_ALT_2:
        case BUILDING_NATIVE_LARGE_HUT_ALT:
        case BUILDING_NATIVE_LARGE_HUT_ALT_2:
        case BUILDING_NATIVE_MEETING:
        case BUILDING_NATIVE_MONUMENT:
        case BUILDING_NATIVE_DECORATION:
        case BUILDING_NATIVE_WATCHTOWER:
        case BUILDING_NATIVE_WELL:
        case BUILDING_NATIVE_PALISADE:
            return 1;
        default:
            // Roads, walls, aqueducts and the like share one record for the whole map
            return building_properties_for_type(b->type)->shared;
    }
}

int multiplayer_players_has_owner(building *b)
{
    return !belongs_to_nobody(building_main(b));
}

int multiplayer_players_may_change(building *b)
{
    b = building_main(b);
    // Ruins, the buildings of the natives and walls and aqueducts are nobody's town
    return belongs_to_nobody(b) || may_decide_for(multiplayer_players_owner_of(b));
}

int multiplayer_players_barracks_allowed(void)
{
    if (!multiplayer_players_enabled()) {
        return 1;
    }
    int players = 0;
    for (int i = 0; i < MULTIPLAYER_SEATS; i++) {
        if (data.seats[i].in_use) {
            players++;
        }
    }
    return players > 0 ? players : 1;
}

int multiplayer_players_may_demolish(building *b)
{
#if MULTIPLAYER_SHARED_DEMOLITION
    (void) b;
    return 1;
#else
    return multiplayer_players_may_change(b);
#endif
}

int multiplayer_players_owner_of_legion(const formation *m)
{
    if (m->building_id <= 0 || m->building_id >= building_count()) {
        return 0;
    }
    return multiplayer_players_owner_of(building_get(m->building_id));
}

static void tell_player(const char *text);

int multiplayer_players_legion_lent_to(const formation *m)
{
    if (!multiplayer_players_enabled() || m->building_id <= 0) {
        return -1;
    }
    int owner = multiplayer_players_owner_of_legion(m);
    for (int i = 0; i < MAX_LENT_LEGIONS; i++) {
        if (data.lent[i].fort_building_id == m->building_id && data.lent[i].lender == owner &&
            is_seat(data.lent[i].to_player) && data.seats[data.lent[i].to_player].in_use) {
            return data.lent[i].to_player;
        }
    }
    return -1;
}

int multiplayer_players_num_lent_legions(void)
{
    int count = 0;
    for (int i = 0; i < MAX_LENT_LEGIONS; i++) {
        if (data.lent[i].fort_building_id > 0) {
            count++;
        }
    }
    return count;
}

int multiplayer_players_may_command(const formation *m)
{
    if (may_decide_for(multiplayer_players_owner_of_legion(m))) {
        return 1;
    }
    int lent_to = multiplayer_players_legion_lent_to(m);
    return lent_to >= 0 && lent_to == deciding_player();
}

void multiplayer_players_execute_lend_legion(int by_player, int formation_id, int to_player)
{
    if (!multiplayer_players_enabled() || formation_id <= 0 || formation_id >= formation_count()) {
        return;
    }
    const formation *m = formation_get(formation_id);
    if (!m->in_use || !m->is_legion || m->building_id <= 0) {
        return;
    }
    int owner = multiplayer_players_owner_of_legion(m);
    if (by_player != owner) {
        return;
    }
    int lend = is_seat(to_player) && to_player != owner && data.seats[to_player].in_use;
    int slot = -1;
    for (int i = 0; i < MAX_LENT_LEGIONS; i++) {
        if (data.lent[i].fort_building_id == m->building_id) {
            slot = i;
            break;
        }
        // An entry is free when it was never used or when its fort is gone
        int fort = data.lent[i].fort_building_id;
        int gone = fort <= 0 || fort >= building_count() || building_get(fort)->state != BUILDING_STATE_IN_USE ||
            !building_is_fort(building_get(fort)->type);
        if (slot < 0 && gone) {
            slot = i;
        }
    }
    if (slot < 0) {
        return;
    }
    int local = multiplayer_players_local();
    int had_it = data.lent[slot].fort_building_id == m->building_id && data.lent[slot].lender == owner ?
        data.lent[slot].to_player : -1;
    char text[120];
    if (lend) {
        data.lent[slot].fort_building_id = m->building_id;
        data.lent[slot].lender = owner;
        data.lent[slot].to_player = to_player;
        if (owner == local) {
            snprintf(text, sizeof(text), "You lent the legion to %s.", data.seats[to_player].name);
            tell_player(text);
        } else if (to_player == local) {
            snprintf(text, sizeof(text), "%s lent you a legion. You can command it now.", data.seats[owner].name);
            tell_player(text);
        }
    } else {
        memset(&data.lent[slot], 0, sizeof(data.lent[slot]));
        if (owner == local) {
            tell_player("You took the legion back.");
        }
    }
    if (had_it >= 0 && had_it != (lend ? to_player : -1) && had_it == local) {
        snprintf(text, sizeof(text), "%s took the legion back.", data.seats[owner].name);
        tell_player(text);
    }
}

void multiplayer_players_say_not_yours(int owner, int is_legion)
{
    int player = multiplayer_command_current_player();
    if (!is_seat(owner) || (player >= 0 && player != multiplayer_players_local())) {
        return;
    }
    refusals++;
    char text[120];
    if (is_legion) {
        snprintf(text, sizeof(text), "That legion takes its orders from %s.", data.seats[owner].name);
    } else {
        snprintf(text, sizeof(text), "%s owns that. Only the owner can change it.", data.seats[owner].name);
    }
    multiplayer_session_show_city_notice(text);
}

void multiplayer_players_get_test_totals(int *own_in, int *own_out, int *shared_in, int *shared_out)
{
    *own_in = test_totals.own_in;
    *own_out = test_totals.own_out;
    *shared_in = test_totals.shared_in;
    *shared_out = test_totals.shared_out;
}

static int town_colors_hidden;

int multiplayer_players_show_town_colors(void)
{
    return !town_colors_hidden;
}

void multiplayer_players_set_show_town_colors(int show)
{
    town_colors_hidden = !show;
}

int multiplayer_players_num_refusals(void)
{
    return refusals;
}

void multiplayer_players_count_town(int player, int *people, int *buildings)
{
    *people = 0;
    *buildings = 0;
    for (int id = 1; id < building_count(); id++) {
        building *b = building_get(id);
        if ((b->state != BUILDING_STATE_IN_USE && b->state != BUILDING_STATE_MOTHBALLED &&
            b->state != BUILDING_STATE_CREATED) || b->prev_part_building_id || belongs_to_nobody(b) ||
            multiplayer_players_owner_of(b) != player) {
            continue;
        }
        (*buildings)++;
        if (b->house_size) {
            *people += b->house_population;
        }
    }
}

static void tell_player(const char *text)
{
    multiplayer_session_show_city_notice(text);
}

void multiplayer_players_execute_give_money(int from_player, int to_player, int amount)
{
    if (!multiplayer_players_enabled() || !is_seat(from_player) || !is_seat(to_player) || from_player == to_player ||
        !data.seats[to_player].in_use || amount <= 0 || amount > MAX_GIFT) {
        return;
    }
    int local = multiplayer_players_local();
    char text[120];
    if (data.seats[from_player].purse < amount) {
        if (from_player == local) {
            tell_player("You do not have that much money to give.");
        }
        return;
    }
    data.seats[from_player].purse -= amount;
    data.seats[to_player].purse += amount;
    if (from_player == local) {
        snprintf(text, sizeof(text), "You gave %d denarii to %s.", amount, data.seats[to_player].name);
        tell_player(text);
    } else if (to_player == local) {
        snprintf(text, sizeof(text), "%s gave you %d denarii.", data.seats[from_player].name, amount);
        tell_player(text);
    }
}

void multiplayer_players_execute_player_left(int player)
{
    if (is_seat(player) && player != 0) {
        data.seats[player].present = 0;
    }
}

static int same_name(const char *a, const char *b)
{
    return strncmp(a, b, MULTIPLAYER_SEAT_NAME_MAX - 1) == 0;
}

int multiplayer_players_host_choose_seat(const char *name, const int *taken)
{
    // The seat this player had before
    for (int i = 1; i < MULTIPLAYER_SEATS; i++) {
        if (!taken[i] && data.seats[i].in_use && same_name(data.seats[i].name, name)) {
            return i;
        }
    }
    // A seat nobody has used yet
    for (int i = 1; i < MULTIPLAYER_SEATS; i++) {
        if (!taken[i] && !data.seats[i].in_use) {
            return i;
        }
    }
    // The seat of somebody who is not here
    for (int i = 1; i < MULTIPLAYER_SEATS; i++) {
        if (!taken[i]) {
            return i;
        }
    }
    return 0;
}

void multiplayer_players_host_set_seats(const char *const *names)
{
    int newcomers = 0;
    for (int i = 0; i < MULTIPLAYER_SEATS; i++) {
        multiplayer_player_info *seat = &data.seats[i];
        if (!names[i]) {
            seat->present = 0;
            continue;
        }
        if (!seat->in_use) {
            newcomers++;
        }
        seat->in_use = 1;
        seat->present = 1;
        snprintf(seat->name, sizeof(seat->name), "%s", names[i]);
    }
    // Money that belongs to no purse yet: the treasury of a city that was never played together,
    // or what the city earned while it was played alone
    share(city_finance_treasury() - sum_of_purses());
    if (newcomers) {
        // Somebody new at the table: the players who are here put their money together and share it out
        int pool = 0;
        for (int i = 0; i < MULTIPLAYER_SEATS; i++) {
            if (data.seats[i].present) {
                pool += data.seats[i].purse;
                data.seats[i].purse = 0;
            }
        }
        share(pool);
    }
}

void multiplayer_players_reset(void)
{
    memset(&data, 0, sizeof(data));
    memset(earmarked, 0, sizeof(earmarked));
    goods_town = -1;
    city_labor_forget_town_priorities();
    city_labor_forget_town_wages();
    city_finance_forget_town_tax_rates();
    city_sentiment_forget_town_moods();
    city_migration_forget_towns();
    city_ratings_forget_towns();
}

void multiplayer_players_save_state(buffer *buf)
{
    size_t start = buf->index;
    buffer_write_u32(buf, SAVED_MAGIC);
    buffer_write_u8(buf, SAVED_VERSION);
    buffer_write_u8(buf, (uint8_t) data.next_odd_denarius);
    for (int i = 0; i < MULTIPLAYER_SEATS; i++) {
        const multiplayer_player_info *seat = &data.seats[i];
        buffer_write_u8(buf, seat->in_use ? 1 : 0);
        buffer_write_u8(buf, seat->present ? 1 : 0);
        buffer_write_i32(buf, seat->purse);
        // Written byte by byte up to the end of the name, zeroes after it: the same on every computer
        size_t length = strlen(seat->name);
        for (size_t c = 0; c < MULTIPLAYER_SEAT_NAME_MAX; c++) {
            buffer_write_u8(buf, c < length ? (uint8_t) seat->name[c] : 0);
        }
    }
    for (int i = 0; i < MAX_LENT_LEGIONS; i++) {
        int used = data.lent[i].fort_building_id > 0;
        buffer_write_u16(buf, used ? (uint16_t) data.lent[i].fort_building_id : 0);
        buffer_write_u8(buf, used ? (uint8_t) (data.lent[i].lender + 1) : 0);
        buffer_write_u8(buf, used ? (uint8_t) (data.lent[i].to_player + 1) : 0);
    }
    city_labor_save_town_priorities(buf);
    city_finance_save_town_tax_rates(buf);
    city_labor_save_town_wages(buf);
    city_sentiment_save_town_moods(buf);
    city_migration_save_towns(buf);
    city_ratings_save_towns(buf);
    size_t written = buf->index - start;
    if (written > SAVED_SIZE) {
        log_error("The co-op part of the saved game is too large", 0, (int) written);
    }
    for (size_t i = written; i < SAVED_SIZE; i++) {
        buffer_write_u8(buf, 0);
    }
}

void multiplayer_players_load_state(buffer *buf)
{
    size_t start = buf->index;
    multiplayer_players_reset();
    int version = 0;
    if (buffer_read_u32(buf) == SAVED_MAGIC) {
        version = buffer_read_u8(buf);
    }
    if (version >= 1 && version <= SAVED_VERSION) {
        data.next_odd_denarius = buffer_read_u8(buf) % MULTIPLAYER_SEATS;
        for (int i = 0; i < MULTIPLAYER_SEATS; i++) {
            multiplayer_player_info *seat = &data.seats[i];
            seat->in_use = buffer_read_u8(buf) ? 1 : 0;
            seat->present = buffer_read_u8(buf) ? 1 : 0;
            seat->purse = buffer_read_i32(buf);
            for (size_t c = 0; c < MULTIPLAYER_SEAT_NAME_MAX; c++) {
                seat->name[c] = (char) buffer_read_u8(buf);
            }
            seat->name[MULTIPLAYER_SEAT_NAME_MAX - 1] = 0;
        }
        for (int i = 0; version >= 2 && i < MAX_LENT_LEGIONS; i++) {
            data.lent[i].fort_building_id = buffer_read_u16(buf);
            data.lent[i].lender = (int) buffer_read_u8(buf) - 1;
            data.lent[i].to_player = (int) buffer_read_u8(buf) - 1;
            if (!is_seat(data.lent[i].lender) || !is_seat(data.lent[i].to_player)) {
                memset(&data.lent[i], 0, sizeof(data.lent[i]));
            }
        }
    }
    if (version >= 3) {
        city_labor_load_town_priorities(buf);
    } else {
        city_labor_forget_town_priorities();
    }
    if (version >= 4) {
        city_finance_load_town_tax_rates(buf);
        city_labor_load_town_wages(buf);
        city_sentiment_load_town_moods(buf);
        city_migration_load_towns(buf);
    }
    if (version >= 5) {
        city_ratings_load_towns(buf);
    }
    buffer_set(buf, (int) (start + SAVED_SIZE));
}
