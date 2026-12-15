#ifndef MAP_ROAD_NETWORK_H
#define MAP_ROAD_NETWORK_H

void map_road_network_clear(void);

int map_road_network_get(int grid_offset);

void map_road_network_update(void);

/**
 * Gives access to the grid of road networks, which is not part of a saved game, so that the computers
 * in a co-op game can check they agree on it
 */
const void *map_road_network_grid_for_comparison(int *size_in_bytes);

#endif // MAP_ROAD_NETWORK_H
