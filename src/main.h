#ifndef MAIN_H
#define MAIN_H

#include "high_impact.h"


// -----------------------------------------------------------------------------
// Button actions

typedef enum {
	A_LEFT,
	A_RIGHT,
	A_JUMP,
	A_SHOOT,
	A_PAUSE,
	A_UP,
	A_DOWN,
	A_OK
} action_t;


// -----------------------------------------------------------------------------
// Global data

typedef enum {
	CONTROLS_BUTTONS,
	CONTROLS_ROUND_PAD,
	CONTROLS_CLASSIC,
	CONTROLS_STYLE_COUNT
} controls_style_t;

typedef struct {
	font_t *font;
	noise_t *noise;
	sound_t music;
	entity_ref_t player;
	
	int death_count;
	int tubes_collected;
	int tubes_total;
	float level_time;

	// Settings; see pause_menu.c
	int controls_style;
	bool music_on;
} global_t;

extern global_t g;


// -----------------------------------------------------------------------------
// Scenes

extern scene_t scene_title;
extern scene_t scene_game;
extern scene_t scene_credits;
extern scene_t scene_stats;

void game_set_level_path(char *path);
void game_set_checkpoint(entity_ref_t checkpoint);
void game_respawn(void);

// On-screen controls for touch devices; see touch_controls.c. With tap_anywhere
// the whole screen acts as the "shoot" button (for menus).
bool touch_controls_active(void);
void touch_controls_update(bool tap_anywhere);
void touch_controls_draw(void);
void touch_controls_release(void);
vec2_t touch_controls_to_logical(vec2_t px);

// Settings and the pause menu of the game scene; see pause_menu.c.
// pause_menu_update() returns true while the game is paused.
void settings_load(void);
void settings_apply_music(void);
void pause_menu_reset(void);
bool pause_menu_update(void);
void pause_menu_draw(void);

entity_t *game_spawn_particle(vec2_t pos, float vel, float vel_variance, float angle, float angle_variance, anim_def_t *sheet);

#endif