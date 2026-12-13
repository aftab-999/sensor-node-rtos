CC ?= gcc
# -Wno-clobbered: swapcontext() returns twice, so gcc warns about locals it
# thinks may be clobbered. Nothing else is suppressed.
CFLAGS ?= -std=c99 -Wall -Wextra -Werror -Wno-clobbered -O2 -Iinclude
BUILD := build

LIB_SRC := src/sim_sched.c src/can_periph.c src/engine_app.c src/generated/dbc_codecs.c
TEST_SRC := tests/main_test.c tests/test_sched.c tests/test_app.c \
            tests/test_inversion.c tests/test_watchdog.c

LIB_OBJ := $(LIB_SRC:%.c=$(BUILD)/%.o)
TEST_OBJ := $(TEST_SRC:%.c=$(BUILD)/%.o)

.PHONY: all test syntax sim codegen codegen-check clean

all: test

$(BUILD)/%.o: %.c
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -MMD -MP -c $< -o $@

-include $(shell find $(BUILD) -name '*.d' 2>/dev/null)

$(BUILD)/test_runner: $(LIB_OBJ) $(TEST_OBJ)
	$(CC) $(CFLAGS) $^ -o $@ -lm

$(BUILD)/sim: $(LIB_OBJ) $(BUILD)/src/sim_main.o
	$(CC) $(CFLAGS) $^ -o $@ -lm

codegen-check:
	@mkdir -p $(BUILD)
	@python3 tools/dbcgen.py dbc/vehicle.dbc --h $(BUILD)/dbc_check.h --c $(BUILD)/dbc_check.c > /dev/null
	@diff -q $(BUILD)/dbc_check.h include/dbc_codecs.h > /dev/null && \
	 diff -q $(BUILD)/dbc_check.c src/generated/dbc_codecs.c > /dev/null && \
	 echo "codegen-check: generated codecs match dbc/vehicle.dbc"

test: codegen-check $(BUILD)/test_runner
	./$(BUILD)/test_runner

syntax:
	$(CC) $(CFLAGS) -fsyntax-only $(LIB_SRC) $(TEST_SRC) src/sim_main.c
	@echo "syntax: clean under -Wall -Wextra -Werror"

sim: $(BUILD)/sim
	./$(BUILD)/sim

codegen:
	python3 tools/dbcgen.py dbc/vehicle.dbc --h include/dbc_codecs.h --c src/generated/dbc_codecs.c

clean:
	rm -rf $(BUILD)
