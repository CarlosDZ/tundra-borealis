#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <time.h>
#include <unistd.h>
#include <wayland-client.h>

#include "ext-session-lock-v1-client-protocol.h"

#define OUTPUTS 8

static struct wl_compositor *compositor;
static struct wl_shm *shm;
static struct ext_session_lock_manager_v1 *manager;
static struct wl_output *outputs[OUTPUTS];
static int noutputs, locked, finished;

static void on_global(void *d, struct wl_registry *r, uint32_t name,
                      const char *iface, uint32_t version) {
	(void)d, (void)version;
	if (!strcmp(iface, wl_compositor_interface.name))
		compositor = wl_registry_bind(r, name, &wl_compositor_interface, 4);
	else if (!strcmp(iface, wl_shm_interface.name))
		shm = wl_registry_bind(r, name, &wl_shm_interface, 1);
	else if (!strcmp(iface, wl_output_interface.name) && noutputs < OUTPUTS)
		outputs[noutputs++] =
		    wl_registry_bind(r, name, &wl_output_interface, 1);
	else if (!strcmp(iface, ext_session_lock_manager_v1_interface.name))
		manager = wl_registry_bind(r, name,
		                           &ext_session_lock_manager_v1_interface, 1);
}

static void on_global_remove(void *d, struct wl_registry *r, uint32_t name) {
	(void)d, (void)r, (void)name;
}

static const struct wl_registry_listener registry_listener = {on_global,
                                                              on_global_remove};

static void on_locked(void *d, struct ext_session_lock_v1 *l) {
	(void)d, (void)l;
	locked = 1;
	printf("locked\n");
	fflush(stdout);
}

static void on_finished(void *d, struct ext_session_lock_v1 *l) {
	(void)d, (void)l;
	finished = 1;
}

static const struct ext_session_lock_v1_listener lock_listener = {on_locked,
                                                                  on_finished};

static void configure(void *d, struct ext_session_lock_surface_v1 *ls,
                      uint32_t serial, uint32_t w, uint32_t h) {
	struct wl_surface *surface = d;
	ext_session_lock_surface_v1_ack_configure(ls, serial);
	int stride = (int)w * 4, size = stride * (int)h;
	int fd = memfd_create("locker", MFD_CLOEXEC);
	if (fd < 0 || ftruncate(fd, size) < 0)
		exit(1);
	struct wl_shm_pool *pool = wl_shm_create_pool(shm, fd, size);
	struct wl_buffer *b = wl_shm_pool_create_buffer(
	    pool, 0, (int)w, (int)h, stride, WL_SHM_FORMAT_XRGB8888);
	wl_shm_pool_destroy(pool);
	close(fd);
	wl_surface_attach(surface, b, 0, 0);
	wl_surface_commit(surface);
}

static const struct ext_session_lock_surface_v1_listener surface_listener = {
    configure};

static long long now_ms(void) {
	struct timespec t;
	clock_gettime(CLOCK_MONOTONIC, &t);
	return (long long)t.tv_sec * 1000 + t.tv_nsec / 1000000;
}

int main(int argc, char **argv) {
	if (argc < 2 || argc > 3 || (argc == 3 && strcmp(argv[2], "die"))) {
		fprintf(stderr, "usage: locker milliseconds [die]\n");
		return 2;
	}
	struct wl_display *dpy = wl_display_connect(NULL);
	if (!dpy)
		return 1;
	struct wl_registry *r = wl_display_get_registry(dpy);
	wl_registry_add_listener(r, &registry_listener, NULL);
	wl_display_roundtrip(dpy);
	if (!manager) {
		printf("nolock\n");
		return 1;
	}
	struct ext_session_lock_v1 *lock =
	    ext_session_lock_manager_v1_lock(manager);
	ext_session_lock_v1_add_listener(lock, &lock_listener, NULL);
	for (int i = 0; i < noutputs; i++) {
		struct wl_surface *s = wl_compositor_create_surface(compositor);
		struct ext_session_lock_surface_v1 *ls =
		    ext_session_lock_v1_get_lock_surface(lock, s, outputs[i]);
		ext_session_lock_surface_v1_add_listener(ls, &surface_listener, s);
	}
	long long end = now_ms() + atoi(argv[1]);
	while (!finished && now_ms() < end) {
		wl_display_flush(dpy);
		struct pollfd p = {wl_display_get_fd(dpy), POLLIN, 0};
		if (poll(&p, 1, 50) > 0 && wl_display_dispatch(dpy) < 0)
			return 1;
		wl_display_dispatch_pending(dpy);
	}
	if (finished) {
		printf("finished\n");
		return 1;
	}
	if (argc == 3) {
		printf("dying\n");
		fflush(stdout);
		_exit(0);
	}
	ext_session_lock_v1_unlock_and_destroy(lock);
	wl_display_roundtrip(dpy);
	printf("unlocked\n");
	return 0;
}
