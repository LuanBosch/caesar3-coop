#ifndef MAP_ROUTING_TERRAIN_H
#define MAP_ROUTING_TERRAIN_H

void map_routing_update_all(void);
void map_routing_update_land(void);
void map_routing_update_land_citizen(void);
void map_routing_update_water(void);
void map_routing_update_walls(void);

int map_routing_is_wall_passable(int grid_offset);
int map_routing_wall_tile_in_radius(int x, int y, int radius, int *x_wall, int *y_wall);

int map_routing_citizen_is_passable(int grid_offset);
int map_routing_citizen_is_road(int grid_offset);
int map_routing_citizen_is_highway(int grid_offset);
int map_routing_citizen_is_passable_terrain(int grid_offset);
int map_routing_is_gate_transformable(int grid_offset);
int map_routing_noncitizen_is_passable(int grid_offset);
int map_routing_is_destroyable(int grid_offset);

enum {
    DESTROYABLE_BUILDING,
    DESTROYABLE_AQUEDUCT_GARDEN,
    DESTROYABLE_WALL,
    DESTROYABLE_GATEHOUSE,
    DESTROYABLE_NONE,
};
int map_routing_get_destroyable(int grid_offset);

/**
 * Gives access to the grids that say where walkers, enemies, boats and wall sentries can go, so that
 * the computers in a co-op game can check they agree on them. Index 0 to 3; returns 0 past the last one.
 */
const void *map_routing_terrain_grid_for_comparison(int index, int *size_in_bytes);

#endif // MAP_ROUTING_TERRAIN_H
