#include "culture.h"

#include "building/building.h"
#include "building/count.h"
#include "building/monument.h"
#include "city/constants.h"
#include "city/data_private.h"
#include "city/entertainment.h"
#include "city/festival.h"
#include "city/population.h"
#include "core/calc.h"
#include "multiplayer/players.h"

#define LARARIUM_COVERAGE 10
#define SHRINE_COVERAGE 50
#define SMALL_TEMPLE_COVERAGE 750
#define LARGE_TEMPLE_COVERAGE 3000
#define ORACLE_COVERAGE 500
#define LARGE_ORACLE_COVERAGE 750
#define PANTHEON_COVERAGE 1500
#define GRAND_TEMPLE_COVERAGE 5000


static struct {
    int theater;
    int amphitheater;
    int colosseum;
    int hippodrome;
    int hospital;
    int school;
    int academy;
    int library;
    int religion[5];
    int religion_raw[5];
    int oracle;
    int tavern;
    int arena;
} coverage, city_coverage;

// Co-op: the people of the town whose coverage is worked out, -1 for the whole city
static int town_people = -1;
static int town_counted = -1;
static int city_religion_coverage;

int city_culture_coverage_tavern(void)
{
    return coverage.tavern;
}

int city_culture_coverage_theater(void)
{
    return coverage.theater;
}

int city_culture_coverage_amphitheater(void)
{
    return coverage.amphitheater;
}

int city_culture_coverage_arena(void)
{
    return coverage.arena;
}

int city_culture_coverage_colosseum(void)
{
    return coverage.colosseum;
}

int city_culture_coverage_hippodrome(void)
{
    return coverage.hippodrome;
}

int city_culture_coverage_average_entertainment(void)
{
    return (coverage.hippodrome + coverage.colosseum + coverage.amphitheater + coverage.theater + coverage.tavern) / 5;
}

int city_culture_coverage_religion(god_type god)
{
    return coverage.religion[god];
}

int city_culture_coverage_religion_raw(god_type god)
{
    return coverage.religion_raw[god];
}

int city_culture_coverage_school(void)
{
    return coverage.school;
}

int city_culture_coverage_library(void)
{
    return coverage.library;
}

int city_culture_coverage_academy(void)
{
    return coverage.academy;
}

int city_culture_coverage_hospital(void)
{
    return coverage.hospital;
}

int city_culture_average_education(void)
{
    return city_data.culture.average_education;
}

int city_culture_average_entertainment(void)
{
    return city_data.culture.average_entertainment;
}

int city_culture_average_health(void)
{
    return city_data.culture.average_health;
}

static int top(int input)
{
    return input > 100 ? 100 : input;
}

void city_culture_update_coverage_of_town(int town, int people)
{
    // What holds for the whole city comes back with city_culture_restore_city_coverage
    city_coverage = coverage;
    city_religion_coverage = city_data.culture.religion_coverage;
    town_people = people;
    town_counted = town;
    building_count_set_town(town);
    city_culture_update_coverage();
    building_count_set_town(-1);
    town_people = -1;
    town_counted = -1;
}

void city_culture_restore_city_coverage(void)
{
    coverage = city_coverage;
    city_data.culture.religion_coverage = city_religion_coverage;
}

