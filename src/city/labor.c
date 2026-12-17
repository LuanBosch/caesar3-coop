#include "labor.h"

#include "building/building.h"
#include "building/monument.h"
#include "building/properties.h"
#include "core/config.h"
#include "city/data_private.h"
#include "city/gods.h"
#include "city/message.h"
#include "city/population.h"
#include "core/calc.h"
#include "core/random.h"
#include "game/time.h"
#include "multiplayer/command.h"
#include "multiplayer/players.h"
#include "multiplayer/session.h"
#include "scenario/data.h"
#include "scenario/property.h"

#include <stdint.h>
#include <string.h>

#define PLEB_PERCENTAGE 45

typedef enum {
    LABOR_CATEGORY_NONE = 0,
    LABOR_CATEGORY_INDUSTRY_COMMERCE,
    LABOR_CATEGORY_FOOD_PRODUCTION,
    LABOR_CATEGORY_ENGINEERING,
    LABOR_CATEGORY_WATER,
    LABOR_CATEGORY_PREFECTURES,
    LABOR_CATEGORY_MILITARY,
    LABOR_CATEGORY_ENTERTAINMENT,
    LABOR_CATEGORY_HEALTH_EDUCATION,
    LABOR_CATEGORY_GOVERNANCE_RELIGION,
    LABOR_CATEGORY_MAX
} labor_category;

