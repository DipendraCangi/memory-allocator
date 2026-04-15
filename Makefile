# ── Makefile for memory-allocator ─────────────────────────────────────────

CC      := gcc
CFLAGS  := -Wall -Wextra -g -O2
LDFLAGS :=

BUILD   := build
SRC     := allocator.c
HDR     := allocator.h
TEST_SRC:= test_allocator.c

# Targets
TEST_BIN      := $(BUILD)/test_allocator
TEST_DEBUG_BIN:= $(BUILD)/test_allocator_debug
LIB           := $(BUILD)/liballoc.so

.PHONY: all test test-debug lib clean

# ── default: build test binary ──────────────────────────────────────────
all: $(TEST_BIN)

$(BUILD):
	mkdir -p $(BUILD)

# Normal test binary
$(TEST_BIN): $(SRC) $(HDR) $(TEST_SRC) | $(BUILD)
	$(CC) $(CFLAGS) $(SRC) $(TEST_SRC) -o $@ $(LDFLAGS)

# Debug test binary — enables canary + double-free checks
$(TEST_DEBUG_BIN): $(SRC) $(HDR) $(TEST_SRC) | $(BUILD)
	$(CC) $(CFLAGS) -DMEM_DEBUG $(SRC) $(TEST_SRC) -o $@ $(LDFLAGS)

# Shared library for LD_PRELOAD use
lib: $(LIB)

$(LIB): $(SRC) $(HDR) | $(BUILD)
	$(CC) $(CFLAGS) -shared -fPIC $(SRC) -o $@ $(LDFLAGS)

# ── run tests ───────────────────────────────────────────────────────────
test: $(TEST_BIN)
	@echo ""
	@echo "── running standard tests ──────────────────────────────"
	./$(TEST_BIN)

test-debug: $(TEST_DEBUG_BIN)
	@echo ""
	@echo "── running debug tests (MEM_DEBUG) ─────────────────────"
	./$(TEST_DEBUG_BIN)

# ── clean ───────────────────────────────────────────────────────────────
clean:
	rm -rf $(BUILD)
