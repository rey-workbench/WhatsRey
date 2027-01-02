CARGO := $(shell command -v cargo 2>/dev/null || echo $(HOME)/.cargo/bin/cargo)

.PHONY: all clean test run dev

all:
	$(CARGO) build --release

test:
	$(CARGO) test

run:
	$(CARGO) run --release

dev:
	@if command -v watchexec >/dev/null 2>&1; then \
		WHATSREY_DEV=1 watchexec -r -w src -w Cargo.toml -e rs,toml -- $(CARGO) run; \
	else \
		trap 'kill $$PID 2>/dev/null; exit 0' INT TERM; \
		LAST=""; PID=""; \
		while true; do \
			CUR=$$(find src Cargo.toml -type f -printf '%T@ %p\n' 2>/dev/null | sort | sha256sum); \
			if [ "$$CUR" != "$$LAST" ]; then \
				LAST="$$CUR"; \
				echo "[dev] building..."; \
				if $(CARGO) build; then \
					[ -n "$$PID" ] && kill $$PID 2>/dev/null && wait $$PID 2>/dev/null; \
					echo "[dev] starting whatsrey..."; \
					WHATSREY_DEV=1 ./target/debug/whatsrey & PID=$$!; \
				fi; \
			fi; \
			sleep 1; \
		done; \
	fi

clean:
	$(CARGO) clean
