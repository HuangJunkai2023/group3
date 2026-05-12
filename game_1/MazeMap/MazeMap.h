#ifndef MAZE_MAP_H
#define MAZE_MAP_H

#include <stdint.h>

#define MAZE_MAP_WIDTH 16
#define MAZE_MAP_HEIGHT 16

typedef enum {
    MAZE_TILE_EMPTY = 0,
    MAZE_TILE_WALL = 1,
    MAZE_TILE_EXIT = 2,
    MAZE_TILE_START = 3
} MazeTile_t;

typedef struct {
    float start_x;
    float start_y;
    uint8_t exit_x;
    uint8_t exit_y;
} MazeMapInfo_t;

void MazeMap_Init(void);
MazeTile_t MazeMap_GetTile(int16_t grid_x, int16_t grid_y);
uint8_t MazeMap_IsBlocking(int16_t grid_x, int16_t grid_y);
uint8_t MazeMap_IsExitCell(int16_t grid_x, int16_t grid_y);
const MazeMapInfo_t* MazeMap_GetInfo(void);

#endif
