CC      := gcc
CFLAGS  := -std=c11 -O2 -Wall -Wextra -Werror -D_POSIX_C_SOURCE=200809L -Isrc
GTK_INC := -I/usr/include/gtk-4.0 -I/usr/include/glib-2.0 -I/usr/lib/x86_64-linux-gnu/glib-2.0/include \
           -I/usr/include/pango-1.0 -I/usr/include/harfbuzz -I/usr/include/cairo \
           -I/usr/include/gdk-pixbuf-2.0 -I/usr/include/graphene-1.0 \
           -I/usr/lib/x86_64-linux-gnu/graphene-1.0/include
LDFLAGS := -lssl -lcrypto -lz -lpthread
GTK_LIB := -lgtk-4 -lcairo -lgio-2.0 -lgobject-2.0 -lglib-2.0

BUILD_DIR := build
SRCS := src/ws_tls.c src/pb.c src/noise.c src/wabinary.c src/signal_wa.c src/store.c src/qrcodegen.c src/ui_gtk.c src/main.c
OBJS := $(patsubst src/%.c,$(BUILD_DIR)/%.o,$(SRCS))

TEST_SRCS := tests/test_core.c src/pb.c src/noise.c src/wabinary.c src/signal_wa.c src/store.c
TEST_OBJS := $(BUILD_DIR)/tests/test_core.o $(BUILD_DIR)/pb.o $(BUILD_DIR)/noise.o $(BUILD_DIR)/wabinary.o $(BUILD_DIR)/signal_wa.o $(BUILD_DIR)/store.o $(BUILD_DIR)/ws_tls.o

.PHONY: all clean test

all: $(BUILD_DIR)/wa_baileys

$(BUILD_DIR)/wa_baileys: $(OBJS)
	@mkdir -p $(BUILD_DIR)
	$(CC) $(CFLAGS) -o $@ $^ $(LDFLAGS) $(GTK_LIB)

$(BUILD_DIR)/test_core: $(TEST_OBJS)
	@mkdir -p $(BUILD_DIR)
	$(CC) $(CFLAGS) -o $@ $^ $(LDFLAGS)

$(BUILD_DIR)/ui_gtk.o: src/ui_gtk.c
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) $(GTK_INC) -c -o $@ $<

$(BUILD_DIR)/%.o: src/%.c
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c -o $@ $<

$(BUILD_DIR)/tests/%.o: tests/%.c
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c -o $@ $<

test: $(BUILD_DIR)/test_core
	./$(BUILD_DIR)/test_core

clean:
	rm -rf $(BUILD_DIR)
