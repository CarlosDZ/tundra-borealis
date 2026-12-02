CC = gcc
PKG_CONFIG ?= pkg-config
VERSION = $(shell grep '^version=' metapkg | cut -d= -f2)

TUNDRA_PKGS = wlroots-0.20 wayland-server xkbcommon libinput pixman-1 libsystemd

TUNDRA_BOREALIS_DIR ?= /etc/tundra/borealis

TUNDRA_STD  = -std=c11
TUNDRA_DEFS = -D_GNU_SOURCE -DWLR_USE_UNSTABLE \
              -DTUNDRA_BOREALIS_VERSION=\"$(VERSION)\" \
              -DTUNDRA_BOREALIS_DIR=\"$(TUNDRA_BOREALIS_DIR)\" \
              -DTUNDRA_BOREALIS_ART=\"$(ART_DIR)\"
TUNDRA_INC  = -Isrc
TUNDRA_LIBS = -ltundra-draw -ltundra-conf
TUNDRA_WL_CFLAGS = $(shell $(PKG_CONFIG) --cflags $(TUNDRA_PKGS))
TUNDRA_WL_LIBS   = $(shell $(PKG_CONFIG) --libs $(TUNDRA_PKGS))

CONF_DEV ?= $(wildcard ../tundra-libconf)
DRAW_DEV ?= $(wildcard ../tundra-libdraw)
TOA_DEV ?= $(wildcard ../tundra-libtoa)
DEV_BUILDS   = $(foreach d,$(CONF_DEV) $(DRAW_DEV) $(TOA_DEV),$(abspath $(d))/build)
TUNDRA_INC  += $(foreach d,$(CONF_DEV) $(DRAW_DEV),-I$(d)/include)
TUNDRA_LIBS := $(DEV_BUILDS:%=-L%) $(TUNDRA_LIBS)
TEST_RPATH   = $(DEV_BUILDS:%=-Wl,-rpath,%)
empty :=
TEST_ENV = $(if $(DEV_BUILDS),LD_LIBRARY_PATH=$(subst $(empty) ,:,$(strip $(DEV_BUILDS))))

CFLAGS ?= -Wall -Wextra -O2

TARGET = tundra-borealis

TOA ?= toa
ifneq ($(TOA_DEV),)
TOA = $(TEST_ENV) $(abspath $(TOA_DEV))/build/toa
endif
ART_DIR = $(PREFIX)/share/tundra/borealis/art

BUILD = build
WAYLAND_SCANNER ?= wayland-scanner
SERVER_PROTO = $(BUILD)/protocols
SERVER_XML = $(wildcard protocols/*.xml)
SERVER_PROTO_HDRS = $(SERVER_XML:protocols/%.xml=$(SERVER_PROTO)/%-protocol.h)
SERVER_PROTO_SRCS = $(SERVER_XML:protocols/%.xml=$(SERVER_PROTO)/%-protocol.c) \
                    $(SERVER_PROTO)/xdg-shell-protocol.c
SERVER_PROTO_OBJS = $(SERVER_PROTO_SRCS:.c=.o)
TUNDRA_INC += -I$(SERVER_PROTO)
SRCS = $(wildcard src/*.c)
HDRS = $(wildcard src/*.h)
OBJS = $(SRCS:src/%.c=$(BUILD)/%.o)
DEPS = $(OBJS:.o=.d)

ART = $(patsubst data/art/%.toas,$(BUILD)/art/%.toa,\
      $(wildcard data/art/*.toas data/art/*/*.toas)) \
      $(BUILD)/art/cursor.shapes

all: $(TARGET) $(ART)

$(TARGET): $(OBJS) $(SERVER_PROTO_OBJS)
	$(CC) $(CFLAGS) $(LDFLAGS) -o $@ $(OBJS) $(SERVER_PROTO_OBJS) $(TUNDRA_LIBS) \
		$(TUNDRA_WL_LIBS)

$(SERVER_PROTO)/%-protocol.h: protocols/%.xml
	@mkdir -p $(dir $@)
	$(WAYLAND_SCANNER) server-header $< $@

$(SERVER_PROTO)/%-protocol.c: protocols/%.xml
	@mkdir -p $(dir $@)
	$(WAYLAND_SCANNER) private-code $< $@

$(SERVER_PROTO)/xdg-shell-protocol.c:
	@mkdir -p $(dir $@)
	$(WAYLAND_SCANNER) private-code $(XDG_SHELL_XML) $@

