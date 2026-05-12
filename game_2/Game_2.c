#include "Game_2.h"
#include "InputHandler.h"
#include "Menu.h"
#include "LCD.h"
#include "PWM.h"
#include "Buzzer.h"
#include "Joystick.h"
#include "stm32l4xx_hal.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

extern ST7789V2_cfg_t cfg0;
extern PWM_cfg_t pwm_cfg;      // LED PWM control
extern Buzzer_cfg_t buzzer_cfg; // Buzzer control
extern Joystick_cfg_t joystick_cfg;
extern Joystick_t joystick_data;

static uint8_t game2_forward_last = 0;
static uint8_t game2_backward_last = 0;

typedef enum {
    GAME1_MENU_START = 0,
    GAME1_MENU_DIFFICULTY,
    GAME1_MENU_VIEW_DECK,
    GAME1_MENU_QUIT
} Game1MenuOption;

typedef enum {
    GAME1_DIFF_EASY = 0,
    GAME1_DIFF_HARD
} Game1Difficulty;

typedef enum {
    GAME1_DIFF_MENU_EASY = 0,
    GAME1_DIFF_MENU_HARD,
    GAME1_DIFF_MENU_QUIT
} Game1DifficultyMenuOption;

typedef enum {
    ACTION_ATTACK = 0,
    ACTION_HEAVY_ATTACK,
    ACTION_DEFENSE,
    ACTION_ENERGY_BOOST
} BattleAction;

typedef enum {
    ENEMY_INTENT_DAMAGE = 0,
    ENEMY_INTENT_DEBUFF,
    ENEMY_INTENT_DEFEND,
    ENEMY_INTENT_ENHANCE
} EnemyIntentType;

typedef enum {
    CLEAR_TYPE_NORMAL = 0,
    CLEAR_TYPE_LIMIT,
    CLEAR_TYPE_SPEED,
    CLEAR_TYPE_PERFECT
} ClearType;

typedef enum {
    ACTION_ANIM_NONE = 0,
    ACTION_ANIM_ATTACK,
    ACTION_ANIM_DEFENSE
} ActionAnimType;

typedef struct {
    EnemyIntentType type;
    uint8_t damage_value;
} EnemyIntent;

typedef struct {
    int16_t player_hp;
    int16_t enemy_hp;
    int16_t player_hp_start;
    uint8_t selected_action;
    BattleAction hand_actions[3];
    uint8_t player_defending;
    uint8_t player_weakened;
    uint8_t next_round_energy_bonus;
    uint8_t energy_boost_used_this_turn;
    uint8_t player_energy;
    uint8_t energy_refill_pending;
    uint8_t enemy_defending;
    uint8_t enemy_enhance_turns;
    uint16_t turn_count;
    ActionAnimType action_anim_type;
    uint8_t action_anim_frame;
    uint8_t action_anim_total_frames;
    EnemyIntent next_intent;
    char result_text[40];
} BattleState;

// Frame rate for this game (in milliseconds)
#define GAME1_FRAME_TIME_MS 30  // ~33 FPS
#define GAME1_MENU_FRAME_TIME_MS 30
#define DAMAGE_FLASH_MS 100

#define PLAYER_HP_MAX 100
#define ENEMY_HP_EASY 90
#define ENEMY_HP_HARD 120

#define ENEMY_DEBUFF_CHANCE_EASY 20
#define ENEMY_DEBUFF_CHANCE_HARD 35

#define PLAYER_ENERGY_MAX 3
#define ACTION_ATTACK_COST 1
#define ACTION_HEAVY_ATTACK_COST 2
#define ACTION_DEFENSE_COST 1

#define PLAYER_ATTACK_DAMAGE 8
#define PLAYER_HEAVY_ATTACK_DAMAGE 18
#define PLAYER_DEFENSE_BLOCK 6
#define PLAYER_WEAKEN_REDUCTION 3

#define ENEMY_ENHANCE_NUM 3
#define ENEMY_ENHANCE_DEN 2
#define ENEMY_ENHANCE_TURNS 2

#define START_DECK_ATTACK 2
#define START_DECK_HEAVY 2
#define START_DECK_DEFEND 2
#define START_DECK_ENERGY_BOOST 0
#define HAND_SIZE 3

#define ACTION_ANIM_ATTACK_FRAMES 6
#define ACTION_ANIM_DEFENSE_FRAMES 6

#define SFX_ATTACK_FREQ_HZ 920
#define SFX_HEAVY_FREQ_HZ 620
#define SFX_DEFENSE_FREQ_HZ 1450
#define SFX_HURT_FREQ_HZ 2100
#define SFX_NOT_ENOUGH_FREQ_HZ 320

#define SFX_ATTACK_VOL 14
#define SFX_HEAVY_VOL 18
#define SFX_DEFENSE_VOL 12
#define SFX_HURT_VOL 16
#define SFX_NOT_ENOUGH_VOL 10

#define SFX_ATTACK_MS 40
#define SFX_HEAVY_MS 60
#define SFX_DEFENSE_MS 45
#define SFX_HURT_MS 35
#define SFX_NOT_ENOUGH_MS 70

static uint8_t rng_seeded = 0;
static uint8_t sfx_active = 0;
static uint32_t sfx_end_tick = 0;
static uint8_t deck_initialized = 0;
static uint8_t deck_attack_count = START_DECK_ATTACK;
static uint8_t deck_heavy_count = START_DECK_HEAVY;
static uint8_t deck_defense_count = START_DECK_DEFEND;
static uint8_t deck_energy_boost_count = START_DECK_ENERGY_BOOST;

