CC      := gcc
CFLAGS  := -std=c11 -O2 -Wall -Wextra -Werror -fstack-protector-strong -D_FORTIFY_SOURCE=2 -MMD -MP -Isrc -Ivendor
GTK_INC := $(shell pkg-config --cflags gtk4 cairo 2>/dev/null)
LDFLAGS := -lssl -lcrypto -lz -lpthread -llmdb
GTK_LIB := $(shell pkg-config --libs gtk4 cairo 2>/dev/null)
BUILD   := build
ifeq ($(OS),Windows_NT)
EXE     := .exe
CFLAGS  += -D_WIN32_WINNT=0x0A00 -DWIN32_LEAN_AND_MEAN -D__USE_MINGW_ANSI_STDIO=1
LDFLAGS += -lws2_32
APP_LDFLAGS := -mwindows
else
CFLAGS  += -D_POSIX_C_SOURCE=200809L
endif

CORE_SRCS   := $(shell find src/net src/proto src/crypto src/store -name '*.c' | sort)
WA_SRCS     := $(shell find src/wa -name '*.c' | sort)
UI_SRCS     := $(shell find src/ui -name '*.c' | sort)
VENDOR_SRCS := $(wildcard vendor/*.c)

APP_SRCS  := $(CORE_SRCS) $(WA_SRCS) $(UI_SRCS) src/main.c
OBJS      := $(patsubst src/%.c,$(BUILD)/%.o,$(APP_SRCS)) $(patsubst vendor/%.c,$(BUILD)/vendor/%.o,$(VENDOR_SRCS))
CORE_OBJS := $(patsubst src/%.c,$(BUILD)/%.o,$(CORE_SRCS))
UNIT_OBJS := $(patsubst tests/%.c,$(BUILD)/tests/%.o,$(wildcard tests/unit/*.c)) $(CORE_OBJS)
INT_OBJS  := $(BUILD)/tests/integration/test_store.o $(CORE_OBJS)
E2E_OBJS  := $(BUILD)/tests/e2e/test_e2e.o $(CORE_OBJS)

.PHONY: all clean test test-unit test-integration test-e2e run deps

all: $(BUILD)/whatsrey$(EXE)

deps:
	@if command -v apt-get >/dev/null 2>&1; then \
		sudo apt-get update && (sudo apt-get install -y build-essential pkg-config libssl-dev zlib1g-dev libgtk-4-dev fonts-noto-color-emoji || { \
			ver=$$(dpkg-query -W -f='$${Version}' libbrotli1 2>/dev/null); \
			[ -n "$$ver" ] && sudo apt-get install -y build-essential pkg-config libssl-dev zlib1g-dev libgtk-4-dev fonts-noto-color-emoji "libbrotli-dev=$$ver"; \
		}); \
	elif command -v dnf >/dev/null 2>&1; then sudo dnf install -y gcc make pkgconf-pkg-config openssl-devel zlib-devel gtk4-devel google-noto-emoji-color-fonts; \
	elif command -v pacman >/dev/null 2>&1; then sudo pacman -S --needed base-devel pkgconf openssl zlib gtk4 noto-fonts-emoji; \
	elif command -v zypper >/dev/null 2>&1; then sudo zypper install -y gcc make pkg-config libopenssl-devel zlib-devel gtk4-devel noto-coloremoji-fonts; \
	elif command -v apk >/dev/null 2>&1; then sudo apk add build-base pkgconf openssl-dev zlib-dev gtk4.0-dev font-noto-emoji; \
	else echo "Install gcc, make, pkg-config, openssl, zlib, gtk4, fonts-noto-color-emoji manually."; exit 1; fi

run:
	@sh -c ' \
	pid=""; cleanup() { [ -n "$$pid" ] && kill "$$pid" 2>/dev/null; exit 0; }; trap cleanup INT TERM; \
	stamp() { find src -type f \( -name "*.c" -o -name "*.h" \) -exec stat -c "%Y" {} + 2>/dev/null | tr "\n" " "; }; \
	last=""; while :; do \
		cur=$$(stamp); \
		if [ "$$cur" != "$$last" ]; then \
			last="$$cur"; \
			if $(MAKE) --no-print-directory all; then \
				[ -n "$$pid" ] && kill "$$pid" 2>/dev/null && wait "$$pid" 2>/dev/null; \
				./$(BUILD)/whatsrey$(EXE) $(ARGS) & pid=$$!; \
			fi; \
		fi; sleep 1; \
	done'

$(BUILD)/whatsrey$(EXE): $(OBJS)
	@mkdir -p $(BUILD) && $(CC) $(CFLAGS) -o $@ $^ $(APP_LDFLAGS) $(LDFLAGS) $(GTK_LIB)
$(BUILD)/test_unit$(EXE): $(UNIT_OBJS)
	@mkdir -p $(BUILD) && $(CC) $(CFLAGS) -o $@ $^ $(LDFLAGS)
$(BUILD)/test_integration$(EXE): $(INT_OBJS)
	@mkdir -p $(BUILD) && $(CC) $(CFLAGS) -o $@ $^ $(LDFLAGS)
$(BUILD)/test_e2e$(EXE): $(E2E_OBJS)
	@mkdir -p $(BUILD) && $(CC) $(CFLAGS) -o $@ $^ $(LDFLAGS)

$(BUILD)/ui/%.o: src/ui/%.c
	@mkdir -p $(dir $@) && $(CC) $(CFLAGS) $(GTK_INC) -c -o $@ $<
$(BUILD)/vendor/%.o: vendor/%.c
	@mkdir -p $(dir $@) && $(CC) $(CFLAGS) -c -o $@ $<
$(BUILD)/%.o: src/%.c
	@mkdir -p $(dir $@) && $(CC) $(CFLAGS) -c -o $@ $<
$(BUILD)/tests/%.o: tests/%.c
	@mkdir -p $(dir $@) && $(CC) $(CFLAGS) -c -o $@ $<

test-unit: $(BUILD)/test_unit$(EXE)
	./$(BUILD)/test_unit$(EXE)
test-integration: $(BUILD)/test_integration$(EXE)
	sh tests/run-isolated.sh ./$(BUILD)/test_integration$(EXE)
test-e2e: $(BUILD)/test_e2e$(EXE)
	sh tests/run-isolated.sh ./$(BUILD)/test_e2e$(EXE)
test: test-unit test-integration test-e2e

clean:
	rm -rf $(BUILD)

-include $(OBJS:.o=.d) $(UNIT_OBJS:.o=.d) $(INT_OBJS:.o=.d) $(E2E_OBJS:.o=.d)