static const int CATEGORY_FOR_BUILDING_TYPE[BUILDING_TYPE_MAX] = {
    [BUILDING_OLIVE_FARM]         = LABOR_CATEGORY_INDUSTRY_COMMERCE,
    [BUILDING_VINES_FARM]         = LABOR_CATEGORY_INDUSTRY_COMMERCE,
    [BUILDING_MARKET]             = LABOR_CATEGORY_INDUSTRY_COMMERCE,
    [BUILDING_WAREHOUSE]          = LABOR_CATEGORY_INDUSTRY_COMMERCE,
    [BUILDING_DOCK]               = LABOR_CATEGORY_INDUSTRY_COMMERCE,
    [BUILDING_MARBLE_QUARRY]      = LABOR_CATEGORY_INDUSTRY_COMMERCE,
    [BUILDING_IRON_MINE]          = LABOR_CATEGORY_INDUSTRY_COMMERCE,
    [BUILDING_TIMBER_YARD]        = LABOR_CATEGORY_INDUSTRY_COMMERCE,
    [BUILDING_CLAY_PIT]           = LABOR_CATEGORY_INDUSTRY_COMMERCE,
    [BUILDING_WINE_WORKSHOP]      = LABOR_CATEGORY_INDUSTRY_COMMERCE,
    [BUILDING_OIL_WORKSHOP]       = LABOR_CATEGORY_INDUSTRY_COMMERCE,
    [BUILDING_WEAPONS_WORKSHOP]   = LABOR_CATEGORY_INDUSTRY_COMMERCE,
    [BUILDING_FURNITURE_WORKSHOP] = LABOR_CATEGORY_INDUSTRY_COMMERCE,
    [BUILDING_POTTERY_WORKSHOP]   = LABOR_CATEGORY_INDUSTRY_COMMERCE,
    [BUILDING_GOLD_MINE]          = LABOR_CATEGORY_INDUSTRY_COMMERCE,
    [BUILDING_CITY_MINT]          = LABOR_CATEGORY_INDUSTRY_COMMERCE,
    [BUILDING_SAND_PIT]           = LABOR_CATEGORY_INDUSTRY_COMMERCE,
    [BUILDING_STONE_QUARRY]       = LABOR_CATEGORY_INDUSTRY_COMMERCE,
    [BUILDING_CONCRETE_MAKER]     = LABOR_CATEGORY_INDUSTRY_COMMERCE,
    [BUILDING_BRICKWORKS]         = LABOR_CATEGORY_INDUSTRY_COMMERCE,
    [BUILDING_DEPOT]              = LABOR_CATEGORY_INDUSTRY_COMMERCE,

    [BUILDING_DISTRIBUTION_CENTER_UNUSED] = LABOR_CATEGORY_INDUSTRY_COMMERCE,

    [BUILDING_GRANARY]        = LABOR_CATEGORY_FOOD_PRODUCTION,
    [BUILDING_SHIPYARD]       = LABOR_CATEGORY_FOOD_PRODUCTION,
    [BUILDING_WHEAT_FARM]     = LABOR_CATEGORY_FOOD_PRODUCTION,
    [BUILDING_VEGETABLE_FARM] = LABOR_CATEGORY_FOOD_PRODUCTION,
    [BUILDING_FRUIT_FARM]     = LABOR_CATEGORY_FOOD_PRODUCTION,
    [BUILDING_WHARF]          = LABOR_CATEGORY_FOOD_PRODUCTION,
    [BUILDING_PIG_FARM]       = LABOR_CATEGORY_FOOD_PRODUCTION,

    [BUILDING_ENGINEERS_POST]  = LABOR_CATEGORY_ENGINEERING,
    [BUILDING_WORKCAMP]        = LABOR_CATEGORY_ENGINEERING,
    [BUILDING_ARCHITECT_GUILD] = LABOR_CATEGORY_ENGINEERING,
    [BUILDING_HIGHWAY_STATION]       = LABOR_CATEGORY_ENGINEERING,

    [BUILDING_FOUNTAIN]   = LABOR_CATEGORY_WATER,

    [BUILDING_PREFECTURE] = LABOR_CATEGORY_PREFECTURES,

    [BUILDING_FORT_ARCHERS]             = LABOR_CATEGORY_MILITARY,
    [BUILDING_FORT_LEGIONARIES]         = LABOR_CATEGORY_MILITARY,
    [BUILDING_FORT_JAVELIN]             = LABOR_CATEGORY_MILITARY,
    [BUILDING_FORT_MOUNTED]             = LABOR_CATEGORY_MILITARY,
    [BUILDING_FORT_AUXILIA_INFANTRY]    = LABOR_CATEGORY_MILITARY,
    [BUILDING_GATEHOUSE]        = LABOR_CATEGORY_MILITARY,
    [BUILDING_TOWER]            = LABOR_CATEGORY_MILITARY,
    [BUILDING_MILITARY_ACADEMY] = LABOR_CATEGORY_MILITARY,
    [BUILDING_BARRACKS]         = LABOR_CATEGORY_MILITARY,
    [BUILDING_MESS_HALL]        = LABOR_CATEGORY_MILITARY,
    [BUILDING_WATCHTOWER]       = LABOR_CATEGORY_MILITARY,
    [BUILDING_ARMOURY]          = LABOR_CATEGORY_MILITARY,

    [BUILDING_AMPHITHEATER]     = LABOR_CATEGORY_ENTERTAINMENT,
    [BUILDING_THEATER]          = LABOR_CATEGORY_ENTERTAINMENT,
    [BUILDING_HIPPODROME]       = LABOR_CATEGORY_ENTERTAINMENT,
    [BUILDING_COLOSSEUM]        = LABOR_CATEGORY_ENTERTAINMENT,
    [BUILDING_GLADIATOR_SCHOOL] = LABOR_CATEGORY_ENTERTAINMENT,
    [BUILDING_LION_HOUSE]       = LABOR_CATEGORY_ENTERTAINMENT,
    [BUILDING_ACTOR_COLONY]     = LABOR_CATEGORY_ENTERTAINMENT,
    [BUILDING_CHARIOT_MAKER]    = LABOR_CATEGORY_ENTERTAINMENT,
    [BUILDING_TAVERN]           = LABOR_CATEGORY_ENTERTAINMENT,
    [BUILDING_ARENA]            = LABOR_CATEGORY_ENTERTAINMENT,

    [BUILDING_DOCTOR]       = LABOR_CATEGORY_HEALTH_EDUCATION,
    [BUILDING_HOSPITAL]     = LABOR_CATEGORY_HEALTH_EDUCATION,
    [BUILDING_BATHHOUSE]    = LABOR_CATEGORY_HEALTH_EDUCATION,
    [BUILDING_BARBER]       = LABOR_CATEGORY_HEALTH_EDUCATION,
    [BUILDING_SCHOOL]       = LABOR_CATEGORY_HEALTH_EDUCATION,
    [BUILDING_ACADEMY]      = LABOR_CATEGORY_HEALTH_EDUCATION,
    [BUILDING_LIBRARY]      = LABOR_CATEGORY_HEALTH_EDUCATION,
    [BUILDING_MISSION_POST] = LABOR_CATEGORY_HEALTH_EDUCATION,
    [BUILDING_LATRINES]     = LABOR_CATEGORY_HEALTH_EDUCATION,
    
    [BUILDING_SMALL_TEMPLE_CERES]   = LABOR_CATEGORY_GOVERNANCE_RELIGION,
    [BUILDING_SMALL_TEMPLE_NEPTUNE] = LABOR_CATEGORY_GOVERNANCE_RELIGION,
    [BUILDING_SMALL_TEMPLE_MERCURY] = LABOR_CATEGORY_GOVERNANCE_RELIGION,
    [BUILDING_SMALL_TEMPLE_MARS]    = LABOR_CATEGORY_GOVERNANCE_RELIGION,
    [BUILDING_SMALL_TEMPLE_VENUS]   = LABOR_CATEGORY_GOVERNANCE_RELIGION,
    [BUILDING_LARGE_TEMPLE_CERES]   = LABOR_CATEGORY_GOVERNANCE_RELIGION,
    [BUILDING_LARGE_TEMPLE_NEPTUNE] = LABOR_CATEGORY_GOVERNANCE_RELIGION,
    [BUILDING_LARGE_TEMPLE_MERCURY] = LABOR_CATEGORY_GOVERNANCE_RELIGION,
    [BUILDING_LARGE_TEMPLE_MARS]    = LABOR_CATEGORY_GOVERNANCE_RELIGION,
    [BUILDING_LARGE_TEMPLE_VENUS]   = LABOR_CATEGORY_GOVERNANCE_RELIGION,
    [BUILDING_GRAND_TEMPLE_CERES]   = LABOR_CATEGORY_GOVERNANCE_RELIGION,
    [BUILDING_GRAND_TEMPLE_NEPTUNE] = LABOR_CATEGORY_GOVERNANCE_RELIGION,
    [BUILDING_GRAND_TEMPLE_MERCURY] = LABOR_CATEGORY_GOVERNANCE_RELIGION,
    [BUILDING_GRAND_TEMPLE_MARS]    = LABOR_CATEGORY_GOVERNANCE_RELIGION,
    [BUILDING_GRAND_TEMPLE_VENUS]   = LABOR_CATEGORY_GOVERNANCE_RELIGION,
    [BUILDING_PANTHEON]             = LABOR_CATEGORY_GOVERNANCE_RELIGION,
    [BUILDING_SENATE]               = LABOR_CATEGORY_GOVERNANCE_RELIGION,
    [BUILDING_FORUM]                = LABOR_CATEGORY_GOVERNANCE_RELIGION,
    [BUILDING_ORACLE]               = LABOR_CATEGORY_GOVERNANCE_RELIGION,
    [BUILDING_LIGHTHOUSE]           = LABOR_CATEGORY_GOVERNANCE_RELIGION,
    [BUILDING_CARAVANSERAI]         = LABOR_CATEGORY_GOVERNANCE_RELIGION,
};

