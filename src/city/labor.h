#ifndef CITY_LABOR_H
#define CITY_LABOR_H

#include "core/buffer.h"

typedef struct {
    int workers_needed;
    int workers_allocated;
    int buildings;
    int priority;
    int total_houses_covered;
} labor_category_data;

int city_labor_unemployment_percentage(void);
int city_labor_unemployment_percentage_for_senate(void);

int city_labor_workers_needed(void);
int city_labor_workers_employed(void);
int city_labor_workers_unemployed(void);

int city_labor_wages(void);
void city_labor_change_wages(int amount);

/**
 * Co-op: every town pays wages of its own and has unemployment of its own.
 * city_labor_wages() gives the wages of the player's own town to a screen and the wages of the city as a
 * whole (the average of its towns) to everything else.
 */
int city_labor_wages_of_town(int town);
int city_labor_unemployment_percentage_of_town(int town);

/**
 * Tests: the buildings of the water service of a town, the workers they ask for and the workers they got
 */
void city_labor_water_of_town(int town, int *buildings, int *workers_needed, int *workers_allocated);
void city_labor_set_town_wages(int town, int wages);
void city_labor_forget_town_wages(void);
void city_labor_save_town_wages(buffer *buf);
void city_labor_load_town_wages(buffer *buf);

int city_labor_wages_rome(void);
int city_labor_raise_wages_rome(void);
int city_labor_lower_wages_rome(void);

const labor_category_data *city_labor_category(int category);

void city_labor_calculate_workers(int num_plebs, int num_patricians);

void city_labor_allocate_workers(void);

void city_labor_update(void);

void city_labor_set_priority(int category, int new_priority);

int city_labor_max_selectable_priority(int category);

/**
 * Puts back what this file keeps between ticks without saving it. Called when a city is loaded, so that
 * every computer in a co-op game continues from the same values.
 */
void city_labor_reset_unsaved_state(void);

/**
 * Co-op: the labour priorities every player chose for their own town. Kept with the players' data in the saved game.
 */
void city_labor_save_town_priorities(buffer *buf);
void city_labor_load_town_priorities(buffer *buf);

/**
 * Co-op: the saved game holds no priorities of the towns (a game for one, or an older co-op version):
 * every town starts with the priorities of the city
 */
void city_labor_forget_town_priorities(void);

/**
 * Co-op: the workforce of one player's town as it was last handed out, for tests and for the Players window
 */
void city_labor_get_town_figures(int town, int *available, int *employed, int *missing);

/**
 * Co-op: how many of a town's people work for other towns, and how many people of other towns work in it
 */
void city_labor_get_town_lending(int town, int *lent, int *borrowed);

#endif // CITY_LABOR_H
