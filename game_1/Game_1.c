#include "Game_1.h"

#include "Joystick.h"
#include "LCD.h"
#include "MazeGame.h"
#include "Buzzer.h"
#include "stm32l4xx_hal.h"

#include <stdint.h>
#include <stdio.h>

extern ST7789V2_cfg_t cfg0;
extern Joystick_cfg_t joystick_cfg;
extern Joystick_t joystick_data;
extern Buzzer_cfg_t buzzer_cfg;

static MazeGame_t maze_game;
static uint8_t buttons_previous = 0;
static uint8_t joystick_previous = 0;
static uint8_t sfx_active = 0;
static uint32_t sfx_end_tick = 0;

typedef enum {
    GAME_TIMER_COUNT_UP = 0,
    GAME_TIMER_COUNT_DOWN
} GameTimerMode;

#define GAME1_FPS 60
#define GAME1_FRAME_TIME_MS (1000U / GAME1_FPS)
#define GAME1_COUNTDOWN_MS 120000U
#define GAME1_BUZZ_MS 220U
#define GAME1_BUZZ_FREQ_HZ 2000U
#define GAME1_BUZZ_VOLUME 50U

#define GAME1_MELODY_GAP_MS 40U

static const uint16_t win_melody_freqs[] = {784, 988, 1175, 1568, 1976, 1568, 1976};
static const uint16_t win_melody_durations[] = {90, 90, 90, 110, 160, 110, 220};

static const uint16_t fail_melody_freqs[] = {392, 330, 262, 196};
static const uint16_t fail_melody_durations[] = {140, 140, 170, 260};

static uint8_t any_board_button_down(void)
{
    if (HAL_GPIO_ReadPin(B1_GPIO_Port, B1_Pin) == GPIO_PIN_RESET) return 1;
    if (HAL_GPIO_ReadPin(BTN2_GPIO_Port, BTN2_Pin) == GPIO_PIN_RESET) return 1;
    if (HAL_GPIO_ReadPin(BTN3_GPIO_Port, BTN3_Pin) == GPIO_PIN_RESET) return 1;
    if (HAL_GPIO_ReadPin(BTN4_GPIO_Port, BTN4_Pin) == GPIO_PIN_RESET) return 1;
    if (HAL_GPIO_ReadPin(BTN6_GPIO_Port, BTN6_Pin) == GPIO_PIN_RESET) return 1;
    if (HAL_GPIO_ReadPin(BTN7_GPIO_Port, BTN7_Pin) == GPIO_PIN_RESET) return 1;
    if (HAL_GPIO_ReadPin(BTN8_GPIO_Port, BTN8_Pin) == GPIO_PIN_RESET) return 1;
    return 0;
}

static MazeButtons_t read_buttons(void)
{
    MazeButtons_t buttons = {0};
    const uint8_t pressed_now = any_board_button_down();
    const uint8_t joystick_now = (uint8_t)(HAL_GPIO_ReadPin(BTN3_GPIO_Port, BTN3_Pin) == GPIO_PIN_RESET);

    buttons.start_pressed = (uint8_t)(pressed_now && !buttons_previous);
    buttons.toggle_view_pressed = (uint8_t)(joystick_now && !joystick_previous);
    buttons_previous = pressed_now;
    joystick_previous = joystick_now;
    return buttons;
}

static uint8_t is_active_low_pressed(GPIO_TypeDef* port, uint16_t pin)
{
    return (uint8_t)(HAL_GPIO_ReadPin(port, pin) == GPIO_PIN_RESET);
}

static UserInput read_direction_buttons(void)
{
    const uint8_t forward_pressed = is_active_low_pressed(GPIOA, GPIO_PIN_6);
    const uint8_t backward_pressed = is_active_low_pressed(GPIOA, GPIO_PIN_7);
    const uint8_t left_pressed = is_active_low_pressed(GPIOC, GPIO_PIN_8);
    const uint8_t right_pressed = is_active_low_pressed(GPIOC, GPIO_PIN_9);
    UserInput input = {
        .direction = CENTRE,
        .magnitude = 0.0f,
        .angle = -1.0f
    };

    if (forward_pressed && !backward_pressed) {
        if (left_pressed && !right_pressed) {
            input.direction = S;
        } else if (right_pressed && !left_pressed) {
            input.direction = N;
        } else {
            input.direction = E;
        }
    } else if (backward_pressed && !forward_pressed) {
        if (left_pressed && !right_pressed) {
            input.direction = S;
        } else if (right_pressed && !left_pressed) {
            input.direction = N;
        } else {
            input.direction = W;
        }
    } else if (left_pressed && !right_pressed) {
        input.direction = S;
    } else if (right_pressed && !left_pressed) {
        input.direction = N;
    }

    if (input.direction != CENTRE) {
        input.magnitude = 1.0f;
        input.angle = 0.0f;
    }

    return input;
}

