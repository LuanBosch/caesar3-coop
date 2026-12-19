#ifndef MULTIPLAYER_PLAYERS_H
#define MULTIPLAYER_PLAYERS_H

#include "building/building.h"
#include "core/buffer.h"
#include "figure/formation.h"

/**
 * @file
 * The players of a co-op city and their money.
 *
 * A city has four seats. Seat 0 is the host's, seats 1 to 3 belong to the players who join. A seat
 * remembers the name of its player, so somebody who comes back another day gets the same seat again.
 * All of this is part of the city: it is saved with it and every computer holds the same values.
 *
 * Every seat has a purse. The purses always add up to the city's treasury:
 * - what a player's own order costs or earns (building, clearing, a festival) goes to that player's purse;
 * - everything the city earns or pays by itself (taxes, wages, trade, tribute) is shared equally
 *   by the players who are in the game at that moment.
 * The treasury itself is left alone, so everything else in the game works as before.
 * Outside a co-op game the purses are not used.
 *
 * Every player also has a town of their own: the buildings that player had built. Only that player
 * can demolish them or change their settings, and a legion takes orders from the player who built its
 * fort. While a player is away from the game, the others look after that town and may do both.
 * The taxes of a house go to the purse of the player who owns it.
 */

#define MULTIPLAYER_SEATS 4
#define MULTIPLAYER_SEAT_NAME_MAX 24

typedef struct {
    int in_use;  /**< Somebody has played from this seat in this city */
    int present; /**< That player is in the game right now */
    int purse;   /**< Denarii */
    char name[MULTIPLAYER_SEAT_NAME_MAX];
} multiplayer_player_info;

// --- for screens ---

/**
 * Whether purses are in use: only in a co-op game
 */
int multiplayer_players_enabled(void);

/**
 * @param player 0 to MULTIPLAYER_SEATS - 1
 * @return The seat; an empty one for a number out of range
 */
const multiplayer_player_info *multiplayer_players_get(int player);

/**
 * Seat of the player at this computer
 */
int multiplayer_players_local(void);

/**
 * Money the player at this computer can spend: the own purse in a co-op game, otherwise the treasury
 */
int multiplayer_players_local_money(void);

/**
 * Number of seats whose player is in the game right now
 */
int multiplayer_players_num_present(void);

/**
 * The local player gives denarii to another player. Nothing happens if the purse does not hold that much.
 */
void multiplayer_players_give_money(int to_player, int amount);

// --- the players' own towns ---

/**
 * The player a building belongs to: the one who had it built. Everything that was there before the
 * players came, and everything built in a game for one, belongs to the host.
 * @return Seat, 0 to MULTIPLAYER_SEATS - 1
 */
int multiplayer_players_owner_of(building *b);

/**
 * Whether a building belongs to a player at all. Ruins, the buildings of the natives and the walls and
 * aqueducts of the map belong to nobody.
 */
int multiplayer_players_has_owner(building *b);

/**
 * Whether the player who is deciding right now may demolish this building or change its settings:
 * the player whose order is being carried out, or on a screen the player at this computer.
 * Always 1 inside a tick of the simulation and outside a co-op game.
 */
int multiplayer_players_may_change(building *b);

/**
 * Whether the player who is deciding right now may clear this building away.
 * With MULTIPLAYER_SHARED_DEMOLITION that is every player; without it, the same as may_change.
 */
int multiplayer_players_may_demolish(building *b);

/**
 * How many barracks the map may have: one for every player who has a seat in this city, whoever
 * builds them. The players asked for this on 19 Dec 2026: with one barracks for all of them, the
 * soldiers of the harder provinces could not be trained fast enough. 1 outside a co-op game.
 */
int multiplayer_players_barracks_allowed(void);

/**
 * The same for giving orders to a legion: it answers to the player who built its fort
 */
int multiplayer_players_may_command(const formation *m);

/**
 * The player a legion answers to
 */
int multiplayer_players_owner_of_legion(const formation *m);

/**
 * The player a legion is lent to: that player commands it as well as its owner does.
 * @return The player, or -1 if the legion is not lent to anybody
 */
int multiplayer_players_legion_lent_to(const formation *m);

/**
 * Carries out the order of a player to lend one of their legions, or to take it back
 * @param by_player The player who gives the order: it only counts from the owner of the legion
 * @param formation_id The legion
 * @param to_player The player who gets to command it, -1 to take it back
 */
void multiplayer_players_execute_lend_legion(int by_player, int formation_id, int to_player);

/**
 * @return How many legions are lent to another player right now, for tests
 */
int multiplayer_players_num_lent_legions(void);

/**
 * Money of the simulation since the program started: what went to or came from single players,
 * and what all players shared. For tests.
 */
void multiplayer_players_get_test_totals(int *own_in, int *own_out, int *shared_in, int *shared_out);

/**
 * Tells the player at this computer that a building or a legion was left alone because it belongs
 * to somebody else. Says nothing while the order of another player is being carried out.
 * @param owner Seat of the owner
 * @param is_legion 1 for a legion, 0 for a building
 */
void multiplayer_players_say_not_yours(int owner, int is_legion);

/**
 * Number of times something was left alone at this computer because it belongs to somebody else.
 * Not part of the city: for the tests.
 */
int multiplayer_players_num_refusals(void);

/**
 * Whether the map shows the colour of the owner under every building. A setting of this computer only.
 */
int multiplayer_players_show_town_colors(void);
void multiplayer_players_set_show_town_colors(int show);

/**
 * Counts the town of a player
 * @param player Seat
 * @param people Receives the number of people who live in the player's houses
 * @param buildings Receives the number of the player's buildings, houses included
 */
void multiplayer_players_count_town(int player, int *people, int *buildings);

