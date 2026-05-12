#ifndef RAYCASTER_H
#define RAYCASTER_H

#define RAYCASTER_SCREEN_WIDTH 240
#define RAYCASTER_SCREEN_HEIGHT 240
#define RAYCASTER_NUM_RAYS 80
#define RAYCASTER_COLUMN_WIDTH (RAYCASTER_SCREEN_WIDTH / RAYCASTER_NUM_RAYS)

void Raycaster_Init(void);
void Raycaster_DrawFrame(float player_x, float player_y, float player_angle);

#endif