static const uint8_t enemy_sprite_16x16[] = {
    255,255,255,255,255,255, 2, 2, 2, 2,255,255,255,255,255,255,
    255,255,255,255,255, 2, 2, 2, 2, 2, 2,255,255,255,255,255,
    255,255,255,255, 2, 2, 1, 1, 1, 1, 2, 2,255,255,255,255,
    255,255,255, 2, 2, 1, 0, 1, 1, 0, 1, 2, 2,255,255,255,
    255,255, 2, 2, 1, 1, 1, 1, 1, 1, 1, 1, 2, 2,255,255,
    255, 2, 2, 1, 1, 0, 1, 1, 1, 1, 0, 1, 1, 2, 2,255,
      2, 2, 1, 1, 1, 1, 1, 3, 3, 1, 1, 1, 1, 1, 2, 2,
      2, 1, 1, 1, 1, 1, 3, 3, 3, 3, 1, 1, 1, 1, 1, 2,
      2, 1, 1, 1, 1, 1, 3, 3, 3, 3, 1, 1, 1, 1, 1, 2,
      2, 2, 1, 1, 1, 1, 1, 3, 3, 1, 1, 1, 1, 1, 2, 2,
    255, 2, 2, 1, 1, 0, 1, 1, 1, 1, 0, 1, 1, 2, 2,255,
    255,255, 2, 2, 1, 1, 1, 1, 1, 1, 1, 1, 2, 2,255,255,
    255,255,255, 2, 2, 1, 1, 2, 2, 1, 1, 2, 2,255,255,255,
    255,255,255,255, 2, 2, 1, 1, 1, 1, 2, 2,255,255,255,255,
    255,255,255,255,255, 2, 2, 1, 1, 2, 2,255,255,255,255,255,
    255,255,255,255,255,255, 2, 2, 2, 2,255,255,255,255,255,255
};

static int16_t clamp_non_negative(int16_t value) {
    if (value < 0) {
        return 0;
    }
    return value;
}

static uint8_t game2_forward_pressed_edge(void) {
    uint8_t forward = (uint8_t)(HAL_GPIO_ReadPin(GPIOA, GPIO_PIN_6) == GPIO_PIN_RESET);
    uint8_t pressed = (uint8_t)(forward && !game2_forward_last);
    game2_forward_last = forward;
    return pressed;
}

static uint8_t game2_backward_pressed_edge(void) {
    uint8_t backward = (uint8_t)(HAL_GPIO_ReadPin(GPIOA, GPIO_PIN_7) == GPIO_PIN_RESET);
    uint8_t pressed = (uint8_t)(backward && !game2_backward_last);
    game2_backward_last = backward;
    return pressed;
}

static void game2_sync_button_states(void) {
    game2_forward_last = (uint8_t)(HAL_GPIO_ReadPin(GPIOA, GPIO_PIN_6) == GPIO_PIN_RESET);
    game2_backward_last = (uint8_t)(HAL_GPIO_ReadPin(GPIOA, GPIO_PIN_7) == GPIO_PIN_RESET);
}

static void play_battle_sfx(uint32_t freq_hz, uint8_t volume, uint16_t duration_ms) {
    if (duration_ms == 0 || volume == 0 || freq_hz == 0) {
        buzzer_off(&buzzer_cfg);
        sfx_active = 0;
        return;
    }

    buzzer_tone(&buzzer_cfg, freq_hz, volume);
    sfx_active = 1;
    sfx_end_tick = HAL_GetTick() + duration_ms;
}

static void update_battle_sfx(void) {
    if (!sfx_active) {
        return;
    }

    if ((int32_t)(HAL_GetTick() - sfx_end_tick) >= 0) {
        buzzer_off(&buzzer_cfg);
        sfx_active = 0;
    }
}

static void start_action_animation(BattleState* state, BattleAction action) {
    if (action == ACTION_ATTACK || action == ACTION_HEAVY_ATTACK) {
        state->action_anim_type = ACTION_ANIM_ATTACK;
        state->action_anim_frame = 0;
        state->action_anim_total_frames = ACTION_ANIM_ATTACK_FRAMES;
    } else if (action == ACTION_DEFENSE) {
        state->action_anim_type = ACTION_ANIM_DEFENSE;
        state->action_anim_frame = 0;
        state->action_anim_total_frames = ACTION_ANIM_DEFENSE_FRAMES;
    }
}

static void step_action_animation(BattleState* state) {
    if (state->action_anim_type == ACTION_ANIM_NONE) {
        return;
    }

    state->action_anim_frame++;
    if (state->action_anim_frame >= state->action_anim_total_frames) {
        state->action_anim_type = ACTION_ANIM_NONE;
        state->action_anim_frame = 0;
        state->action_anim_total_frames = 0;
    }
}

