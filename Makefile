CARGO := $(shell command -v cargo 2>/dev/null || echo $(HOME)/.cargo/bin/cargo)

.PHONY: all clean test run

all:
	$(CARGO) build --release

test:
	$(CARGO) test

run:
	$(CARGO) run --release

dev:
	WHATSREY_DEV=1 $(CARGO) run

clean:
	$(CARGO) clean