static struct {
    labor_category category;
    int workers;
} DEFAULT_PRIORITY[LABOR_CATEGORY_MAX] = {
    {LABOR_CATEGORY_ENGINEERING, 3},
    {LABOR_CATEGORY_WATER, 1},
    {LABOR_CATEGORY_PREFECTURES, 3},
    {LABOR_CATEGORY_MILITARY, 2},
    {LABOR_CATEGORY_FOOD_PRODUCTION, 4},
    {LABOR_CATEGORY_INDUSTRY_COMMERCE, 2},
    {LABOR_CATEGORY_ENTERTAINMENT, 1},
    {LABOR_CATEGORY_HEALTH_EDUCATION, 1},
    {LABOR_CATEGORY_GOVERNANCE_RELIGION, 1},
};

// Co-op: every player has a workforce of their own. The people of a player's houses work in that player's
// buildings first, and each player sets their own priorities. Those a town has no work for work in the
// buildings of the towns that are short of workers (MULTIPLAYER_SHARED_WORKERS). The figures of the whole
// map stay in city_data.labor, as the sum of the towns, for everything that still looks at the map as one
// city. A town's figures are about its own people: where they work, at home or for an ally, they have work.
typedef struct {
    int workers_available;
    int workers_needed; // workers that are missing
    int workers_employed;
    int workers_unemployed;
    int unemployment_percentage;
    int workers_lent;     // of its people, how many work for other towns
    int workers_borrowed; // how many people of other towns work here
    labor_category_data categories[10]; // the priority in here is the one the player chose
} town_labor;

static town_labor towns[MULTIPLAYER_SEATS];
static int priorities_loaded;
// While the workers of one town are handed out, only the buildings of that town are looked at
static int town_in_progress = -1;

static int is_in_town_in_progress(building *b)
{
    return town_in_progress < 0 || multiplayer_players_owner_of(b) == town_in_progress;
}

// Whose figures a caller gets. The simulation and the orders of the players work with the whole map
// (-1), so that every computer calculates the same. A screen shows the town of the player in front of it.
static int town_for_caller(void)
{
    if (!multiplayer_players_enabled() || multiplayer_session_is_running_tick() ||
        multiplayer_command_current_player() >= 0) {
        return -1;
    }
    return multiplayer_players_local();
}

int city_labor_unemployment_percentage(void)
{
    int town = town_for_caller();
    return town < 0 ? city_data.labor.unemployment_percentage : towns[town].unemployment_percentage;
}

int city_labor_unemployment_percentage_for_senate(void)
{
    return city_data.labor.unemployment_percentage_for_senate;
}

int city_labor_workers_needed(void)
{
    int town = town_for_caller();
    return town < 0 ? city_data.labor.workers_needed : towns[town].workers_needed;
}

int city_labor_workers_employed(void)
{
    int town = town_for_caller();
    return town < 0 ? city_data.labor.workers_employed : towns[town].workers_employed;
}

int city_labor_workers_unemployed(void)
{
    int town = town_for_caller();
    return town < 0 ? city_data.labor.workers_unemployed : towns[town].workers_unemployed;
}

// Co-op: every town pays the wages it chooses. Kept as the wages plus one: 0 means that the town has never
// set them and follows the wages of the city.
static uint8_t town_wages[MULTIPLAYER_SEATS];

static int wages_of_town(int town)
{
    return town_wages[town] ? town_wages[town] - 1 : city_data.labor.wages;
}

int city_labor_wages(void)
{
    // A screen shows the wages of the player's own town
    int town = town_for_caller();
    return town < 0 ? city_data.labor.wages : wages_of_town(town);
}

int city_labor_wages_of_town(int town)
{
    return town >= 0 && town < MULTIPLAYER_SEATS && multiplayer_players_enabled() ?
        wages_of_town(town) : city_data.labor.wages;
}

void city_labor_water_of_town(int town, int *buildings, int *workers_needed, int *workers_allocated)
{
    const labor_category_data *water = town >= 0 && town < MULTIPLAYER_SEATS && multiplayer_players_enabled() ?
        &towns[town].categories[LABOR_CATEGORY_WATER - 1] : &city_data.labor.categories[LABOR_CATEGORY_WATER - 1];
    *buildings = water->buildings;
    *workers_needed = water->workers_needed;
    *workers_allocated = water->workers_allocated;
}

int city_labor_unemployment_percentage_of_town(int town)
{
    return town >= 0 && town < MULTIPLAYER_SEATS && multiplayer_players_enabled() ?
        towns[town].unemployment_percentage : city_data.labor.unemployment_percentage;
}

void city_labor_change_wages(int amount)
{
    city_data.labor.wages += amount;
    city_data.labor.wages = calc_bound(city_data.labor.wages, 0, 100);
    // An order for the whole city holds for every town
    for (int town = 0; town < MULTIPLAYER_SEATS; town++) {
        if (town_wages[town]) {
            town_wages[town] = (uint8_t) (city_data.labor.wages + 1);
        }
    }
}