static void reset_button_edges(void)
{
    buttons_previous = any_board_button_down();
    joystick_previous = (uint8_t)(HAL_GPIO_ReadPin(BTN3_GPIO_Port, BTN3_Pin) == GPIO_PIN_RESET);
}

static Direction read_menu_navigation_direction(void)
{
    Direction joystick_direction;

    if (HAL_GPIO_ReadPin(GPIOA, GPIO_PIN_7) == GPIO_PIN_RESET ||
        HAL_GPIO_ReadPin(GPIOC, GPIO_PIN_9) == GPIO_PIN_RESET) {
        return N;
    }

    if (HAL_GPIO_ReadPin(GPIOA, GPIO_PIN_6) == GPIO_PIN_RESET ||
        HAL_GPIO_ReadPin(GPIOC, GPIO_PIN_8) == GPIO_PIN_RESET) {
        return S;
    }

    Joystick_Read(&joystick_cfg, &joystick_data);
    joystick_direction = joystick_data.direction;

    switch (joystick_direction) {
        case W:
        case NW:
        case SW:
            return N;

        case E:
        case NE:
        case SE:
            return S;

        default:
            return CENTRE;
    }
}

static uint8_t is_select_pressed(void)
{
    return (uint8_t)(HAL_GPIO_ReadPin(BTN3_GPIO_Port, BTN3_Pin) == GPIO_PIN_RESET);
}

static void Game1_DrawLogo(void)
{
    LCD_Fill_Buffer(0);
    LCD_printString("GAME 1", 50, 66, 8, 4);
    LCD_printString("3D MAZE", 48, 122, 1, 3);
    LCD_printString("Get Ready", 62, 184, 2, 2);
    LCD_Refresh(&cfg0);
}

static void Game1_DrawTimerMenu(uint8_t selected_option)
{
    LCD_Fill_Buffer(0);
    LCD_printString("GAME 1", 62, 28, 8, 3);
    LCD_printString("Timer Mode", 48, 68, 1, 2);

    if (selected_option == GAME_TIMER_COUNT_UP) {
        LCD_printString(">", 42, 124, 1, 2);
    }
    LCD_printString("Count Up", 72, 124, 1, 2);

    if (selected_option == GAME_TIMER_COUNT_DOWN) {
        LCD_printString(">", 42, 168, 1, 2);
    }
    LCD_printString("Count Down", 72, 168, 1, 2);

    LCD_printString("Press BT3", 56, 224, 1, 1);
    LCD_Refresh(&cfg0);
}

static GameTimerMode Game1_SelectTimerMode(void)
{
    uint8_t selected_option = GAME_TIMER_COUNT_UP;
    Direction last_direction = CENTRE;
    uint8_t last_select_pressed = is_select_pressed();

    while (1) {
        const uint32_t frame_start = HAL_GetTick();
        const Direction current_direction = read_menu_navigation_direction();
        const uint8_t select_pressed = is_select_pressed();

        if ((current_direction == S && last_direction != S) ||
            (current_direction == N && last_direction != N)) {
            selected_option = (uint8_t)(1U - selected_option);
        }

        last_direction = current_direction;

        if (select_pressed && !last_select_pressed) {
            HAL_Delay(120);
            return (GameTimerMode)selected_option;
        }

        last_select_pressed = select_pressed;
        Game1_DrawTimerMenu(selected_option);

        {
            const uint32_t frame_time = HAL_GetTick() - frame_start;
            if (frame_time < 30U) {
                HAL_Delay(30U - frame_time);
            }
        }
    }
}

static void Game1_DrawCountdownTimer(uint32_t elapsed_ms)
{
    char timer_text[8];
    uint32_t remaining_ms = 0;
    uint32_t remaining_seconds;

    if (elapsed_ms < GAME1_COUNTDOWN_MS) {
        remaining_ms = GAME1_COUNTDOWN_MS - elapsed_ms;
    }

    remaining_seconds = (remaining_ms + 999U) / 1000U;
    snprintf(timer_text, sizeof(timer_text), "%02lu:%02lu",
             (unsigned long)(remaining_seconds / 60U),
             (unsigned long)(remaining_seconds % 60U));

    LCD_Draw_Rect(0, 0, 78, 20, 0, 1);
    LCD_printString(timer_text, 4, 4, 8, 2);
}

static void Game1_PlaySfx(uint32_t freq_hz, uint8_t volume, uint32_t duration_ms)
{
    if (duration_ms == 0U || volume == 0U || freq_hz == 0U) {
        buzzer_off(&buzzer_cfg);
        sfx_active = 0;
        return;
    }

    buzzer_tone(&buzzer_cfg, freq_hz, volume);
    sfx_active = 1;
    sfx_end_tick = HAL_GetTick() + duration_ms;
}

static void Game1_PlayMelody(const uint16_t* freqs, const uint16_t* durations, uint8_t count)
{
    for (uint8_t i = 0; i < count; i++) {
        buzzer_tone(&buzzer_cfg, freqs[i], 55);
        HAL_Delay(durations[i]);
        buzzer_off(&buzzer_cfg);
        HAL_Delay(GAME1_MELODY_GAP_MS);
    }
}

