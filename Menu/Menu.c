#include "Menu.h"

#include "LCD.h"
#include "Joystick.h"
#include "main.h"

#include <stdint.h>

extern ST7789V2_cfg_t cfg0;
extern Joystick_cfg_t joystick_cfg;
extern Joystick_t joystick_data;

static const char* const menu_options[] = {
    "Game 1",
    "Game 2",
    "Game 3"
};

#define NUM_MENU_OPTIONS ((uint8_t)3)
#define MENU_FRAME_TIME_MS 30U

static uint8_t Menu_IsSelectPressed(void)
{
    return (uint8_t)(HAL_GPIO_ReadPin(BTN3_GPIO_Port, BTN3_Pin) == GPIO_PIN_RESET);
}

static Direction Menu_ReadNavigationDirection(void)
{
    Direction joystick_direction;

    if (HAL_GPIO_ReadPin(GPIOA, GPIO_PIN_7) == GPIO_PIN_RESET) {
        return N;
    }

    if (HAL_GPIO_ReadPin(GPIOA, GPIO_PIN_6) == GPIO_PIN_RESET) {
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

static void Menu_RenderHome(const MenuSystem* menu)
{
    uint8_t i;

    LCD_Fill_Buffer(0);
    LCD_printString("MAIN MENU", 50, 10, 1, 3);

    for (i = 0; i < NUM_MENU_OPTIONS; i++) {
        const uint16_t y_pos = (uint16_t)(70 + (i * 40));

        if (i == menu->selected_option) {
            LCD_printString(">", 40, y_pos, 1, 2);
        }

        LCD_printString((char*)menu_options[i], 70, y_pos, 1, 2);
    }

    LCD_printString("Press BT3", 50, 240, 1, 1);
    LCD_Refresh(&cfg0);
}

void Menu_Init(MenuSystem* menu)
{
    menu->selected_option = 0;
}

MenuState Menu_Run(MenuSystem* menu)
{
    Direction last_direction = CENTRE;
    uint8_t last_select_pressed = 0;

    while (1) {
        const uint32_t frame_start = HAL_GetTick();
        const Direction current_direction = Menu_ReadNavigationDirection();
        const uint8_t select_pressed = Menu_IsSelectPressed();

        if (current_direction == S && last_direction != S) {
            menu->selected_option = (uint8_t)((menu->selected_option + 1U) % NUM_MENU_OPTIONS);
        } else if (current_direction == N && last_direction != N) {
            if (menu->selected_option == 0U) {
                menu->selected_option = (uint8_t)(NUM_MENU_OPTIONS - 1U);
            } else {
                menu->selected_option--;
            }
        }

        last_direction = current_direction;

        if (select_pressed && !last_select_pressed) {
            return (MenuState)(MENU_STATE_GAME_1 + menu->selected_option);
        }

        last_select_pressed = select_pressed;

        Menu_RenderHome(menu);

        {
            const uint32_t frame_time = HAL_GetTick() - frame_start;
            if (frame_time < MENU_FRAME_TIME_MS) {
                HAL_Delay(MENU_FRAME_TIME_MS - frame_time);
            }
        }
    }
}
