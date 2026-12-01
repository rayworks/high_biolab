#include "main.h"

// On-screen controls for touch devices. Fingers are hit-tested each frame and
// the result is fed into the input system as gamepad buttons, so everything
// that is bound in main_init() just works.
//
// There are three layouts, selected by g.controls_style (see the pause menu):
//   CONTROLS_BUTTONS    round left/right buttons, round jump and fire buttons
//   CONTROLS_ROUND_PAD  one round 4-way pad (up jumps) and a round fire button
//   CONTROLS_CLASSIC    four square buttons: left, right, fire, jump

typedef struct {
	button_t button;
	bool is_down;  // what the finger does (and what is drawn)
	bool is_sent;  // what the input system was told
} touch_button_t;

enum { TB_LEFT, TB_RIGHT, TB_JUMP, TB_DOWN, TB_FIRE, TB_COUNT };

static touch_button_t buttons[TB_COUNT] = {
	[TB_LEFT]  = {INPUT_GAMEPAD_DPAD_LEFT},
	[TB_RIGHT] = {INPUT_GAMEPAD_DPAD_RIGHT},
	[TB_JUMP]  = {INPUT_GAMEPAD_B},          // bound to A_JUMP
	[TB_DOWN]  = {INPUT_GAMEPAD_DPAD_DOWN},  // round pad only; no use in game
	[TB_FIRE]  = {INPUT_GAMEPAD_A},          // bound to A_SHOOT
};

// All sizes in logical pixels

// The game shoots once per press; holding fire repeats it
#define FIRE_REPEAT 0.25   // seconds between shots while fire is held

// CONTROLS_BUTTONS
#define SIDE_MARGIN 16     // keeps clear of rounded screen corners
#define BOTTOM_MARGIN 10
#define MOVE_RADIUS 18
#define MOVE_GAP 8         // between the left and right button
#define MOVE_ZONE_PAD 26   // the move buttons react this far outside
#define JUMP_RADIUS 22
#define FIRE_RADIUS 18
#define FIRE_OFFSET_X -40  // fire button center, relative to jump
#define FIRE_OFFSET_Y -20
#define ACTION_OVERLAP 7   // jump/fire both react this far outside their disc,
                           // so a thumb in between presses both
#define ACTION_REACH 1.6   // a single one still reacts this far out (x radius)

// CONTROLS_ROUND_PAD
#define PAD_RADIUS 30
#define PAD_MARGIN 8
#define PAD_DEADZONE 5     // no direction this close to the center
#define PAD_REACH 1.6      // the pad still reacts this far out (x radius)
#define PAD_FIRE_RADIUS 20
#define PAD_FIRE_MARGIN 14
#define PAD_FIRE_REACH 1.5
// A direction is active when the finger is within 67.5 degrees of its axis, so
// the diagonals press two directions at once (e.g. run right and jump).
#define PAD_DIAGONAL 0.3827 // cos(67.5 deg)

// CONTROLS_CLASSIC
#define CLASSIC_SIZE 30
#define CLASSIC_MARGIN 8
#define CLASSIC_ZONE_WIDTH 46
#define CLASSIC_ZONE_TOP 48

static const rgba_t color_idle    = {{255, 255, 255, 55}};
static const rgba_t color_pressed = {{255, 255, 255, 120}};
static const rgba_t color_glyph   = {{255, 255, 255, 180}};

static float fire_held_time = 0;

bool touch_controls_active(void) {
	#if defined(__ANDROID__)
		return true;
	#else
		return input_touch_seen();
	#endif
}

// Converts a touch position from real pixels to the logical render size. This
// mirrors what render_resize() does with our RENDER_SCALE_MODE; the image is
// anchored to the bottom of the window.
vec2_t touch_controls_to_logical(vec2_t px) {
	vec2i_t window = platform_screen_size();
	float scale = min(window.x / (float)RENDER_WIDTH, window.y / (float)RENDER_HEIGHT);
	if (RENDER_SCALE_MODE == RENDER_SCALE_DISCRETE) {
		scale = max(floor(scale), 0.5);
	}
	float top = window.y - RENDER_HEIGHT * scale;
	return vec2(px.x / scale, (px.y - top) / scale);
}


// -----------------------------------------------------------------------------
// Layout and hit testing

static vec2_t buttons_center(int b) {
	vec2i_t size = render_size();
	float move_y = size.y - BOTTOM_MARGIN - MOVE_RADIUS;
	vec2_t jump = vec2(size.x - SIDE_MARGIN - JUMP_RADIUS, size.y - BOTTOM_MARGIN - JUMP_RADIUS);
	switch (b) {
		case TB_LEFT:  return vec2(SIDE_MARGIN + MOVE_RADIUS, move_y);
		case TB_RIGHT: return vec2(SIDE_MARGIN + MOVE_RADIUS * 3 + MOVE_GAP, move_y);
		case TB_FIRE:  return vec2(jump.x + FIRE_OFFSET_X, jump.y + FIRE_OFFSET_Y);
		default:       return jump;
	}
}

