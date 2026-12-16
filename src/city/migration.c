#include "migration.h"

#include "building/house_population.h"
#include "building/monument.h"
#include "city/data_private.h"
#include "city/figures.h"
#include "city/message.h"
#include "city/sentiment.h"
#include "core/calc.h"
#include "game/tutorial.h"
#include "multiplayer/players.h"

#include <string.h>

// Co-op: every town has its own coming and going, by its own mood and the room in its own houses.
// While one town is worked on, the migration figures of the city hold those of that town.
typedef struct {
    int percentage;
    int immigration_duration;
    int emigration_duration;
    int immigration_queue_size;
    int emigration_queue_size;
    int newcomers;
    int room_in_houses;
} town_migration;

static town_migration town_migrations[MULTIPLAYER_SEATS];
static int town_in_progress = -1;
// For the tests: the people who came to and left every town since the program started
static int test_arrived[MULTIPLAYER_SEATS];
static int test_left[MULTIPLAYER_SEATS];

static int town_for_screen(void)
{
    return multiplayer_players_town_on_screen();
}

// sentiment and population: those of the city, or of the town that is worked on
static void update_status(int sentiment, int population)
{
    if (sentiment > 70) {
        city_data.migration.percentage = 100;
    } else if (sentiment > 60) {
        city_data.migration.percentage = 75;
    } else if (sentiment >= 50) {
        city_data.migration.percentage = 50;
    } else if (sentiment > 40) {
        city_data.migration.percentage = 0;
    } else if (sentiment > 30) {
        city_data.migration.percentage = -10;
    } else if (sentiment > 20) {
        city_data.migration.percentage = -25;
    } else {
        city_data.migration.percentage = -50;
    }

    city_data.migration.immigration_amount_per_batch = 0;
    city_data.migration.emigration_amount_per_batch = 0;

    int population_cap = tutorial_get_population_cap(200000);
    if (city_data.population.population >= population_cap) {
        city_data.migration.percentage = 0;
        return;
    }
    // war scares immigrants away
    if (city_figures_total_invading_enemies() > 3 &&
        city_data.migration.percentage > 0) {
        city_data.migration.percentage = 0;
        return;
    }
    if (city_data.migration.percentage > 0) {
        // immigration
        if (city_data.migration.emigration_duration) {
            city_data.migration.emigration_duration--;
        } else {
            city_data.migration.immigration_amount_per_batch = calc_adjust_with_percentage(12,
                calc_adjust_with_percentage(city_data.migration.percentage,
                city_data.migration.adjust_percentage_immigration));
            city_data.migration.immigration_duration = 2;
        }
    } else if (city_data.migration.percentage < 0) {
        // emigration
        if (city_data.migration.immigration_duration) {
            city_data.migration.immigration_duration--;
        } else if (population > 100) {
            city_data.migration.emigration_amount_per_batch = calc_adjust_with_percentage(12,
                -calc_adjust_with_percentage(city_data.migration.percentage,
                city_data.migration.adjust_percentage_emigration));
            city_data.migration.emigration_duration = 2;
        }
    }
}

static void create_immigrants(int num_people)
{
    int immigrated = house_population_create_immigrants_in_town(num_people, town_in_progress);
    city_data.migration.immigrated_today += immigrated;
    city_data.migration.newcomers += city_data.migration.immigrated_today;
    if (immigrated == 0) {
        city_data.migration.refused_immigrants_today += num_people;
    }
}

static void create_emigrants(int num_people)
{
    city_data.migration.emigrated_today += house_population_create_emigrants_in_town(num_people, town_in_progress);
}

static void create_migrants(void)
{
    city_data.migration.immigrated_today = 0;
    city_data.migration.emigrated_today = 0;
    city_data.migration.refused_immigrants_today = 0;

    if (city_data.migration.immigration_amount_per_batch > 0) {
        if (city_data.migration.immigration_amount_per_batch >= 4) {
            create_immigrants(city_data.migration.immigration_amount_per_batch);
        } else if (city_data.migration.immigration_amount_per_batch
            + city_data.migration.immigration_queue_size >= 4) {
            create_immigrants(city_data.migration.immigration_amount_per_batch
                + city_data.migration.immigration_queue_size);
            city_data.migration.immigration_queue_size = 0;
        } else {
            // queue them for next round
            city_data.migration.immigration_queue_size += city_data.migration.immigration_amount_per_batch;
        }
    }
    if (city_data.migration.emigration_amount_per_batch > 0) {
        if (city_data.migration.emigration_amount_per_batch >= 4) {
            create_emigrants(city_data.migration.emigration_amount_per_batch);
        } else if (city_data.migration.emigration_amount_per_batch + city_data.migration.emigration_queue_size >= 4) {
            create_emigrants(city_data.migration.emigration_amount_per_batch
                + city_data.migration.emigration_queue_size);
            city_data.migration.emigration_queue_size = 0;
            if (!city_data.migration.emigration_message_shown) {
                city_data.migration.emigration_message_shown = 1;
                city_message_post(1, MESSAGE_EMIGRATION, 0, 0);
            }
        } else {
            // queue them for next round
            city_data.migration.emigration_queue_size += city_data.migration.emigration_amount_per_batch;
        }
    }
    city_data.migration.immigration_amount_per_batch = 0;
    city_data.migration.emigration_amount_per_batch = 0;
}