static void Game1_PlayWinMelody(void)
{
    const uint8_t count = (uint8_t)(sizeof(win_melody_freqs) / sizeof(win_melody_freqs[0]));
    Game1_PlayMelody(win_melody_freqs, win_melody_durations, count);
}

static void Game1_PlayFailMelody(void)
{
    const uint8_t count = (uint8_t)(sizeof(fail_melody_freqs) / sizeof(fail_melody_freqs[0]));
    Game1_PlayMelody(fail_melody_freqs, fail_melody_durations, count);
}

static void Game1_UpdateSfx(void)
{
    if (!sfx_active) {
        return;
    }

    if ((int32_t)(HAL_GetTick() - sfx_end_tick) >= 0) {
        buzzer_off(&buzzer_cfg);
        sfx_active = 0;
    }
}

static void Game1_PlayBeep(void)
{
    Game1_PlaySfx(GAME1_BUZZ_FREQ_HZ, GAME1_BUZZ_VOLUME, GAME1_BUZZ_MS);
}

static void Game1_UpdateCountdownBuzzer(uint32_t elapsed_ms, int32_t* last_buzz_second)
{
    uint32_t elapsed_seconds;
    int32_t remaining_seconds;
    uint8_t should_buzz = 0;

    if (elapsed_ms >= GAME1_COUNTDOWN_MS) {
        buzzer_off(&buzzer_cfg);
        sfx_active = 0;
        return;
    }

    elapsed_seconds = elapsed_ms / 1000U;
    remaining_seconds = (int32_t)(GAME1_COUNTDOWN_MS / 1000U) - (int32_t)elapsed_seconds;

    if (remaining_seconds <= 30) {
        should_buzz = 1;
    } else if ((remaining_seconds % 5) == 0 && remaining_seconds != (int32_t)(GAME1_COUNTDOWN_MS / 1000U)) {
        should_buzz = 1;
    }

    if (should_buzz && remaining_seconds != *last_buzz_second) {
        Game1_PlayBeep();
        *last_buzz_second = remaining_seconds;
    }
}

static MenuState Game1_ShowFailScreen(void)
{
    reset_button_edges();
    buzzer_off(&buzzer_cfg);

    Game1_PlayFailMelody();

    LCD_Fill_Buffer(0);
    LCD_printString("TIME UP", 44, 58, 3, 3);
    LCD_printString("YOU FAILED", 42, 112, 1, 2);
    LCD_printString("Press BT3", 56, 190, 8, 2);
    LCD_printString("to return", 62, 214, 1, 1);
    LCD_Refresh(&cfg0);

    HAL_Delay(2000);
    return MENU_STATE_HOME;
}

MenuState Game1_Run(void)
{
    uint32_t last_tick = HAL_GetTick();
    GameTimerMode timer_mode;
    int32_t last_buzz_second = -1;

    Game1_DrawLogo();
    HAL_Delay(2000);
    reset_button_edges();
    timer_mode = Game1_SelectTimerMode();
    if (timer_mode == GAME_TIMER_COUNT_DOWN) {
        Game1_PlayBeep();
    }
    MazeGame_Init(&maze_game);
    MazeGame_Start(&maze_game);
    reset_button_edges();
    buzzer_off(&buzzer_cfg);
    last_tick = HAL_GetTick();

    while (1)
    {
        const uint32_t now = HAL_GetTick();
        MazeButtons_t buttons;
        UserInput input;

        if ((now - last_tick) < GAME1_FRAME_TIME_MS) {
            continue;
        }

        input.direction = CENTRE;
        input.magnitude = 0.0f;
        input.angle = -1.0f;

        Joystick_Read(&joystick_cfg, &joystick_data);
        input = read_direction_buttons();
        if (input.direction == CENTRE) {
            input = Joystick_GetInput(&joystick_data);
        }

        buttons = read_buttons();

        MazeGame_Update(&maze_game, input, buttons, now - last_tick);

        if (timer_mode == GAME_TIMER_COUNT_DOWN && maze_game.elapsed_ms >= GAME1_COUNTDOWN_MS) {
            return Game1_ShowFailScreen();
        }

        MazeGame_Draw(&maze_game);

        if (timer_mode == GAME_TIMER_COUNT_DOWN && maze_game.state == MAZE_GAME_PLAYING) {
            Game1_UpdateCountdownBuzzer(maze_game.elapsed_ms, &last_buzz_second);
            Game1_DrawCountdownTimer(maze_game.elapsed_ms);
        }

        if (maze_game.state == MAZE_GAME_WIN) {
            buzzer_off(&buzzer_cfg);
            Game1_PlayWinMelody();
            LCD_Refresh(&cfg0);
            HAL_Delay(2000);
            return MENU_STATE_HOME;
        }

        Game1_UpdateSfx();

        LCD_Refresh(&cfg0);

        last_tick = now;
    }
}
