#ifndef GRAPHICS_IMAGE_H
#define GRAPHICS_IMAGE_H

#include "core/image.h"
#include "graphics/color.h"
#include "graphics/font.h"

#define SCALE_NONE 1.0f

void image_draw(int image_id, int x, int y, color_t color, float scale);

void image_draw_silhouette(int image_id, int x, int y, color_t color, float scale);
void image_draw_enemy(int image_id, int x, int y, float scale);

void image_draw_scaled_centered(int image_id, int x, int y, color_t color, int draw_scale_percent);

void image_draw_letter(font_t font, int letter_id, int x, int y, color_t color, float scale);

void image_draw_fullscreen_background(int image_id);
void image_draw_blurred_fullscreen(int image_id, int intensity);

void image_draw_border(int base_image_id, int x, int y, color_t color);

void image_draw_isometric_footprint(int image_id, int x, int y, color_t color_mask, float scale);
void image_draw_isometric_footprint_from_draw_tile(int image_id, int x, int y, color_t color_mask, float scale);
void image_blend_footprint_color(int x, int y, color_t color, float scale);

void image_draw_isometric_top(int image_id, int x, int y, color_t color_mask, float scale);
void image_draw_isometric_top_from_draw_tile(int image_id, int x, int y, color_t color_mask, float scale);

/**
 * Co-op: draws the roof tiles of a building picture in a player's colour. Called right after the footprint
 * or the top of the picture was drawn at the same place, with the same coordinates.
 */
void image_draw_isometric_footprint_team_color_from_draw_tile(int image_id, int x, int y, color_t color, float scale);
void image_draw_isometric_top_team_color_from_draw_tile(int image_id, int x, int y, color_t color, float scale);
/** The same for a picture that is drawn with image_draw. parts: TEAM_COLOR_ROOF, TEAM_COLOR_CLOTH or both */
void image_draw_team_color(int image_id, int x, int y, color_t color, float scale, int parts);
/** Whether the picture of a building, its footprint or its top, has a roof that takes a player's colour */
int image_has_team_color(int image_id);
void image_draw_set_isometric_top_from_draw_tile(int image_id, int x, int y, color_t color_mask, float scale);

#endif // GRAPHICS_IMAGE_H