void city_labor_set_town_wages(int town, int wages)
{
    if (town < 0 || town >= MULTIPLAYER_SEATS) {
        return;
    }
    // From the first wages that a town sets, every town keeps its own
    for (int i = 0; i < MULTIPLAYER_SEATS; i++) {
        if (!town_wages[i]) {
            town_wages[i] = (uint8_t) (city_data.labor.wages + 1);
        }
    }
    town_wages[town] = (uint8_t) (calc_bound(wages, 0, 100) + 1);
    // The wages of the city as a whole, which it keeps when it is played alone again: the average of its towns
    int sum = 0;
    int in_use = 0;
    for (int i = 0; i < MULTIPLAYER_SEATS; i++) {
        if (multiplayer_players_get(i)->in_use) {
            sum += wages_of_town(i);
            in_use++;
        }
    }
    if (in_use) {
        city_data.labor.wages = sum / in_use;
    }
}

void city_labor_forget_town_wages(void)
{
    memset(town_wages, 0, sizeof(town_wages));
}

void city_labor_save_town_wages(buffer *buf)
{
    for (int town = 0; town < MULTIPLAYER_SEATS; town++) {
        buffer_write_u8(buf, town_wages[town]);
    }
}

void city_labor_load_town_wages(buffer *buf)
{
    for (int town = 0; town < MULTIPLAYER_SEATS; town++) {
        int wages = buffer_read_u8(buf);
        town_wages[town] = (uint8_t) (wages <= 101 ? wages : 0);
    }
}

int city_labor_wages_rome(void)
{
    return city_data.labor.wages_rome;
}

int city_labor_raise_wages_rome(void)
{
    if (city_data.labor.wages_rome >= scenario.random_events.max_wages) {
        return 0;
    }
    city_data.labor.wages_rome += 1 + (random_byte_alt() & 3);
    if (city_data.labor.wages_rome > scenario.random_events.max_wages) {
        city_data.labor.wages_rome = scenario.random_events.max_wages;
    }
    return 1;
}

int city_labor_lower_wages_rome(void)
{
    if (city_data.labor.wages_rome <= scenario.random_events.min_wages) {
        return 0;
    }
    city_data.labor.wages_rome -= 1 + (random_byte_alt() & 3);
    if (city_data.labor.wages_rome < scenario.random_events.min_wages) {
        city_data.labor.wages_rome = scenario.random_events.min_wages;
    }
    return 1;
}

const labor_category_data *city_labor_category(int category)
{
    int town = town_for_caller();
    return town < 0 ? &city_data.labor.categories[category] : &towns[town].categories[category];
}

void city_labor_calculate_workers(int num_plebs, int num_patricians)
{
    int venus_blessing_modifier = 0;
    city_data.population.percentage_plebs = calc_percentage(num_plebs, num_plebs + num_patricians);

    if (config_get(CONFIG_GP_CH_FIXED_WORKERS)) {
        venus_blessing_modifier = city_god_venus_bonus_employment();
        city_data.population.working_age = calc_adjust_with_percentage(num_plebs, PLEB_PERCENTAGE + venus_blessing_modifier);
        city_data.labor.workers_available = city_data.population.working_age;
    } else {
        city_data.population.working_age = calc_adjust_with_percentage(city_population_people_of_working_age(), 60);
        city_data.labor.workers_available = calc_adjust_with_percentage(
            city_data.population.working_age, city_data.population.percentage_plebs);
    }
}

static int is_industry_disabled(building *b)
{
    if (!b->output_resource_id || b->output_resource_id == RESOURCE_DENARII) {
        return 0;
    }
    int resource = b->output_resource_id;
    if (city_data.resource.mothballed[resource]) {
        return 1;
    }
    return 0;
}

static int should_have_workers(building *b, int category, int check_access)
{
    if (category == LABOR_CATEGORY_NONE) {
        return 0;
    }

    if (b->type == BUILDING_LATRINES) {
        return 1;
    }

    if (category == LABOR_CATEGORY_ENTERTAINMENT) {
        if (b->type == BUILDING_HIPPODROME && b->prev_part_building_id) {
            return 0;
        }
    } else if (category == LABOR_CATEGORY_FOOD_PRODUCTION || category == LABOR_CATEGORY_INDUSTRY_COMMERCE) {
        if (is_industry_disabled(b)) {
            return 0;
        }
    }
    // engineering and water are always covered
    if (category == LABOR_CATEGORY_ENGINEERING || category == LABOR_CATEGORY_WATER) {
        return 1;
    }

    if (check_access) {
        return b->houses_covered > 0 ? 1 : 0;
    }
    return 1;
}

static void calculate_workers_needed_per_category(void)
{
    for (int cat = 0; cat < LABOR_CATEGORY_MAX; cat++) {
        city_data.labor.categories[cat].buildings = 0;
        city_data.labor.categories[cat].total_houses_covered = 0;
        city_data.labor.categories[cat].workers_allocated = 0;
        city_data.labor.categories[cat].workers_needed = 0;
    }
    for (int i = 1; i < building_count(); i++) {
        building *b = building_get(i);
        if (b->state != BUILDING_STATE_IN_USE || !is_in_town_in_progress(b)) {
            continue;
        }
        int category = CATEGORY_FOR_BUILDING_TYPE[b->type];
        b->labor_category = category - 1;
        if (!should_have_workers(b, category, 1)) {
            continue;
        }

        city_data.labor.categories[category - 1].workers_needed += building_get_laborers(b->type);

        city_data.labor.categories[category - 1].total_houses_covered += b->houses_covered;
        city_data.labor.categories[category - 1].buildings++;
    }
}