static void render_action_animation(const BattleState* state) {
    if (state->action_anim_type == ACTION_ANIM_NONE) {
        return;
    }

    if (state->action_anim_type == ACTION_ANIM_ATTACK) {
        uint16_t sword_x = 36 + (uint16_t)(state->action_anim_frame * 16);
        uint16_t sword_y = 102 - (uint16_t)(state->action_anim_frame * 4);

        LCD_Draw_Line((uint16_t)(sword_x - 8), (uint16_t)(sword_y + 8), sword_x, sword_y, 1);
        LCD_Draw_Line(sword_x, sword_y, (uint16_t)(sword_x + 16), (uint16_t)(sword_y - 16), 1);
        LCD_Draw_Rect((uint16_t)(sword_x - 4), (uint16_t)(sword_y + 8), 8, 2, 6, 1);
    } else {
        uint8_t pulse = state->action_anim_frame;
        if (pulse > 2) {
            pulse = (uint8_t)(5 - pulse);
        }

        uint16_t shield_x = 34;
        uint16_t shield_y = 88;
        uint16_t shield_w = (uint16_t)(14 + pulse * 2);
        uint16_t shield_h = (uint16_t)(12 + pulse * 2);

        LCD_Draw_Rect(shield_x, shield_y, shield_w, shield_h, 3, 1);
        LCD_Draw_Line((uint16_t)(shield_x + shield_w / 2), shield_y,
                      (uint16_t)(shield_x + shield_w / 2), (uint16_t)(shield_y + shield_h), 1);
    }
}

static int random_range(int min_val, int max_val) {
    if (max_val <= min_val) {
        return min_val;
    }
    return min_val + (rand() % (max_val - min_val + 1));
}

static int enemy_damage_roll(Game1Difficulty difficulty) {
    if (difficulty == GAME1_DIFF_HARD) {
        return random_range(12, 20);
    }
    return random_range(8, 14);
}

static int player_attack_roll(Game1Difficulty difficulty) {
    (void)difficulty;
    return PLAYER_ATTACK_DAMAGE;
}

static int player_heavy_attack_roll(Game1Difficulty difficulty) {
    (void)difficulty;
    return PLAYER_HEAVY_ATTACK_DAMAGE;
}

static const char* action_name_short(BattleAction action) {
    if (action == ACTION_ATTACK) {
        return "ATTACK";
    }
    if (action == ACTION_HEAVY_ATTACK) {
        return "HEAVY";
    }
    if (action == ACTION_ENERGY_BOOST) {
        return "BOOST";
    }
    return "DEFENSE";
}

static void ensure_deck_initialized(void) {
    if (deck_initialized) {
        return;
    }

    deck_attack_count = START_DECK_ATTACK;
    deck_heavy_count = START_DECK_HEAVY;
    deck_defense_count = START_DECK_DEFEND;
    deck_energy_boost_count = START_DECK_ENERGY_BOOST;
    deck_initialized = 1;
}

static uint16_t current_deck_total(void) {
    return (uint16_t)(deck_attack_count + deck_heavy_count + deck_defense_count + deck_energy_boost_count);
}

static void draw_hand_for_new_round(BattleState* state) {
    uint8_t temp_attack = deck_attack_count;
    uint8_t temp_heavy = deck_heavy_count;
    uint8_t temp_defense = deck_defense_count;
    uint8_t temp_boost = deck_energy_boost_count;

    for (uint8_t i = 0; i < HAND_SIZE; i++) {
        uint16_t total = (uint16_t)(temp_attack + temp_heavy + temp_defense + temp_boost);

        if (total == 0) {
            state->hand_actions[i] = ACTION_ATTACK;
            continue;
        }

        uint16_t roll = (uint16_t)(rand() % total);
        if (roll < temp_attack) {
            state->hand_actions[i] = ACTION_ATTACK;
            if (temp_attack > 0) {
                temp_attack--;
            }
        } else if (roll < (uint16_t)(temp_attack + temp_heavy)) {
            state->hand_actions[i] = ACTION_HEAVY_ATTACK;
            if (temp_heavy > 0) {
                temp_heavy--;
            }
        } else if (roll < (uint16_t)(temp_attack + temp_heavy + temp_defense)) {
            state->hand_actions[i] = ACTION_DEFENSE;
            if (temp_defense > 0) {
                temp_defense--;
            }
        } else {
            state->hand_actions[i] = ACTION_ENERGY_BOOST;
            if (temp_boost > 0) {
                temp_boost--;
            }
        }
    }

    state->selected_action = 0;
}

static BattleAction award_random_card_to_deck(void) {
    uint8_t roll = (uint8_t)(rand() % 4);
    if (roll == 0) {
        deck_attack_count++;
        return ACTION_ATTACK;
    }
    if (roll == 1) {
        deck_heavy_count++;
        return ACTION_HEAVY_ATTACK;
    }
    if (roll == 2) {
        deck_defense_count++;
        return ACTION_DEFENSE;
    }
    deck_energy_boost_count++;
    return ACTION_ENERGY_BOOST;
}

static EnemyIntent generate_enemy_intent(Game1Difficulty difficulty) {
    EnemyIntent intent;
    uint8_t roll = (uint8_t)(rand() % 100);

    if (difficulty == GAME1_DIFF_HARD) {
        if (roll < 15) {
            intent.type = ENEMY_INTENT_ENHANCE;
            intent.damage_value = 0;
        } else if (roll < 25) {
            intent.type = ENEMY_INTENT_DEFEND;
            intent.damage_value = 0;
        } else if (roll < 50) {
            intent.type = ENEMY_INTENT_DEBUFF;
            intent.damage_value = 0;
        } else {
            intent.type = ENEMY_INTENT_DAMAGE;
            intent.damage_value = (uint8_t)enemy_damage_roll(difficulty);
        }
    } else {
        if (roll < 10) {
            intent.type = ENEMY_INTENT_ENHANCE;
            intent.damage_value = 0;
        } else if (roll < 20) {
            intent.type = ENEMY_INTENT_DEFEND;
            intent.damage_value = 0;
        } else if (roll < 40) {
            intent.type = ENEMY_INTENT_DEBUFF;
            intent.damage_value = 0;
        } else {
            intent.type = ENEMY_INTENT_DAMAGE;
            intent.damage_value = (uint8_t)enemy_damage_roll(difficulty);
        }
    }

    return intent;
}

