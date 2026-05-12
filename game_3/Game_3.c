#include "Game_3.h"

#include "InputHandler.h"
#include "LCD.h"
#include "PWM.h"
#include "Buzzer.h"
#include "Joystick.h"

#include "stm32l4xx_hal.h"

#include <stdio.h>
#include <string.h>

extern ST7789V2_cfg_t cfg0;
extern PWM_cfg_t pwm_cfg;
extern Buzzer_cfg_t buzzer_cfg;
extern Joystick_cfg_t joystick_cfg;
extern Joystick_t joystick_data;

#define FRAME_MS 16U
#define MSG_TIME 60U
#define TOTAL_STAGES 15U

/* ==================== Type System ==================== */
typedef enum {
    TYPE_NORMAL = 0,
    TYPE_FIRE,
    TYPE_WATER,
    TYPE_GRASS,
    TYPE_ELECTRIC,
    TYPE_POISON,
    TYPE_FLYING,
    TYPE_BUG,
    TYPE_ROCK,
    TYPE_COUNT
} PokeType;

static const uint8_t type_chart[TYPE_COUNT][TYPE_COUNT] = {
    {10, 10, 10, 10, 10, 10, 10, 10, 10},
    {10, 10,  5, 20, 10, 10, 10, 20,  5},
    {10, 20, 10,  5, 10, 10, 10, 10, 20},
    {10,  5, 20, 10, 10,  5, 10,  5, 20},
    {10, 10, 20, 10, 10, 10, 20, 10, 10},
    {10, 10, 10, 20, 10, 10, 10, 10, 10},
    {10, 10, 10, 20,  5, 10, 10, 20, 10},
    {10,  5, 10, 20, 10, 10,  5, 10, 10},
    {10, 20,  5,  5, 10, 10, 20, 10, 10}
};

/* ==================== Item System ==================== */
typedef enum {
    ITEM_NONE = 0,
    ITEM_POTION,
    ITEM_SUPER_POTION,
    ITEM_POKE_BALL,
    ITEM_GREAT_BALL,
    ITEM_COUNT
} ItemType;

static const char* item_names[ITEM_COUNT] = {
    "----", "Potion", "SuperPotion", "PokeBall", "GreatBall"
};

static uint8_t bag[ITEM_COUNT];

/* ==================== Data Structures ==================== */
typedef struct {
    char name[16];
    uint8_t type;
    uint8_t power;
    uint8_t accuracy;
    uint8_t pp;
    uint8_t max_pp;
} Skill;

typedef struct {
    char name[16];
    uint8_t type1;
    uint8_t type2;
    uint8_t level;
    uint16_t hp;
    uint16_t max_hp;
    uint8_t atk;
    uint8_t def;
    uint8_t spd;
    uint16_t exp;
    uint16_t exp_to_next;
    Skill skills[4];
    uint8_t is_alive;
    uint8_t evolved;
    uint8_t species_id;
    uint8_t is_wild;
} Pokemon;

/* ==================== Encounter Types ==================== */
typedef enum {
    ENC_WILD = 0,
    ENC_POKECENTER,
    ENC_RANDOM,
    ENC_ELITE,
    ENC_TRADE,
    ENC_GYMN,
    ENC_COUNT
} EncounterType;

static const char* encounter_names[ENC_COUNT] = {
    "Wild Battle", "PokeCenter", "Random Event", "Elite Trainer", "Trade", "GYM LEADER"
};

typedef enum {
    STATE_TITLE,
    STATE_SELECT_STARTER,
    STATE_MAP,
    STATE_MAP_SELECT,
    STATE_BATTLE_START,
    STATE_BATTLE_MENU,
    STATE_BATTLE_SKILL,
    STATE_BATTLE_BAG,
    STATE_BATTLE_POKEMON,
    STATE_BATTLE_ANIM_PLAYER,
    STATE_BATTLE_ANIM_ENEMY,
    STATE_BATTLE_CATCH,
    STATE_BATTLE_WIN,
    STATE_POKECENTER,
    STATE_RANDOM_EVENT,
    STATE_EVENT_RESULT,
    STATE_ELITE_START,
    STATE_TRADE,
    STATE_STAGE_CLEAR,
    STATE_EVOLVE,
    STATE_GAME_OVER,
    STATE_VICTORY
} GameState;

/* ==================== Global Variables ==================== */
static GameState g_state = STATE_TITLE;
static uint32_t frame_cnt = 0;
static uint8_t stage = 1;
static uint8_t menu_cursor = 0;
static uint8_t skill_cursor = 0;
static uint8_t starter_cursor = 0;
static uint8_t bag_cursor = 0;
static uint8_t party_cursor = 0;

static Pokemon party[6];
static uint8_t party_cnt = 0;
static uint8_t cur_mon = 0;

static Pokemon enemy;
static Pokemon enemy_party[6];
static uint8_t enemy_party_cnt = 0;
static uint8_t cur_enemy_mon = 0;
static uint8_t is_elite_battle = 0;
static uint8_t is_gym_battle = 0;
static uint8_t is_rocket_battle = 0;

static char msg_top[64] = "";
static char msg_bottom[64] = "";
static uint8_t msg_tmr = 0;
static uint8_t shake = 0;
static uint8_t catch_success = 0;
static uint8_t evolve_pending = 0;
static uint8_t pending_learn = 0;
static char pending_skill_name[16] = "";
static uint8_t evolve_who = 0;

static EncounterType map_options[2];
static uint8_t map_select_cursor = 0;
static uint8_t map_options_generated = 0;

static uint8_t event_type = 0;
static uint8_t event_param = 0;

static Pokemon trade_offer;

static uint8_t joy_wait_release = 0;

static uint32_t rng_seed = 12345;
static uint32_t rand_u32(void)
{
    rng_seed = (rng_seed * 1103515245u + 12345u) & 0x7fffffffu;
    return rng_seed;
}

/* ==================== Gym System: Unique Random ==================== */
static uint8_t used_gyms[7] = {0};
static PokeType gym_type_list[7] = {
    TYPE_ROCK, TYPE_WATER, TYPE_FIRE, TYPE_GRASS,
    TYPE_BUG, TYPE_FLYING, TYPE_ELECTRIC
};

static PokeType get_random_unique_gym(void)
{
    uint8_t avail[7];
    uint8_t cnt = 0;

    for (int i = 0; i < 7; i++) {
        if (!used_gyms[i]) {
            avail[cnt++] = (uint8_t)i;
        }
    }

    if (cnt == 0) {
        return TYPE_ROCK;
    }

    uint8_t idx = avail[rand_u32() % cnt];
    used_gyms[idx] = 1;
    return gym_type_list[idx];
}

static uint8_t is_high_exp_stage(void)
{
    return (stage == 2u || stage == 7u || stage == 12u);
}

/* ==================== Sound Effects ==================== */
static void sound(uint16_t f, uint16_t ms, uint8_t v)
{
    buzzer_tone(&buzzer_cfg, f, v);
    HAL_Delay(ms);
    buzzer_off(&buzzer_cfg);
}
static void sound_hit(void)
{
    sound(800, 50, 40);
    HAL_Delay(30);
    sound(600, 80, 40);
}
static void sound_level(void)
{
    sound(1000, 100, 30);
    HAL_Delay(50);
    sound(1200, 100, 30);
    HAL_Delay(50);
    sound(1500, 150, 30);
}
static void sound_catch(void)
{
    sound(2000, 100, 30);
    HAL_Delay(50);
    sound(2500, 200, 30);
}
static void sound_evolve(void)
{
    sound(800, 100, 30);
    HAL_Delay(50);
    sound(1200, 100, 30);
    HAL_Delay(50);
    sound(1600, 100, 30);
    HAL_Delay(50);
    sound(2000, 200, 40);
}