static void update_towns(void)
{
    int people[MULTIPLAYER_SEATS] = { 0 };
    int room[MULTIPLAYER_SEATS] = { 0 };
    for (building_type type = BUILDING_HOUSE_SMALL_TENT; type <= BUILDING_HOUSE_LUXURY_PALACE; type++) {
        for (building *b = building_first_of_type(type); b; b = b->next_of_type) {
            if (b->state == BUILDING_STATE_IN_USE && b->house_size) {
                int town = multiplayer_players_owner_of(b);
                people[town] += b->house_population;
                if (b->distance_from_entry > 0 && b->house_population_room > 0) {
                    room[town] += b->house_population_room;
                }
            }
        }
    }
    int immigrated = 0;
    int emigrated = 0;
    int refused = 0;
    int newcomers = 0;
    int percentage = 0;
    int all_people = 0;
    for (int town = 0; town < MULTIPLAYER_SEATS; town++) {
        town_migration *m = &town_migrations[town];
        m->room_in_houses = room[town];
        if (!multiplayer_players_get(town)->in_use) {
            continue;
        }
        city_data.migration.immigration_duration = m->immigration_duration;
        city_data.migration.emigration_duration = m->emigration_duration;
        city_data.migration.immigration_queue_size = m->immigration_queue_size;
        city_data.migration.emigration_queue_size = m->emigration_queue_size;
        city_data.migration.newcomers = m->newcomers;

        town_in_progress = town;
        update_status(city_sentiment_of_town(town), people[town]);
        m->percentage = city_data.migration.percentage;
        create_migrants();
        town_in_progress = -1;

        m->immigration_duration = city_data.migration.immigration_duration;
        m->emigration_duration = city_data.migration.emigration_duration;
        m->immigration_queue_size = city_data.migration.immigration_queue_size;
        m->emigration_queue_size = city_data.migration.emigration_queue_size;
        m->newcomers = city_data.migration.newcomers;

        test_arrived[town] += city_data.migration.immigrated_today;
        test_left[town] += city_data.migration.emigrated_today;
        immigrated += city_data.migration.immigrated_today;
        emigrated += city_data.migration.emigrated_today;
        refused += city_data.migration.refused_immigrants_today;
        newcomers += m->newcomers;
        percentage += m->percentage * people[town];
        all_people += people[town];
    }
    // The city as a whole, for whatever looks at all of it, and for when it is played alone again
    city_data.migration.immigration_duration = 0;
    city_data.migration.emigration_duration = 0;
    city_data.migration.immigration_queue_size = 0;
    city_data.migration.emigration_queue_size = 0;
    city_data.migration.immigrated_today = immigrated;
    city_data.migration.emigrated_today = emigrated;
    city_data.migration.refused_immigrants_today = refused;
    city_data.migration.newcomers = newcomers;
    city_data.migration.percentage = all_people ? percentage / all_people : 0;
}

void city_migration_update(void)
{
    if (multiplayer_players_enabled()) {
        update_towns();
        return;
    }
    update_status(city_data.sentiment.value, city_data.population.population);
    create_migrants();
}

int city_migration_percentage_of_town(int town)
{
    return town >= 0 && town < MULTIPLAYER_SEATS && multiplayer_players_enabled() ?
        town_migrations[town].percentage : city_data.migration.percentage;
}

void city_migration_get_test_totals(int town, int *arrived, int *left)
{
    *arrived = test_arrived[town];
    *left = test_left[town];
}

void city_migration_forget_towns(void)
{
    memset(town_migrations, 0, sizeof(town_migrations));
    town_in_progress = -1;
}

void city_migration_reset_unsaved_state(void)
{
    // What a saved game does not hold: the same on every computer after a player has joined
    for (int town = 0; town < MULTIPLAYER_SEATS; town++) {
        town_migrations[town].percentage = 0;
        town_migrations[town].newcomers = 0;
        town_migrations[town].room_in_houses = 0;
    }
}