static void allocate_workers_to_categories(void)
{
    int workers_needed = 0;
    for (int i = 0; i < LABOR_CATEGORY_MAX; i++) {
        city_data.labor.categories[i].workers_allocated = 0;
        workers_needed += city_data.labor.categories[i].workers_needed;
    }
    city_data.labor.workers_needed = 0;
    if (workers_needed <= city_data.labor.workers_available) {
        for (int i = 0; i < LABOR_CATEGORY_MAX; i++) {
            city_data.labor.categories[i].workers_allocated = city_data.labor.categories[i].workers_needed;
        }
        city_data.labor.workers_employed = workers_needed;
    } else {
        // not enough workers
        int available = city_data.labor.workers_available;
        // distribute by user-defined priority
        for (int p = 1; p <= 9 && available > 0; p++) {
            for (int c = 0; c < 9; c++) {
                if (p == city_data.labor.categories[c].priority) {
                    int to_allocate = city_data.labor.categories[c].workers_needed;
                    if (to_allocate > available) {
                        to_allocate = available;
                    }
                    city_data.labor.categories[c].workers_allocated = to_allocate;
                    available -= to_allocate;
                    break;
                }
            }
        }
        // (sort of) round-robin distribution over unprioritized categories:
        int guard = 0;
        do {
            guard++;
            if (guard >= city_data.labor.workers_available) {
                break;
            }
            for (int p = 0; p < 9; p++) {
                int cat = DEFAULT_PRIORITY[p].category - 1;
                if (!city_data.labor.categories[cat].priority) {
                    int needed = city_data.labor.categories[cat].workers_needed
                        - city_data.labor.categories[cat].workers_allocated;
                    if (needed > 0) {
                        int to_allocate = DEFAULT_PRIORITY[p].workers;
                        if (to_allocate > available) {
                            to_allocate = available;
                        }
                        if (to_allocate > needed) {
                            to_allocate = needed;
                        }
                        city_data.labor.categories[cat].workers_allocated += to_allocate;
                        available -= to_allocate;
                        if (available <= 0) {
                            break;
                        }
                    }
                }
            }
        } while (available > 0);

        city_data.labor.workers_employed = city_data.labor.workers_available;
        for (int i = 0; i < 9; i++) {
            city_data.labor.workers_needed +=
                city_data.labor.categories[i].workers_needed - city_data.labor.categories[i].workers_allocated;
        }
    }
    city_data.labor.workers_unemployed = city_data.labor.workers_available - city_data.labor.workers_employed;
    city_data.labor.unemployment_percentage =
        calc_percentage(city_data.labor.workers_unemployed, city_data.labor.workers_available);
}

static void note_employment(int orig_needed)
{
    // senate unemployment display is delayed when unemployment is rising
    if (city_data.labor.unemployment_percentage < city_data.labor.unemployment_percentage_for_senate) {
        city_data.labor.unemployment_percentage_for_senate = city_data.labor.unemployment_percentage;
    } else if (city_data.labor.unemployment_percentage < city_data.labor.unemployment_percentage_for_senate + 5) {
        city_data.labor.unemployment_percentage_for_senate = city_data.labor.unemployment_percentage;
    } else {
        city_data.labor.unemployment_percentage_for_senate += 5;
    }
    if (city_data.labor.unemployment_percentage_for_senate > 100) {
        city_data.labor.unemployment_percentage_for_senate = 100;
    }

    // workers needed message
    if (!orig_needed && city_data.labor.workers_needed > 0) {
        if (game_time_year() >= scenario_property_start_year()) {
            city_message_post_with_message_delay(MESSAGE_CAT_WORKERS_NEEDED, 0, MESSAGE_WORKERS_NEEDED, 6);
        }
    }
}

static void check_employment(void)
{
    int orig_needed = city_data.labor.workers_needed;
    allocate_workers_to_categories();
    note_employment(orig_needed);
}

static void set_building_worker_weight(void)
{
    int water_per_10k_per_building = calc_percentage(100, city_data.labor.categories[LABOR_CATEGORY_WATER - 1].buildings);
    for (building_type type = 0; type < BUILDING_TYPE_MAX; type++) {
        int cat = CATEGORY_FOR_BUILDING_TYPE[type];
        if (cat == LABOR_CATEGORY_NONE) {
            continue;
        }
        for (building *b = building_first_of_type(type); b; b = b->next_of_type) {
            if (b->state != BUILDING_STATE_IN_USE || !is_in_town_in_progress(b)) {
                continue;
            }
            if (cat == LABOR_CATEGORY_WATER) {
                b->percentage_houses_covered = water_per_10k_per_building;
            } else {
                b->percentage_houses_covered = 0;

                if (b->houses_covered) {
                    b->percentage_houses_covered =
                        calc_percentage(100 * b->houses_covered,
                        city_data.labor.categories[cat - 1].total_houses_covered);
                }
            }
        }
    }
}

// Where the next hand-out of scarce water workers starts: one place for the whole city in a game for one,
// one for every town in a co-op game
static int start_building_ids[MULTIPLAYER_SEATS] = { 1, 1, 1, 1 };
#define start_building_id start_building_ids[town_in_progress < 0 ? 0 : town_in_progress]

void city_labor_reset_unsaved_state(void)
{
    for (int i = 0; i < MULTIPLAYER_SEATS; i++) {
        start_building_ids[i] = 1;
    }
    // The figures of the towns are worked out again with the next hand-out. The priorities the players
    // chose stay: they belong to the saved game and were read before this is called.
    for (int town = 0; town < MULTIPLAYER_SEATS; town++) {
        int priorities[LABOR_CATEGORY_MAX];
        for (int c = 0; c < LABOR_CATEGORY_MAX; c++) {
            priorities[c] = towns[town].categories[c].priority;
        }
        memset(&towns[town], 0, sizeof(towns[town]));
        for (int c = 0; c < LABOR_CATEGORY_MAX; c++) {
            towns[town].categories[c].priority = priorities[c];
        }
    }
}