/* ==================== Skill Database ==================== */
static const Skill skill_db[20] = {
    {"ThunderShock", TYPE_ELECTRIC, 40, 100, 30, 30},
    {"QuickAttack", TYPE_NORMAL, 40, 100, 30, 30},
    {"Thunderbolt", TYPE_ELECTRIC, 90, 100, 15, 15},
    {"IronTail", TYPE_NORMAL, 100, 75, 15, 15},
    {"Scratch", TYPE_NORMAL, 40, 100, 35, 35},
    {"Ember", TYPE_FIRE, 40, 100, 25, 25},
    {"FireFang", TYPE_FIRE, 65, 95, 15, 15},
    {"Flamethrower", TYPE_FIRE, 90, 100, 15, 15},
    {"Tackle", TYPE_NORMAL, 40, 100, 35, 35},
    {"WaterGun", TYPE_WATER, 40, 100, 25, 25},
    {"Bite", TYPE_NORMAL, 60, 100, 25, 25},
    {"HydroPump", TYPE_WATER, 90, 80, 5, 5},
    {"VineWhip", TYPE_GRASS, 45, 100, 25, 25},
    {"PoisonPowder", TYPE_POISON, 30, 75, 15, 15},
    {"RazorLeaf", TYPE_GRASS, 55, 95, 25, 25},
    {"Tackle", TYPE_NORMAL, 40, 100, 35, 35},
    {"Gust", TYPE_FLYING, 40, 100, 35, 35},
    {"StringShot", TYPE_BUG, 20, 95, 40, 40},
    {"PoisonSting", TYPE_POISON, 30, 100, 35, 35},
    {"Absorb", TYPE_GRASS, 35, 100, 25, 25}
};

/* ==================== Player Learnset ==================== */
typedef struct {
    uint8_t level;
    uint8_t skill_id;
} LearnMove;

static const LearnMove learnset[4][4] = {
    {{1, 0}, {1, 1}, {8, 2}, {15, 3}},
    {{1, 4}, {1, 5}, {9, 6}, {16, 7}},
    {{1, 8}, {1, 9}, {10, 10}, {17, 11}},
    {{1, 12}, {1, 13}, {8, 14}, {14, 15}}
};

/* ==================== Evolution Chain ==================== */
typedef struct {
    const char* names[3];
    uint8_t evo_level[2];
    uint16_t hp_bonus[2];
    uint8_t atk_bonus[2];
    uint8_t def_bonus[2];
    uint8_t spd_bonus[2];
} EvoChain;

static const EvoChain evo_chains[4] = {
    {{"Pikachu", "Raichu", "Raichu"}, {12, 99}, {15, 0}, {5, 0}, {5, 0}, {5, 0}},
    {{"Charmander", "Charmeleon", "Charizard"}, {12, 24}, {15, 20}, {4, 5}, {4, 5}, {3, 4}},
    {{"Squirtle", "Wartortle", "Blastoise"}, {12, 24}, {18, 22}, {3, 4}, {6, 6}, {3, 3}},
    {{"Bulbasaur", "Ivysaur", "Venusaur"}, {12, 24}, {16, 20}, {4, 5}, {5, 6}, {4, 4}}
};

/* ==================== Wild Pokemon Data ==================== */
typedef struct {
    const char* name;
    const char* evo_name;
    uint8_t evo_level;
    uint8_t type1;
    uint8_t type2;
    uint16_t base_hp;
    uint8_t base_atk;
    uint8_t base_def;
    uint8_t base_spd;
    uint8_t hp_growth;
    uint8_t atk_growth;
    uint8_t def_growth;
    uint8_t spd_growth;
    uint8_t skill1_id;
    uint8_t skill2_id;
    uint8_t skill3_id;
    uint8_t skill4_id;
    uint8_t skill1_lv;
    uint8_t skill2_lv;
    uint8_t skill3_lv;
    uint8_t skill4_lv;
} WildMonData;

static const WildMonData wild_data[8] = {
    {"Rattata", "Raticate", 12, TYPE_NORMAL, TYPE_COUNT,
     25, 10, 8, 12, 8, 2, 2, 3,
     15, 15, 15, 15, 1, 1, 8, 12},
    {"Pidgey", "Pidgeotto", 12, TYPE_NORMAL, TYPE_FLYING,
     28, 9, 8, 11, 9, 2, 2, 3,
     15, 16, 15, 16, 1, 1, 9, 12},
    {"Caterpie", "Butterfree", 10, TYPE_BUG, TYPE_COUNT,
     30, 7, 9, 8, 10, 1, 2, 2,
     17, 18, 17, 18, 1, 7, 10, 10},
    {"Weedle", "Beedrill", 10, TYPE_BUG, TYPE_POISON,
     28, 9, 7, 10, 9, 2, 1, 3,
     17, 18, 17, 18, 1, 7, 10, 10},
    {"Lotad", "Lombre", 12, TYPE_WATER, TYPE_GRASS,
     30, 8, 10, 7, 10, 2, 2, 2,
     15, 19, 15, 19, 1, 1, 10, 12},
    {"Spearow", "Fearow", 14, TYPE_NORMAL, TYPE_FLYING,
     26, 11, 7, 13, 8, 3, 2, 3,
     15, 16, 15, 16, 1, 1, 10, 14},
    {"Oddish", "Gloom", 14, TYPE_GRASS, TYPE_POISON,
     30, 9, 10, 7, 10, 2, 2, 2,
     19, 14, 19, 14, 1, 1, 10, 14},
    {"Paras", "Parasect", 16, TYPE_BUG, TYPE_GRASS,
     28, 10, 9, 6, 9, 2, 2, 1,
     17, 19, 17, 19, 1, 1, 12, 16}
};

/* ==================== Pokemon Init ==================== */
static void init_pokemon(Pokemon* mon, uint8_t id, uint8_t level)
{
    memset(mon, 0, sizeof(Pokemon));
    mon->level = level;
    mon->type2 = TYPE_COUNT;
    mon->is_alive = 1;
    mon->exp_to_next = (uint16_t)(level * 5u);
    mon->evolved = 0;
    mon->species_id = id;
    mon->is_wild = 0;

    switch (id) {
        case 0:
            strcpy(mon->name, "Pikachu");
            mon->type1 = TYPE_ELECTRIC;
            mon->max_hp = (uint16_t)(40u + level * 10u);
            mon->atk = (uint8_t)(10u + level);
            mon->def = (uint8_t)(12u + level * 2u);
            mon->spd = (uint8_t)(15u + level * 2u);
            break;
        case 1:
            strcpy(mon->name, "Charmander");
            mon->type1 = TYPE_FIRE;
            mon->max_hp = (uint16_t)(45u + level * 10u);
            mon->atk = (uint8_t)(12u + level);
            mon->def = (uint8_t)(12u + level * 2u);
            mon->spd = (uint8_t)(11u + level);
            break;
        case 2:
            strcpy(mon->name, "Squirtle");
            mon->type1 = TYPE_WATER;
            mon->max_hp = (uint16_t)(50u + level * 11u);
            mon->atk = (uint8_t)(8u + level);
            mon->def = (uint8_t)(16u + level * 2u);
            mon->spd = (uint8_t)(8u + level);
            break;
        case 3:
            strcpy(mon->name, "Bulbasaur");
            mon->type1 = TYPE_GRASS;
            mon->type2 = TYPE_POISON;
            mon->max_hp = (uint16_t)(48u + level * 11u);
            mon->atk = (uint8_t)(9u + level);
            mon->def = (uint8_t)(14u + level * 2u);
            mon->spd = (uint8_t)(9u + level);
            break;
        default:
            strcpy(mon->name, "Mon");
            mon->type1 = TYPE_NORMAL;
            mon->max_hp = (uint16_t)(40u + level * 10u);
            mon->atk = (uint8_t)(10u + level);
            mon->def = (uint8_t)(10u + level);
            mon->spd = (uint8_t)(10u + level);
            break;
    }

    mon->hp = mon->max_hp;

    uint8_t slot = 0;
    for (int i = 0; i < 4; i++) {
        if (level >= learnset[id][i].level && slot < 4u) {
            mon->skills[slot++] = skill_db[learnset[id][i].skill_id];
        }
    }
    for (int i = slot; i < 4; i++) {
        strcpy(mon->skills[i].name, "----");
        mon->skills[i].pp = 0;
        mon->skills[i].max_pp = 0;
        mon->skills[i].power = 0;
    }

    for (int e = 0; e < 2; e++) {
        if (level >= evo_chains[id].evo_level[e] && evo_chains[id].evo_level[e] < 99u) {
            mon->evolved = (uint8_t)(e + 1);
            strcpy(mon->name, evo_chains[id].names[e + 1]);
            mon->max_hp = (uint16_t)(mon->max_hp + evo_chains[id].hp_bonus[e]);
            mon->hp = (uint16_t)(mon->hp + evo_chains[id].hp_bonus[e]);
            mon->atk = (uint8_t)(mon->atk + evo_chains[id].atk_bonus[e]);
            mon->def = (uint8_t)(mon->def + evo_chains[id].def_bonus[e]);
            mon->spd = (uint8_t)(mon->spd + evo_chains[id].spd_bonus[e]);
        }
    }
}