static void buttons_hit_test(vec2_t pos, bool *down) {
	// Movement: one zone around both buttons, split in the middle. Sliding the
	// thumb across switches direction without lifting it.
	vec2_t left = buttons_center(TB_LEFT);
	vec2_t right = buttons_center(TB_RIGHT);
	if (
		pos.x < right.x + MOVE_RADIUS + MOVE_ZONE_PAD &&
		pos.y > left.y - MOVE_RADIUS - MOVE_ZONE_PAD
	) {
		down[pos.x < (left.x + right.x) * 0.5 ? TB_LEFT : TB_RIGHT] = true;
		return;
	}

	float jump_dist = vec2_len(vec2_sub(pos, buttons_center(TB_JUMP)));
	float fire_dist = vec2_len(vec2_sub(pos, buttons_center(TB_FIRE)));
	bool jump = jump_dist < JUMP_RADIUS + ACTION_OVERLAP;
	bool fire = fire_dist < FIRE_RADIUS + ACTION_OVERLAP;
	if (!jump && !fire) {
		// A sloppy thumb gets the nearer button
		float jump_rel = jump_dist / (JUMP_RADIUS * ACTION_REACH);
		float fire_rel = fire_dist / (FIRE_RADIUS * ACTION_REACH);
		jump = jump_rel < 1 && jump_rel <= fire_rel;
		fire = fire_rel < 1 && fire_rel < jump_rel;
	}
	if (jump) { down[TB_JUMP] = true; }
	if (fire) { down[TB_FIRE] = true; }
}

static vec2_t pad_center(void) {
	return vec2(PAD_MARGIN + PAD_RADIUS, render_size().y - PAD_MARGIN - PAD_RADIUS);
}

static vec2_t pad_fire_center(void) {
	vec2i_t size = render_size();
	return vec2(
		size.x - PAD_FIRE_MARGIN - PAD_FIRE_RADIUS,
		size.y - PAD_FIRE_MARGIN - PAD_FIRE_RADIUS
	);
}

static void pad_hit_test(vec2_t pos, bool *down) {
	vec2_t d = vec2_sub(pos, pad_center());
	float len = vec2_len(d);
	if (len < PAD_RADIUS * PAD_REACH) {
		if (len > PAD_DEADZONE) {
			float nx = d.x / len;
			float ny = d.y / len;
			if (nx < -PAD_DIAGONAL) { down[TB_LEFT] = true; }
			if (nx >  PAD_DIAGONAL) { down[TB_RIGHT] = true; }
			if (ny < -PAD_DIAGONAL) { down[TB_JUMP] = true; }
			if (ny >  PAD_DIAGONAL) { down[TB_DOWN] = true; }
		}
		return;
	}

	if (vec2_len(vec2_sub(pos, pad_fire_center())) < PAD_FIRE_RADIUS * PAD_FIRE_REACH) {
		down[TB_FIRE] = true;
	}
}

static void classic_hit_test(vec2_t pos, bool *down) {
	float w = render_size().x;
	if (pos.y < CLASSIC_ZONE_TOP) {
		return;
	}
	if      (pos.x < CLASSIC_ZONE_WIDTH)          { down[TB_LEFT] = true; }
	else if (pos.x < CLASSIC_ZONE_WIDTH * 2)      { down[TB_RIGHT] = true; }
	else if (pos.x >= w - CLASSIC_ZONE_WIDTH)     { down[TB_JUMP] = true; }
	else if (pos.x >= w - CLASSIC_ZONE_WIDTH * 2) { down[TB_FIRE] = true; }
}

static void send(bool *down) {
	for (int i = 0; i < TB_COUNT; i++) {
		if (down[i] != buttons[i].is_sent) {
			buttons[i].is_sent = down[i];
			input_set_button_state(buttons[i].button, down[i] ? 1.0 : 0.0);
		}
	}
}