static uint8_t action_energy_cost(BattleAction action) {
    if (action == ACTION_ATTACK) {
        return ACTION_ATTACK_COST;
    }
    if (action == ACTION_HEAVY_ATTACK) {
        return ACTION_HEAVY_ATTACK_COST;
    }
    if (action == ACTION_ENERGY_BOOST) {
        return 0;
    }
    return ACTION_DEFENSE_COST;
}

static const char* action_to_string(BattleAction action) {
    if (action == ACTION_ATTACK) {
        return "ATTACK 1E DMG8";
    }
    if (action == ACTION_HEAVY_ATTACK) {
        return "HEAVY 2E DMG18";
    }
    if (action == ACTION_ENERGY_BOOST) {
        return "BOOST 0E NEXT+1";
    }
    return "DEFEND 1E BLK6";
}

static const char* clear_type_to_string(ClearType clear_type) {
    if (clear_type == CLEAR_TYPE_PERFECT) {
        return "PERFECT CLEAR";
    }
    if (clear_type == CLEAR_TYPE_SPEED) {
        return "SPEED CLEAR";
    }
    if (clear_type == CLEAR_TYPE_LIMIT) {
        return "LIMIT CLEAR";
    }
    return "NORMAL CLEAR";
}

static ClearType evaluate_clear_type(const BattleState* state) {
    if (state->player_hp == state->player_hp_start) {
        return CLEAR_TYPE_PERFECT;
    }
    if (state->turn_count <= 5) {
        return CLEAR_TYPE_SPEED;
    }
    if (state->player_hp <= 10) {
        return CLEAR_TYPE_LIMIT;
    }
    return CLEAR_TYPE_NORMAL;
}

static void trigger_damage_flash(void) {
    LCD_Fill(&cfg0, 0, 0, 239, 239, RGB565_MAROON);
    HAL_Delay(DAMAGE_FLASH_MS);
}

static void battle_state_init(BattleState* state, Game1Difficulty difficulty) {
    ensure_deck_initialized();

    state->player_hp = PLAYER_HP_MAX;
    state->player_hp_start = PLAYER_HP_MAX;
    state->enemy_hp = (difficulty == GAME1_DIFF_HARD) ? ENEMY_HP_HARD : ENEMY_HP_EASY;
    state->selected_action = 0;
    state->player_defending = 0;
    state->player_weakened = 0;
    state->next_round_energy_bonus = 0;
    state->energy_boost_used_this_turn = 0;
    state->player_energy = PLAYER_ENERGY_MAX;
    state->energy_refill_pending = 0;
    state->enemy_defending = 0;
    state->enemy_enhance_turns = 0;
    state->turn_count = 0;
    state->action_anim_type = ACTION_ANIM_NONE;
    state->action_anim_frame = 0;
    state->action_anim_total_frames = 0;
    state->next_intent = generate_enemy_intent(difficulty);
    draw_hand_for_new_round(state);
    strcpy(state->result_text, "Choose your action");
}

static const char* difficulty_to_string(Game1Difficulty difficulty) {
    if (difficulty == GAME1_DIFF_HARD) {
        return "Hard";
    }
    return "Easy";
}

static uint16_t game1_frame_time_by_difficulty(Game1Difficulty difficulty) {
    if (difficulty == GAME1_DIFF_EASY) {
        return 45;
    }
    if (difficulty == GAME1_DIFF_HARD) {
        return 20;
    }
    return GAME1_FRAME_TIME_MS;
}

static void render_game1_menu(Game1MenuOption selected, Game1Difficulty difficulty) {
    LCD_Fill_Buffer(0);

    LCD_printString("SLAY THE", 75, 10, 1, 2);
    LCD_printString("ROUND TOWER", 55, 32, 1, 2);

    LCD_printString((selected == GAME1_MENU_START) ? ">" : " ", 35, 80, 1, 2);
    LCD_printString("Start Game", 60, 80, 1, 2);

    LCD_printString((selected == GAME1_MENU_DIFFICULTY) ? ">" : " ", 35, 120, 1, 2);
    LCD_printString("Difficulty", 60, 120, 1, 2);
    LCD_printString((char*)difficulty_to_string(difficulty), 190, 120, 1, 2);

    LCD_printString((selected == GAME1_MENU_VIEW_DECK) ? ">" : " ", 35, 160, 1, 2);
    LCD_printString("View Deck", 60, 160, 1, 2);

    LCD_printString((selected == GAME1_MENU_QUIT) ? ">" : " ", 35, 190, 1, 2);
    LCD_printString("Quit", 60, 190, 1, 2);

    LCD_printString("Joystick Up/Down: Move", 10, 215, 1, 1);
    LCD_printString("FWD: Select", 86, 230, 1, 1);

    LCD_Refresh(&cfg0);
}

static void render_enemy_intent(const EnemyIntent* intent) {
    LCD_printString("Next:", 140, 35, 1, 1);

    if (intent->type == ENEMY_INTENT_DAMAGE) {
        char dmg_text[20];
        sprintf(dmg_text, "%d DMG", intent->damage_value);
        LCD_printString(dmg_text, 140, 48, 2, 1);
    } else if (intent->type == ENEMY_INTENT_DEFEND) {
        LCD_Draw_Rect(158, 45, 20, 14, 3, 1);
        LCD_printString("Defend", 182, 48, 3, 1);
    } else if (intent->type == ENEMY_INTENT_ENHANCE) {
        LCD_Draw_Circle(170, 52, 7, 6, 1);
        LCD_printString("Enhance", 182, 48, 6, 1);
    } else {
        LCD_Draw_Circle(170, 52, 7, 3, 1);
        LCD_printString("Debuff", 182, 48, 3, 1);
    }
}