static void init_wild_pokemon(Pokemon* mon, uint8_t wild_id, uint8_t level)
{
    memset(mon, 0, sizeof(Pokemon));
    const WildMonData* wd = &wild_data[wild_id];

    mon->level = level;
    mon->type1 = wd->type1;
    mon->type2 = wd->type2;
    mon->is_alive = 1;
    mon->evolved = 0;
    mon->species_id = wild_id;
    mon->is_wild = 1;

    strcpy(mon->name, wd->name);
    mon->max_hp = (uint16_t)(wd->base_hp + level * wd->hp_growth);
    mon->atk = (uint8_t)(wd->base_atk + level * wd->atk_growth);
    mon->def = (uint8_t)(wd->base_def + level * wd->def_growth);
    mon->spd = (uint8_t)(wd->base_spd + level * wd->spd_growth);
    mon->hp = mon->max_hp;

    uint8_t slot = 0;
    if (level >= wd->skill1_lv) mon->skills[slot++] = skill_db[wd->skill1_id];
    if (level >= wd->skill2_lv && slot < 4u) mon->skills[slot++] = skill_db[wd->skill2_id];
    if (level >= wd->skill3_lv && slot < 4u) mon->skills[slot++] = skill_db[wd->skill3_id];
    if (level >= wd->skill4_lv && slot < 4u) mon->skills[slot++] = skill_db[wd->skill4_id];

    for (int i = slot; i < 4; i++) {
        strcpy(mon->skills[i].name, "----");
        mon->skills[i].pp = 0;
        mon->skills[i].max_pp = 0;
        mon->skills[i].power = 0;
    }

    if (level >= wd->evo_level) {
        mon->evolved = 1;
        strcpy(mon->name, wd->evo_name);
        mon->max_hp = (uint16_t)(mon->max_hp + 15u);
        mon->hp = (uint16_t)(mon->hp + 15u);
        mon->atk = (uint8_t)(mon->atk + 4u);
        mon->def = (uint8_t)(mon->def + 4u);
        mon->spd = (uint8_t)(mon->spd + 3u);
    }
}

static void init_rocket_pokemon(Pokemon* mon, uint8_t is_arbok, uint8_t level)
{
    memset(mon, 0, sizeof(Pokemon));
    mon->level = level;
    mon->is_alive = 1;
    mon->evolved = 1;
    mon->species_id = 99;
    mon->is_wild = 1;
    is_rocket_battle = 1;

    if (is_arbok) {
        strcpy(mon->name, "Arbok");
        mon->type1 = TYPE_POISON;
        mon->max_hp = (uint16_t)(45u + level * 9u);
        mon->atk = (uint8_t)(12u + level);
        mon->def = (uint8_t)(10u + level);
        mon->spd = (uint8_t)(10u + level);
    } else {
        strcpy(mon->name, "Weezing");
        mon->type1 = TYPE_POISON;
        mon->max_hp = (uint16_t)(50u + level * 10u);
        mon->atk = (uint8_t)(10u + level);
        mon->def = (uint8_t)(14u + level);
        mon->spd = (uint8_t)(8u + level);
    }

    mon->hp = mon->max_hp;
    mon->skills[0] = skill_db[18];
    mon->skills[1] = skill_db[19];
    mon->skills[2] = skill_db[15];
    mon->skills[3] = skill_db[13];
}

static void init_gym_pokemon(Pokemon* mon, PokeType type, uint8_t level)
{
    memset(mon, 0, sizeof(Pokemon));
    mon->level = level;
    mon->is_alive = 1;
    mon->evolved = 1;
    mon->species_id = 100;
    mon->is_wild = 0;
    mon->type2 = TYPE_COUNT;
    is_gym_battle = 1;

    switch (type) {
        case TYPE_ROCK:
            strcpy(mon->name, "Onix");
            mon->type1 = TYPE_ROCK;
            break;
        case TYPE_WATER:
            strcpy(mon->name, "Gyarados");
            mon->type1 = TYPE_WATER;
            break;
        case TYPE_FIRE:
            strcpy(mon->name, "Arcanine");
            mon->type1 = TYPE_FIRE;
            break;
        case TYPE_GRASS:
            strcpy(mon->name, "Venusaur");
            mon->type1 = TYPE_GRASS;
            mon->type2 = TYPE_POISON;
            break;
        case TYPE_BUG:
            strcpy(mon->name, "Butterfree");
            mon->type1 = TYPE_BUG;
            break;
        case TYPE_FLYING:
            strcpy(mon->name, "Pidgeot");
            mon->type1 = TYPE_FLYING;
            break;
        case TYPE_ELECTRIC:
            strcpy(mon->name, "Raichu");
            mon->type1 = TYPE_ELECTRIC;
            break;
        default:
            strcpy(mon->name, "GymMon");
            mon->type1 = TYPE_NORMAL;
            break;
    }

    mon->max_hp = (uint16_t)(60u + level * 12u);
    mon->atk = (uint8_t)(15u + level * 2u);
    mon->def = (uint8_t)(14u + level * 2u);
    mon->spd = (uint8_t)(10u + level);
    mon->hp = mon->max_hp;

    mon->skills[0] = skill_db[0];
    mon->skills[1] = skill_db[5];
    mon->skills[2] = skill_db[9];
    mon->skills[3] = skill_db[12];
}

static void check_evolve(Pokemon* mon, uint8_t silent)
{
    if (mon->is_wild) {
        const WildMonData* wd = &wild_data[mon->species_id];
        if (mon->level >= wd->evo_level && !mon->evolved) {
            mon->evolved = 1;
            strcpy(mon->name, wd->evo_name);
            mon->max_hp = (uint16_t)(mon->max_hp + 15u);
            mon->hp = (uint16_t)(mon->hp + 15u);
            mon->atk = (uint8_t)(mon->atk + 4u);
            mon->def = (uint8_t)(mon->def + 4u);
            mon->spd = (uint8_t)(mon->spd + 3u);
            if (!silent) {
                evolve_pending = 1;
                evolve_who = (uint8_t)(mon - party);
            }
        }
        return;
    }

    uint8_t id = mon->species_id;
    for (int e = 0; e < 2; e++) {
        if (mon->level >= evo_chains[id].evo_level[e] && evo_chains[id].evo_level[e] < 99u &&
            mon->evolved <= (uint8_t)e) {
            mon->evolved = (uint8_t)(e + 1);
            strcpy(mon->name, evo_chains[id].names[e + 1]);
            mon->max_hp = (uint16_t)(mon->max_hp + evo_chains[id].hp_bonus[e]);
            mon->hp = (uint16_t)(mon->hp + evo_chains[id].hp_bonus[e]);
            mon->atk = (uint8_t)(mon->atk + evo_chains[id].atk_bonus[e]);
            mon->def = (uint8_t)(mon->def + evo_chains[id].def_bonus[e]);
            mon->spd = (uint8_t)(mon->spd + evo_chains[id].spd_bonus[e]);
            if (!silent) {
                evolve_pending = 1;
                evolve_who = (uint8_t)(mon - party);
            }
        }
    }
}

static void check_learn_move(Pokemon* mon)
{
    if (mon->is_wild) return;

    uint8_t id = mon->species_id;
    for (int i = 0; i < 4; i++) {
        if (mon->level == learnset[id][i].level) {
            uint8_t known = 0;
            for (int j = 0; j < 4; j++) {
                if (strcmp(mon->skills[j].name, skill_db[learnset[id][i].skill_id].name) == 0) {
                    known = 1;
                    break;
                }
            }
            if (!known) {
                uint8_t slot = 0;
                for (int j = 0; j < 4; j++) {
                    if (mon->skills[j].max_pp == 0u) {
                        slot = (uint8_t)j;
                        break;
                    }
                }
                mon->skills[slot] = skill_db[learnset[id][i].skill_id];
                pending_learn = 1;
                strcpy(pending_skill_name, skill_db[learnset[id][i].skill_id].name);
                return;
            }
        }
    }
}

static uint8_t calc_enemy_level(uint8_t stg)
{
    if (stg == 2u) return 3u;

    if (stg <= 3u) return (uint8_t)(2u + stg);
    if (stg <= 5u) return (uint8_t)(5u + (stg - 3u));
    if (stg <= 8u) return (uint8_t)(7u + (stg - 5u) * 2u);
    if (stg <= 12u) return (uint8_t)(13u + (stg - 8u));
    return (uint8_t)(17u + (stg - 12u) * 2u);
}

static void spawn_enemy(void)
{
    uint8_t wild_id = (uint8_t)(rand_u32() % 8u);
    uint8_t lv = calc_enemy_level(stage);
    if (lv < 1u) lv = 1u;
    init_wild_pokemon(&enemy, wild_id, lv);
}

