CC      := gcc
CFLAGS  := -std=c11 -O2 -Wall -Wextra -Werror -fstack-protector-strong -D_FORTIFY_SOURCE=2 -MMD -MP -Isrc -Ivendor
GTK_INC := $(shell pkg-config --cflags gtk4 cairo 2>/dev/null)
LDFLAGS := -lssl -lcrypto -lz -lpthread -llmdb
GTK_LIB := $(shell pkg-config --libs gtk4 cairo 2>/dev/null)
BUILD   := build
SAN     :=
include mk/platform.mk
CFLAGS  += $(SAN)
LDFLAGS += $(SAN)

CARGO   := $(shell command -v cargo 2>/dev/null || echo $(HOME)/.cargo/bin/cargo)
RUST_LIB := crates/whatsrey-core/target/release/libwhatsrey_core.a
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
FUZZ_OBJS := $(BUILD)/tests/fuzz/fuzz_decoders.o $(CORE_OBJS)

.PHONY: all clean test test-unit test-integration test-e2e run deps seed install asan fuzz

all: $(BUILD)/whatsrey$(EXE)

install: deps all seed
	@mkdir -p "$(INSTALL_ICO)" "$(INSTALL_BIN)"
	@cp -f assets/hicolor/scalable/actions/*.svg "$(INSTALL_ICO)/"
	@cp -f $(BUILD)/whatsrey$(EXE) "$(INSTALL_BIN)/whatsrey$(EXE)"
	@if [ "$(PLATFORM)" = "linux" ]; then mkdir -p ~/.local/share/applications ~/.local/share/icons/hicolor/256x256/apps && cp -f assets/hicolor/256x256/apps/com.rey.whatsrey.png ~/.local/share/icons/hicolor/256x256/apps/ && printf '[Desktop Entry]\nName=WhatsRey\nGenericName=WhatsApp Client\nExec=%s/whatsrey\nIcon=com.rey.whatsrey\nType=Application\nTerminal=false\nStartupWMClass=WhatsRey\nKeywords=whatsapp;whatsrey;chat;messaging;\nCategories=Network;InstantMessaging;\n' "$(INSTALL_BIN)" > ~/.local/share/applications/com.rey.whatsrey.desktop && (update-desktop-database -q ~/.local/share/applications 2>/dev/null || true) && (gtk-update-icon-cache -q -t -f ~/.local/share/icons/hicolor 2>/dev/null || true); fi

seed: $(CORE_OBJS)
	@mkdir -p $(BUILD) && $(CC) $(CFLAGS) -o $(BUILD)/seed_emoji$(EXE) scripts/seed_emoji.c $(CORE_OBJS) $(LDFLAGS)
	@./$(BUILD)/seed_emoji$(EXE) assets/emojis.tsv

deps:
	@$(PKG_DEPS_CMD)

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

$(RUST_LIB): $(shell find crates/whatsrey-core/src -name '*.rs') crates/whatsrey-core/Cargo.toml
	$(CARGO) build --release --manifest-path crates/whatsrey-core/Cargo.toml

$(BUILD)/whatsrey$(EXE): $(OBJS) $(RUST_LIB)
	@mkdir -p $(BUILD) && $(CC) $(CFLAGS) -o $@ $^ $(APP_LDFLAGS) $(LDFLAGS) $(GTK_LIB)
$(BUILD)/test_unit$(EXE): $(UNIT_OBJS) $(RUST_LIB)
	@mkdir -p $(BUILD) && $(CC) $(CFLAGS) -o $@ $^ $(LDFLAGS)
$(BUILD)/test_integration$(EXE): $(INT_OBJS) $(RUST_LIB)
	@mkdir -p $(BUILD) && $(CC) $(CFLAGS) -o $@ $^ $(LDFLAGS)
$(BUILD)/test_e2e$(EXE): $(E2E_OBJS) $(RUST_LIB)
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

$(BUILD)/fuzz$(EXE): $(FUZZ_OBJS) $(RUST_LIB)
	@mkdir -p $(BUILD) && $(CC) $(CFLAGS) -o $@ $^ $(LDFLAGS)
fuzz: $(BUILD)/fuzz$(EXE)
	sh tests/run-isolated.sh ./$(BUILD)/fuzz$(EXE) $(or $(N),200000)
asan:
	$(MAKE) BUILD=build/asan SAN='-O1 -fsanitize=address,undefined -fno-omit-frame-pointer -g -U_FORTIFY_SOURCE' clean test fuzz

clean:
	rm -rf $(BUILD)

-include $(OBJS:.o=.d) $(UNIT_OBJS:.o=.d) $(INT_OBJS:.o=.d) $(E2E_OBJS:.o=.d)
