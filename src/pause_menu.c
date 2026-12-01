#include "main.h"

// The pause menu of the game scene, and the settings that can be changed in
// it. Opened with the on-screen pause button, ESC/P or gamepad START.

#define SETTINGS_FILE "settings.bin"
#define SETTINGS_VERSION 1

typedef struct {
	uint8_t version;
	uint8_t controls_style;
	uint8_t music_on;
} settings_file_t;

void settings_load(void) {
	g.controls_style = CONTROLS_BUTTONS;
	g.music_on = true;

	uint32_t size;
	uint8_t *data = platform_load_userdata(SETTINGS_FILE, &size);
	if (!data) {
		return;
	}
	settings_file_t *file = (settings_file_t *)data;
	if (
		size == sizeof(settings_file_t) &&
		file->version == SETTINGS_VERSION &&
		file->controls_style < CONTROLS_STYLE_COUNT
	) {
		g.controls_style = file->controls_style;
		g.music_on = file->music_on != 0;
	}
	temp_free(data);
}

static void settings_save(void) {
	settings_file_t file = {SETTINGS_VERSION, g.controls_style, g.music_on};
	platform_store_userdata(SETTINGS_FILE, &file, sizeof(file));
}

void settings_apply_music(void) {
	if (g.music_on) {
		sound_unpause(g.music);
	}
	else {
		sound_pause(g.music);
	}
}


// -----------------------------------------------------------------------------
// Menu

enum { ROW_RESUME, ROW_CONTROLS, ROW_MUSIC, ROW_COUNT };

// All sizes in logical pixels
#define ROW_WIDTH 140
#define ROW_HEIGHT 16
#define ROW_SPACING 22
#define ROW_TOP 46
#define TITLE_Y 26
#define PAUSE_BUTTON_SIZE 16
#define PAUSE_BUTTON_MARGIN 6
#define PAUSE_BUTTON_REACH 14 // the button reacts this far outside

static bool paused = false;
static int selected = ROW_RESUME;
static bool touch_was_down[INPUT_TOUCH_MAX];

static void set_paused(bool p) {
	paused = p;
	// Entities, animations and timers all run on engine.time
	engine.time_scale = p ? 0.0 : 1.0;
	if (p) {
		selected = ROW_RESUME;
		touch_controls_release();
	}
}

void pause_menu_reset(void) {
	set_paused(false);
}

static vec2_t row_pos(int row) {
	return vec2((render_size().x - ROW_WIDTH) / 2, ROW_TOP + row * ROW_SPACING);
}

static vec2_t pause_button_pos(void) {
	return vec2(render_size().x - PAUSE_BUTTON_MARGIN - PAUSE_BUTTON_SIZE, PAUSE_BUTTON_MARGIN);
}

static bool in_rect(vec2_t p, vec2_t pos, float w, float h, float pad) {
	return (
		p.x >= pos.x - pad && p.x < pos.x + w + pad &&
		p.y >= pos.y - pad && p.y < pos.y + h + pad
	);
}

static void activate(int row, int dir) {
	if (row == ROW_RESUME) {
		set_paused(false);
	}
	else if (row == ROW_CONTROLS) {
		g.controls_style = (g.controls_style + dir + CONTROLS_STYLE_COUNT) % CONTROLS_STYLE_COUNT;
		settings_save();
	}
	else if (row == ROW_MUSIC) {
		g.music_on = !g.music_on;
		settings_apply_music();
		settings_save();
	}
}

bool pause_menu_update(void) {
	// Fingers that went down in this frame
	vec2_t taps[INPUT_TOUCH_MAX];
	int taps_len = 0;
	const input_touch_t *touches = input_touches();
	for (int i = 0; i < INPUT_TOUCH_MAX; i++) {
		if (touches[i].down && !touch_was_down[i]) {
			taps[taps_len++] = touch_controls_to_logical(touches[i].pos);
		}
		touch_was_down[i] = touches[i].down;
	}

	if (!paused) {
		bool pause = input_pressed(A_PAUSE);
		for (int i = 0; i < taps_len; i++) {
			if (in_rect(taps[i], pause_button_pos(), PAUSE_BUTTON_SIZE, PAUSE_BUTTON_SIZE, PAUSE_BUTTON_REACH)) {
				pause = true;
			}
		}
		if (pause) {
			set_paused(true);
		}
		return paused;
	}

	// We return true for the frame in which the game is resumed, too, so the
	// button press that did it doesn't reach the player.
	if (input_pressed(A_PAUSE)) {
		set_paused(false);
		return true;
	}

	if (input_pressed(A_UP)) {
		selected = (selected + ROW_COUNT - 1) % ROW_COUNT;
	}
	if (input_pressed(A_DOWN)) {
		selected = (selected + 1) % ROW_COUNT;
	}

	int dir = 0;
	if (input_pressed(A_RIGHT) || input_pressed(A_SHOOT) || input_pressed(A_OK)) {
		dir = 1;
	}
	else if (input_pressed(A_LEFT)) {
		dir = -1;
	}
	for (int i = 0; i < taps_len; i++) {
		for (int row = 0; row < ROW_COUNT; row++) {
			if (in_rect(taps[i], row_pos(row), ROW_WIDTH, ROW_HEIGHT, (ROW_SPACING - ROW_HEIGHT) / 2)) {
				selected = row;
				dir = 1;
			}
		}
	}
	if (dir != 0) {
		activate(selected, dir);
	}
	return true;
}

static void draw_rect(vec2_t pos, float w, float h, rgba_t color) {
	render_draw(pos, vec2(w, h), RENDER_NO_TEXTURE, vec2(0, 0), vec2(0, 0), color);
}

void pause_menu_draw(void) {
	vec2i_t size = render_size();

	if (!paused) {
		touch_controls_draw();
		if (touch_controls_active()) {
			vec2_t p = pause_button_pos();
			draw_rect(p, PAUSE_BUTTON_SIZE, PAUSE_BUTTON_SIZE, rgba(255, 255, 255, 55));
			draw_rect(vec2(p.x + 5, p.y + 4), 2, 8, rgba(255, 255, 255, 180));
			draw_rect(vec2(p.x + 9, p.y + 4), 2, 8, rgba(255, 255, 255, 180));
		}
		return;
	}

	// The controls are drawn on top of the dimmed game, as a preview of the
	// selected style
	draw_rect(vec2(0, 0), size.x, size.y, rgba(0, 0, 0, 170));
	touch_controls_draw();

	static char *style_names[CONTROLS_STYLE_COUNT] = {
		[CONTROLS_BUTTONS]   = "Buttons",
		[CONTROLS_ROUND_PAD] = "Round pad",
		[CONTROLS_CLASSIC]   = "Classic",
	};
	char *labels[ROW_COUNT] = {
		[ROW_RESUME]   = "Resume",
		[ROW_CONTROLS] = str_format("Controls: %s", style_names[g.controls_style]),
		[ROW_MUSIC]    = g.music_on ? "Music: On" : "Music: Off",
	};

	font_draw(g.font, vec2(size.x / 2, TITLE_Y), "PAUSED", FONT_ALIGN_CENTER);
	for (int row = 0; row < ROW_COUNT; row++) {
		vec2_t p = row_pos(row);
		draw_rect(p, ROW_WIDTH, ROW_HEIGHT, rgba(255, 255, 255, row == selected ? 90 : 40));
		font_draw(g.font, vec2(size.x / 2, p.y + ROW_HEIGHT / 2 - 4), labels[row], FONT_ALIGN_CENTER);
	}
}