static void render_deck_view_screen(void) {
    char line_attack[24];
    char line_heavy[24];
    char line_defense[24];
    char line_boost[24];
    char total_line[24];

    sprintf(line_attack, "Attack  x%u", deck_attack_count);
    sprintf(line_heavy, "Heavy   x%u", deck_heavy_count);
    sprintf(line_defense, "Defense x%u", deck_defense_count);
    sprintf(line_boost, "Boost   x%u", deck_energy_boost_count);
    sprintf(total_line, "Total: %u", current_deck_total());

    LCD_Fill_Buffer(0);

    LCD_printString("DECK VIEW", 72, 14, 1, 2);
    LCD_printString("Current Pool", 68, 40, 1, 1);

    LCD_printString(line_attack, 58, 68, 1, 2);
    LCD_printString(line_heavy, 58, 94, 1, 2);
    LCD_printString(line_defense, 58, 120, 1, 2);
    LCD_printString(line_boost, 58, 146, 1, 2);
    LCD_printString(total_line, 86, 174, 1, 1);

    LCD_printString("FWD: Back", 82, 200, 1, 1);
    LCD_printString("View cards gained this run", 24, 218, 1, 1);

    LCD_Refresh(&cfg0);
}

static void render_battle_screen(const BattleState* state, Game1Difficulty difficulty) {
    LCD_Fill_Buffer(0);

    LCD_printString("SLAY ROUND TOWER", 30, 5, 1, 1);
    LCD_printString((char*)difficulty_to_string(difficulty), 170, 5, 6, 1);

    char enemy_hp_text[24];
    int enemy_hp_max = (difficulty == GAME1_DIFF_HARD) ? ENEMY_HP_HARD : ENEMY_HP_EASY;
    sprintf(enemy_hp_text, "Enemy HP:%d/%d", state->enemy_hp, enemy_hp_max);
    LCD_printString(enemy_hp_text, 8, 20, 2, 1);

    render_enemy_intent(&state->next_intent);

    if (state->enemy_defending) {
        LCD_printString("Enemy Guard", 8, 34, 3, 1);
    }
    if (state->enemy_enhance_turns > 0) {
        char rage_text[20];
        sprintf(rage_text, "Enemy Rage:%d", state->enemy_enhance_turns);
        LCD_printString(rage_text, 8, 46, 6, 1);
    }

    render_action_animation(state);

    LCD_Draw_Sprite_Scaled(88, 45, 16, 16, enemy_sprite_16x16, 4);

    LCD_Draw_Line(0, 120, 239, 120, 1);

    for (int i = 0; i < HAND_SIZE; i++) {
        uint16_t y = 132 + (i * 28);
        BattleAction slot_action = state->hand_actions[i];
        uint8_t selected = ((int)state->selected_action == i);
        uint8_t can_use = (state->player_energy >= action_energy_cost(slot_action));

        if (selected) {
            uint8_t box_color = can_use ? 9 : 2;
            LCD_Draw_Rect(12, y, 216, 24, box_color, 1);
            LCD_printString(can_use ? ">" : "!", 18, y + 8, 1, 1);
            LCD_printString((char*)action_to_string(slot_action), 32, y + 8, 1, 1);
        } else {
            uint8_t text_color = can_use ? 13 : 12;
            LCD_Draw_Rect(12, y, 216, 24, text_color, 0);
            LCD_printString((char*)action_to_string(slot_action), 32, y + 8, text_color, 1);
        }
    }

    char player_hp_text[24];
    sprintf(player_hp_text, "Player HP:%d/%d", state->player_hp, PLAYER_HP_MAX);
    LCD_printString(player_hp_text, 8, 206, 4, 1);

    LCD_printString("EN:", 8, 220, 1, 1);
    for (int i = 0; i < PLAYER_ENERGY_MAX; i++) {
        uint16_t block_x = 38 + (uint16_t)(i * 14);
        uint8_t filled = (state->player_energy > i);
        LCD_Draw_Rect(block_x, 219, 10, 10, filled ? 6 : 13, filled ? 1 : 0);
    }

    LCD_printString(state->result_text, 8, 232, 1, 1);
    LCD_printString("BACK: End Turn", 100, 220, 1, 1);

    LCD_Refresh(&cfg0);
}

static void game1_show_deck_view(void) {
    game2_sync_button_states();
    while (1) {
        uint32_t frame_start = HAL_GetTick();

        Input_Read();
        if (game2_forward_pressed_edge()) {
            return;
        }

        render_deck_view_screen();

        uint32_t frame_time = HAL_GetTick() - frame_start;
        if (frame_time < GAME1_MENU_FRAME_TIME_MS) {
            HAL_Delay(GAME1_MENU_FRAME_TIME_MS - frame_time);
        }
    }
}

