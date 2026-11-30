CC      := gcc
CFLAGS  := -std=c11 -O2 -Wall -Wextra -Werror -fstack-protector-strong -D_FORTIFY_SOURCE=2 -MMD -MP -D_POSIX_C_SOURCE=200809L -Isrc
GTK_INC := $(shell pkg-config --cflags gtk4 cairo 2>/dev/null)
LDFLAGS := -lssl -lcrypto -lz -lpthread
GTK_LIB := $(shell pkg-config --libs gtk4 cairo 2>/dev/null)

BUILD_DIR := build
SRCS := src/net/ws_tls.c src/proto/pb.c src/crypto/noise.c src/proto/wabinary.c src/crypto/signal_wa.c src/store/store.c src/store/session.c src/ui/qrcodegen.c src/ui/ui_gtk.c src/wa/outbox.c src/wa/handlers.c src/wa/history.c src/wa/appstate.c src/main.c
OBJS := $(patsubst src/%.c,$(BUILD_DIR)/%.o,$(SRCS))

TEST_CORE_OBJS := $(BUILD_DIR)/proto/pb.o $(BUILD_DIR)/crypto/noise.o $(BUILD_DIR)/proto/wabinary.o $(BUILD_DIR)/crypto/signal_wa.o $(BUILD_DIR)/store/store.o $(BUILD_DIR)/store/session.o $(BUILD_DIR)/net/ws_tls.o
TEST_UNIT_OBJS := $(BUILD_DIR)/tests/unit/test_unit.o $(TEST_CORE_OBJS)
TEST_INT_OBJS  := $(BUILD_DIR)/tests/integration/test_store.o $(TEST_CORE_OBJS)
TEST_E2E_OBJS  := $(BUILD_DIR)/tests/e2e/test_e2e.o $(TEST_CORE_OBJS)

.PHONY: all clean test test-unit test-integration test-e2e run deps

all: $(BUILD_DIR)/wa_baileys

deps:
	@if command -v apt-get >/dev/null 2>&1; then \
		sudo apt-get update && (sudo apt-get install -y build-essential pkg-config libssl-dev zlib1g-dev libgtk-4-dev || { \
			ver=$$(dpkg-query -W -f='$${Version}' libbrotli1 2>/dev/null); \
			[ -n "$$ver" ] && sudo apt-get install -y build-essential pkg-config libssl-dev zlib1g-dev libgtk-4-dev "libbrotli-dev=$$ver"; \
		}); \
	elif command -v dnf >/dev/null 2>&1; then \
		sudo dnf install -y gcc make pkgconf-pkg-config openssl-devel zlib-devel gtk4-devel; \
	elif command -v pacman >/dev/null 2>&1; then \
		sudo pacman -S --needed base-devel pkgconf openssl zlib gtk4; \
	elif command -v zypper >/dev/null 2>&1; then \
		sudo zypper install -y gcc make pkg-config libopenssl-devel zlib-devel gtk4-devel; \
	elif command -v apk >/dev/null 2>&1; then \
		sudo apk add build-base pkgconf openssl-dev zlib-dev gtk4.0-dev; \
	else \
		echo "Unsupported package manager. Install gcc, make, pkg-config, openssl, zlib, gtk4 manually."; exit 1; \
	fi

run:
	@sh -c ' \
	pid=""; \
	cleanup() { [ -n "$$pid" ] && kill "$$pid" 2>/dev/null; exit 0; }; \
	trap cleanup INT TERM; \
	stamp() { find src -type f \( -name "*.c" -o -name "*.h" \) -exec stat -c "%Y" {} + 2>/dev/null | tr "\n" " "; }; \
	last=""; \
	while :; do \
		cur=$$(stamp); \
		if [ "$$cur" != "$$last" ]; then \
			last="$$cur"; \
			if $(MAKE) --no-print-directory all; then \
				[ -n "$$pid" ] && kill "$$pid" 2>/dev/null && wait "$$pid" 2>/dev/null; \
				./$(BUILD_DIR)/wa_baileys $(ARGS) & \
				pid=$$!; \
			fi; \
		fi; \
		sleep 1; \
	done'

$(BUILD_DIR)/wa_baileys: $(OBJS)
	@mkdir -p $(BUILD_DIR)
	$(CC) $(CFLAGS) -o $@ $^ $(LDFLAGS) $(GTK_LIB)

$(BUILD_DIR)/test_unit: $(TEST_UNIT_OBJS)
	@mkdir -p $(BUILD_DIR)
	$(CC) $(CFLAGS) -o $@ $^ $(LDFLAGS)

$(BUILD_DIR)/test_integration: $(TEST_INT_OBJS)
	@mkdir -p $(BUILD_DIR)
	$(CC) $(CFLAGS) -o $@ $^ $(LDFLAGS)

$(BUILD_DIR)/test_e2e: $(TEST_E2E_OBJS)
	@mkdir -p $(BUILD_DIR)
	$(CC) $(CFLAGS) -o $@ $^ $(LDFLAGS)

$(BUILD_DIR)/ui/ui_gtk.o: src/ui/ui_gtk.c
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) $(GTK_INC) -c -o $@ $<

$(BUILD_DIR)/%.o: src/%.c
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c -o $@ $<

$(BUILD_DIR)/tests/%.o: tests/%.c
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c -o $@ $<

test-unit: $(BUILD_DIR)/test_unit
	./$(BUILD_DIR)/test_unit

test-integration: $(BUILD_DIR)/test_integration
	./$(BUILD_DIR)/test_integration

test-e2e: $(BUILD_DIR)/test_e2e
	./$(BUILD_DIR)/test_e2e

test: test-unit test-integration test-e2e

clean:
	rm -rf $(BUILD_DIR)

-include $(OBJS:.o=.d) $(TEST_UNIT_OBJS:.o=.d) $(TEST_INT_OBJS:.o=.d) $(TEST_E2E_OBJS:.o=.d)
