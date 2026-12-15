#include "players.h"

#include "building/properties.h"
#include "city/finance.h"
#include "city/warning.h"
#include "core/string.h"
#include "multiplayer/call.h"
#include "multiplayer/command.h"
#include "multiplayer/session.h"

#include <stdio.h>
#include <string.h>

#define SAVED_SIZE 284 // the unused space at the end of a saved game
#define SAVED_MAGIC 0x504f4f43u // "COOP"
#define SAVED_VERSION 1
#define DEBT_LIMIT 5000
#define MAX_GIFT 1000000

static struct {
    multiplayer_player_info seats[MULTIPLAYER_SEATS];
    int next_odd_denarius; // seat that gets the next denarius that cannot be shared equally
} data;

static const multiplayer_player_info empty_seat;

// Money of the tick that is running which belongs to one player. Empty between ticks, so not saved.
static int earmarked[MULTIPLAYER_SEATS];
static int refusals;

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
    if (multiplayer_players_enabled() && is_seat(player)) {
        earmarked[player] += amount;
    }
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
        }
        earmarked[i] = 0;
    }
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

int multiplayer_players_owner_of_legion(const formation *m)
{
    if (m->building_id <= 0 || m->building_id >= building_count()) {
        return 0;
    }
    return multiplayer_players_owner_of(building_get(m->building_id));
}

int multiplayer_players_may_command(const formation *m)
{
    return may_decide_for(multiplayer_players_owner_of_legion(m));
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
    size_t written = buf->index - start;
    for (size_t i = written; i < SAVED_SIZE; i++) {
        buffer_write_u8(buf, 0);
    }
}

void multiplayer_players_load_state(buffer *buf)
{
    size_t start = buf->index;
    multiplayer_players_reset();
    if (buffer_read_u32(buf) == SAVED_MAGIC && buffer_read_u8(buf) == SAVED_VERSION) {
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
    }
    buffer_set(buf, (int) (start + SAVED_SIZE));
}
