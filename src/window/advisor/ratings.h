#ifndef WINDOW_ADVISOR_RATINGS_H
#define WINDOW_ADVISOR_RATINGS_H

#include "city/ratings.h"
#include "window/advisors.h"

const advisor_window_type *window_advisor_ratings(void);

/**
 * Picks the rating this player reads about, as a click on it does
 */
void window_advisor_ratings_select(selected_rating rating);

void draw_rating_column(int x_offset, int y_offset, int value, int has_reached);


#endif // WINDOW_ADVISOR_RATINGS_H