static uint8_t run_battle_turn(BattleState* state, Game1Difficulty difficulty, uint8_t force_end_turn) {
    int player_damage_done = 0;
    int player_damage_taken = 0;
    BattleAction chosen_action = ACTION_ATTACK;
    uint8_t required_energy = 0;
    EnemyIntent executed_enemy_intent = state->next_intent;
    uint8_t enemy_acted = 0;

    if (!force_end_turn) {
        chosen_action = state->hand_actions[state->selected_action % HAND_SIZE];
        required_energy = action_energy_cost(chosen_action);
    }

    if (state->player_energy < required_energy) {
        strcpy(state->result_text, "Not enough energy");
        play_battle_sfx(SFX_NOT_ENOUGH_FREQ_HZ, SFX_NOT_ENOUGH_VOL, SFX_NOT_ENOUGH_MS);
        return 0;
    }

    if (state->player_energy == PLAYER_ENERGY_MAX) {
        state->turn_count++;
    }

    if (force_end_turn) {
        state->player_energy = 0;
        strcpy(state->result_text, "Turn ended");
    } else {
        state->player_energy = (uint8_t)(state->player_energy - required_energy);
        start_action_animation(state, chosen_action);

        if (chosen_action == ACTION_ATTACK) {
            play_battle_sfx(SFX_ATTACK_FREQ_HZ, SFX_ATTACK_VOL, SFX_ATTACK_MS);
            player_damage_done = player_attack_roll(difficulty);
            if (state->player_weakened && player_damage_done > PLAYER_WEAKEN_REDUCTION) {
                player_damage_done -= PLAYER_WEAKEN_REDUCTION;
            }
            if (state->enemy_defending) {
                player_damage_done /= 2;
                state->enemy_defending = 0;
            }
            state->player_weakened = 0;
            state->enemy_hp = clamp_non_negative(state->enemy_hp - player_damage_done);
            state->player_defending = 0;
        } else if (chosen_action == ACTION_HEAVY_ATTACK) {
            play_battle_sfx(SFX_HEAVY_FREQ_HZ, SFX_HEAVY_VOL, SFX_HEAVY_MS);
            player_damage_done = player_heavy_attack_roll(difficulty);
            if (state->player_weakened && player_damage_done > PLAYER_WEAKEN_REDUCTION) {
                player_damage_done -= PLAYER_WEAKEN_REDUCTION;
            }
            if (state->enemy_defending) {
                player_damage_done /= 2;
                state->enemy_defending = 0;
            }
            state->player_weakened = 0;
            state->enemy_hp = clamp_non_negative(state->enemy_hp - player_damage_done);
            state->player_defending = 0;
        } else if (chosen_action == ACTION_DEFENSE) {
            play_battle_sfx(SFX_DEFENSE_FREQ_HZ, SFX_DEFENSE_VOL, SFX_DEFENSE_MS);
            state->player_defending = 1;
            state->player_weakened = 0;
        } else {
            if (state->energy_boost_used_this_turn) {
                strcpy(state->result_text, "Boost already used");
                play_battle_sfx(SFX_NOT_ENOUGH_FREQ_HZ, SFX_NOT_ENOUGH_VOL, SFX_NOT_ENOUGH_MS);
                return 0;
            }

            state->next_round_energy_bonus++;
            state->energy_boost_used_this_turn = 1;
            strcpy(state->result_text, "Next round +1 EN");
        }
    }

    if (state->enemy_hp > 0 && (state->player_energy == 0 || force_end_turn)) {
        enemy_acted = 1;
        if (executed_enemy_intent.type == ENEMY_INTENT_DAMAGE) {
            player_damage_taken = executed_enemy_intent.damage_value;

            if (state->enemy_enhance_turns > 0) {
                player_damage_taken = (player_damage_taken * ENEMY_ENHANCE_NUM) / ENEMY_ENHANCE_DEN;
                state->enemy_enhance_turns--;
            }

            if (state->player_defending) {
                player_damage_taken = clamp_non_negative(player_damage_taken - PLAYER_DEFENSE_BLOCK);
            }
            state->player_hp = clamp_non_negative(state->player_hp - player_damage_taken);
            state->player_defending = 0;
            if (player_damage_taken > 0) {
                play_battle_sfx(SFX_HURT_FREQ_HZ, SFX_HURT_VOL, SFX_HURT_MS);
            }
        } else if (executed_enemy_intent.type == ENEMY_INTENT_DEBUFF) {
            state->player_weakened = 1;
            state->player_defending = 0;
        } else if (executed_enemy_intent.type == ENEMY_INTENT_DEFEND) {
            state->enemy_defending = 1;
            state->player_defending = 0;
        } else {
            state->enemy_enhance_turns = ENEMY_ENHANCE_TURNS;
            state->player_defending = 0;
        }

        state->next_intent = generate_enemy_intent(difficulty);
        state->energy_refill_pending = 1;
    }

    if (!enemy_acted) {
        if (state->enemy_hp <= 0) {
            sprintf(state->result_text, "%s dealt %d", action_to_string(chosen_action), player_damage_done);
        } else if (force_end_turn) {
            sprintf(state->result_text, "Turn ended. EN:%d", state->player_energy);
        } else if (chosen_action == ACTION_ENERGY_BOOST) {
            sprintf(state->result_text, "Boost set. EN:%d", state->player_energy);
        } else if (chosen_action == ACTION_DEFENSE) {
            sprintf(state->result_text, "Defend ready. EN:%d", state->player_energy);
        } else {
            sprintf(state->result_text, "%s %d, EN:%d", action_to_string(chosen_action), player_damage_done, state->player_energy);
        }
    } else {
        if (chosen_action == ACTION_DEFENSE) {
            if (player_damage_taken > 0) {
                sprintf(state->result_text, "Defend. Took %d", player_damage_taken);
            } else if (executed_enemy_intent.type == ENEMY_INTENT_DEFEND) {
                strcpy(state->result_text, "Both sides defended");
            } else if (executed_enemy_intent.type == ENEMY_INTENT_ENHANCE) {
                strcpy(state->result_text, "Defend. Enemy enhanced");
            } else if (executed_enemy_intent.type == ENEMY_INTENT_DEBUFF) {
                strcpy(state->result_text, "Defend. Enemy used debuff");
            } else {
                strcpy(state->result_text, "Defend stance active");
            }
        } else {
            if (state->enemy_hp <= 0) {
                sprintf(state->result_text, "%s dealt %d", action_to_string(chosen_action), player_damage_done);
            } else if (player_damage_taken > 0) {
                sprintf(state->result_text, "%s %d, took %d", action_to_string(chosen_action), player_damage_done, player_damage_taken);
            } else if (executed_enemy_intent.type == ENEMY_INTENT_DAMAGE) {
                sprintf(state->result_text, "%s %d, blocked all", action_to_string(chosen_action), player_damage_done);
            } else if (executed_enemy_intent.type == ENEMY_INTENT_DEFEND) {
                sprintf(state->result_text, "%s %d, enemy defend", action_to_string(chosen_action), player_damage_done);
            } else if (executed_enemy_intent.type == ENEMY_INTENT_ENHANCE) {
                sprintf(state->result_text, "%s %d, enemy enhanced", action_to_string(chosen_action), player_damage_done);
            } else {
                sprintf(state->result_text, "%s %d, enemy debuff", action_to_string(chosen_action), player_damage_done);
            }
        }
    }

    if (player_damage_done > 0 || player_damage_taken > 0) {
        return 1;
    }
    return 0;
}