static void spawn_gym_leader(void)
{
    PokeType type = get_random_unique_gym();
    uint8_t lv = (uint8_t)(calc_enemy_level(stage) + 3u);
    init_gym_pokemon(&enemy, type, lv);
}

static void spawn_elite_party(void)
{
    uint8_t lv = calc_enemy_level(stage);
    enemy_party_cnt = party_cnt;
    if (enemy_party_cnt < 1u) enemy_party_cnt = 1u;
    for (int i = 0; i < enemy_party_cnt; i++) {
        uint8_t wid = (uint8_t)(rand_u32() % 8u);
        init_wild_pokemon(&enemy_party[i], wid, lv);
    }
    cur_enemy_mon = 0;
    enemy = enemy_party[0];
    is_elite_battle = 1;
}

/* ==================== Battle Calculation ==================== */
static int calc_dmg(Pokemon* atk, Pokemon* def, Skill* sk)
{
    if (sk->pp == 0u) return -2;
    if ((rand_u32() % 100u) >= sk->accuracy) return -1;
    sk->pp--;

    int dmg = (sk->power * atk->atk) / (def->def + 2);
    dmg = dmg * (100 + atk->level * 5) / 100;

    int eff = type_chart[sk->type][def->type1];
    if (def->type2 < TYPE_COUNT) {
        eff = (eff * type_chart[sk->type][def->type2]) / 10;
    }
    dmg = (dmg * eff) / 10;

    int rf = 85 + (int)(rand_u32() % 16u);
    dmg = (dmg * rf) / 100;
    if (dmg < 1) dmg = 1;
    return dmg;
}

static void gain_exp(Pokemon* mon, uint16_t xp, uint8_t silent)
{
    mon->exp = (uint16_t)(mon->exp + xp);

    while (mon->exp >= mon->exp_to_next && mon->level < 99u) {
        mon->exp = (uint16_t)(mon->exp - mon->exp_to_next);
        mon->level++;
        mon->exp_to_next = (uint16_t)(mon->level * 5u);

        const uint16_t hp_inc = 6u;
        mon->max_hp = (uint16_t)(mon->max_hp + hp_inc);
        mon->hp = (uint16_t)(mon->hp + hp_inc);
        if (mon->hp > mon->max_hp) mon->hp = mon->max_hp;

        mon->atk = (uint8_t)(mon->atk + 2u);
        mon->def = (uint8_t)(mon->def + 2u);
        mon->spd = (uint8_t)(mon->spd + 2u);
        if (!silent) sound_level();

        check_evolve(mon, silent);
        if (!silent) check_learn_move(mon);
    }
}

static uint8_t calc_catch_rate(Pokemon* t, uint8_t ball_type)
{
    const int level = t->level;
    const int hp_pct = (t->hp * 100) / t->max_hp;

    int base_rate = 55 - level * 2;
    if (base_rate < 5) base_rate = 5;

    const int hp_bonus = (100 - hp_pct) / 2;
    const int ball_bonus = (ball_type == ITEM_GREAT_BALL) ? 15 : 0;

    int rate = base_rate + hp_bonus + ball_bonus;
    if (rate > 95) rate = 95;
    if (rate < 5) rate = 5;
    return (uint8_t)((rand_u32() % 100u) < (uint32_t)rate);
}

/* ==================== Joystick Input ==================== */
static Direction get_joy_dir(void)
{
    static Direction last_reported = CENTRE;

    /* Match Game1/Menu behavior: allow the board's digital direction keys to drive
       vertical navigation. In Game1, the effective DOWN inputs include PA6 or PC8. */
    const uint8_t up_pressed = (uint8_t)((HAL_GPIO_ReadPin(GPIOA, GPIO_PIN_7) == GPIO_PIN_RESET) ||
                                        (HAL_GPIO_ReadPin(GPIOC, GPIO_PIN_9) == GPIO_PIN_RESET));
    const uint8_t down_pressed = (uint8_t)((HAL_GPIO_ReadPin(GPIOA, GPIO_PIN_6) == GPIO_PIN_RESET) ||
                                          (HAL_GPIO_ReadPin(GPIOC, GPIO_PIN_8) == GPIO_PIN_RESET));

    Direction d = CENTRE;
    if (up_pressed && !down_pressed) {
        d = N;
    } else if (down_pressed && !up_pressed) {
        d = S;
    } else {
        Joystick_Read(&joystick_cfg, &joystick_data);
        UserInput ui = Joystick_GetInput(&joystick_data);
        d = ui.direction;
    }

    if (d == NE || d == NW) d = N;
    else if (d == SE || d == SW) d = S;

    // ====================== 修复摇杆方向（只加了这一段）======================
    switch(d) {
        case N: d = E; break;  // 右推→上 → 修正为 右
        case S: d = W; break;  // 左推→下 → 修正为 左
        case E: d = S; break;
        case W: d = N; break;
        default: break;
    }
    // ========================================================================

    if (d == CENTRE) {
        joy_wait_release = 0;
        last_reported = CENTRE;
        return CENTRE;
    }

    if (d != last_reported) {
        joy_wait_release = 0;
    }

    if (!joy_wait_release) {
        joy_wait_release = 1;
        last_reported = d;
        return d;
    }

    return CENTRE;
}

/* ==================== Render Helpers ==================== */
static void set_msg(const char* t, const char* b)
{
    strncpy(msg_top, t, sizeof(msg_top) - 1u);
    msg_top[sizeof(msg_top) - 1u] = '\0';
    strncpy(msg_bottom, b, sizeof(msg_bottom) - 1u);
    msg_bottom[sizeof(msg_bottom) - 1u] = '\0';
    msg_tmr = MSG_TIME;
}

static void draw_hp(uint16_t x, uint16_t y, uint16_t cur, uint16_t max)
{
    char buf[32];
    sprintf(buf, "%d/%d", cur, max);
    LCD_printString(buf, x, (uint16_t)(y + 10u), 1, 1);
    uint8_t blk = (uint8_t)((cur * 10u) / max);
    char bar[16] = "[";
    for (uint8_t i = 0; i < 10u; i++) strcat(bar, (i < blk) ? "=" : " ");
    strcat(bar, "]");
    LCD_printString(bar, x, y, 1, 1);
}

static void draw_hint(void)
{
    LCD_printString("Keys/Stick:Move BT3:OK BT2:Back", 5, 285, 1, 1);
}

