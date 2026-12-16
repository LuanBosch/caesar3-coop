#ifndef CITY_SENTIMENT_H
#define CITY_SENTIMENT_H

#include "building/building.h"
#include "core/buffer.h"

int city_sentiment(void);

int city_sentiment_low_mood_cause(void);

/**
 * Co-op: every town has a mood of its own. city_sentiment() and city_sentiment_low_mood_cause() give those
 * of the player's own town to a screen and those of the city as a whole to everything else.
 */
int city_sentiment_of_town(int town);
int city_sentiment_low_mood_cause_of_town(int town);
void city_sentiment_forget_town_moods(void);
void city_sentiment_save_town_moods(buffer *buf);
void city_sentiment_load_town_moods(buffer *buf);

void city_sentiment_change_happiness(int amount);

void city_sentiment_set_happiness(int amount_set);

void city_sentiment_set_max_happiness(int max);
void city_sentiment_set_min_happiness(int min);
void city_sentiment_set_min_happiness_in_town(int min, int town);

int city_sentiment_get_population_below_happiness(int happiness);
/** The same for the houses of one town (-1: every house); town_population receives all its people */
int city_sentiment_get_population_below_happiness_in_town(int happiness, int town, int *town_population);

void city_sentiment_reset_protesters_criminals(void);

void city_sentiment_add_protester(void);
void city_sentiment_add_criminal(void);

int city_sentiment_protesters(void);
int city_sentiment_criminals(void);
int city_sentiment_crime_cooldown(void);
void city_sentiment_set_crime_cooldown(void);
void city_sentiment_reduce_crime_cooldown(void);
int city_sentiment_get_blessing_festival_boost(void);
void city_sentiment_decrement_blessing_boost(void);

int city_sentiment_house_happiness_delta(const struct building *b);

void city_sentiment_update(int sentiment_cooldown_delta);

#endif // CITY_SENTIMENT_H
