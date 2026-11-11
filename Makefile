CC ?= cc
PKG_CONFIG ?= pkg-config
CFLAGS ?= -g -O2
CPPFLAGS += $(shell $(PKG_CONFIG) --cflags glib-2.0 purple)
CFLAGS += -Wall -Wextra -Werror -fPIC
LDLIBS += $(shell $(PKG_CONFIG) --libs glib-2.0 purple) -lm
PLUGIN_DIR ?= $(shell $(PKG_CONFIG) --variable=plugindir purple)
DATA_DIR ?= $(shell $(PKG_CONFIG) --variable=datadir purple)
.DEFAULT_GOAL := all

include  ./nanopb/extra/nanopb.mk


##
## INCLUDE PATHS
##
INCLUDE_PATHS += \
        -I. \
        -I$(NANOPB_DIR)

##
##  SOURCES, OBJECTS
##
CSRC =	\
meshtastic/mesh.pb.c \
meshtastic/telemetry.pb.c \
meshtastic/config.pb.c \
meshtastic/channel.pb.c \
meshtastic/xmodem.pb.c \
meshtastic/device_ui.pb.c \
meshtastic/module_config.pb.c \
meshtastic/admin.pb.c \
meshtastic/connection_status.pb.c \
$(NANOPB_DIR)/pb_encode.c \
$(NANOPB_DIR)/pb_decode.c \
$(NANOPB_DIR)/pb_common.c \
mt_pending.c \
mt_framing.c \
mt_safety.c \
mtstrings.c \
meshtastic.c

all: libmeshtastic.so

libmeshtastic.so: $(CSRC) $(wildcard *.h meshtastic/*.h nanopb/*.h)
	$(CC) $(CPPFLAGS) $(INCLUDE_PATHS) $(CFLAGS) $(CSRC) $(LDFLAGS) -shared -o $@ $(LDLIBS)
clean:
	rm -f libmeshtastic.so libmeshtastic.dll pidgin-meshtastic-setup.exe *.o tests/test_core tests/test_plugin tests/test_core-sanitize tests/test_plugin-sanitize
install: libmeshtastic.so
	install -d "$(DESTDIR)$(PLUGIN_DIR)"
	install -m 644 libmeshtastic.so "$(DESTDIR)$(PLUGIN_DIR)"
	install -d "$(DESTDIR)$(DATA_DIR)/pixmaps/pidgin/emblems/16"
	install -m 644 pixmaps/pidgin/emblems/16/meshtastic-signal-0.png "$(DESTDIR)$(DATA_DIR)/pixmaps/pidgin/emblems/16"
	install -m 644 pixmaps/pidgin/emblems/16/meshtastic-signal-1.png "$(DESTDIR)$(DATA_DIR)/pixmaps/pidgin/emblems/16"
	install -m 644 pixmaps/pidgin/emblems/16/meshtastic-signal-2.png "$(DESTDIR)$(DATA_DIR)/pixmaps/pidgin/emblems/16"
	install -m 644 pixmaps/pidgin/emblems/16/meshtastic-signal-3.png "$(DESTDIR)$(DATA_DIR)/pixmaps/pidgin/emblems/16"
	install -m 644 pixmaps/pidgin/emblems/16/meshtastic-signal-4.png "$(DESTDIR)$(DATA_DIR)/pixmaps/pidgin/emblems/16"
	install -d "$(DESTDIR)$(DATA_DIR)/pixmaps/pidgin/protocols/16"
	install -m 644 pixmaps/pidgin/protocols/16/meshtastic.png "$(DESTDIR)$(DATA_DIR)/pixmaps/pidgin/protocols/16/meshtastic.png"
	install -d "$(DESTDIR)$(DATA_DIR)/pixmaps/pidgin/protocols/22"
	install -m 644 pixmaps/pidgin/protocols/22/meshtastic.png "$(DESTDIR)$(DATA_DIR)/pixmaps/pidgin/protocols/22/meshtastic.png"
	install -d "$(DESTDIR)$(DATA_DIR)/pixmaps/pidgin/protocols/48"
	install -m 644 pixmaps/pidgin/protocols/48/meshtastic.png "$(DESTDIR)$(DATA_DIR)/pixmaps/pidgin/protocols/48/meshtastic.png"

.PHONY: all clean install test test-sanitize
TEST_FLAGS = -std=c99 -Wall -Wextra -Werror -g $(shell pkg-config --cflags glib-2.0) -I.
TEST_LIBS = $(shell pkg-config --libs glib-2.0) -lm
TEST_SRC = tests/test_core.c mt_safety.c mt_framing.c mt_pending.c

tests/test_core: $(TEST_SRC) mt_safety.h mt_framing.h mt_pending.h
	$(CC) $(TEST_FLAGS) $(TEST_SRC) -o $@ $(TEST_LIBS)

PLUGIN_TEST_SRC = tests/test_plugin.c $(filter-out meshtastic.c,$(CSRC))
PLUGIN_TEST_FLAGS = -std=c99 -Wall -Wextra -Werror -g $(shell pkg-config --cflags purple) $(INCLUDE_PATHS)
PLUGIN_TEST_LIBS = $(shell pkg-config --libs purple) -lm
PLUGIN_TEST_WRAP = -Wl,--wrap=purple_blist_get_root,--wrap=purple_request_close_with_handle,--wrap=purple_connection_error_reason,--wrap=purple_notify_message
tests/test_plugin: $(PLUGIN_TEST_SRC) meshtastic.c $(wildcard *.h)
	$(CC) $(PLUGIN_TEST_FLAGS) $(PLUGIN_TEST_SRC) -o $@ $(PLUGIN_TEST_LIBS) $(PLUGIN_TEST_WRAP)
test: tests/test_core tests/test_plugin
	./tests/test_core
	./tests/test_plugin

test-sanitize:
	$(CC) $(TEST_FLAGS) -fsanitize=address,undefined -fno-omit-frame-pointer $(TEST_SRC) -o tests/test_core-sanitize $(TEST_LIBS)
	ASAN_OPTIONS=detect_leaks=1 ./tests/test_core-sanitize
	$(CC) $(PLUGIN_TEST_FLAGS) -fsanitize=address,undefined -fno-omit-frame-pointer $(PLUGIN_TEST_SRC) -o tests/test_plugin-sanitize $(PLUGIN_TEST_LIBS) $(PLUGIN_TEST_WRAP)
	ASAN_OPTIONS=detect_leaks=1 ./tests/test_plugin-sanitize

.PHONY: test-valgrind analyze
test-valgrind: tests/test_core tests/test_plugin
	valgrind --leak-check=full --errors-for-leak-kinds=definite,indirect --error-exitcode=1 ./tests/test_core
	valgrind --leak-check=full --errors-for-leak-kinds=definite,indirect --error-exitcode=1 ./tests/test_plugin
analyze:
	clang --analyze -fno-caret-diagnostics -Xanalyzer -analyzer-werror $(CPPFLAGS) $(INCLUDE_PATHS) meshtastic.c mt_safety.c mt_framing.c mt_pending.c mtstrings.c
