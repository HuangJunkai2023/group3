#include "Raycaster.h"

#include "LCD.h"
#include "MazeMap.h"

#include <math.h>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

#define RAYCASTER_FOV_DEG 60.0f
#define RAYCASTER_MAX_DISTANCE 24.0f
#define RAYCASTER_EPSILON 0.0001f

#define COLOUR_SKY 14
#define COLOUR_FLOOR 6
#define COLOUR_WALL 2
#define COLOUR_EXIT 8

static float ray_angle_offsets[RAYCASTER_NUM_RAYS];
static float ray_angle_corrections[RAYCASTER_NUM_RAYS];

static float Raycaster_NormalizeAngle(float angle)
{
    while (angle < 0.0f) {
        angle += 2.0f * (float)M_PI;
    }

    while (angle >= 2.0f * (float)M_PI) {
        angle -= 2.0f * (float)M_PI;
    }

    return angle;
}

static uint8_t Raycaster_GetWallColour(MazeTile_t tile)
{
    if (tile == MAZE_TILE_EXIT) {
        return COLOUR_EXIT;
    }

    return COLOUR_WALL;
}

void Raycaster_Init(void)
{
    const float fov_rad = RAYCASTER_FOV_DEG * (float)M_PI / 180.0f;
    const float step = fov_rad / (float)RAYCASTER_NUM_RAYS;
    int ray_index;

    for (ray_index = 0; ray_index < RAYCASTER_NUM_RAYS; ray_index++) {
        const float offset = (-0.5f * fov_rad) + ((float)ray_index + 0.5f) * step;
        ray_angle_offsets[ray_index] = offset;
        ray_angle_corrections[ray_index] = cosf(offset);
    }
}

void Raycaster_DrawFrame(float player_x, float player_y, float player_angle)
{
    int ray_index;

    LCD_Draw_Rect(0, 0, RAYCASTER_SCREEN_WIDTH, RAYCASTER_SCREEN_HEIGHT / 2, COLOUR_SKY, 1);
    LCD_Draw_Rect(0, RAYCASTER_SCREEN_HEIGHT / 2, RAYCASTER_SCREEN_WIDTH,
                  RAYCASTER_SCREEN_HEIGHT / 2, COLOUR_FLOOR, 1);

    for (ray_index = 0; ray_index < RAYCASTER_NUM_RAYS; ray_index++) {
        const float ray_angle = Raycaster_NormalizeAngle(player_angle + ray_angle_offsets[ray_index]);
        const float ray_dir_x = cosf(ray_angle);
        const float ray_dir_y = sinf(ray_angle);
        int map_x = (int)player_x;
        int map_y = (int)player_y;
        const float delta_dist_x = (fabsf(ray_dir_x) > RAYCASTER_EPSILON) ? fabsf(1.0f / ray_dir_x) : 1e30f;
        const float delta_dist_y = (fabsf(ray_dir_y) > RAYCASTER_EPSILON) ? fabsf(1.0f / ray_dir_y) : 1e30f;
        float side_dist_x;
        float side_dist_y;
        int step_x;
        int step_y;
        MazeTile_t hit_tile = MAZE_TILE_EMPTY;
        float ray_distance = 0.0f;
        float perp_wall_dist;
        int line_height;
        int draw_start;
        int draw_end;
        uint8_t wall_colour;
        int column_x;

        if (ray_dir_x < 0.0f) {
            step_x = -1;
            side_dist_x = (player_x - (float)map_x) * delta_dist_x;
        } else {
            step_x = 1;
            side_dist_x = ((float)(map_x + 1) - player_x) * delta_dist_x;
        }

        if (ray_dir_y < 0.0f) {
            step_y = -1;
            side_dist_y = (player_y - (float)map_y) * delta_dist_y;
        } else {
            step_y = 1;
            side_dist_y = ((float)(map_y + 1) - player_y) * delta_dist_y;
        }

        while (hit_tile == MAZE_TILE_EMPTY && ray_distance < RAYCASTER_MAX_DISTANCE) {
            if (side_dist_x < side_dist_y) {
                map_x += step_x;
                ray_distance = side_dist_x;
                side_dist_x += delta_dist_x;
            } else {
                map_y += step_y;
                ray_distance = side_dist_y;
                side_dist_y += delta_dist_y;
            }

            hit_tile = MazeMap_GetTile(map_x, map_y);
        }

        perp_wall_dist = ray_distance * ray_angle_corrections[ray_index];
        if (perp_wall_dist < 0.15f) {
            perp_wall_dist = 0.15f;
        }

        line_height = (int)((float)RAYCASTER_SCREEN_HEIGHT / perp_wall_dist);
        if (line_height > RAYCASTER_SCREEN_HEIGHT) {
            line_height = RAYCASTER_SCREEN_HEIGHT;
        }

        draw_start = (RAYCASTER_SCREEN_HEIGHT - line_height) / 2;
        if (draw_start < 0) {
            draw_start = 0;
        }

        draw_end = draw_start + line_height;
        if (draw_end > RAYCASTER_SCREEN_HEIGHT) {
            draw_end = RAYCASTER_SCREEN_HEIGHT;
        }

        wall_colour = Raycaster_GetWallColour(hit_tile);
        column_x = ray_index * RAYCASTER_COLUMN_WIDTH;
        LCD_Draw_Rect((uint16_t)column_x, (uint16_t)draw_start, RAYCASTER_COLUMN_WIDTH,
                      (uint16_t)(draw_end - draw_start), wall_colour, 1);
    }
}