static void render_difficulty_menu(Game1DifficultyMenuOption selected, Game1Difficulty difficulty) {
    LCD_Fill_Buffer(0);

    LCD_printString("DIFFICULTY", 50, 20, 1, 3);

    LCD_printString((selected == GAME1_DIFF_MENU_EASY) ? ">" : " ", 35, 90, 1, 2);
    LCD_printString("Easy", 60, 90, 1, 2);

    LCD_printString((selected == GAME1_DIFF_MENU_HARD) ? ">" : " ", 35, 130, 1, 2);
    LCD_printString("Hard", 60, 130, 1, 2);

    LCD_printString((selected == GAME1_DIFF_MENU_QUIT) ? ">" : " ", 35, 170, 1, 2);
    LCD_printString("Quit", 60, 170, 1, 2);

    LCD_printString("Current:", 150, 100, 1, 2);
    LCD_printString((char*)difficulty_to_string(difficulty), 150, 125, 1, 2);

    LCD_printString("Joystick Up/Down: Move", 10, 215, 1, 1);
    LCD_printString("FWD: Select", 86, 230, 1, 1);

    LCD_Refresh(&cfg0);
}

// Returns 1 if user selected Quit, 0 otherwise.
static uint8_t game1_run_difficulty_menu(Game1Difficulty* difficulty) {
    Game1DifficultyMenuOption selected = GAME1_DIFF_MENU_EASY;
    Direction last_direction = CENTRE;

    game2_sync_button_states();

    while (1) {
        uint32_t frame_start = HAL_GetTick();

        Input_Read();
        Joystick_Read(&joystick_cfg, &joystick_data);

        Direction current_direction = joystick_data.direction;
        if (current_direction == S && last_direction != S) {
            selected = (Game1DifficultyMenuOption)((selected + 1) % 3);
        } else if (current_direction == N && last_direction != N) {
            selected = (Game1DifficultyMenuOption)((selected + 2) % 3);
        }
        last_direction = current_direction;

        if (game2_forward_pressed_edge()) {
            if (selected == GAME1_DIFF_MENU_EASY) {
                *difficulty = GAME1_DIFF_EASY;
                return 0;
            }
            if (selected == GAME1_DIFF_MENU_HARD) {
                *difficulty = GAME1_DIFF_HARD;
                return 0;
            }
            if (selected == GAME1_DIFF_MENU_QUIT) {
                return 1;
            }
        }

        render_difficulty_menu(selected, *difficulty);

        uint32_t frame_time = HAL_GetTick() - frame_start;
        if (frame_time < GAME1_MENU_FRAME_TIME_MS) {
            HAL_Delay(GAME1_MENU_FRAME_TIME_MS - frame_time);
        }
    }
}

