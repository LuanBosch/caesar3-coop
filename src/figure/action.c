#include "action.h"

#include "building/building.h"
#include "multiplayer/players.h"

#include "city/entertainment.h"
#include "city/figures.h"
#include "figure/figure.h"
#include "figuretype/animal.h"
#include "figuretype/cartpusher.h"
#include "figuretype/crime.h"
#include "figuretype/depot.h"
#include "figuretype/docker.h"
#include "figuretype/editor.h"
#include "figuretype/enemy.h"
#include "figuretype/entertainer.h"
#include "figuretype/maintenance.h"
#include "figuretype/migrant.h"
#include "figuretype/missile.h"
#include "figuretype/native.h"
#include "figuretype/service.h"
#include "figuretype/soldier.h"
#include "figuretype/supplier.h"
#include "figuretype/trader.h"
#include "figuretype/wall.h"
#include "figuretype/water.h"
#include "figuretype/workcamp.h"


static void figure_nobody_action(figure *f)
{}

static void (*figure_action_callbacks[])(figure *f) = {
    figure_nobody_action, //0
    figure_immigrant_action,
    figure_emigrant_action,
    figure_homeless_action,
    figure_cartpusher_action,
    figure_labor_seeker_action,
    figure_explosion_cloud_action,
    figure_tax_collector_action,
    figure_engineer_action,
    figure_warehouseman_action,
    figure_prefect_action, //10
    figure_soldier_action,
    figure_soldier_action,
    figure_soldier_action,
    figure_military_standard_action,
    figure_entertainer_action,
    figure_entertainer_action,
    figure_entertainer_action,
    figure_entertainer_action,
    figure_trade_caravan_action,
    figure_trade_ship_action, //20
    figure_trade_caravan_donkey_action,
    figure_protestor_action,
    figure_rioter_action,
    figure_rioter_action,
    figure_fishing_boat_action,
    figure_market_trader_action,
    figure_priest_action,
    figure_school_child_action,
    figure_teacher_action,
    figure_librarian_action, //30
    figure_barber_action,
    figure_bathhouse_worker_action,
    figure_doctor_action,
    figure_doctor_action,
    figure_worker_action,
    figure_editor_flag_action,
    figure_flotsam_action,
    figure_docker_action,
    figure_supplier_action,
    figure_patrician_action, //40
    figure_indigenous_native_action,
    figure_tower_sentry_action,
    figure_enemy43_spear_action,
    figure_enemy44_sword_action,
    figure_enemy45_sword_action,
    figure_enemy_camel_action,
    figure_enemy_elephant_action,
    figure_enemy_chariot_action,
    figure_enemy49_fast_sword_action,
    figure_enemy50_sword_action, //50
    figure_enemy51_spear_action,
    figure_enemy52_mounted_archer_action,
    figure_enemy53_axe_action,
    figure_enemy_gladiator_action,
    figure_nobody_action,
    figure_nobody_action,
    figure_enemy_caesar_legionary_action,
    figure_native_trader_action,
    figure_arrow_action,
    figure_javelin_action, //60
    figure_bolt_action,
    figure_ballista_action,
    figure_nobody_action,
    figure_missionary_action,
    figure_seagulls_action,
    figure_delivery_boy_action,
    figure_shipwreck_action,
    figure_sheep_action,
    figure_wolf_action,
    figure_zebra_action, //70
    figure_spear_action,
    figure_hippodrome_horse_action,
    figure_workcamp_worker_action,
    figure_workcamp_slave_action,
    figure_workcamp_architect_action,
    figure_supplier_action,
    figure_delivery_boy_action,
    figure_supplier_action,
    figure_tavern_action,
    figure_supplier_action, // 80
    figure_tourist_action,
    figure_watchman_action,
    figure_watchtower_archer_action,
    figure_friendly_arrow_action,
    figure_supplier_action,
    figure_robber_action,
    figure_looter_action,
    figure_delivery_boy_action,
    figure_supplier_action,
    figure_fort_supplier_action, // 90
    figure_depot_cartpusher_action,
    figure_soldier_action,
    figure_beggar_action,
    figure_soldier_action,
    figure_enemy_catapult_action,
    figure_catapult_missile_action,
    figure_plebian_action,
    figure_dog_action,
    figure_supplier_action,
};