static void draw_battle(void)
{
    LCD_Fill_Buffer(0);
    char buf[48];

    sprintf(buf, "%s Lv%d", enemy.name, enemy.level);
    LCD_printString(buf, 10, 5, 1, 2);
    draw_hp(10, 22, enemy.hp, enemy.max_hp);

    LCD_printString("VS", 110, 65, 1, 3);

    if (strlen(msg_top)) LCD_printString(msg_top, 10, 95, 1, 1);
    if (strlen(msg_bottom)) LCD_printString(msg_bottom, 10, 110, 1, 1);

    Pokemon* p = &party[cur_mon];
    sprintf(buf, "%s Lv%d", p->name, p->level);
    LCD_printString(buf, 10, 140, 1, 2);
    draw_hp(10, 157, p->hp, p->max_hp);

    if (g_state == STATE_BATTLE_MENU) {
        LCD_printString("FIGHT", 20, 185, 1, 2);
        LCD_printString("BAG", 130, 185, 1, 2);
        LCD_printString("POKE", 20, 210, 1, 2);
        LCD_printString("RUN", 130, 210, 1, 2);

        uint8_t can_run = (uint8_t)(enemy.is_wild && !is_gym_battle && !is_rocket_battle && !is_elite_battle);
        if (!can_run) {
            LCD_printString("X", 130, 210, 1, 2);
        }

        uint16_t cx;
        uint16_t cy;
        switch (menu_cursor) {
            case 0:
                cx = 5;
                cy = 185;
                break;
            case 1:
                cx = 115;
                cy = 185;
                break;
            case 2:
                cx = 5;
                cy = 210;
                break;
            default:
                cx = 115;
                cy = 210;
                break;
        }
        LCD_printString(">", cx, cy, 1, 2);
    } else if (g_state == STATE_BATTLE_SKILL) {
        Pokemon* pl = &party[cur_mon];
        for (int i = 0; i < 4; i++) {
            char line[32];
            if (pl->skills[i].max_pp > 0u) {
                sprintf(line, "%s %d/%d", pl->skills[i].name, pl->skills[i].pp, pl->skills[i].max_pp);
            } else {
                sprintf(line, "----");
            }
            uint16_t yy = (uint16_t)(200 + (uint16_t)((i / 2) * 22));
            uint16_t xx = (uint16_t)(20 + (uint16_t)((i % 2) * 110));
            LCD_printString(line, xx, yy, 1, 1);
        }
        LCD_printString("BACK", 20, 244, 1, 1);

        uint16_t cy;
        uint16_t cx;
        if (skill_cursor < 4u) {
            cy = (uint16_t)(200 + (uint16_t)((skill_cursor / 2u) * 22u));
            cx = (uint16_t)(10 + (uint16_t)((skill_cursor % 2u) * 110u));
        } else {
            cy = 244;
            cx = 10;
        }
        LCD_printString(">", cx, cy, 1, 1);
    } else if (g_state == STATE_BATTLE_BAG) {
        uint8_t allow_catch = (uint8_t)(enemy.is_wild && !is_gym_battle && !is_rocket_battle && !is_elite_battle);
        char line[32];
        sprintf(line, "%s x%d", item_names[ITEM_POTION], bag[ITEM_POTION]);
        LCD_printString(line, 20, 190, 1, 1);
        sprintf(line, "%s x%d", item_names[ITEM_SUPER_POTION], bag[ITEM_SUPER_POTION]);
        LCD_printString(line, 140, 190, 1, 1);
        sprintf(line, "%s x%d", item_names[ITEM_POKE_BALL], bag[ITEM_POKE_BALL]);
        LCD_printString(line, 20, 212, 1, 1);
        sprintf(line, "%s x%d", item_names[ITEM_GREAT_BALL], bag[ITEM_GREAT_BALL]);
        LCD_printString(line, 140, 212, 1, 1);

        if (!allow_catch) {
            LCD_printString("X", 20, 212, 1, 1);
            LCD_printString("X", 140, 212, 1, 1);
        }

        LCD_printString("BACK", 20, 234, 1, 1);

        uint16_t cx;
        uint16_t cy;
        if (bag_cursor == 0u) {
            cx = 10;
            cy = 190;
        } else if (bag_cursor == 1u) {
            cx = 130;
            cy = 190;
        } else if (bag_cursor == 2u) {
            cx = 10;
            cy = 212;
        } else if (bag_cursor == 3u) {
            cx = 130;
            cy = 212;
        } else {
            cx = 10;
            cy = 234;
        }
        LCD_printString(">", cx, cy, 1, 1);
    } else if (g_state == STATE_BATTLE_POKEMON) {
        for (int i = 0; i < 6; i++) {
            char line[20];
            if (i < party_cnt) {
                char short_name[8];
                strncpy(short_name, party[i].name, 7);
                short_name[7] = '\0';
                sprintf(line, "%d.%s Lv%d", i + 1, short_name, party[i].level);
                if (i == cur_mon) strcat(line, "*");
                if (party[i].hp == 0u) strcat(line, "X");
            } else {
                sprintf(line, "%d.----", i + 1);
            }
            uint16_t xx = (uint16_t)((i < 3) ? 10 : 130);
            uint16_t yy = (uint16_t)(185 + (i % 3) * 22);
            LCD_printString(line, xx, yy, 1, 1);
        }
        uint16_t cx = (uint16_t)((party_cursor < 3u) ? 0 : 120);
        uint16_t cy = (uint16_t)(185 + (party_cursor % 3u) * 22u);
        LCD_printString(">", cx, cy, 1, 1);
    }

    sprintf(buf, "Stg%d/%d", stage, (uint8_t)TOTAL_STAGES);
    LCD_printString(buf, 170, 5, 1, 1);

    draw_hint();
}

static void draw_title(void)
{
    LCD_Fill_Buffer(0);
    LCD_printString("POKEMON", 40, 40, 1, 4);
    LCD_printString("ROGUE", 80, 80, 1, 4);
    LCD_printString("Pokemon Rogue", 50, 150, 1, 2);
    LCD_printString("Press BT3 Start", 50, 220, 1, 2);
    draw_hint();
}

static void draw_starter(void)
{
    LCD_Fill_Buffer(0);
    LCD_printString("Choose Starter", 50, 20, 1, 2);
    const char* names[4] = {"Pikachu(Elec)", "Charmander(Fire)", "Squirtle(Water)", "Bulbasaur(Grs+Ps)"};
    for (int i = 0; i < 4; i++) {
        LCD_printString(names[i], 40, (uint16_t)(70 + i * 40), 1, 2);
    }
    LCD_printString(">", 20, (uint16_t)(70 + starter_cursor * 40u), 1, 2);
    draw_hint();
}

static void draw_map_select(void)
{
    LCD_Fill_Buffer(0);
    char buf[48];
    sprintf(buf, "Stage %d", stage);
    LCD_printString(buf, 80, 30, 1, 3);
    LCD_printString("Choose path:", 50, 80, 1, 2);

    LCD_printString("A.", 30, 120, 1, 2);
    LCD_printString(encounter_names[map_options[0]], 55, 120, 1, 2);
    LCD_printString("B.", 30, 160, 1, 2);
    LCD_printString(encounter_names[map_options[1]], 55, 160, 1, 2);

    LCD_printString(">", 10, (uint16_t)((map_select_cursor == 0u) ? 120 : 160), 1, 2);
    draw_hint();
}

static void draw_pokecenter(void)
{
    LCD_Fill_Buffer(0);
    LCD_printString("PokeCenter", 60, 60, 1, 3);
    LCD_printString("All Pokemon", 50, 110, 1, 2);
    LCD_printString("fully healed!", 45, 140, 1, 2);
    LCD_printString("Press BT3", 70, 220, 1, 2);
    draw_hint();
}

static void draw_random_event(void)
{
    LCD_Fill_Buffer(0);
    LCD_printString("Random Event!", 20, 40, 1, 3);
    LCD_printString(msg_top, 20, 100, 1, 1);
    LCD_printString(msg_bottom, 20, 120, 1, 1);
    LCD_printString("Press BT3", 70, 220, 1, 2);
    draw_hint();
}

static void draw_event_result(void)
{
    LCD_Fill_Buffer(0);
    LCD_printString("Event Result", 20, 40, 1, 3);
    LCD_printString(msg_top, 20, 100, 1, 1);
    LCD_printString(msg_bottom, 20, 120, 1, 1);
    LCD_printString("Press BT3", 70, 220, 1, 2);
    draw_hint();
}

static void draw_trade(void)
{
    LCD_Fill_Buffer(0);
    LCD_printString("Trade Offer", 55, 30, 1, 3);
    char buf[48];
    sprintf(buf, "Give: %s Lv%d", party[cur_mon].name, party[cur_mon].level);
    LCD_printString(buf, 20, 90, 1, 1);
    sprintf(buf, "Get:  %s Lv%d", trade_offer.name, trade_offer.level);
    LCD_printString(buf, 20, 115, 1, 1);
    LCD_printString("UP/DOWN: Choose", 30, 160, 1, 1);
    LCD_printString("BT3: Confirm", 40, 180, 1, 1);

    if (menu_cursor == 0u) {
        LCD_printString("> ACCEPT", 70, 200, 1, 2);
        LCD_printString("  DECLINE", 70, 220, 1, 2);
    } else {
        LCD_printString("  ACCEPT", 70, 200, 1, 2);
        LCD_printString("> DECLINE", 70, 220, 1, 2);
    }
    draw_hint();
}

static void draw_game_over(void)
{
    LCD_Fill_Buffer(0);
    LCD_printString("GAME OVER", 20, 80, 1, 4);
    char buf[32];
    sprintf(buf, "Fell at Stage %d", stage);
    LCD_printString(buf, 40, 140, 1, 2);
    LCD_printString("Press BT3 Retry", 35, 200, 1, 2);
    draw_hint();
}

static void draw_victory(void)
{
    LCD_Fill_Buffer(0);
    LCD_printString("VICTORY!", 30, 80, 1, 4);
    LCD_printString("You became", 60, 140, 1, 2);
    LCD_printString("Pokemon Master!", 30, 170, 1, 2);
    LCD_printString("Press BT3 Back", 40, 220, 1, 2);
    draw_hint();
}

static void draw_evolve(void)
{
    LCD_Fill_Buffer(0);
    LCD_printString("What?", 80, 80, 1, 3);
    char buf[48];
    sprintf(buf, "%s", party[evolve_who].name);
    LCD_printString(buf, 60, 130, 1, 2);
    LCD_printString("is evolving!", 60, 160, 1, 2);
    LCD_printString("Press BT3", 70, 220, 1, 2);
}