void city_labor_get_town_figures(int town, int *available, int *employed, int *missing)
{
    *available = *employed = *missing = 0;
    if (town >= 0 && town < MULTIPLAYER_SEATS) {
        *available = towns[town].workers_available;
        *employed = towns[town].workers_employed;
        *missing = towns[town].workers_needed;
    }
}

void city_labor_get_town_lending(int town, int *lent, int *borrowed)
{
    *lent = *borrowed = 0;
    if (town >= 0 && town < MULTIPLAYER_SEATS && multiplayer_players_enabled()) {
        *lent = towns[town].workers_lent;
        *borrowed = towns[town].workers_borrowed;
    }
}

void city_labor_forget_town_priorities(void)
{
    priorities_loaded = 0;
}

static void allocate_workers_to_water(void)
{
    labor_category_data *water_cat = &city_data.labor.categories[LABOR_CATEGORY_WATER - 1];

    int percentage_not_filled = 100 - calc_percentage(water_cat->workers_allocated, water_cat->workers_needed);

    int buildings_to_skip = calc_adjust_with_percentage(water_cat->buildings, percentage_not_filled);

    int workers_per_building;
    if (buildings_to_skip == water_cat->buildings) {
        workers_per_building = 1;
    } else {
        workers_per_building = water_cat->workers_allocated / (water_cat->buildings - buildings_to_skip);
    }
    int building_id = start_building_id;
    start_building_id = 0;
    for (int guard = 1; guard < building_count(); guard++, building_id++) {
        if (building_id >= building_count()) {
            building_id = 1;
        }
        building *b = building_get(building_id);
        if (b->state != BUILDING_STATE_IN_USE || CATEGORY_FOR_BUILDING_TYPE[b->type] != LABOR_CATEGORY_WATER ||
            !is_in_town_in_progress(b)) {
            continue;
        }
        b->num_workers = 0;
        if (b->percentage_houses_covered > 0) {
            if (percentage_not_filled > 0) {
                if (buildings_to_skip) {
                    --buildings_to_skip;
                } else if (start_building_id) {
                    b->num_workers = workers_per_building;
                } else {
                    start_building_id = building_id;
                    b->num_workers = workers_per_building;
                }
            } else {
                b->num_workers = building_get_laborers(b->type);
            }
        }
    }
    if (!start_building_id) {
        // no buildings assigned or full employment
        start_building_id = 1;
    }
}

static void allocate_workers_to_non_water_buildings(void)
{
    int category_workers_needed[LABOR_CATEGORY_MAX];
    int category_workers_allocated[LABOR_CATEGORY_MAX];
    for (int i = 0; i < LABOR_CATEGORY_MAX; i++) {
        category_workers_allocated[i] = 0;
        category_workers_needed[i] =
            city_data.labor.categories[i].workers_allocated < city_data.labor.categories[i].workers_needed
            ? 1 : 0;
    }
    for (building_type type = 0; type < BUILDING_TYPE_MAX; type++) {
        int cat = CATEGORY_FOR_BUILDING_TYPE[type];
        if (cat == LABOR_CATEGORY_WATER || cat == LABOR_CATEGORY_NONE) {
            // water is handled by allocate_workers_to_water(void)
            continue;
        }
        for (building *b = building_first_of_type(type); b; b = b->next_of_type) {
            if (b->state != BUILDING_STATE_IN_USE || !is_in_town_in_progress(b)) {
                continue;
            }
            b->num_workers = 0;
            if (b->type != BUILDING_LATRINES && (!should_have_workers(b, cat, 0) || b->percentage_houses_covered <= 0)) {
                continue;
            }

            int required_workers = model_get_building(b->type)->laborers;
            if (category_workers_needed[cat - 1]) {
                int num_workers = calc_adjust_with_percentage(
                    city_data.labor.categories[cat - 1].workers_allocated,
                    b->percentage_houses_covered) / 100;
                if (num_workers > required_workers) {
                    num_workers = required_workers;
                }
                b->num_workers = num_workers;
                category_workers_allocated[cat - 1] += num_workers;
            } else {
                b->num_workers = required_workers;
            }
        }
    }
    for (int i = 0; i < LABOR_CATEGORY_MAX; i++) {
        if (category_workers_needed[i]) {
            // watch out: category_workers_needed is now reset to 'unallocated workers available'
            if (category_workers_allocated[i] >= city_data.labor.categories[i].workers_allocated) {
                category_workers_needed[i] = 0;
                category_workers_allocated[i] = 0;
            } else {
                category_workers_needed[i] =
                    city_data.labor.categories[i].workers_allocated - category_workers_allocated[i];
            }
        }
    }
    for (building_type type = 0; type < BUILDING_TYPE_MAX; type++) {
        int cat = CATEGORY_FOR_BUILDING_TYPE[type];
        if (cat == LABOR_CATEGORY_NONE || cat == LABOR_CATEGORY_WATER || cat == LABOR_CATEGORY_MILITARY) {
            continue;
        }
        for (building *b = building_first_of_type(type); b; b = b->next_of_type) {
            if (b->state != BUILDING_STATE_IN_USE || !is_in_town_in_progress(b)) {
                continue;
            }
            if (!should_have_workers(b, cat, 0)) {
                continue;
            }
            if (b->percentage_houses_covered > 0 && category_workers_needed[cat - 1]) {
                int required_workers = model_get_building(b->type)->laborers;
                if (b->num_workers < required_workers) {
                    int needed = required_workers - b->num_workers;
                    if (needed > category_workers_needed[cat - 1]) {
                        b->num_workers += category_workers_needed[cat - 1];
                        category_workers_needed[cat - 1] = 0;
                    } else {
                        b->num_workers += needed;
                        category_workers_needed[cat - 1] -= needed;
                    }
                }
            }
        }
    }
}

