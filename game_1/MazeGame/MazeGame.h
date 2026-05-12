#ifndef MAZE_GAME_H
#define MAZE_GAME_H

#include <stdint.h>

#include "Joystick.h"

typedef enum {
    MAZE_GAME_TITLE = 0,
    MAZE_GAME_PLAYING,
    MAZE_GAME_WIN
} MazeGameState_t;

typedef enum {
    MAZE_VIEW_FIRST_PERSON = 0,
    MAZE_VIEW_MINIMAP
} MazeViewMode_t;

typedef struct {
    uint8_t start_pressed;
    uint8_t toggle_view_pressed;
} MazeButtons_t;

typedef struct {
    float player_x;
    float player_y;
    float player_angle;
    uint32_t elapsed_ms;
    MazeGameState_t state;
    MazeViewMode_t view_mode;
} MazeGame_t;

void MazeGame_Init(MazeGame_t* game);
void MazeGame_Start(MazeGame_t* game);
void MazeGame_Update(MazeGame_t* game, UserInput input, MazeButtons_t buttons, uint32_t delta_ms);
void MazeGame_Draw(MazeGame_t* game);
uint8_t MazeGame_IsFinished(MazeGame_t* game);

#endif
