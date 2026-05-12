#include "MazeMap.h"

static const uint8_t maze_map[MAZE_MAP_HEIGHT][MAZE_MAP_WIDTH] = {
    {1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1},
    {1, 3, 0, 0, 0, 0, 1, 0, 0, 0, 0, 0, 0, 0, 0, 1},
    {1, 1, 1, 0, 1, 0, 1, 0, 1, 1, 1, 1, 1, 1, 0, 1},
    {1, 0, 0, 0, 1, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 1},
    {1, 0, 1, 1, 1, 1, 1, 0, 1, 0, 1, 1, 0, 1, 0, 1},
    {1, 0, 1, 0, 0, 0, 1, 0, 1, 0, 0, 1, 0, 1, 0, 1},
    {1, 0, 1, 0, 1, 0, 1, 0, 1, 1, 0, 1, 0, 1, 0, 1},
    {1, 0, 0, 0, 1, 0, 0, 0, 0, 0, 0, 1, 0, 0, 0, 1},
    {1, 0, 1, 1, 1, 1, 1, 1, 1, 1, 0, 1, 1, 1, 0, 1},
    {1, 0, 0, 0, 0, 0, 0, 0, 0, 1, 0, 0, 0, 1, 0, 1},
    {1, 1, 1, 1, 1, 1, 1, 1, 0, 1, 1, 1, 0, 1, 0, 1},
    {1, 0, 0, 0, 0, 0, 0, 1, 0, 0, 0, 1, 0, 1, 0, 1},
    {1, 0, 1, 1, 1, 1, 0, 1, 1, 1, 0, 1, 0, 1, 0, 1},
    {1, 0, 1, 0, 0, 1, 0, 0, 0, 1, 0, 0, 0, 1, 0, 1},
    {1, 0, 0, 0, 0, 0, 0, 1, 0, 0, 0, 1, 0, 0, 2, 1},
    {1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1}
};

static MazeMapInfo_t maze_map_info = {
    .start_x = 1.5f,
    .start_y = 1.5f,
    .exit_x = 14,
    .exit_y = 14
};

void MazeMap_Init(void)
{
    int16_t y;
    int16_t x;

    for (y = 0; y < MAZE_MAP_HEIGHT; y++) {
        for (x = 0; x < MAZE_MAP_WIDTH; x++) {
            if (maze_map[y][x] == MAZE_TILE_START) {
                maze_map_info.start_x = (float)x + 0.5f;
                maze_map_info.start_y = (float)y + 0.5f;
            } else if (maze_map[y][x] == MAZE_TILE_EXIT) {
                maze_map_info.exit_x = (uint8_t)x;
                maze_map_info.exit_y = (uint8_t)y;
            }
        }
    }
}

MazeTile_t MazeMap_GetTile(int16_t grid_x, int16_t grid_y)
{
    if (grid_x < 0 || grid_x >= MAZE_MAP_WIDTH || grid_y < 0 || grid_y >= MAZE_MAP_HEIGHT) {
        return MAZE_TILE_WALL;
    }

    return (MazeTile_t)maze_map[grid_y][grid_x];
}

uint8_t MazeMap_IsBlocking(int16_t grid_x, int16_t grid_y)
{
    return MazeMap_GetTile(grid_x, grid_y) == MAZE_TILE_WALL;
}

uint8_t MazeMap_IsExitCell(int16_t grid_x, int16_t grid_y)
{
    return MazeMap_GetTile(grid_x, grid_y) == MAZE_TILE_EXIT;
}

const MazeMapInfo_t* MazeMap_GetInfo(void)
{
    return &maze_map_info;
}