static void allocate_workers_to_buildings(void)
{
    set_building_worker_weight();
    allocate_workers_to_water();
    allocate_workers_to_non_water_buildings();
}

// The priorities a player chose are kept per town. A city that comes from a game for one, or from an older
// co-op version, starts every town with the priorities the city had.
static void make_sure_towns_have_priorities(void)
{
    if (priorities_loaded) {
        return;
    }
    priorities_loaded = 1;
    for (int town = 0; town < MULTIPLAYER_SEATS; town++) {
        for (int c = 0; c < LABOR_CATEGORY_MAX; c++) {
            towns[town].categories[c].priority = city_data.labor.categories[c].priority;
        }
    }
}

// The workers of the whole map are split over the towns by the number of plebs who live in them
static void split_workers_over_towns(int *available)
{
    int plebs[MULTIPLAYER_SEATS] = { 0 };
    int total_plebs = 0;
    for (building_type type = BUILDING_HOUSE_SMALL_TENT; type < BUILDING_HOUSE_SMALL_VILLA; type++) {
        for (building *b = building_first_of_type(type); b; b = b->next_of_type) {
            if (b->state == BUILDING_STATE_IN_USE && b->house_population > 0) {
                plebs[multiplayer_players_owner_of(b)] += b->house_population;
                total_plebs += b->house_population;
            }
        }
    }
    int all = city_data.labor.workers_available;
    int handed_out = 0;
    int largest = 0;
    for (int town = 0; town < MULTIPLAYER_SEATS; town++) {
        available[town] = total_plebs > 0 ? (int) ((int64_t) all * plebs[town] / total_plebs) : 0;
        handed_out += available[town];
        if (plebs[town] > plebs[largest]) {
            largest = town;
        }
    }
    // What rounding leaves over goes to the largest town
    if (total_plebs > 0) {
        available[largest] += all - handed_out;
    }
}

// Splits an amount over the towns by their shares, in whole workers. What rounding leaves over goes one
// by one to the towns in order of their seats, so that every computer hands out the same.
static void split_by_shares(int amount, const int *shares, int *parts)
{
    int all_shares = 0;
    for (int town = 0; town < MULTIPLAYER_SEATS; town++) {
        parts[town] = 0;
        all_shares += shares[town];
    }
    if (amount <= 0 || all_shares <= 0) {
        return;
    }
    if (amount > all_shares) {
        amount = all_shares;
    }
    int handed_out = 0;
    for (int town = 0; town < MULTIPLAYER_SEATS; town++) {
        parts[town] = (int) ((int64_t) amount * shares[town] / all_shares);
        handed_out += parts[town];
    }
    for (int town = 0; handed_out < amount; town = (town + 1) % MULTIPLAYER_SEATS) {
        if (parts[town] < shares[town]) {
            parts[town]++;
            handed_out++;
        }
    }
}

// Workers a town has no work for go to work for the towns that have too few: each town that is short
// gets its part of them by how many it is short, each town with spare workers gives by how many it has spare.
static void lend_spare_workers(const int *own, int *lent, int *borrowed)
{
    int spare[MULTIPLAYER_SEATS];
    int missing[MULTIPLAYER_SEATS];
    int all_spare = 0;
    int all_missing = 0;
    for (int town = 0; town < MULTIPLAYER_SEATS; town++) {
        town_in_progress = town;
        calculate_workers_needed_per_category();
        int needed = 0;
        for (int c = 0; c < LABOR_CATEGORY_MAX; c++) {
            needed += city_data.labor.categories[c].workers_needed;
        }
        spare[town] = own[town] > needed ? own[town] - needed : 0;
        missing[town] = needed > own[town] ? needed - own[town] : 0;
        all_spare += spare[town];
        all_missing += missing[town];
    }
    town_in_progress = -1;
    int moving = all_spare < all_missing ? all_spare : all_missing;
    split_by_shares(moving, spare, lent);
    split_by_shares(moving, missing, borrowed);
}