static MenuState game1_play_loop(Game1Difficulty difficulty) {
    BattleState battle_state;
    Direction last_direction = CENTRE;

    if (!rng_seeded) {
        srand(HAL_GetTick());
        rng_seeded = 1;
    }

    battle_state_init(&battle_state, difficulty);

    // Play a brief startup sound
    buzzer_tone(&buzzer_cfg, 1200, 30);
    HAL_Delay(60);
    buzzer_off(&buzzer_cfg);

    game2_sync_button_states();

    while (1) {
        uint32_t frame_start = HAL_GetTick();
        uint16_t frame_time_target = game1_frame_time_by_difficulty(difficulty);

        update_battle_sfx();

        if (battle_state.energy_refill_pending) {
            battle_state.player_energy = (uint8_t)(PLAYER_ENERGY_MAX + battle_state.next_round_energy_bonus);
            battle_state.next_round_energy_bonus = 0;
            battle_state.energy_boost_used_this_turn = 0;
            battle_state.energy_refill_pending = 0;
            draw_hand_for_new_round(&battle_state);
        }

        Input_Read();
        Joystick_Read(&joystick_cfg, &joystick_data);

        Direction current_direction = joystick_data.direction;
        if (current_direction == S && last_direction != S) {
            battle_state.selected_action = (uint8_t)((battle_state.selected_action + 1) % HAND_SIZE);
        } else if (current_direction == N && last_direction != N) {
            battle_state.selected_action = (uint8_t)((battle_state.selected_action + (HAND_SIZE - 1)) % HAND_SIZE);
        }
        last_direction = current_direction;

        if (game2_backward_pressed_edge() && battle_state.player_energy > 0) {
            uint8_t took_damage = run_battle_turn(&battle_state, difficulty, 1);

            if (took_damage) {
                trigger_damage_flash();
            }

            if (battle_state.enemy_hp <= 0) {
                ClearType clear_type = evaluate_clear_type(&battle_state);
                BattleAction gained_card = award_random_card_to_deck();
                char gained_text[32];
                sprintf(gained_text, "Gained: %s", action_name_short(gained_card));
                buzzer_off(&buzzer_cfg);
                sfx_active = 0;
                LCD_Fill_Buffer(0);
                LCD_printString("VICTORY", 80, 100, 3, 3);
                LCD_printString((char*)clear_type_to_string(clear_type), 50, 140, 1, 2);
                LCD_printString(gained_text, 58, 170, 1, 1);
                LCD_Refresh(&cfg0);
                HAL_Delay(1200);
                PWM_SetDuty(&pwm_cfg, 50);
                return MENU_STATE_HOME;
            }

            if (battle_state.player_hp <= 0) {
                buzzer_off(&buzzer_cfg);
                sfx_active = 0;
                LCD_Fill_Buffer(0);
                LCD_printString("DEFEAT", 88, 100, 2, 3);
                LCD_Refresh(&cfg0);
                HAL_Delay(1200);
                PWM_SetDuty(&pwm_cfg, 50);
                return MENU_STATE_HOME;
            }
        } else if (game2_forward_pressed_edge()) {
            uint8_t took_damage = run_battle_turn(&battle_state, difficulty, 0);

            if (took_damage) {
                trigger_damage_flash();
            }

            if (battle_state.enemy_hp <= 0) {
                ClearType clear_type = evaluate_clear_type(&battle_state);
                BattleAction gained_card = award_random_card_to_deck();
                char gained_text[32];
                sprintf(gained_text, "Gained: %s", action_name_short(gained_card));
                buzzer_off(&buzzer_cfg);
                sfx_active = 0;
                LCD_Fill_Buffer(0);
                LCD_printString("VICTORY", 80, 100, 3, 3);
                LCD_printString((char*)clear_type_to_string(clear_type), 50, 140, 1, 2);
                LCD_printString(gained_text, 58, 170, 1, 1);
                LCD_Refresh(&cfg0);
                HAL_Delay(1200);
                PWM_SetDuty(&pwm_cfg, 50);
                return MENU_STATE_HOME;
            }

            if (battle_state.player_hp <= 0) {
                buzzer_off(&buzzer_cfg);
                sfx_active = 0;
                LCD_Fill_Buffer(0);
                LCD_printString("DEFEAT", 88, 100, 2, 3);
                LCD_Refresh(&cfg0);
                HAL_Delay(1200);
                PWM_SetDuty(&pwm_cfg, 50);
                return MENU_STATE_HOME;
            }
        }

        uint8_t brightness = (uint8_t)((battle_state.player_hp * 100) / PLAYER_HP_MAX);
        PWM_SetDuty(&pwm_cfg, brightness);

        render_battle_screen(&battle_state, difficulty);

        uint32_t frame_time = HAL_GetTick() - frame_start;
        if (frame_time < frame_time_target) {
            HAL_Delay(frame_time_target - frame_time);
        }

        step_action_animation(&battle_state);
    }
}

MenuState Game2_Run(void) {
    Game1MenuOption selected_option = GAME1_MENU_START;
    Game1Difficulty difficulty = GAME1_DIFF_EASY;
    Direction last_direction = CENTRE;

    game2_sync_button_states();

    // Pre-game menu loop
    while (1) {
        uint32_t frame_start = HAL_GetTick();

        // Read input
        Input_Read();

        // Read joystick for menu navigation
        Joystick_Read(&joystick_cfg, &joystick_data);
        Direction current_direction = joystick_data.direction;

        if (current_direction == S && last_direction != S) {
            selected_option = (Game1MenuOption)((selected_option + 1) % 4);
        } else if (current_direction == N && last_direction != N) {
            selected_option = (Game1MenuOption)((selected_option + 3) % 4);
        }
        last_direction = current_direction;

        // Forward confirms current menu item
        if (game2_forward_pressed_edge()) {
            if (selected_option == GAME1_MENU_START) {
                return game1_play_loop(difficulty);
            }
            if (selected_option == GAME1_MENU_DIFFICULTY) {
                if (game1_run_difficulty_menu(&difficulty)) {
                    PWM_SetDuty(&pwm_cfg, 50);
                    return MENU_STATE_HOME;
                }
                last_direction = CENTRE;
            }
            if (selected_option == GAME1_MENU_VIEW_DECK) {
                game1_show_deck_view();
                last_direction = CENTRE;
            }
            if (selected_option == GAME1_MENU_QUIT) {
                PWM_SetDuty(&pwm_cfg, 50);
                return MENU_STATE_HOME;
            }
        }

        render_game1_menu(selected_option, difficulty);

        uint32_t frame_time = HAL_GetTick() - frame_start;
        if (frame_time < GAME1_MENU_FRAME_TIME_MS) {
            HAL_Delay(GAME1_MENU_FRAME_TIME_MS - frame_time);
        }
    }
}