void touch_controls_release(void) {
	bool down[TB_COUNT] = {0};
	for (int i = 0; i < TB_COUNT; i++) {
		buttons[i].is_down = false;
	}
	fire_held_time = 0;
	send(down);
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
			continue;
		}
		vec2_t pos = touch_controls_to_logical(touches[i].pos);
		switch (g.controls_style) {
			case CONTROLS_ROUND_PAD: pad_hit_test(pos, down); break;
			case CONTROLS_CLASSIC:   classic_hit_test(pos, down); break;
			default:                 buttons_hit_test(pos, down); break;
		}
	}

	for (int i = 0; i < TB_COUNT; i++) {
		buttons[i].is_down = down[i];
	}

	// While fire is held, release it for one frame every FIRE_REPEAT seconds
	// so it gets pressed again.
	if (down[TB_FIRE] && !tap_anywhere) {
		fire_held_time += engine.tick;
		if (fire_held_time >= FIRE_REPEAT) {
			fire_held_time = 0;
			down[TB_FIRE] = false;
		}
	}
	else {
		fire_held_time = 0;
	}

	send(down);
}


// -----------------------------------------------------------------------------
// Drawing. We only have rects to work with, so discs are drawn as one or more
// horizontal runs per pixel row - which also suits the pixel art.

static void draw_rect(float x, float y, float w, float h, rgba_t color) {
	render_draw(vec2(x, y), vec2(w, h), RENDER_NO_TEXTURE, vec2(0, 0), vec2(0, 0), color);
}

static void draw_label(vec2_t center, char *text) {
	font_draw(g.font, vec2(center.x, center.y - 4), text, FONT_ALIGN_CENTER);
}

// Which quarter of the round pad a pixel (relative to the center) belongs to
static int pad_quarter(float dx, float dy) {
	if (fabsf(dx) > fabsf(dy)) {
		return dx < 0 ? TB_LEFT : TB_RIGHT;
	}
	return dy < 0 ? TB_JUMP : TB_DOWN;
}

// With quarters, each quarter is lit by its own pad direction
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

static void buttons_draw(void) {
	static const int radius[TB_COUNT] = {
		[TB_LEFT] = MOVE_RADIUS, [TB_RIGHT] = MOVE_RADIUS,
		[TB_JUMP] = JUMP_RADIUS, [TB_FIRE] = FIRE_RADIUS,
	};
	for (int i = 0; i < TB_COUNT; i++) {
		if (radius[i]) {
			draw_disc(buttons_center(i), radius[i], false, buttons[i].is_down);
		}
	}

	vec2_t left = buttons_center(TB_LEFT);
	vec2_t right = buttons_center(TB_RIGHT);
	draw_arrow(vec2(left.x - 5, left.y), -1, 0, 8);
	draw_arrow(vec2(right.x + 5, right.y), 1, 0, 8);
	draw_label(buttons_center(TB_JUMP), "JUMP");
	draw_label(buttons_center(TB_FIRE), "FIRE");
}

static void pad_draw(void) {
	vec2_t pad = pad_center();
	draw_disc(pad, PAD_RADIUS, true, false);

	float tip = PAD_RADIUS - 7;
	draw_arrow(vec2(pad.x - tip, pad.y), -1,  0, 6);
	draw_arrow(vec2(pad.x + tip, pad.y),  1,  0, 6);
	draw_arrow(vec2(pad.x, pad.y - tip),  0, -1, 6);
	draw_arrow(vec2(pad.x, pad.y + tip),  0,  1, 6);

	vec2_t fire = pad_fire_center();
	draw_disc(fire, PAD_FIRE_RADIUS, false, buttons[TB_FIRE].is_down);
	draw_label(fire, "FIRE");
}

static void classic_draw(void) {
	vec2i_t size = render_size();
	float y = size.y - CLASSIC_SIZE - CLASSIC_MARGIN;
	float inset = (CLASSIC_ZONE_WIDTH - CLASSIC_SIZE) / 2.0;
	struct { int button; float x; char *label; } items[] = {
		{TB_LEFT,  inset, "<"},
		{TB_RIGHT, CLASSIC_ZONE_WIDTH + inset, ">"},
		{TB_FIRE,  size.x - CLASSIC_ZONE_WIDTH * 2 + inset, "FIRE"},
		{TB_JUMP,  size.x - CLASSIC_ZONE_WIDTH + inset, "JUMP"},
	};
	for (int i = 0; i < (int)len(items); i++) {
		bool pressed = buttons[items[i].button].is_down;
		draw_rect(items[i].x, y, CLASSIC_SIZE, CLASSIC_SIZE, pressed ? color_pressed : color_idle);
		draw_label(vec2(items[i].x + CLASSIC_SIZE / 2, y + CLASSIC_SIZE / 2), items[i].label);
	}
}

void touch_controls_draw(void) {
	if (!touch_controls_active()) {
		return;
	}
	switch (g.controls_style) {
		case CONTROLS_ROUND_PAD: pad_draw(); break;
		case CONTROLS_CLASSIC:   classic_draw(); break;
		default:                 buttons_draw(); break;
	}
}
