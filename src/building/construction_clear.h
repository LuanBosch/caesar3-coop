#ifndef BUILDING_CONSTRUCTION_CLEAR_H
#define BUILDING_CONSTRUCTION_CLEAR_H

#define BUILDING_CONSTRUCTION_CLEAR_LAND_INTERRUPTED ((unsigned int) -1)

#include "graphics/color.h"

/**
 * Selects how many tiles would be cleared by clear land
 * @param x_start Start X
 * @param y_start Start Y
 * @param x_end End X
 * @param y_end End Y
 * @return Number of tiles cleared
 */
unsigned int building_construction_clear_select(int x_start, int y_start, int x_end, int y_end);

/**
 * Clears land
 * @param x_start Start X
 * @param y_start Start Y
 * @param x_end End X
 * @param y_end End Y
 * @return Number of tiles cleared
 */
unsigned int building_construction_clear_land(int x_start, int y_start, int x_end, int y_end);

/**
 * Gets the color used for highlighting clearing or repairing land
 * @return Color
 */
color_t building_construction_clear_color(void);

/**
 *@brief Repairs land and buildings on that land.
 *
 * @param measure_only if `1`, the function only calculates the cost and number of buildings that would be repaired without actually performing the repairs.
 * @param x_start Start X
 * @param y_start Start Y
 * @param x_end End X
 * @param y_end End Y
 * @param buildings_count Pointer to store the number of buildings that would be repaired
 * @return The total cost of repairs
 */
int building_construction_repair_land(int measure_only, int x_start, int y_start, int x_end, int y_end, int *buildings_count);

/**
 * Co-op: asks the player what clearing this area needs to know (delete the fort, the bridge, the monument?)
 * without clearing anything. Calls on_answer with the answers: 1 yes, -1 no, 0 not asked.
 * It is called at once when there is nothing to ask.
 */
void building_construction_clear_land_ask(int x_start, int y_start, int x_end, int y_end,
    void (*on_answer)(int fort, int bridge, int monument));

/**
 * Co-op: clears the area with the answers that the player who gave the order chose. Asks nothing.
 * @return Number of items cleared
 */
unsigned int building_construction_clear_land_answered(int x_start, int y_start, int x_end, int y_end,
    int fort, int bridge, int monument);

/**
 * Co-op: asks the player whether to repair the buildings in the area for the price shown, without repairing.
 * Calls on_accept when the player agrees. Does nothing when there is nothing to repair.
 */
void building_construction_repair_land_ask(int x_start, int y_start, int x_end, int y_end, void (*on_accept)(void));

/**
 * Co-op: repairs the buildings in the area. Asks nothing.
 * @return The cost of the repairs
 */
int building_construction_repair_land_answered(int x_start, int y_start, int x_end, int y_end);

#endif // BUILDING_CONSTRUCTION_CLEAR_H