/* ==================== Game Logic ==================== */
static void reset_game(void)
{
    g_state = STATE_TITLE;
    stage = 1;
    party_cnt = 0;
    cur_mon = 0;
    menu_cursor = 0;
    skill_cursor = 0;
    starter_cursor = 0;
    bag_cursor = 0;
    party_cursor = 0;
    map_select_cursor = 0;
    map_options_generated = 0;
    msg_top[0] = '\0';
    msg_bottom[0] = '\0';
    msg_tmr = 0;
    shake = 0;
    catch_success = 0;
    evolve_pending = 0;
    pending_learn = 0;
    evolve_who = 0;
    is_elite_battle = 0;
    is_gym_battle = 0;
    is_rocket_battle = 0;
    enemy_party_cnt = 0;
    cur_enemy_mon = 0;
    joy_wait_release = 0;
    rng_seed = HAL_GetTick();
    memset(bag, 0, sizeof(bag));
    memset(used_gyms, 0, sizeof(used_gyms));
}

static void goto_map_select(void)
{
    g_state = STATE_MAP_SELECT;
    map_options_generated = 0;
}

static EncounterType weighted_random_encounter(void)
{
    if (stage == 2u || stage == 7u || stage == 12u) {
        return ENC_WILD;
    }

    if (stage == 5u || stage == 10u || stage == 15u) {
        return ENC_GYMN;
    }

    uint8_t r = (uint8_t)(rand_u32() % 100u);
    if (r < 55u) return ENC_WILD;
    if (r < 80u) return ENC_RANDOM;
    if (r < 87u) return ENC_POKECENTER;
    if (r < 94u) return ENC_ELITE;
    return ENC_TRADE;
}

static void player_attack(void)
{
    Pokemon* p = &party[cur_mon];
    Pokemon* e = &enemy;
    Skill* s = &p->skills[skill_cursor];

    if (s->max_pp == 0u) {
        set_msg("Not learned!", "");
        g_state = STATE_BATTLE_ANIM_PLAYER;
        return;
    }
    if (s->pp == 0u) {
        set_msg("No PP left!", "Pick another");
        g_state = STATE_BATTLE_ANIM_PLAYER;
        return;
    }

    int dmg = calc_dmg(p, e, s);
    if (dmg == -1) {
        char buf[48];
        sprintf(buf, "%s's %s", p->name, s->name);
        set_msg(buf, "Missed!");
    } else {
        if (dmg > 0) {
            dmg = dmg / 2;
            if (dmg < 1) dmg = 1;
        }

        e->hp = (e->hp > (uint16_t)dmg) ? (uint16_t)(e->hp - (uint16_t)dmg) : 0u;

        char buf1[48];
        char buf2[48];
        sprintf(buf1, "%s used", p->name);
        sprintf(buf2, "%s!", s->name);
        int eff = type_chart[s->type][e->type1];
        if (e->type2 < TYPE_COUNT) eff = (eff * type_chart[s->type][e->type2]) / 10;
        if (eff > 10) strcat(buf2, " Super!");
        else if (eff < 10) strcat(buf2, " Weak..");
        set_msg(buf1, buf2);
        sound_hit();
        shake = 5;
    }

    g_state = STATE_BATTLE_ANIM_PLAYER;
}

static void enemy_attack(void)
{
    Pokemon* p = &party[cur_mon];
    Pokemon* e = &enemy;

    uint8_t valid[4];
    uint8_t vc = 0;
    for (int i = 0; i < 4; i++) {
        if (e->skills[i].pp > 0u) valid[vc++] = (uint8_t)i;
    }
    if (vc == 0u) {
        set_msg("Enemy no PP!", "Cannot attack");
        g_state = STATE_BATTLE_ANIM_ENEMY;
        return;
    }

    uint8_t si = valid[rand_u32() % vc];
    Skill* s = &e->skills[si];
    int dmg = calc_dmg(e, p, s);

    if (dmg == -1) {
        char buf[48];
        sprintf(buf, "%s's %s", e->name, s->name);
        set_msg(buf, "Missed!");
    } else {
        if (dmg > 0) {
            dmg = dmg / 2;
            if (dmg < 1) dmg = 1;
        }
        p->hp = (p->hp > (uint16_t)dmg) ? (uint16_t)(p->hp - (uint16_t)dmg) : 0u;
        char buf1[48];
        char buf2[48];
        sprintf(buf1, "%s used", e->name);
        sprintf(buf2, "%s!", s->name);
        set_msg(buf1, buf2);
        sound_hit();
    }

    g_state = STATE_BATTLE_ANIM_ENEMY;
}

