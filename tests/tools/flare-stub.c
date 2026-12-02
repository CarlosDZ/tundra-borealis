#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <unistd.h>
#include <wayland-client.h>

#include "tundra-flare-v1-client-protocol.h"
#include "wlr-layer-shell-unstable-v1-client-protocol.h"

static struct wl_compositor *compositor;
static struct wl_shm *shm;
static struct wl_seat *seat;
static struct zwlr_layer_shell_v1 *shell;
static struct tundra_flare_v1 *flare;
static struct wl_surface *surface;
static struct zwlr_layer_surface_v1 *layer;
static int width = 200, height = 60, closed;

static void say(const char *fmt, unsigned v) {
	printf(fmt, v);
	printf("\n");
	fflush(stdout);
}

static void on_global(void *d, struct wl_registry *r, uint32_t name,
                      const char *iface, uint32_t version) {
	(void)d, (void)version;
	if (!strcmp(iface, wl_compositor_interface.name))
		compositor = wl_registry_bind(r, name, &wl_compositor_interface, 4);
	else if (!strcmp(iface, wl_shm_interface.name))
		shm = wl_registry_bind(r, name, &wl_shm_interface, 1);
	else if (!strcmp(iface, wl_seat_interface.name) && !seat)
		seat = wl_registry_bind(r, name, &wl_seat_interface, 5);
	else if (!strcmp(iface, zwlr_layer_shell_v1_interface.name))
		shell = wl_registry_bind(r, name, &zwlr_layer_shell_v1_interface, 4);
	else if (!strcmp(iface, tundra_flare_v1_interface.name))
		flare = wl_registry_bind(r, name, &tundra_flare_v1_interface,
		                         version < 2 ? version : 2);
}

static void on_global_remove(void *d, struct wl_registry *r, uint32_t name) {
	(void)d, (void)r, (void)name;
}

static const struct wl_registry_listener registry_listener = {on_global,
                                                              on_global_remove};

static int focused;

static void send_cards(void) {
	const char *spec = getenv("FLARE_STUB_CARDS");
	int x, y, w, h, n;
	unsigned flags;
	if (!spec || wl_proxy_get_version((struct wl_proxy *)flare) < 2)
		return;
	for (int i = 0;
	     sscanf(spec, "%d %d %d %d %u%n", &x, &y, &w, &h, &flags, &n) == 5;
	     i++) {
		if (i == 0 && focused)
			flags |= TUNDRA_FLARE_V1_CARD_FLAGS_FOCUSED;
		tundra_flare_v1_card(flare, x, y, w, h, flags);
		spec += n;
		while (*spec == ',' || *spec == ' ')
			spec++;
	}
	tundra_flare_v1_cards_done(flare);
}