void city_culture_update_coverage(void)
{
    int population = town_people >= 0 ? town_people : city_data.population.population;

    // entertainment
    coverage.tavern = top(calc_percentage(city_culture_get_tavern_person_coverage(), population));
    coverage.theater = top(calc_percentage(city_culture_get_theatre_person_coverage(), population));
    coverage.amphitheater = top(calc_percentage(city_culture_get_ampitheatre_person_coverage(), population));
    coverage.arena = top(calc_percentage(city_culture_get_arena_person_coverage(), population));

    if (building_monument_working(BUILDING_HIPPODROME) <= 0) {
        coverage.hippodrome = 0;
    } else {
        coverage.hippodrome = 100;
    }

    if (building_monument_working(BUILDING_COLOSSEUM) <= 0) {
        coverage.colosseum = 0;
    } else {
        coverage.colosseum = 100;
    }

    // religion
    // Co-op: the towns share their temples. For a town, all places of worship on the map count, against
    // all people on the map: every town has the coverage of the map as a whole.
    int worshippers = population;
    int shares_temples = town_people >= 0 && MULTIPLAYER_SHARED_TEMPLES;
    if (shares_temples) {
        building_count_set_town(-1);
        worshippers = city_data.population.population;
    }
    int oracles = building_count_active(BUILDING_ORACLE);
    int larariums = building_count_total(BUILDING_LARARIUM);
    int nymphaeums = building_count_active(BUILDING_NYMPHAEUM);
    int small_mausoleums = building_count_active(BUILDING_SMALL_MAUSOLEUM);
    int large_mausoleums = building_count_active(BUILDING_LARGE_MAUSOLEUM);
    coverage.religion_raw[GOD_CERES] =
        LARARIUM_COVERAGE * larariums +
        ORACLE_COVERAGE * (oracles + small_mausoleums) +
        LARGE_ORACLE_COVERAGE * (nymphaeums + large_mausoleums) +
        SHRINE_COVERAGE * building_count_total(BUILDING_SHRINE_CERES) +
        SMALL_TEMPLE_COVERAGE * building_count_active(BUILDING_SMALL_TEMPLE_CERES) +
        LARGE_TEMPLE_COVERAGE * building_count_active(BUILDING_LARGE_TEMPLE_CERES) +
        PANTHEON_COVERAGE * building_count_active(BUILDING_PANTHEON) +
        GRAND_TEMPLE_COVERAGE * building_count_active(BUILDING_GRAND_TEMPLE_CERES);
    coverage.religion[GOD_CERES] = top(calc_percentage(coverage.religion_raw[GOD_CERES], worshippers));
    coverage.religion_raw[GOD_NEPTUNE] =
        LARARIUM_COVERAGE * larariums +
        ORACLE_COVERAGE * (oracles + small_mausoleums) +
        LARGE_ORACLE_COVERAGE * (nymphaeums + large_mausoleums) +
        SHRINE_COVERAGE * building_count_total(BUILDING_SHRINE_NEPTUNE) +
        SMALL_TEMPLE_COVERAGE * building_count_active(BUILDING_SMALL_TEMPLE_NEPTUNE) +
        LARGE_TEMPLE_COVERAGE * building_count_active(BUILDING_LARGE_TEMPLE_NEPTUNE) +
        PANTHEON_COVERAGE * building_count_active(BUILDING_PANTHEON) +
        GRAND_TEMPLE_COVERAGE * building_count_active(BUILDING_GRAND_TEMPLE_NEPTUNE);
    coverage.religion[GOD_NEPTUNE] = top(calc_percentage(coverage.religion_raw[GOD_NEPTUNE], worshippers));
    coverage.religion_raw[GOD_MERCURY] =
        LARARIUM_COVERAGE * larariums +
        ORACLE_COVERAGE * (oracles + small_mausoleums) +
        LARGE_ORACLE_COVERAGE * (nymphaeums + large_mausoleums) +
        SHRINE_COVERAGE * building_count_total(BUILDING_SHRINE_MERCURY) +
        SMALL_TEMPLE_COVERAGE * building_count_active(BUILDING_SMALL_TEMPLE_MERCURY) +
        LARGE_TEMPLE_COVERAGE * building_count_active(BUILDING_LARGE_TEMPLE_MERCURY) +
        PANTHEON_COVERAGE * building_count_active(BUILDING_PANTHEON) +
        GRAND_TEMPLE_COVERAGE * building_count_active(BUILDING_GRAND_TEMPLE_MERCURY);
    coverage.religion[GOD_MERCURY] = top(calc_percentage(coverage.religion_raw[GOD_MERCURY], worshippers));
    coverage.religion_raw[GOD_MARS] =
        LARARIUM_COVERAGE * larariums +
        ORACLE_COVERAGE * (oracles + small_mausoleums) +
        LARGE_ORACLE_COVERAGE * (nymphaeums + large_mausoleums) +
        SHRINE_COVERAGE * building_count_total(BUILDING_SHRINE_MARS) +
        SMALL_TEMPLE_COVERAGE * building_count_active(BUILDING_SMALL_TEMPLE_MARS) +
        LARGE_TEMPLE_COVERAGE * building_count_active(BUILDING_LARGE_TEMPLE_MARS) +
        PANTHEON_COVERAGE * building_count_active(BUILDING_PANTHEON) +
        GRAND_TEMPLE_COVERAGE * building_count_active(BUILDING_GRAND_TEMPLE_MARS);
    coverage.religion[GOD_MARS] = top(calc_percentage(coverage.religion_raw[GOD_MARS], worshippers));
    coverage.religion_raw[GOD_VENUS] =
        LARARIUM_COVERAGE * larariums +
        ORACLE_COVERAGE * (oracles + small_mausoleums) +
        LARGE_ORACLE_COVERAGE * (nymphaeums + large_mausoleums) +
        SHRINE_COVERAGE * building_count_total(BUILDING_SHRINE_VENUS) +
        SMALL_TEMPLE_COVERAGE * building_count_active(BUILDING_SMALL_TEMPLE_VENUS) +
        LARGE_TEMPLE_COVERAGE * building_count_active(BUILDING_LARGE_TEMPLE_VENUS) +
        PANTHEON_COVERAGE * building_count_active(BUILDING_PANTHEON) +
        GRAND_TEMPLE_COVERAGE * building_count_active(BUILDING_GRAND_TEMPLE_VENUS);
    coverage.religion[GOD_VENUS] = top(calc_percentage(coverage.religion_raw[GOD_VENUS], worshippers));
    coverage.oracle = top(calc_percentage(ORACLE_COVERAGE * oracles, worshippers));

    city_data.culture.religion_coverage =
        coverage.religion[GOD_CERES] +
        coverage.religion[GOD_NEPTUNE] +
        coverage.religion[GOD_MERCURY] +
        coverage.religion[GOD_MARS] +
        coverage.religion[GOD_VENUS];
    city_data.culture.religion_coverage /= 5;
    if (shares_temples) {
        building_count_set_town(town_counted);
    }

    // education
    city_population_calculate_educational_age();
    int school_age = city_population_school_age();
    int academy_age = city_population_academy_age();
    if (town_people >= 0) {
        // The children of a town: its part of the children of the map
        int all_people = city_data.population.population;
        school_age = all_people > 0 ? (int) ((int64_t) school_age * town_people / all_people) : 0;
        academy_age = all_people > 0 ? (int) ((int64_t) academy_age * town_people / all_people) : 0;
    }

    coverage.school = top(calc_percentage(
        city_culture_get_school_person_coverage(), school_age));
    coverage.library = top(calc_percentage(
        city_culture_get_library_person_coverage(), population));
    coverage.academy = top(calc_percentage(
        city_culture_get_academy_person_coverage(), academy_age));

    // health
    coverage.hospital = top(calc_percentage(
        HOSPITAL_COVERAGE * building_count_active(BUILDING_HOSPITAL), population));
}

