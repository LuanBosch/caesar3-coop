#ifndef BUILDING_ROTATION_H
#define BUILDING_ROTATION_H

#include "building/type.h"

int building_rotation_get_road_orientation(void);

void building_rotation_force_two_orientations(void);
int building_rotation_get_building_orientation(int);
int building_rotation_get_delta_with_rotation(int default_delta);
void building_rotation_get_offset_with_rotation(int offset, int rotation, int *x, int *y);
int building_rotation_get_rotation(void);

int building_rotation_get_rotation_with_limit(int limit);

int building_rotation_get_corner(int rot);

void building_rotation_rotate_forward(void);
void building_rotation_rotate_backward(void);
void building_rotation_reset_rotation(void);
void building_rotation_setup_rotation(int variant);
void building_rotation_remove_rotation(void);

int building_rotation_type_has_rotations(building_type type);

/**
 * The rotation a player picked for the building they are placing
 */
typedef struct {
    int rotation;
    int extra_rotation;
    int road_orientation;
    int warning_id;
} building_rotation_state;

void building_rotation_get_state(building_rotation_state *state);
void building_rotation_set_state(const building_rotation_state *state);

/**
 * Turns the building that is picked for construction the way it was in the given state.
 * For use right after the building was picked again, for example after a city was loaded.
 */
void building_rotation_restore_state(const building_rotation_state *state);

#endif // BUILDING_ROTATION_H