// Hands out the workers town by town with the code of a game for one, which reads and writes
// city_data.labor: for the length of a town's turn that holds the town's figures, afterwards the sums.
static void hand_out_workers_per_town(void)
{
    make_sure_towns_have_priorities();
    int own[MULTIPLAYER_SEATS];
    int available[MULTIPLAYER_SEATS];
    int lent[MULTIPLAYER_SEATS] = { 0 };
    int borrowed[MULTIPLAYER_SEATS] = { 0 };
    split_workers_over_towns(own);
    if (MULTIPLAYER_SHARED_WORKERS) {
        lend_spare_workers(own, lent, borrowed);
    }
    for (int town = 0; town < MULTIPLAYER_SEATS; town++) {
        available[town] = own[town] - lent[town] + borrowed[town];
    }

    int all_available = city_data.labor.workers_available;
    int city_priorities[LABOR_CATEGORY_MAX];
    labor_category_data sums[LABOR_CATEGORY_MAX];
    memset(sums, 0, sizeof(sums));
    int employed = 0;
    int missing = 0;
    for (int c = 0; c < LABOR_CATEGORY_MAX; c++) {
        city_priorities[c] = city_data.labor.categories[c].priority;
    }
    for (int town = 0; town < MULTIPLAYER_SEATS; town++) {
        town_in_progress = town;
        city_data.labor.workers_available = available[town];
        calculate_workers_needed_per_category();
        for (int c = 0; c < LABOR_CATEGORY_MAX; c++) {
            city_data.labor.categories[c].priority = towns[town].categories[c].priority;
        }
        allocate_workers_to_categories();
        allocate_workers_to_buildings();

        // The town's figures are about its own people. Those who work for an ally have work; those an
        // ally lends work here and are counted in their own town.
        town_labor *result = &towns[town];
        int at_work_here = city_data.labor.workers_employed;
        result->workers_available = own[town];
        result->workers_needed = city_data.labor.workers_needed;
        result->workers_employed = at_work_here - borrowed[town] + lent[town];
        result->workers_unemployed = own[town] - result->workers_employed;
        result->unemployment_percentage = calc_percentage(result->workers_unemployed, own[town]);
        result->workers_lent = lent[town];
        result->workers_borrowed = borrowed[town];
        for (int c = 0; c < LABOR_CATEGORY_MAX; c++) {
            result->categories[c] = city_data.labor.categories[c];
            sums[c].workers_needed += result->categories[c].workers_needed;
            sums[c].workers_allocated += result->categories[c].workers_allocated;
            sums[c].buildings += result->categories[c].buildings;
            sums[c].total_houses_covered += result->categories[c].total_houses_covered;
        }
        employed += at_work_here;
        missing += result->workers_needed;
    }
    town_in_progress = -1;

    city_data.labor.workers_available = all_available;
    city_data.labor.workers_employed = employed;
    city_data.labor.workers_needed = missing;
    city_data.labor.workers_unemployed = all_available - employed;
    city_data.labor.unemployment_percentage = calc_percentage(city_data.labor.workers_unemployed, all_available);
    for (int c = 0; c < LABOR_CATEGORY_MAX; c++) {
        city_data.labor.categories[c] = sums[c];
        city_data.labor.categories[c].priority = city_priorities[c];
    }
}

void city_labor_allocate_workers(void)
{
    if (multiplayer_players_enabled()) {
        hand_out_workers_per_town();
        return;
    }
    allocate_workers_to_categories();
    allocate_workers_to_buildings();
}

void city_labor_update(void)
{
    if (multiplayer_players_enabled()) {
        int missing_before = city_data.labor.workers_needed;
        hand_out_workers_per_town();
        note_employment(missing_before);
        return;
    }
    calculate_workers_needed_per_category();
    check_employment();
    allocate_workers_to_buildings();
}

// Whose priorities an order or a screen is about: the player who gave the order, or the player in front
// of the screen. -1 in a game for one.
static int town_for_priorities(void)
{
    if (!multiplayer_players_enabled()) {
        return -1;
    }
    int player = multiplayer_command_current_player();
    return player >= 0 && player < MULTIPLAYER_SEATS ? player : multiplayer_players_local();
}

void city_labor_set_priority(int category, int new_priority)
{
    int town = town_for_priorities();
    if (town >= 0) {
        make_sure_towns_have_priorities();
    }
    labor_category_data *categories = town < 0 ? city_data.labor.categories : towns[town].categories;
    int old_priority = categories[category].priority;
    if (old_priority == new_priority) {
        return;
    }
    int shift;
    int from_prio;
    int to_prio;
    if (!old_priority && new_priority) {
        // shift all bigger than 'new_priority' by one down (+1)
        shift = 1;
        from_prio = new_priority;
        to_prio = 9;
    } else if (old_priority && !new_priority) {
        // shift all bigger than 'old_priority' by one up (-1)
        shift = -1;
        from_prio = old_priority;
        to_prio = 9;
    } else if (new_priority < old_priority) {
        // shift all between new and old by one down (+1)
        shift = 1;
        from_prio = new_priority;
        to_prio = old_priority;
    } else {
        // shift all between old and new by one up (-1)
        shift = -1;
        from_prio = old_priority;
        to_prio = new_priority;
    }
    categories[category].priority = new_priority;
    for (int i = 0; i < 9; i++) {
        if (i == category) {
            continue;
        }
        int current_priority = categories[i].priority;
        if (from_prio <= current_priority && current_priority <= to_prio) {
            categories[i].priority += shift;
        }
    }
    city_labor_allocate_workers();
}

int city_labor_max_selectable_priority(int category)
{
    int town = town_for_priorities();
    if (town >= 0) {
        make_sure_towns_have_priorities();
    }
    const labor_category_data *categories = town < 0 ? city_data.labor.categories : towns[town].categories;
    int max = 0;
    for (int i = 0; i < 9; i++) {
        if (categories[i].priority > 0) {
            ++max;
        }
    }
    if (max < 9 && !categories[category].priority) {
        // allow space for new priority
        ++max;
    }
    return max;
}

void city_labor_save_town_priorities(buffer *buf)
{
    // Written whether or not they were ever used, so that the saved game always has the same layout
    for (int town = 0; town < MULTIPLAYER_SEATS; town++) {
        for (int c = 0; c < 9; c++) {
            int priority = priorities_loaded ? towns[town].categories[c].priority : city_data.labor.categories[c].priority;
            buffer_write_u8(buf, (uint8_t) priority);
        }
    }
}

void city_labor_load_town_priorities(buffer *buf)
{
    for (int town = 0; town < MULTIPLAYER_SEATS; town++) {
        for (int c = 0; c < 9; c++) {
            int priority = buffer_read_u8(buf);
            towns[town].categories[c].priority = priority <= 9 ? priority : 0;
        }
    }
    priorities_loaded = 1;
}