static void check_elite_next(void)
{
    if (is_elite_battle) {
        enemy_party[cur_enemy_mon] = enemy;
        cur_enemy_mon++;
        if (cur_enemy_mon < enemy_party_cnt) {
            enemy = enemy_party[cur_enemy_mon];
            char buf[48];
            sprintf(buf, "%s sent out", "Trainer");
            set_msg(buf, enemy.name);
            g_state = STATE_ELITE_START;
            return;
        }
    }

    is_elite_battle = 0;
}
/* ==================== Main Game Loop ==================== */
MenuState Game3_Run(void)
{
    reset_game();
    sound(1500, 50, 30);
    HAL_Delay(50);
    buzzer_off(&buzzer_cfg);

    MenuState exit_state = MENU_STATE_HOME;

    while (1) {
        uint32_t frame_start = HAL_GetTick();
        frame_cnt++;

        Input_Read();
        Direction dir = get_joy_dir();
        uint8_t ok_pressed = current_input.btn3_pressed;
        uint8_t back_pressed = current_input.btn2_pressed;

        if (back_pressed) {
            PWM_SetDuty(&pwm_cfg, 50);
            exit_state = MENU_STATE_HOME;
            break;
        }

        if (g_state == STATE_MAP_SELECT && !map_options_generated) {
            map_options[0] = weighted_random_encounter();
            map_options[1] = weighted_random_encounter();
            map_select_cursor = 0;
            map_options_generated = 1;
        }

        switch (g_state) {
            case STATE_TITLE:
                draw_title();
                static uint8_t title_click_count = 0; 
                if(ok_pressed)
                {
                    title_click_count++;
                    sound(2000, 50, 30);
                    if(title_click_count >= 2)
                    {
                        g_state = STATE_SELECT_STARTER;
                        title_click_count = 0; // 重置计数
                    }
                }
                break;

            case STATE_SELECT_STARTER:
                if (dir == N && starter_cursor > 0u) {
                    starter_cursor--;
                    sound(1000, 20, 20);
                }
                if (dir == S && starter_cursor < 3u) {
                    starter_cursor++;
                    sound(1000, 20, 20);
                }
                if (ok_pressed) {
                    init_pokemon(&party[0], starter_cursor, 5);
                    party_cnt = 1;
                    bag[ITEM_POTION] = 3;
                    bag[ITEM_POKE_BALL] = 3;
                    bag[ITEM_SUPER_POTION] = 1;
                    goto_map_select();
                    sound(2000, 100, 30);
                }
                break;

            case STATE_MAP:
                goto_map_select();
                break;

            case STATE_MAP_SELECT:
                if (dir == N && map_select_cursor > 0u) {
                    map_select_cursor--;
                    sound(1000, 20, 20);
                }
                if (dir == S && map_select_cursor < 1u) {
                    map_select_cursor++;
                    sound(1000, 20, 20);
                }
                if (ok_pressed) {
                    EncounterType enc = map_options[map_select_cursor];
                    switch (enc) {
                        case ENC_WILD:
                            spawn_enemy();
                            g_state = STATE_BATTLE_START;
                            set_msg("Wild battle!", "");
                            sound(1200, 100, 30);
                            break;
                        case ENC_POKECENTER:
                            g_state = STATE_POKECENTER;
                            set_msg("PokeCenter", "Healing...");
                            sound(1500, 100, 30);
                            break;
                        case ENC_RANDOM:
                            g_state = STATE_RANDOM_EVENT;
                            event_type = (uint8_t)(rand_u32() % 5u);
                            switch (event_type) {
                                case 0:
                                    set_msg("Prof. Oak appeared!", "He has a gift.");
                                    break;
                                case 1:
                                    set_msg("A gym!", "Training session.");
                                    break;
                                case 2:
                                    set_msg("A healer!", "She offers help.");
                                    break;
                                case 3:
                                    set_msg("Team Rocket!", "They attack!");
                                    break;
                                case 4:
                                    set_msg("You found a vial!", "Stat booster!");
                                    break;
                                default:
                                    break;
                            }
                            break;
                        case ENC_ELITE:
                            spawn_elite_party();
                            g_state = STATE_ELITE_START;
                            set_msg("Elite Trainer!", "Multi-battle!");
                            sound(1200, 100, 30);
                            break;
                        case ENC_TRADE:
                            g_state = STATE_TRADE;
                            menu_cursor = 0;
                            {
                                uint8_t wid = (uint8_t)(rand_u32() % 8u);
                                uint8_t lv = party[cur_mon].level;
                                init_wild_pokemon(&trade_offer, wid, lv);
                            }
                            set_msg("Trade offer!", "Check screen");
                            break;
                        case ENC_GYMN:
                            spawn_gym_leader();
                            g_state = STATE_BATTLE_START;
                            set_msg("GYM BATTLE!", "LEADER CHALLENGE");
                            sound(1800, 150, 40);
                            break;
                        default:
                            break;
                    }
                }
                break;

            case STATE_POKECENTER:
                if (ok_pressed) {
                    for (int i = 0; i < party_cnt; i++) {
                        party[i].hp = party[i].max_hp;
                        for (int j = 0; j < 4; j++) party[i].skills[j].pp = party[i].skills[j].max_pp;
                    }
                    stage++;
                    if (stage > TOTAL_STAGES) g_state = STATE_VICTORY;
                    else goto_map_select();
                    sound(2000, 50, 30);
                }
                break;

            case STATE_RANDOM_EVENT:
                if (ok_pressed) {
                    uint8_t lv = calc_enemy_level(stage);
                    uint16_t xp = (uint16_t)(lv * 20u + 30u);
                    switch (event_type) {
                        case 0:
                            event_param = (uint8_t)(1u + (rand_u32() % 3u));
                            {
                                uint8_t drop = (uint8_t)(rand_u32() % 4u) + 1u;
                                bag[drop] = (uint8_t)(bag[drop] + event_param);
                                sprintf(msg_top, "Oak gave you");
                                sprintf(msg_bottom, "%s x%d!", item_names[drop], event_param);
                            }
                            break;
                        case 1:
                            for (int i = 0; i < party_cnt; i++) {
                                if (party[i].hp > 0u) gain_exp(&party[i], xp, (uint8_t)(i != cur_mon));
                            }
                            sprintf(msg_top, "Training done!");
                            sprintf(msg_bottom, "Team got %d XP", xp);
                            break;
                        case 2:
                            for (int i = 0; i < party_cnt; i++) {
                                party[i].hp = party[i].max_hp;
                                for (int j = 0; j < 4; j++) party[i].skills[j].pp = party[i].skills[j].max_pp;
                            }
                            sprintf(msg_top, "All healed!");
                            sprintf(msg_bottom, "HP & PP restored");
                            break;
                        case 3:
                            {
                                uint8_t is_arbok = (uint8_t)(rand_u32() % 2u);
                                init_rocket_pokemon(&enemy, is_arbok, lv);
                                g_state = STATE_BATTLE_START;
                                set_msg("Team Rocket!", "Battle start!");
                                sound(800, 100, 30);
                                continue;
                            }
                        case 4:
                            event_param = (uint8_t)(rand_u32() % 3u);
                            for (int i = 0; i < party_cnt; i++) {
                                if (event_param == 0u) {
                                    party[i].atk = (uint8_t)(party[i].atk * 1.2f);
                                    party[i].def = (uint8_t)(party[i].def * 1.2f);
                                } else if (event_param == 1u) {
                                    party[i].max_hp = (uint16_t)(party[i].max_hp * 1.2f);
                                    party[i].hp = (uint16_t)(party[i].hp * 1.2f);
                                } else {
                                    party[i].spd = (uint8_t)(party[i].spd * 1.2f);
                                }
                            }
                            {
                                const char* boost_names[3] = {"ATK+DEF", "HP", "SPD"};
                                sprintf(msg_top, "All stats up!");
                                sprintf(msg_bottom, "Boost: %s +20%%", boost_names[event_param]);
                            }
                            break;
                        default:
                            break;
                    }
                    if (g_state != STATE_BATTLE_START) {
                        g_state = STATE_EVENT_RESULT;
                    }
                }
                break;

            case STATE_EVENT_RESULT:
                if (ok_pressed) {
                    stage++;
                    if (stage > TOTAL_STAGES) g_state = STATE_VICTORY;
                    else goto_map_select();
                }
                break;

            case STATE_ELITE_START:
                if (msg_tmr) msg_tmr--;
                else g_state = STATE_BATTLE_MENU;
                break;

            case STATE_TRADE:
                if (dir == N && menu_cursor > 0u) menu_cursor--;
                if (dir == S && menu_cursor < 1u) menu_cursor++;
                if (ok_pressed) {
                    if (menu_cursor == 0u && party_cnt > 0u) {
                        party[cur_mon] = trade_offer;
                        set_msg("Trade complete!", "");
                    } else {
                        set_msg("Declined.", "");
                    }
                    msg_tmr = MSG_TIME;
                    stage++;
                    if (stage > TOTAL_STAGES) g_state = STATE_VICTORY;
                    else goto_map_select();
                }
                break;

            case STATE_BATTLE_START:
                if (msg_tmr) msg_tmr--;
                else g_state = STATE_BATTLE_MENU;
                break;

            case STATE_BATTLE_MENU:
                if (dir == N && menu_cursor > 1u) menu_cursor = (uint8_t)(menu_cursor - 2u);
                if (dir == S && menu_cursor < 2u) menu_cursor = (uint8_t)(menu_cursor + 2u);
                if (dir == W && (menu_cursor % 2u) == 1u) menu_cursor--;
                if (dir == E && (menu_cursor % 2u) == 0u) menu_cursor++;
                if (ok_pressed) {
                    uint8_t can_run = (uint8_t)(enemy.is_wild && !is_gym_battle && !is_rocket_battle && !is_elite_battle);
                    if (menu_cursor == 0u) {
                        g_state = STATE_BATTLE_SKILL;
                        skill_cursor = 0;
                    } else if (menu_cursor == 1u) {
                        g_state = STATE_BATTLE_BAG;
                        bag_cursor = 0;
                    } else if (menu_cursor == 2u) {
                        g_state = STATE_BATTLE_POKEMON;
                        party_cursor = 0;
                    } else {
                        if (can_run) {
                            set_msg("Got away safely!", "");
                            msg_tmr = MSG_TIME;
                            g_state = STATE_BATTLE_ANIM_PLAYER;
                        } else {
                            set_msg("Can't run!", "Trainer battle!");
                            msg_tmr = MSG_TIME;
                        }
                    }
                }
                break;

            case STATE_BATTLE_SKILL:
                if (dir == N && skill_cursor > 0u) {
                    skill_cursor--;
                    sound(1000, 20, 20);
                }
                if (dir == S && skill_cursor < 4u) {
                    skill_cursor++;
                    sound(1000, 20, 20);
                }
                if (dir == W) {
                    if (skill_cursor == 1u) skill_cursor = 0u;
                    if (skill_cursor == 3u) skill_cursor = 2u;
                }
                if (dir == E) {
                    if (skill_cursor == 0u) skill_cursor = 1u;
                    if (skill_cursor == 2u) skill_cursor = 3u;
                }

                if (ok_pressed) {
                    if (skill_cursor == 4u) g_state = STATE_BATTLE_MENU;
                    else player_attack();
                }
                break;

            case STATE_BATTLE_BAG:
                if (dir == N && bag_cursor > 1u) bag_cursor = (uint8_t)(bag_cursor - 2u);
                if (dir == S && bag_cursor < 3u) bag_cursor = (uint8_t)(bag_cursor + 2u);
                if (dir == W && (bag_cursor % 2u) == 1u) bag_cursor--;
                if (dir == E && (bag_cursor % 2u) == 0u) bag_cursor++;
                if (ok_pressed) {
                    uint8_t allow_catch = (uint8_t)(enemy.is_wild && !is_gym_battle && !is_rocket_battle && !is_elite_battle);
                    if (bag_cursor == 4u) {
                        g_state = STATE_BATTLE_MENU;
                    } else {
                        uint8_t item = (uint8_t)(bag_cursor + 1u);
                        if (bag[item] == 0u) {
                            set_msg("No items!", "");
                            msg_tmr = MSG_TIME;
                        } else if (item == ITEM_POTION || item == ITEM_SUPER_POTION) {
                            Pokemon* p = &party[cur_mon];
                            if (p->hp >= p->max_hp) {
                                set_msg("HP is full!", "");
                            } else {
                                bag[item]--;
                                uint16_t heal = (uint16_t)((item == ITEM_POTION) ? 50u : 100u);
                                p->hp = (uint16_t)(p->hp + heal);
                                if (p->hp > p->max_hp) p->hp = p->max_hp;
                                char buf[48];
                                sprintf(buf, "%s used!", item_names[item]);
                                set_msg(buf, "HP restored!");
                            }
                            msg_tmr = MSG_TIME;
                            g_state = STATE_BATTLE_ANIM_PLAYER;
                        } else {
                            if (!allow_catch) {
                                set_msg("Can't catch!", "Trainer battle!");
                                msg_tmr = MSG_TIME;
                            } else {
                                bag[item]--;
                                catch_success = calc_catch_rate(&enemy, item);
                                if (catch_success) {
                                    sound_catch();
                                    set_msg("Success!", "Caught it!");
                                    if (party_cnt < 6u) {
                                        enemy.hp = enemy.max_hp;
                                        for (int j = 0; j < 4; j++) enemy.skills[j].pp = enemy.skills[j].max_pp;
                                        party[party_cnt++] = enemy;
                                    }
                                } else {
                                    set_msg("Oh no! Failed!", "");
                                    sound(800, 100, 30);
                                }
                                g_state = STATE_BATTLE_CATCH;
                            }
                        }
                    }
                }
                break;

            case STATE_BATTLE_POKEMON:
                if (dir == N && party_cursor > 0u) party_cursor--;
                if (dir == S && party_cursor < 5u) party_cursor++;
                if (ok_pressed) {
                    if (party_cursor < party_cnt && party_cursor != cur_mon && party[party_cursor].hp > 0u) {
                        cur_mon = party_cursor;
                        char buf[48];
                        sprintf(buf, "Go %s!", party[cur_mon].name);
                        set_msg(buf, "");
                        g_state = STATE_BATTLE_START;
                    } else if (party_cursor >= party_cnt || party_cursor == cur_mon) {
                        g_state = STATE_BATTLE_MENU;
                    } else {
                        set_msg("Cannot switch!", "Fainted!");
                        msg_tmr = MSG_TIME;
                        g_state = STATE_BATTLE_ANIM_PLAYER;
                    }
                }
                break;

            case STATE_BATTLE_ANIM_PLAYER:
                if (msg_tmr) msg_tmr--;
                else {
                    if (enemy.hp == 0u) {
                        uint16_t base_xp = (uint16_t)(enemy.level * 15u + 25u);
                        if (is_high_exp_stage()) base_xp = (uint16_t)(base_xp * 3u);

                        for (int i = 0; i < party_cnt; i++) {
                            if (party[i].hp > 0u) {
                                if (i == cur_mon) gain_exp(&party[i], base_xp, 0);
                                else gain_exp(&party[i], base_xp, 1);
                            }
                        }
                        sprintf(msg_top, "%s fainted!", enemy.name);
                        sprintf(msg_bottom, "Team got %d XP", base_xp);
                        msg_tmr = MSG_TIME;

                        if (is_elite_battle) {
                            check_elite_next();
                            if (g_state == STATE_ELITE_START) break;
                        }

                        g_state = STATE_BATTLE_WIN;
                        sound(1500, 150, 30);
                    } else if (strstr(msg_top, "Got away")) {
                        goto_map_select();
                    } else {
                        enemy_attack();
                    }
                }
                if (ok_pressed && msg_tmr > 5u) msg_tmr = 5u;
                break;

            case STATE_BATTLE_ANIM_ENEMY:
                if (msg_tmr) msg_tmr--;
                else {
                    Pokemon* p = &party[cur_mon];
                    if (p->hp == 0u) {
                        p->is_alive = 0;
                        uint8_t alive = 0;
                        for (uint8_t i = 0; i < party_cnt; i++) if (party[i].hp > 0u) alive = 1;
                        if (!alive) {
                            g_state = STATE_GAME_OVER;
                            sound(400, 500, 40);
                        } else {
                            for (uint8_t i = 0; i < party_cnt; i++) {
                                if (party[i].hp > 0u) {
                                    cur_mon = i;
                                    break;
                                }
                            }
                            char buf[48];
                            sprintf(buf, "Go %s!", party[cur_mon].name);
                            set_msg(buf, "");
                            g_state = STATE_BATTLE_START;
                        }
                    } else {
                        g_state = STATE_BATTLE_MENU;
                    }
                }
                if (ok_pressed && msg_tmr > 5u) msg_tmr = 5u;
                break;

            case STATE_BATTLE_CATCH:
                if (msg_tmr) msg_tmr--;
                else {
                    if (catch_success) {
                        stage++;
                        if (stage > TOTAL_STAGES) g_state = STATE_VICTORY;
                        else goto_map_select();
                    } else {
                        enemy_attack();
                    }
                }
                if (ok_pressed && msg_tmr > 5u) msg_tmr = 5u;
                break;

            case STATE_BATTLE_WIN:
                if (msg_tmr) msg_tmr--;
                else {
                    if (evolve_pending) {
                        g_state = STATE_EVOLVE;
                        sound_evolve();
                    } else if (pending_learn) {
                        sprintf(msg_top, "%s learned", party[cur_mon].name);
                        sprintf(msg_bottom, "%s!", pending_skill_name);
                        msg_tmr = MSG_TIME;
                        pending_learn = 0;
                    } else {
                        stage++;
                        if (stage > TOTAL_STAGES) {
                            g_state = STATE_VICTORY;
                        } else {
                            uint8_t drop = (uint8_t)(rand_u32() % 4u) + 1u;
                            bag[drop]++;
                            char buf[48];
                            sprintf(buf, "Found %s!", item_names[drop]);
                            set_msg("Stage Clear!", buf);
                            g_state = STATE_STAGE_CLEAR;
                        }
                    }
                }
                if (ok_pressed && msg_tmr > 5u) msg_tmr = 5u;
                break;

            case STATE_EVOLVE:
                if (ok_pressed) {
                    evolve_pending = 0;
                    g_state = STATE_BATTLE_WIN;
                }
                break;

            case STATE_STAGE_CLEAR:
                if (msg_tmr) msg_tmr--;
                else goto_map_select();
                if (ok_pressed && msg_tmr > 5u) msg_tmr = 5u;
                break;

            case STATE_GAME_OVER:
                if (ok_pressed) {
                    reset_game();
                    sound(2000, 50, 30);
                }
                break;

            case STATE_VICTORY:
                if (ok_pressed) reset_game();
                break;

            default:
                break;
        }

        switch (g_state) {
            case STATE_TITLE:
                draw_title();
                break;
            case STATE_SELECT_STARTER:
                draw_starter();
                break;
            case STATE_MAP:
            case STATE_MAP_SELECT:
                draw_map_select();
                break;
            case STATE_POKECENTER:
                draw_pokecenter();
                break;
            case STATE_RANDOM_EVENT:
                draw_random_event();
                break;
            case STATE_EVENT_RESULT:
                draw_event_result();
                break;
            case STATE_ELITE_START:
            case STATE_BATTLE_START:
            case STATE_BATTLE_MENU:
            case STATE_BATTLE_SKILL:
            case STATE_BATTLE_BAG:
            case STATE_BATTLE_POKEMON:
            case STATE_BATTLE_ANIM_PLAYER:
            case STATE_BATTLE_ANIM_ENEMY:
            case STATE_BATTLE_CATCH:
                draw_battle();
                break;
            case STATE_BATTLE_WIN:
            case STATE_STAGE_CLEAR:
                LCD_Fill_Buffer(0);
                LCD_printString(msg_top, 60, 100, 1, 2);
                LCD_printString(msg_bottom, 40, 130, 1, 2);
                draw_hint();
                break;
            case STATE_TRADE:
                draw_trade();
                break;
            case STATE_EVOLVE:
                draw_evolve();
                break;
            case STATE_GAME_OVER:
                draw_game_over();
                break;
            case STATE_VICTORY:
                draw_victory();
                break;
            default:
                break;
        }

        if (shake) {
            PWM_SetDuty(&pwm_cfg, 90);
            shake--;
        } else {
            PWM_SetDuty(&pwm_cfg, (uint8_t)(20u + (uint8_t)(frame_cnt % 30u)));
        }

        LCD_Refresh(&cfg0);

        uint32_t ft = HAL_GetTick() - frame_start;
        if (ft < FRAME_MS) HAL_Delay(FRAME_MS - ft);
    }

    return exit_state;
}