// Co-op: the walkers that fetch, bring and hand out goods for a building. While one of them has its turn,
// only the storage, workshops and houses of the town of that building exist for it. Traders from other
// cities and the carts of a cart depot are not among them: they go where the players send them.
static int carries_goods_for_a_town(const figure *f)
{
    if (f->building_id <= 0 || f->building_id >= building_count()) {
        return 0;
    }
    switch (f->type) {
        case FIGURE_CART_PUSHER:
        case FIGURE_WAREHOUSEMAN:
        case FIGURE_MARKET_TRADER:
        case FIGURE_MARKET_SUPPLIER:
        case FIGURE_DOCKER:
        case FIGURE_WORK_CAMP_WORKER:
        case FIGURE_WORK_CAMP_SLAVE:
        case FIGURE_WORK_CAMP_ARCHITECT:
        case FIGURE_MESS_HALL_SUPPLIER:
        case FIGURE_MESS_HALL_COLLECTOR:
        case FIGURE_MESS_HALL_FORT_SUPPLIER:
        case FIGURE_PRIEST_SUPPLIER:
        case FIGURE_BARKEEP:
        case FIGURE_BARKEEP_SUPPLIER:
        case FIGURE_CARAVANSERAI_SUPPLIER:
        case FIGURE_CARAVANSERAI_COLLECTOR:
        case FIGURE_LIGHTHOUSE_SUPPLIER:
        case FIGURE_HIGHWAY_STATION_SUPPLIER: {
            building *home = building_get(f->building_id);
            return home->state != BUILDING_STATE_UNUSED && multiplayer_players_has_owner(home);
        }
        default:
            return 0;
    }
}

// For tests: how often a walker that carries goods for one town was on its way to a building of another
static int trips_outside_town;
// The same counted per stretch of 500 ticks: trips that began before a town changed hands die out,
// trips that the rules still allow keep coming
static int trips_this_round;
static int trips_last_round;
static int ticks_this_round;
static int last_trip_figure_type;
static int last_trip_building_type;

static void note_destination_outside_town(const figure *f)
{
    // A market trader roams: what it keeps as destination is a gate or tower on its way, not a place for goods
    if (f->type == FIGURE_MARKET_TRADER) {
        return;
    }
    if (f->state != FIGURE_STATE_ALIVE || f->destination_building_id <= 0 ||
        f->destination_building_id >= building_count() || f->destination_building_id == f->building_id) {
        return;
    }
    building *destination = building_get(f->destination_building_id);
    if (destination->state != BUILDING_STATE_IN_USE || !multiplayer_players_has_owner(destination) ||
        destination->house_size) {
        return;
    }
    if (multiplayer_players_owner_of(destination) != multiplayer_players_owner_of(building_get(f->building_id))) {
        trips_outside_town++;
        trips_this_round++;
        last_trip_figure_type = f->type;
        last_trip_building_type = destination->type;
    }
}

int figure_action_trips_outside_town(int *figure_type, int *building_type, int *recent)
{
    *figure_type = last_trip_figure_type;
    *building_type = last_trip_building_type;
    *recent = trips_last_round;
    return trips_outside_town;
}

void figure_action_handle(void)
{
    if (++ticks_this_round >= 500) {
        ticks_this_round = 0;
        trips_last_round = trips_this_round;
        trips_this_round = 0;
    }
    city_figures_reset();
    city_entertainment_set_hippodrome_has_race(0);
    for (unsigned int i = 1; i < figure_count(); i++) {
        figure *f = figure_get(i);
        if (f->state) {
            if (f->targeted_by_figure_id) {
                figure *attacker = figure_get(f->targeted_by_figure_id);
                if (attacker->state != FIGURE_STATE_ALIVE) {
                    f->targeted_by_figure_id = 0;
                }
                if (attacker->target_figure_id != i) {
                    f->targeted_by_figure_id = 0;
                }
            }
            int carries_goods = multiplayer_players_enabled() && carries_goods_for_a_town(f);
            if (carries_goods) {
                multiplayer_players_set_goods_town(multiplayer_players_owner_of(building_get(f->building_id)));
            }
            figure_action_callbacks[f->type](f);
            if (carries_goods) {
                multiplayer_players_set_goods_town(-1);
                note_destination_outside_town(f);
            }
            if (f->state == FIGURE_STATE_DEAD) {
                figure_delete(f);
            }
        }
    }
}