static void draw(void) {
	int stride = width * 4, size = stride * height;
	int fd = memfd_create("flare-stub", MFD_CLOEXEC);
	if (fd < 0 || ftruncate(fd, size) < 0)
		return;
	uint32_t *px =
	    mmap(NULL, (size_t)size, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
	for (int i = 0; px != MAP_FAILED && i < width * height; i++)
		px[i] = 0xffff8800;
	if (px != MAP_FAILED)
		munmap(px, (size_t)size);
	struct wl_shm_pool *pool = wl_shm_create_pool(shm, fd, size);
	struct wl_buffer *b = wl_shm_pool_create_buffer(
	    pool, 0, width, height, stride, WL_SHM_FORMAT_ARGB8888);
	wl_shm_pool_destroy(pool);
	close(fd);
	wl_surface_attach(surface, b, 0, 0);
	wl_surface_damage_buffer(surface, 0, 0, width, height);
	send_cards();
	wl_surface_commit(surface);
}

static void layer_configure(void *d, struct zwlr_layer_surface_v1 *l,
                            uint32_t serial, uint32_t w, uint32_t h) {
	(void)d;
	if (w)
		width = (int)w;
	if (h)
		height = (int)h;
	zwlr_layer_surface_v1_ack_configure(l, serial);
	draw();
}

static void layer_closed(void *d, struct zwlr_layer_surface_v1 *l) {
	(void)d, (void)l;
	closed = 1;
}

static const struct zwlr_layer_surface_v1_listener layer_listener = {
    layer_configure, layer_closed};

static void on_attend(void *d, struct tundra_flare_v1 *f) {
	(void)d, (void)f;
	say("attend%.0u", 0);
	zwlr_layer_surface_v1_set_keyboard_interactivity(
	    layer, ZWLR_LAYER_SURFACE_V1_KEYBOARD_INTERACTIVITY_EXCLUSIVE);
	focused = 1;
	send_cards();
	wl_surface_commit(surface);
}

static void on_locked(void *d, struct tundra_flare_v1 *f, uint32_t locked) {
	(void)d, (void)f;
	say("locked %u", locked);
}

static void on_line(void *d, struct tundra_flare_v1 *f, int32_t line) {
	(void)d, (void)f;
	say("line %u", (unsigned)line);
}

static const struct tundra_flare_v1_listener flare_listener = {
    on_attend, on_locked, on_line};

static void kb_keymap(void *d, struct wl_keyboard *k, uint32_t f, int32_t fd,
                      uint32_t s) {
	(void)d, (void)k, (void)f, (void)s;
	close(fd);
}
static void kb_enter(void *d, struct wl_keyboard *k, uint32_t s,
                     struct wl_surface *sf, struct wl_array *a) {
	(void)d, (void)k, (void)s, (void)a;
	if (sf == surface)
		say("keyboard%.0u", 0);
}
static void kb_leave(void *d, struct wl_keyboard *k, uint32_t s,
                     struct wl_surface *sf) {
	(void)d, (void)k, (void)s, (void)sf;
}
static void kb_key(void *d, struct wl_keyboard *k, uint32_t s, uint32_t t,
                   uint32_t key, uint32_t state) {
	(void)d, (void)k, (void)s, (void)t;
	if (state != WL_KEYBOARD_KEY_STATE_PRESSED)
		return;
	say("key %u", key);
	if (key == 1) {
		zwlr_layer_surface_v1_set_keyboard_interactivity(
		    layer, ZWLR_LAYER_SURFACE_V1_KEYBOARD_INTERACTIVITY_NONE);
		focused = 0;
		send_cards();
		wl_surface_commit(surface);
	}
}
static void kb_mods(void *d, struct wl_keyboard *k, uint32_t s, uint32_t a,
                    uint32_t b, uint32_t c, uint32_t g) {
	(void)d, (void)k, (void)s, (void)a, (void)b, (void)c, (void)g;
}
static void kb_repeat(void *d, struct wl_keyboard *k, int32_t r, int32_t de) {
	(void)d, (void)k, (void)r, (void)de;
}
static const struct wl_keyboard_listener kb_listener = {
    kb_keymap, kb_enter, kb_leave, kb_key, kb_mods, kb_repeat};

int main(void) {
	struct wl_display *dpy = wl_display_connect(NULL);
	if (!dpy) {
		fprintf(stderr, "flare-stub: no display\n");
		return 1;
	}
	struct wl_registry *reg = wl_display_get_registry(dpy);
	wl_registry_add_listener(reg, &registry_listener, NULL);
	wl_display_roundtrip(dpy);
	say("shell %u", shell != NULL);
	say("flare %u", flare != NULL);
	if (!shell || !flare || !compositor || !shm)
		return 1;
	tundra_flare_v1_add_listener(flare, &flare_listener, NULL);
	if (seat)
		wl_keyboard_add_listener(wl_seat_get_keyboard(seat), &kb_listener,
		                         NULL);
	surface = wl_compositor_create_surface(compositor);
	layer = zwlr_layer_shell_v1_get_layer_surface(
	    shell, surface, NULL, ZWLR_LAYER_SHELL_V1_LAYER_OVERLAY, "flare");
	zwlr_layer_surface_v1_add_listener(layer, &layer_listener, NULL);
	zwlr_layer_surface_v1_set_size(layer, (uint32_t)width, (uint32_t)height);
	zwlr_layer_surface_v1_set_anchor(layer,
	                                 ZWLR_LAYER_SURFACE_V1_ANCHOR_TOP |
	                                     ZWLR_LAYER_SURFACE_V1_ANCHOR_RIGHT);
	wl_surface_commit(surface);
	while (!closed && wl_display_dispatch(dpy) >= 0)
		;
	return 0;
}
