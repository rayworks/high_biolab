#include "main.h"

// On-screen controls for touch devices: a round d-pad in the bottom left and a
// fire button in the bottom right. Fingers are hit-tested each frame and the
// result is fed into the input system as gamepad buttons, so everything that
// is bound in main_init() just works.

typedef struct {
	button_t button;
	bool is_down;
} touch_button_t;

enum { TB_LEFT, TB_RIGHT, TB_UP, TB_DOWN, TB_FIRE, TB_COUNT };

static touch_button_t buttons[TB_COUNT] = {
	[TB_LEFT]  = {INPUT_GAMEPAD_DPAD_LEFT},
	[TB_RIGHT] = {INPUT_GAMEPAD_DPAD_RIGHT},
	[TB_UP]    = {INPUT_GAMEPAD_B},          // bound to A_JUMP
	[TB_DOWN]  = {INPUT_GAMEPAD_DPAD_DOWN},  // not used by the game (yet)
	[TB_FIRE]  = {INPUT_GAMEPAD_A},          // bound to A_SHOOT
};

// All sizes in logical pixels
#define PAD_RADIUS 30
#define PAD_MARGIN 8
#define PAD_DEADZONE 5    // no direction this close to the center
#define PAD_REACH 1.6     // the pad still reacts this far out (x radius)
#define FIRE_RADIUS 20
#define FIRE_MARGIN 14
#define FIRE_REACH 1.5

// A direction is active when the finger is within 67.5 degrees of its axis, so
// the diagonals press two directions at once (e.g. run right and jump).
#define PAD_DIAGONAL 0.3827 // cos(67.5 deg)

static const rgba_t color_idle    = {{255, 255, 255, 55}};
static const rgba_t color_pressed = {{255, 255, 255, 120}};
static const rgba_t color_glyph   = {{255, 255, 255, 180}};

bool touch_controls_active(void) {
	#if defined(__ANDROID__)
		return true;
	#else
		return input_touch_seen();
	#endif
}

static vec2_t pad_center(void) {
	return vec2(PAD_MARGIN + PAD_RADIUS, render_size().y - PAD_MARGIN - PAD_RADIUS);
}

static vec2_t fire_center(void) {
	vec2i_t size = render_size();
	return vec2(size.x - FIRE_MARGIN - FIRE_RADIUS, size.y - FIRE_MARGIN - FIRE_RADIUS);
}

// Converts a touch position from real pixels to the logical render size. This
// mirrors what render_resize() does with our RENDER_SCALE_MODE; the image is
// anchored to the bottom of the window.
static vec2_t touch_to_logical(vec2_t px) {
	vec2i_t window = platform_screen_size();
	float scale = min(window.x / (float)RENDER_WIDTH, window.y / (float)RENDER_HEIGHT);
	if (RENDER_SCALE_MODE == RENDER_SCALE_DISCRETE) {
		scale = max(floor(scale), 0.5);
	}
	float top = window.y - RENDER_HEIGHT * scale;
	return vec2(px.x / scale, (px.y - top) / scale);
}

static void hit_test(vec2_t pos, bool *down) {
	vec2_t d = vec2_sub(pos, pad_center());
	float len = vec2_len(d);
	if (len < PAD_RADIUS * PAD_REACH) {
		if (len > PAD_DEADZONE) {
			float nx = d.x / len;
			float ny = d.y / len;
			if (nx < -PAD_DIAGONAL) { down[TB_LEFT] = true; }
			if (nx >  PAD_DIAGONAL) { down[TB_RIGHT] = true; }
			if (ny < -PAD_DIAGONAL) { down[TB_UP] = true; }
			if (ny >  PAD_DIAGONAL) { down[TB_DOWN] = true; }
		}
		return;
	}

	if (vec2_len(vec2_sub(pos, fire_center())) < FIRE_RADIUS * FIRE_REACH) {
		down[TB_FIRE] = true;
	}
}

void touch_controls_update(bool tap_anywhere) {
	if (!touch_controls_active()) {
		return;
	}

	bool down[TB_COUNT] = {0};
	const input_touch_t *touches = input_touches();
	for (int i = 0; i < INPUT_TOUCH_MAX; i++) {
		if (!touches[i].down) {
			continue;
		}
		// In menus the whole screen acts as one big button
		if (tap_anywhere) {
			down[TB_FIRE] = true;
		}
		else {
			hit_test(touch_to_logical(touches[i].pos), down);
		}
	}

	for (int i = 0; i < TB_COUNT; i++) {
		if (down[i] != buttons[i].is_down) {
			buttons[i].is_down = down[i];
			input_set_button_state(buttons[i].button, down[i] ? 1.0 : 0.0);
		}
	}
}


// Drawing. We only have rects to work with, so discs are drawn as one or more
// horizontal runs per pixel row - which also suits the pixel art.

static void draw_rect(float x, float y, float w, float h, rgba_t color) {
	render_draw(vec2(x, y), vec2(w, h), RENDER_NO_TEXTURE, vec2(0, 0), vec2(0, 0), color);
}

// Which quarter of the pad a pixel (relative to the center) belongs to
static int pad_quarter(float dx, float dy) {
	if (fabsf(dx) > fabsf(dy)) {
		return dx < 0 ? TB_LEFT : TB_RIGHT;
	}
	return dy < 0 ? TB_UP : TB_DOWN;
}

static void draw_disc(vec2_t center, int radius, bool quarters, bool all_pressed) {
	for (int y = -radius; y < radius; y++) {
		float dy = y + 0.5;
		int half = (int)sqrtf(radius * radius - dy * dy);
		int run_start = -half;
		bool run_pressed = false;

		for (int x = -half; x <= half; x++) {
			bool pressed = all_pressed;
			if (x < half && quarters) {
				pressed = buttons[pad_quarter(x + 0.5, dy)].is_down;
			}
			if (x == -half) {
				run_pressed = pressed;
			}
			if (x == half || pressed != run_pressed) {
				draw_rect(
					center.x + run_start, center.y + y, x - run_start, 1,
					run_pressed ? color_pressed : color_idle
				);
				run_start = x;
				run_pressed = pressed;
			}
		}
	}
}

// A small triangle with its tip at pos, pointing in direction (dx, dy)
static void draw_arrow(vec2_t tip, int dx, int dy, int size) {
	for (int i = 0; i < size; i++) {
		if (dx != 0) {
			draw_rect(tip.x - dx * i - (dx > 0 ? 1 : 0), tip.y - i - 0.5, 1, i * 2 + 1, color_glyph);
		}
		else {
			draw_rect(tip.x - i - 0.5, tip.y - dy * i - (dy > 0 ? 1 : 0), i * 2 + 1, 1, color_glyph);
		}
	}
}

void touch_controls_draw(void) {
	if (!touch_controls_active()) {
		return;
	}

	vec2_t pad = pad_center();
	draw_disc(pad, PAD_RADIUS, true, false);

	float tip = PAD_RADIUS - 7;
	draw_arrow(vec2(pad.x - tip, pad.y), -1,  0, 6);
	draw_arrow(vec2(pad.x + tip, pad.y),  1,  0, 6);
	draw_arrow(vec2(pad.x, pad.y - tip),  0, -1, 6);
	draw_arrow(vec2(pad.x, pad.y + tip),  0,  1, 6);

	vec2_t fire = fire_center();
	draw_disc(fire, FIRE_RADIUS, false, buttons[TB_FIRE].is_down);
	font_draw(g.font, vec2(fire.x, fire.y - 4), "FIRE", FONT_ALIGN_CENTER);
}
