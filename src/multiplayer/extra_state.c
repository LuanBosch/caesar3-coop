#include "extra_state.h"

#include "city/data_private.h"

void multiplayer_extra_state_capture(int32_t *values)
{
    int i = 0;
    values[i++] = city_data.games.selected_games_id;
    values[i++] = city_data.games.months_to_go;
    values[i++] = city_data.games.remaining_duration;
    values[i++] = city_data.games.months_since_last;
    values[i++] = city_data.games.games_is_active;
    values[i++] = city_data.games.naval_battle_bonus_months;
    values[i++] = city_data.games.executions_bonus_months;
    values[i++] = city_data.games.imperial_games_bonus_months;
    values[i++] = city_data.games.games_4_bonus_months;
    values[i++] = city_data.finance.tourism_lowest_factor;
    values[i++] = city_data.finance.tourist_spawn_delay;
}

void multiplayer_extra_state_apply(const int32_t *values)
{
    int i = 0;
    city_data.games.selected_games_id = values[i++];
    city_data.games.months_to_go = values[i++];
    city_data.games.remaining_duration = values[i++];
    city_data.games.months_since_last = values[i++];
    city_data.games.games_is_active = values[i++];
    city_data.games.naval_battle_bonus_months = values[i++];
    city_data.games.executions_bonus_months = values[i++];
    city_data.games.imperial_games_bonus_months = values[i++];
    city_data.games.games_4_bonus_months = values[i++];
    city_data.finance.tourism_lowest_factor = values[i++];
    city_data.finance.tourist_spawn_delay = (int16_t) values[i++];
}
