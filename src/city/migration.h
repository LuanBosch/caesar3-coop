#ifndef CITY_MIGRATION_H
#define CITY_MIGRATION_H

#include "core/buffer.h"

void city_migration_update(void);

/**
 * Co-op: every town has its own coming and going. The figures below give those of the player's own town
 * to a screen.
 */
int city_migration_percentage_of_town(int town);
void city_migration_get_test_totals(int town, int *arrived, int *left);
void city_migration_forget_towns(void);
void city_migration_reset_unsaved_state(void);
void city_migration_save_towns(buffer *buf);
void city_migration_load_towns(buffer *buf);

void city_migration_determine_no_immigration_cause(void);

int city_migration_no_immigration_cause(void);

int city_migration_no_room_for_immigrants(void);

int city_migration_percentage(void);

void city_migration_set_adjust_percentage_immigration(int percentage);
void city_migration_set_adjust_percentage_emigration(int percentage);

int city_migration_newcomers(void);

void city_migration_reset_newcomers(void);

#endif // CITY_MIGRATION_H