$(SERVER_PROTO)/%-protocol.o: $(SERVER_PROTO)/%-protocol.c
	$(CC) $(CPPFLAGS) $(CFLAGS) $(TUNDRA_WL_CFLAGS) -c $< -o $@

$(BUILD)/art/cursor.shapes: data/art/cursor.shapes
	@mkdir -p $(dir $@)
	cp $< $@

$(BUILD)/art/%.toa: data/art/%.toas
	@mkdir -p $(dir $@)
	$(TOA) build $< -o $@

$(BUILD)/%.o: src/%.c
	@mkdir -p $(dir $@)
	$(CC) $(TUNDRA_STD) $(CPPFLAGS) $(CFLAGS) $(TUNDRA_INC) $(TUNDRA_WL_CFLAGS) \
		$(TUNDRA_DEFS) -MMD -MP -c $< -o $@

-include $(DEPS)

$(OBJS): Makefile metapkg | $(SERVER_PROTO_HDRS)

clean:
	rm -rf $(BUILD) $(TARGET)

TEST_BUILD = $(BUILD)/test
TEST_BIN = $(TEST_BUILD)/tundra-borealis
TEST_TOOLS = $(patsubst tests/tools/%.c,$(TEST_BUILD)/tools/%,$(wildcard tests/tools/*.c))
TEST_DEFS = -D_GNU_SOURCE -DWLR_USE_UNSTABLE -DTUNDRA_BOREALIS_TEST \
            -DTUNDRA_BOREALIS_VERSION=\"$(VERSION)-test\" \
            -DTUNDRA_BOREALIS_DIR=\"$(TUNDRA_BOREALIS_DIR)\"

$(TEST_BIN): FORCE $(SERVER_PROTO_HDRS) $(SERVER_PROTO_SRCS)
	@mkdir -p $(dir $@)
	$(CC) $(TUNDRA_STD) $(CFLAGS) $(TUNDRA_INC) $(TUNDRA_WL_CFLAGS) $(TEST_DEFS) \
		-o $@ $(SRCS) $(SERVER_PROTO_SRCS) $(TUNDRA_LIBS) $(TUNDRA_WL_LIBS) \
		$(TEST_RPATH)

TEST_PROTO = $(TEST_BUILD)/protocols
XDG_SHELL_XML = $(shell $(PKG_CONFIG) --variable=pkgdatadir wayland-protocols)/stable/xdg-shell/xdg-shell.xml
TOOL_CFLAGS = $(shell $(PKG_CONFIG) --cflags wayland-client)
TOOL_LIBS = $(shell $(PKG_CONFIG) --libs wayland-client)

$(TEST_PROTO)/xdg-shell-client-protocol.h:
	@mkdir -p $(dir $@)
	$(WAYLAND_SCANNER) client-header $(XDG_SHELL_XML) $@

$(TEST_PROTO)/xdg-shell-protocol.c:
	@mkdir -p $(dir $@)
	$(WAYLAND_SCANNER) private-code $(XDG_SHELL_XML) $@

PRIMARY_XML = $(shell $(PKG_CONFIG) --variable=pkgdatadir wayland-protocols)/unstable/primary-selection/primary-selection-unstable-v1.xml

$(TEST_PROTO)/primary-selection-unstable-v1-client-protocol.h:
	@mkdir -p $(dir $@)
	$(WAYLAND_SCANNER) client-header $(PRIMARY_XML) $@

$(TEST_PROTO)/primary-selection-unstable-v1-protocol.c:
	@mkdir -p $(dir $@)
	$(WAYLAND_SCANNER) private-code $(PRIMARY_XML) $@

$(TEST_BUILD)/tools/client: tests/tools/client.c \
		$(TEST_PROTO)/xdg-shell-client-protocol.h $(TEST_PROTO)/xdg-shell-protocol.c \
		$(TEST_PROTO)/primary-selection-unstable-v1-client-protocol.h \
		$(TEST_PROTO)/primary-selection-unstable-v1-protocol.c
	@mkdir -p $(dir $@)
	$(CC) $(TUNDRA_STD) $(CFLAGS) -I$(TEST_PROTO) $(TOOL_CFLAGS) -o $@ $< \
		$(TEST_PROTO)/xdg-shell-protocol.c \
		$(TEST_PROTO)/primary-selection-unstable-v1-protocol.c $(TOOL_LIBS)

LOCK_XML = $(shell $(PKG_CONFIG) --variable=pkgdatadir wayland-protocols)/staging/ext-session-lock/ext-session-lock-v1.xml

$(TEST_PROTO)/ext-session-lock-v1-client-protocol.h:
	@mkdir -p $(dir $@)
	$(WAYLAND_SCANNER) client-header $(LOCK_XML) $@

$(TEST_PROTO)/ext-session-lock-v1-protocol.c:
	@mkdir -p $(dir $@)
	$(WAYLAND_SCANNER) private-code $(LOCK_XML) $@

$(TEST_BUILD)/tools/locker: tests/tools/locker.c \
		$(TEST_PROTO)/ext-session-lock-v1-client-protocol.h \
		$(TEST_PROTO)/ext-session-lock-v1-protocol.c
	@mkdir -p $(dir $@)
	$(CC) $(TUNDRA_STD) $(CFLAGS) -D_GNU_SOURCE -I$(TEST_PROTO) $(TOOL_CFLAGS) \
		-o $@ $< $(TEST_PROTO)/ext-session-lock-v1-protocol.c $(TOOL_LIBS)

$(TEST_PROTO)/%-client-protocol.h: protocols/%.xml
	@mkdir -p $(dir $@)
	$(WAYLAND_SCANNER) client-header $< $@

$(TEST_PROTO)/%-protocol.c: protocols/%.xml
	@mkdir -p $(dir $@)
	$(WAYLAND_SCANNER) private-code $< $@

STUB_PROTOS = tundra-flare-v1 wlr-layer-shell-unstable-v1
$(TEST_BUILD)/tools/flare-stub: tests/tools/flare-stub.c \
		$(STUB_PROTOS:%=$(TEST_PROTO)/%-client-protocol.h) \
		$(STUB_PROTOS:%=$(TEST_PROTO)/%-protocol.c) \
		$(TEST_PROTO)/xdg-shell-client-protocol.h $(TEST_PROTO)/xdg-shell-protocol.c
	@mkdir -p $(dir $@)
	$(CC) $(TUNDRA_STD) $(CFLAGS) -D_GNU_SOURCE -I$(TEST_PROTO) $(TOOL_CFLAGS) \
		-o $@ $< $(STUB_PROTOS:%=$(TEST_PROTO)/%-protocol.c) \
		$(TEST_PROTO)/xdg-shell-protocol.c $(TOOL_LIBS)

$(TEST_BUILD)/tools/%: tests/tools/%.c
	@mkdir -p $(dir $@)
	$(CC) $(TUNDRA_STD) $(CFLAGS) -D_GNU_SOURCE -o $@ $<

UNIT_FLAGS = -g -fsanitize=address,undefined -fno-omit-frame-pointer
UNIT_TESTS = $(patsubst tests/unit/%.c,$(TEST_BUILD)/unit/%,$(wildcard tests/unit/*.c))

$(TEST_BUILD)/unit/%: tests/unit/%.c tests/unit/test.h $(SRCS) $(HDRS)
	@mkdir -p $(dir $@)
	$(CC) $(TUNDRA_STD) $(CFLAGS) $(UNIT_FLAGS) $(TUNDRA_INC) -Itests/unit \
		$(TEST_DEFS) -o $@ $< $(TUNDRA_LIBS) -lm $(TEST_RPATH)

check-unit: $(UNIT_TESTS)
	@rc=0; for t in $(UNIT_TESTS); do echo "# $$t"; $(TEST_ENV) $$t || rc=1; done; \
		exit $$rc

check: check-unit $(TEST_BIN) $(TEST_TOOLS) $(ART)
	@$(TEST_ENV) sh tests/wl/run.sh

FORCE:

.PHONY: all install uninstall clean check check-unit FORCE

PREFIX ?= /usr
DESTDIR ?=

install: $(TARGET) $(ART)
	install -Dm755 $(TARGET) $(DESTDIR)$(PREFIX)/bin/$(TARGET)
	for f in $(ART); do \
		install -Dm644 $$f $(DESTDIR)$(ART_DIR)/$${f#$(BUILD)/art/} || exit 1; \
	done
	install -Dm644 LICENSE $(DESTDIR)$(PREFIX)/share/licenses/$(TARGET)/LICENSE

uninstall:
	rm -f $(DESTDIR)$(PREFIX)/bin/$(TARGET)
	rm -rf $(DESTDIR)$(PREFIX)/share/licenses/$(TARGET)
	rm -rf $(DESTDIR)$(PREFIX)/share/tundra/borealis