void city_culture_calculate(void)
{
    city_data.culture.average_entertainment = 0;
    city_data.culture.average_religion = 0;
    city_data.culture.average_education = 0;
    city_data.culture.average_health = 0;
    city_data.culture.average_desirability = 0;
    city_data.culture.population_with_venus_access = 0; //venus

    int num_houses = 0;
    for (building_type type = BUILDING_HOUSE_SMALL_TENT; type <= BUILDING_HOUSE_LUXURY_PALACE; type++) {
        for (building *b = building_first_of_type(type); b; b = b->next_of_type) {
            if (b->state == BUILDING_STATE_IN_USE && b->house_size) {
                num_houses++;
                city_data.culture.average_entertainment += b->data.house.entertainment;
                city_data.culture.average_religion += b->data.house.num_gods;
                city_data.culture.average_education += b->data.house.education;
                city_data.culture.average_health += b->data.house.health;
                city_data.culture.average_desirability += b->desirability;
                if (b->data.house.temple_venus) {
                    city_data.culture.population_with_venus_access += b->house_population;
                }
            }
        }
    }
    if (num_houses) {
        city_data.culture.average_entertainment /= num_houses;
        city_data.culture.average_religion /= num_houses;
        city_data.culture.average_education /= num_houses;
        city_data.culture.average_health /= num_houses;
        city_data.culture.average_desirability /= num_houses;
    }

    city_entertainment_calculate_shows();
    city_festival_calculate_costs();
}

