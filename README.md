# STM32 Ray-Casting Maze

This project turns the original Pong demo into a simple pseudo-3D maze game for STM32. The player explores a maze from a first-person view and wins by finding the exit.

## Features

- Ray-casting renderer inspired by classic Wolfenstein-style engines
- First-person maze exploration on the ST7789 240x240 LCD
- Joystick control for forward, backward, left turn, and right turn
- Single built-in maze with a visible exit portal
- Start screen and win screen for a complete demo flow

## Controls

- Joystick `UP`: move forward
- Joystick `DOWN`: move backward
- Joystick `LEFT`: turn left
- Joystick `RIGHT`: turn right
- Any board key: start or restart

## Project Structure

```text
MazeGame/
  MazeGame.c/.h     Game state, movement, win detection, screen flow
MazeMap/
  MazeMap.c/.h      Maze layout, spawn position, exit lookup
Raycaster/
  Raycaster.c/.h    Column ray-casting renderer
Core/Src/main.c     Hardware init and fixed-rate game loop
Joystick/           ADC joystick driver
ST7789V2_Driver_STM32L4/
                    LCD driver and drawing primitives
```

## Rendering Approach

The renderer follows the same high-level idea as `Maze3D_ESP32-main`, but it is rewritten for this STM32 project:

- precompute ray angle offsets for a 60 degree field of view
- cast 80 rays per frame across the screen
- use DDA grid stepping to find the first visible wall or exit portal
- correct the distance to avoid fish-eye distortion
- draw each ray as a 3-pixel-wide wall column

This version intentionally keeps the visuals lightweight:

- no wall textures
- no strafing, jumping, or crouching
- no keys, doors, or enemies

## Reference

The ray-casting structure was inspired by the local reference project in `Maze3D_ESP32-main`, especially its rendering loop, configuration layout, and movement/collision organization. The STM32 implementation here does not reuse its ESP32 display stack.