void city_migration_save_towns(buffer *buf)
{
    for (int town = 0; town < MULTIPLAYER_SEATS; town++) {
        const town_migration *m = &town_migrations[town];
        buffer_write_u8(buf, (uint8_t) m->immigration_duration);
        buffer_write_u8(buf, (uint8_t) m->emigration_duration);
        buffer_write_u8(buf, (uint8_t) m->immigration_queue_size);
        buffer_write_u8(buf, (uint8_t) m->emigration_queue_size);
    }
}

void city_migration_load_towns(buffer *buf)
{
    city_migration_forget_towns();
    for (int town = 0; town < MULTIPLAYER_SEATS; town++) {
        town_migration *m = &town_migrations[town];
        m->immigration_duration = buffer_read_u8(buf);
        m->emigration_duration = buffer_read_u8(buf);
        m->immigration_queue_size = buffer_read_u8(buf);
        m->emigration_queue_size = buffer_read_u8(buf);
    }
}

void city_migration_determine_no_immigration_cause(void)
{
    switch (city_data.sentiment.low_mood_cause) {
        case LOW_MOOD_CAUSE_NO_FOOD:
            city_data.migration.no_immigration_cause = NO_IMMIGRATION_NO_FOOD;
            break;
        case LOW_MOOD_CAUSE_NO_JOBS:
            city_data.migration.no_immigration_cause = NO_IMMIGRATION_NO_JOBS;
            break;
        case LOW_MOOD_CAUSE_HIGH_TAXES:
            city_data.migration.no_immigration_cause = NO_IMMIGRATION_HIGH_TAXES;
            break;
        case LOW_MOOD_CAUSE_LOW_WAGES:
            city_data.migration.no_immigration_cause = NO_IMMIGRATION_LOW_WAGES;
            break;
        case LOW_MOOD_CAUSE_MANY_TENTS:
            city_data.migration.no_immigration_cause = NO_IMMIGRATION_MANY_TENTS;
            break;
        case LOW_MOOD_CAUSE_SQUALOR:
            city_data.migration.no_immigration_cause = NO_IMMIGRATION_SQUALOR;
            break;
        default:
            city_data.migration.no_immigration_cause = NO_IMMIGRATION_LOW_MOOD;
            break;
    }
}

static int no_immigration_cause_for(int low_mood_cause)
{
    switch (low_mood_cause) {
        case LOW_MOOD_CAUSE_NO_FOOD:
            return NO_IMMIGRATION_NO_FOOD;
        case LOW_MOOD_CAUSE_NO_JOBS:
            return NO_IMMIGRATION_NO_JOBS;
        case LOW_MOOD_CAUSE_HIGH_TAXES:
            return NO_IMMIGRATION_HIGH_TAXES;
        case LOW_MOOD_CAUSE_LOW_WAGES:
            return NO_IMMIGRATION_LOW_WAGES;
        case LOW_MOOD_CAUSE_MANY_TENTS:
            return NO_IMMIGRATION_MANY_TENTS;
        case LOW_MOOD_CAUSE_SQUALOR:
            return NO_IMMIGRATION_SQUALOR;
        default:
            return NO_IMMIGRATION_LOW_MOOD;
    }
}

int city_migration_no_immigration_cause(void)
{
    // Co-op: a screen shows the player's own town
    int town = town_for_screen();
    return town < 0 ? city_data.migration.no_immigration_cause :
        no_immigration_cause_for(city_sentiment_low_mood_cause_of_town(town));
}

int city_migration_no_room_for_immigrants(void)
{
    int town = town_for_screen();
    return (town < 0 ? city_data.population.room_in_houses : town_migrations[town].room_in_houses) <= 0;
}

int city_migration_percentage(void)
{
    int town = town_for_screen();
    return town < 0 ? city_data.migration.percentage : town_migrations[town].percentage;
}

void city_migration_set_adjust_percentage_immigration(int percentage)
{
    city_data.migration.adjust_percentage_immigration = percentage;
}

void city_migration_set_adjust_percentage_emigration(int percentage)
{
    city_data.migration.adjust_percentage_emigration = percentage;
}

int city_migration_newcomers(void)
{
    int town = town_for_screen();
    return town < 0 ? city_data.migration.newcomers : town_migrations[town].newcomers;
}

void city_migration_reset_newcomers(void)
{
    city_data.migration.newcomers = 0;
    for (int town = 0; town < MULTIPLAYER_SEATS; town++) {
        town_migrations[town].newcomers = 0;
    }
}
