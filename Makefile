CC := gcc
CFLAGS := -std=c11 -Wall -Wextra -O2 -g -Iinclude
LDFLAGS := -lpthread
BUILD_DIR := build

COMMON_SRCS := src/common/net_utils.c src/common/logger.c src/common/timeutil.c
SENDER_SRCS := src/sender/main.c src/sender/tcp_info.c $(COMMON_SRCS)
RECEIVER_SRCS := src/receiver/main.c $(COMMON_SRCS)

SENDER_BIN := $(BUILD_DIR)/sender
RECEIVER_BIN := $(BUILD_DIR)/receiver

.PHONY: all clean run-demo

all: $(SENDER_BIN) $(RECEIVER_BIN)

$(BUILD_DIR):
	mkdir -p $(BUILD_DIR)

$(SENDER_BIN): $(SENDER_SRCS) | $(BUILD_DIR)
	$(CC) $(CFLAGS) $(SENDER_SRCS) $(LDFLAGS) -o $@

$(RECEIVER_BIN): $(RECEIVER_SRCS) | $(BUILD_DIR)
	$(CC) $(CFLAGS) $(RECEIVER_SRCS) $(LDFLAGS) -o $@

clean:
	rm -rf $(BUILD_DIR)

run-demo: all
	@echo "run-demo: TBD (placeholder)"
