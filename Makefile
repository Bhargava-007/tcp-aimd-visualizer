CC := gcc
CFLAGS := -Wall -Wextra -O2 -g -Iinclude
BUILD_DIR := build

.PHONY: all clean run-demo

all: $(BUILD_DIR)
	@echo "Build directory ready (no sources yet)."

$(BUILD_DIR):
	mkdir -p $(BUILD_DIR)

clean:
	rm -rf $(BUILD_DIR)

run-demo: all
	@echo "run-demo: TBD (placeholder)"
