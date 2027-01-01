ifeq ($(OS),Windows_NT)
PLATFORM := windows
else ifeq ($(shell uname -s 2>/dev/null),Darwin)
PLATFORM := macos
else
PLATFORM := linux
endif

ifeq ($(PLATFORM),windows)
EXE         := .exe
CFLAGS      += -D_WIN32_WINNT=0x0A00 -DWIN32_LEAN_AND_MEAN -D__USE_MINGW_ANSI_STDIO=1
LDFLAGS     += -lws2_32 -lwinmm
APP_LDFLAGS := -mwindows
PKG_DEPS_CMD = pacman -S --needed --noconfirm mingw-w64-x86_64-gcc make mingw-w64-x86_64-pkgconf mingw-w64-x86_64-openssl mingw-w64-x86_64-zlib mingw-w64-x86_64-lmdb mingw-w64-x86_64-gtk4 mingw-w64-x86_64-ffmpeg
INSTALL_BIN  = $(if $(LOCALAPPDATA),$(LOCALAPPDATA)/WhatsRey,$(HOME)/.local/bin)
INSTALL_ICO  = $(INSTALL_BIN)/assets/hicolor/scalable/actions
else ifeq ($(PLATFORM),macos)
CFLAGS      += -D_POSIX_C_SOURCE=200809L $(shell pkg-config --cflags openssl 2>/dev/null)
LDFLAGS     += $(shell pkg-config --libs openssl 2>/dev/null)
PKG_DEPS_CMD = brew install pkg-config openssl zlib lmdb gtk4 ffmpeg
INSTALL_BIN  = $(HOME)/.local/bin
INSTALL_ICO  = $(HOME)/.local/share/icons/hicolor/scalable/actions
else
CFLAGS      += -D_POSIX_C_SOURCE=200809L
INSTALL_BIN  = $(HOME)/.local/bin
INSTALL_ICO  = $(HOME)/.local/share/icons/hicolor/scalable/actions
PKG_DEPS_CMD = \
	if command -v apt-get >/dev/null 2>&1; then sudo apt-get update && sudo apt-get install -y build-essential pkg-config libssl-dev zlib1g-dev liblmdb-dev libgtk-4-dev fonts-noto-color-emoji; \
	elif command -v dnf >/dev/null 2>&1; then sudo dnf install -y gcc make pkgconf-pkg-config openssl-devel zlib-devel lmdb-devel gtk4-devel google-noto-emoji-color-fonts; \
	elif command -v pacman >/dev/null 2>&1; then sudo pacman -S --needed base-devel pkgconf openssl zlib lmdb gtk4 noto-fonts-emoji; \
	elif command -v zypper >/dev/null 2>&1; then sudo zypper install -y gcc make pkg-config libopenssl-devel zlib-devel lmdb-devel gtk4-devel noto-coloremoji-fonts; \
	elif command -v apk >/dev/null 2>&1; then sudo apk add build-base pkgconf openssl-dev zlib-dev lmdb-dev gtk4.0-dev font-noto-emoji; \
	else echo "Install gcc, make, pkg-config, openssl, zlib, lmdb, gtk4, fonts-noto-color-emoji manually."; exit 1; fi
endif
