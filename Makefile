CC := gcc
CFLAGS := -std=c11 -Wall -Wextra -O2 -g -Iinclude
LDFLAGS := -lpthread
SIM_LDFLAGS := -lpthread -lm
BUILD_DIR := build

COMMON_SRCS := src/common/net_utils.c src/common/logger.c src/common/timeutil.c
SENDER_SRCS := src/sender/main.c src/sender/tcp_info.c $(COMMON_SRCS)
RECEIVER_SRCS := src/receiver/main.c $(COMMON_SRCS)
SIM_SENDER_SRCS := src/sim/sim_sender.c src/sender/aimd.c $(COMMON_SRCS)
SIM_RECEIVER_SRCS := src/sim/sim_receiver.c $(COMMON_SRCS)
TEST_AIMD_SRCS := tests/test_aimd.c src/sender/aimd.c

SENDER_BIN := $(BUILD_DIR)/sender
RECEIVER_BIN := $(BUILD_DIR)/receiver
SIM_SENDER_BIN := $(BUILD_DIR)/sim_sender
SIM_RECEIVER_BIN := $(BUILD_DIR)/sim_receiver
TEST_AIMD_BIN := $(BUILD_DIR)/test_aimd

.PHONY: all clean test run-demo

all: $(SENDER_BIN) $(RECEIVER_BIN) $(SIM_SENDER_BIN) $(SIM_RECEIVER_BIN)

$(BUILD_DIR):
	mkdir -p $(BUILD_DIR)

$(SENDER_BIN): $(SENDER_SRCS) | $(BUILD_DIR)
	$(CC) $(CFLAGS) $(SENDER_SRCS) $(LDFLAGS) -o $@

$(RECEIVER_BIN): $(RECEIVER_SRCS) | $(BUILD_DIR)
	$(CC) $(CFLAGS) $(RECEIVER_SRCS) $(LDFLAGS) -o $@

$(SIM_SENDER_BIN): $(SIM_SENDER_SRCS) | $(BUILD_DIR)
	$(CC) $(CFLAGS) $(SIM_SENDER_SRCS) $(SIM_LDFLAGS) -o $@

$(SIM_RECEIVER_BIN): $(SIM_RECEIVER_SRCS) | $(BUILD_DIR)
	$(CC) $(CFLAGS) $(SIM_RECEIVER_SRCS) $(LDFLAGS) -o $@

$(TEST_AIMD_BIN): $(TEST_AIMD_SRCS) | $(BUILD_DIR)
	$(CC) $(CFLAGS) $(TEST_AIMD_SRCS) -lm -o $@

test: $(TEST_AIMD_BIN)
	./$(TEST_AIMD_BIN)

clean:
	rm -rf $(BUILD_DIR)

run-demo: all
	./scripts/run_experiment.sh loss1
	python3 viz/plot_cwnd.py results/raw/loss1_flow1.csv \
		--out results/figures/demo_cwnd.png \
		--title "Demo: TCP Reno (50 ms RTT, 1% Loss, 10 Mbit/s)"