// --- for the simulation ---

/**
 * To be called inside a tick for money the treasury received that belongs to one player, such as the
 * taxes of that player's houses. It goes to that purse when the tick is settled instead of being
 * shared. If the player is not in the game, it is shared after all.
 */
void multiplayer_players_earmark(int player, int amount);

/**
 * The same for money that a building earned or cost: it goes to the purse of the player who owns it.
 * Only counts inside a tick of the simulation; what an order of a player costs is settled with that order.
 * @param b The building, such as the warehouse that sold goods to a trader
 * @param amount Denarii, negative for a cost
 */
void multiplayer_players_earmark_for_owner(building *b, int amount);

/**
 * Splits an amount of the running tick over the players by the number of people who live in their houses
 * @param amount Denarii, negative for a cost
 */
void multiplayer_players_earmark_by_people(int amount);

/**
 * The people a player sees as theirs: those of their own town in a co-op game, the whole city otherwise
 */
int multiplayer_players_local_people(void);

/**
 * Counts the workers in the buildings of every player
 * @param workers Receives the number of workers per player
 */
void multiplayer_players_count_workers(int workers[MULTIPLAYER_SEATS]);

/**
 * Interest on debt, for every player on their own debt
 * @return The interest of all players together, which the city pays this month
 */
int multiplayer_players_charge_interest(void);

/**
 * What the towns share. The players first asked for towns that keep everything to themselves, played
 * that, and then asked (16 Dec 2026) to share goods, spare workers, trade and temples. Money, taxes,
 * wages, mood, migration and ratings stay each town's own. The code for the other choice is kept:
 * set one of these to 0 to have it back.
 *
 * GOODS: any building takes goods from and brings goods to the storage of any player, markets feed
 *   the houses of every player, docks serve every player's warehouses.
 * WORKERS: a town's people work in its own buildings first; those it has no work for work in the
 *   buildings of the towns that are short of workers, which pay them.
 * TRADE: what imports cost and exports bring in, and the price of a trade route, is split evenly.
 * TEMPLES: for a town's culture rating all places of worship on the map count, against all people.
 * DEMOLITION (asked for on 17 Dec 2026): every player can clear away any building, also one of
 *   another player's town. Changing a building's settings stays with its owner.
 */
#define MULTIPLAYER_SHARED_DEMOLITION 1
#define MULTIPLAYER_SHARED_GOODS 1
#define MULTIPLAYER_SHARED_WORKERS 1
#define MULTIPLAYER_SHARED_TRADE 1
#define MULTIPLAYER_SHARED_TEMPLES 1

/**
 * Pays an amount to, or takes it from, the owner of a building for trade: nothing when trade is shared,
 * so that the amount stays with the city and is split evenly
 */
void multiplayer_players_earmark_trade_for_owner(building *b, int amount);

/**
 * For the tests: what trade cost and brought in on this computer since the program started, split evenly
 */
void multiplayer_players_get_trade_split_evenly(int *paid, int *earned);

/**
 * Co-op: goods stay in the town they belong to. While "a town is at work" (a walker that carries goods for one
 * of its buildings has its turn, a building of it looks for a storage, or its player gave an order that takes
 * goods) every search through storage buildings, workshops and the like only finds what belongs to that town.
 * With no town at work, as for the sums of the whole map and for traders from other cities, everything is found.
 * @param town The town that is at work from now on, -1 for none
 */
void multiplayer_players_set_goods_town(int town);

/**
 * @return 1 if the building can be used by the town that is at work, or if no town is at work
 */
int multiplayer_players_goods_reach(building *b);

/**
 * Puts the town of a building at work, unless a town is at work already
 * @return What to hand to multiplayer_players_end_goods afterwards
 */
int multiplayer_players_begin_goods_of(building *b);
void multiplayer_players_end_goods(int town_before);

/**
 * @return The player a screen is being shown to, or -1 while the simulation or an order is running
 *         (they see the whole map) and outside a co-op game
 */
int multiplayer_players_town_on_screen(void);

/**
 * Whether the player who is deciding right now has no money left to spend: the player whose order is
 * being carried out, or on a screen the player at this computer. Always 0 inside a tick of the
 * simulation and outside a co-op game.
 */
int multiplayer_players_current_is_out_of_money(void);

/**
 * To be called after an order of a player was carried out: what it did to the treasury goes to a purse
 * @param player Player who gave the order
 * @param shared 1 if all players share it instead
 */
void multiplayer_players_settle_order(int player, int shared);

/**
 * To be called after every tick: what the tick did to the treasury is shared by the players in the game
 */
void multiplayer_players_settle_tick(void);

/**
 * Carries out MP_CALL_GIVE_MONEY and MP_CALL_PLAYER_LEFT
 */
void multiplayer_players_execute_give_money(int from_player, int to_player, int amount);
void multiplayer_players_execute_player_left(int player);

// --- for the host, right before it sends its city to the others ---

/**
 * Seat that a player with this name should get
 * @param name Name of the player
 * @param taken taken[seat] is 1 for seats that already went to somebody else. Seat 0 is the host's.
 * @return Seat 1 to 3, or 0 if all are taken
 */
int multiplayer_players_host_choose_seat(const char *name, const int *taken);

/**
 * Says who sits where. A seat that gets a player for the first time shares the money
 * with the players that are present.
 * @param names names[seat] is the name of the player in that seat, or 0 if nobody is there
 */
void multiplayer_players_host_set_seats(const char *const *names);

// --- for the saved game ---

void multiplayer_players_reset(void);
void multiplayer_players_save_state(buffer *buf);
void multiplayer_players_load_state(buffer *buf);

#endif // MULTIPLAYER_PLAYERS_H
