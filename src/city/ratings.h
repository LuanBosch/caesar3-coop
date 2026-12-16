#ifndef CITY_RATINGS_H
#define CITY_RATINGS_H

#include "building/type.h"
#include "core/buffer.h"

typedef enum {
    SELECTED_RATING_NONE = 0,
    SELECTED_RATING_CULTURE = 1,
    SELECTED_RATING_PROSPERITY = 2,
    SELECTED_RATING_PEACE = 3,
    SELECTED_RATING_FAVOR = 4,
    SELECTED_RATING_POPULATION = 5
} selected_rating;

int city_rating_culture(void);
int city_rating_prosperity(void);
int city_rating_peace(void);
int city_rating_favor(void);

selected_rating city_rating_selected(void);
void city_rating_select(selected_rating rating);
int city_rating_explanation_for(selected_rating rating);

void city_ratings_reduce_prosperity_after_bailout(void);

void city_ratings_peace_building_destroyed(building_type type);

void city_ratings_peace_record_criminal(void);

void city_ratings_peace_record_rioter(void);

int city_ratings_peace_num_rioters(void);

void city_ratings_change_favor(int amount);

void city_ratings_change_peace(int amount);

void city_ratings_change_prosperity(int amount);

void city_ratings_set_peace(int value);

void city_ratings_set_prosperity(int value);

void city_ratings_reset_favor_emperor_change(void);

void city_ratings_reduce_favor_missed_request(int penalty);

void city_ratings_limit_favor(int max_favor);

void city_ratings_update_favor_explanation(void);

void city_ratings_update_explanations(void);

void city_ratings_update(int is_yearly_update, int is_monthly_update);

/**
 * Co-op: the ratings of every town by itself. They decide nothing: the mission is won with the ratings of
 * the whole map. Favor is with all towns together.
 */
int city_rating_culture_of_town(int town);

/**
 * For the tests: the coverage by temples that went into the culture rating of a town, -1 for the city
 */
int city_rating_religion_coverage_of_town(int town);
int city_rating_prosperity_of_town(int town);
int city_rating_peace_of_town(int town);
void city_ratings_note_town_spent_on_building(int town, int cost);
void city_ratings_note_town_criminal(int town);
void city_ratings_note_town_rioter(int town);
void city_ratings_note_town_building_destroyed(int town, building_type type);
void city_ratings_forget_towns(void);
void city_ratings_save_towns(buffer *buf);
void city_ratings_load_towns(buffer *buf);

int city_ratings_prosperity_max(void);

#endif // CITY_RATINGS_H