int city_culture_get_theatre_person_coverage(void)
{
    return THEATER_COVERAGE * building_count_active(BUILDING_THEATER) + THEATER_UPGRADE_BONUS_COVERAGE * building_count_upgraded(BUILDING_THEATER);;
}

int city_culture_get_school_person_coverage(void)
{
    return SCHOOL_COVERAGE * building_count_active(BUILDING_SCHOOL) + SCHOOL_UPGRADE_BONUS_COVERAGE * building_count_upgraded(BUILDING_SCHOOL);
}

int city_culture_get_library_person_coverage(void)
{
    return LIBRARY_COVERAGE * building_count_active(BUILDING_LIBRARY) + LIBRARY_UPGRADE_BONUS_COVERAGE * building_count_upgraded(BUILDING_LIBRARY);;
}

int city_culture_get_academy_person_coverage(void)
{
    return ACADEMY_COVERAGE * building_count_active(BUILDING_ACADEMY) + ACADEMY_UPGRADE_BONUS_COVERAGE * building_count_upgraded(BUILDING_ACADEMY);
}

int city_culture_get_tavern_person_coverage(void)
{
    return TAVERN_COVERAGE * building_count_active(BUILDING_TAVERN) + TAVERN_UPGRADE_BONUS_COVERAGE * building_count_upgraded(BUILDING_TAVERN);
}

int city_culture_get_ampitheatre_person_coverage(void)
{
    return AMPHITHEATER_COVERAGE * building_count_active(BUILDING_AMPHITHEATER) + AMPHITHEATER_UPGRADE_BONUS_COVERAGE * building_count_upgraded(BUILDING_AMPHITHEATER);
}

int city_culture_get_arena_person_coverage(void)
{
    return ARENA_COVERAGE * building_count_active(BUILDING_ARENA) + ARENA_UPGRADE_BONUS_COVERAGE * building_count_upgraded(BUILDING_ARENA);
}


void city_culture_save_state(buffer *buf)
{
    // Yes, hospital is saved twice
    buffer_write_i32(buf, coverage.theater);
    buffer_write_i32(buf, coverage.amphitheater);
    buffer_write_i32(buf, coverage.colosseum);
    buffer_write_i32(buf, coverage.hospital);
    buffer_write_i32(buf, coverage.hippodrome);
    for (int i = GOD_CERES; i <= GOD_VENUS; i++) {
        buffer_write_i32(buf, coverage.religion[i]);
        buffer_write_i32(buf, coverage.religion_raw[i]);
    }
    buffer_write_i32(buf, coverage.oracle);
    buffer_write_i32(buf, coverage.school);
    buffer_write_i32(buf, coverage.library);
    buffer_write_i32(buf, coverage.academy);
    buffer_write_i32(buf, coverage.hospital);
}

void city_culture_load_state(buffer *buf, int version)
{
    // Not saved: worked out again within a game day
    coverage.tavern = 0;
    coverage.arena = 0;
    // Yes, hospital is saved twice
    coverage.theater = buffer_read_i32(buf);
    coverage.amphitheater = buffer_read_i32(buf);
    coverage.colosseum = buffer_read_i32(buf);
    coverage.hospital = buffer_read_i32(buf);
    coverage.hippodrome = buffer_read_i32(buf);
    for (int i = GOD_CERES; i <= GOD_VENUS; i++) {
        coverage.religion[i] = buffer_read_i32(buf);
        if (version > SAVE_GAME_LAST_NO_RAW_RELIGION_COVERAGE) {
            coverage.religion_raw[i] = buffer_read_i32(buf);
        }
    }
    coverage.oracle = buffer_read_i32(buf);
    coverage.school = buffer_read_i32(buf);
    coverage.library = buffer_read_i32(buf);
    coverage.academy = buffer_read_i32(buf);
    coverage.hospital = buffer_read_i32(buf);
}
