CFLAGS = -Wall -Werror -g -O2 -fPIC -pipe `pkg-config --cflags glib-2.0 purple`
LDFLAGS = `pkg-config --libs glib-2.0 purple`
PLUGIN_DIR = `pkg-config --variable=plugindir purple`
DATA_DIR = `pkg-config --variable=datadir purple`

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

libmeshtastic.so: $(CSRC) $(wildcard *.h meshtastic/*.h nanopb/*.h)
	$(CC) $(INCLUDE_PATHS) $(CSRC) -o $@ $(CFLAGS) $(LDFLAGS) -olibmeshtastic.so -shared
clean:
	rm -f *.so *.o
install: libmeshtastic.so
	install -d $(PLUGIN_DIR)
	install -m 644 libmeshtastic.so $(PLUGIN_DIR)
	install -d $(DATA_DIR)/pixmaps/pidgin/emblems/16
	install -m 644 pixmaps/pidgin/emblems/16/meshtastic-signal-0.png $(DATA_DIR)/pixmaps/pidgin/emblems/16
	install -m 644 pixmaps/pidgin/emblems/16/meshtastic-signal-1.png $(DATA_DIR)/pixmaps/pidgin/emblems/16
	install -m 644 pixmaps/pidgin/emblems/16/meshtastic-signal-2.png $(DATA_DIR)/pixmaps/pidgin/emblems/16
	install -m 644 pixmaps/pidgin/emblems/16/meshtastic-signal-3.png $(DATA_DIR)/pixmaps/pidgin/emblems/16
	install -m 644 pixmaps/pidgin/emblems/16/meshtastic-signal-4.png $(DATA_DIR)/pixmaps/pidgin/emblems/16
	install -d $(DATA_DIR)/pixmaps/pidgin/protocols/16
	install -m 644 pixmaps/pidgin/protocols/16/meshtastic.png $(DATA_DIR)/pixmaps/pidgin/protocols/16/meshtastic.png
	install -d $(DATA_DIR)/pixmaps/pidgin/protocols/22
	install -m 644 pixmaps/pidgin/protocols/22/meshtastic.png $(DATA_DIR)/pixmaps/pidgin/protocols/22/meshtastic.png
	install -d $(DATA_DIR)/pixmaps/pidgin/protocols/48
	install -m 644 pixmaps/pidgin/protocols/48/meshtastic.png $(DATA_DIR)/pixmaps/pidgin/protocols/48/meshtastic.png

.PHONY: all clean install test test-sanitize
TEST_FLAGS = -std=c99 -Wall -Wextra -Werror -g $(shell pkg-config --cflags glib-2.0) -I.
TEST_LIBS = $(shell pkg-config --libs glib-2.0) -lm
TEST_SRC = tests/test_core.c mt_safety.c mt_framing.c mt_pending.c

tests/test_core: $(TEST_SRC) mt_safety.h mt_framing.h
	$(CC) $(TEST_FLAGS) $(TEST_SRC) -o $@ $(TEST_LIBS)
test: tests/test_core
	./tests/test_core
test-sanitize:
	$(CC) $(TEST_FLAGS) -fsanitize=address,undefined -fno-omit-frame-pointer $(TEST_SRC) -o tests/test_core-sanitize $(TEST_LIBS)
	ASAN_OPTIONS=detect_leaks=1 ./tests/test_core-sanitize
