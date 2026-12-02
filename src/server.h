#ifndef TUNDRA_SERVER_H
#define TUNDRA_SERVER_H

#include <wayland-server-core.h>

#include "anim.h"
#include "clients.h"
#include "colors.h"
#include "desk.h"
#include "head.h"
#include "keys.h"
#include "motion.h"
#include "pointer.h"
#include "prefs.h"
#include "screens.h"
#include "status.h"
#include "wheel.h"

#define FLARE_CARDS 8

struct fills;
struct ring;

struct flare_card {
	int x, y, w, h;
	uint32_t flags;
};
struct tdraw_theme;
struct window;

struct pixbuf;
struct wlr_layer_shell_v1;

struct server {
	struct wl_display *display;
	struct wlr_backend *backend;
	struct wlr_renderer *renderer;
	struct wlr_allocator *allocator;
	struct wlr_output_layout *output_layout;
	struct wlr_scene *scene;
	struct wlr_scene_output_layout *scene_layout;
	struct wlr_scene_tree *backgrounds;
	struct wlr_scene_tree *header_tree;
	struct wlr_scene_tree *canvas[DESK_CANVASES];
	struct wlr_scene_tree *limbo;
	struct wlr_xdg_shell *xdg_shell;
	struct wlr_xdg_decoration_manager_v1 *decorations;
	struct wlr_seat *seat;
	struct wlr_virtual_keyboard_manager_v1 *virtual_keyboards;
	struct wlr_virtual_pointer_manager_v1 *virtual_pointers;
	struct wlr_session *session;
	struct wlr_cursor *cursor;
	struct pointer_conf pconf;
	struct pointer_shapes pshapes;
	struct pixbuf *pbuf[POINTER_SHAPES];
	int phot[POINTER_SHAPES][2], psize, pclient;
	enum pointer_shape pshape;
	struct wlr_cursor_shape_manager_v1 *shape_mgr;
	struct wl_listener set_shape;
	struct wlr_pointer_gestures_v1 *gestures;

	struct wl_list outputs;
	struct wl_list windows;
	struct wl_list popups;
	struct wl_list headers;
	struct wl_listener new_output;
	struct wl_listener new_toplevel;
	struct wl_listener new_popup;
	struct wl_listener new_decoration;
	struct wl_list keyboards;
	struct wl_listener new_input, request_set_cursor, request_set_selection;
	struct wl_listener request_set_primary_selection;
	struct wl_listener new_virtual_keyboard, new_virtual_pointer;
	struct wl_listener cursor_motion, cursor_motion_absolute, cursor_button,
	    cursor_axis, cursor_frame;
	struct wl_listener swipe_begin, swipe_update, swipe_end;
	struct wl_listener pinch_begin, pinch_update, pinch_end;
	struct wl_listener hold_begin, hold_end;
	int input_ready;

	struct desk desk;
	struct prefs prefs;
	struct fixed_canvas fixed[DESK_CANVASES];
	struct fixed_run runs[DESK_CANVASES][FIXED_MAX];
	unsigned int next_id;
	struct keys keys;
	struct window *active;
	int pointer_locked;
	uint32_t swipe_fingers;
	double swipe_dx, swipe_dy;
	struct screens_conf screens;
	int mirror;
	int stopping;

	struct tdraw_theme *theme;
	struct colors colors;
	struct wl_list rings, ghosts;
	struct motion motion;
	struct wl_event_source *motion_timer;
	int view_mode;
	struct wheel_conf wheel;
	uint32_t wheel_lut[WHEEL_LUT];
	double wheel_rot;
	struct anim wheel_speed;
	uint64_t wheel_at, last_input;
	struct wl_event_source *wheel_timer, *wheel_watch;
	int wheel_inotify, wheel_wd, wheel_level;
	struct status status;
	struct fills *fills;
	struct wl_event_source *theme_source, *minute_source;
	int minute_fd;
	char clock[HEAD_TEXT];

	int entry;
	struct wl_client *entry_client;
	struct wl_listener entry_gone;
	struct wlr_session_lock_manager_v1 *lock_mgr;
	struct wlr_session_lock_v1 *lock;
	struct wl_listener new_lock, lock_unlock, lock_destroy, lock_new_surface;
	struct wlr_scene_tree *lock_tree;
	struct wlr_scene_rect *lock_cover;
	int locked;
	struct wl_client *locker;
	struct wl_listener locker_gone;
	struct wl_event_source *relock;
	int lock_shown, lock_cut, curtain_then;
	struct anim curtain;
	uint64_t intro_at, curtain_scale;
	int lid_mode;
	int sleep_after_lock, release_after_lock;
	unsigned int suspends, releases;
	struct wlr_layer_shell_v1 *layer_shell;
	struct wl_listener flare_new_layer;
	struct wlr_scene_tree *flare_tree;
	struct wl_global *flare_global;
	struct wl_client *flare;
	struct wl_listener flare_gone;
	struct wl_resource *flare_res;
	struct fixed_deaths flare_deaths;
	struct wl_event_source *flare_restart;
	unsigned int flare_runs;
	struct wl_list flare_overlays;
	struct flare_card card_next[FLARE_CARDS], card[FLARE_CARDS];
	int ncard_next, card_building, card_ready, ncard, card_dark, flare_kb;
	int flare_line;
	struct wlr_scene_tree *card_tree[FLARE_CARDS];
	struct ring *card_ring[FLARE_CARDS];
	struct wl_event_source *blink_timer;
};

int server_run(char **entry);

void server_arrange(struct server *s, int index);
void server_arrange_all(struct server *s);

void server_canvas_origin(struct server *s, int index, int *x, int *y);

#endif
