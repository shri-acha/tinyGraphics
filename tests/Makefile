# Host tests for the portable display backend, SSD1306 driver and
# framebuffer allocation. No SDK, GLFW or OpenGL needed.
#   make -C tests          # build + run (ASan/UBSan when available)
#   make -C tests SAN=     # without sanitizers
CC      ?= cc
SAN     ?= -fsanitize=address,undefined -fno-sanitize-recover=all
CFLAGS  ?= -std=c11 -O1 -g -Wall -Wextra -Wno-unused-parameter
DEFS    = -DTINY_NO_GLFW -DTINY_NO_FAST_OBJ -D_DEFAULT_SOURCE
BUILD   ?= build

CORE = ../graphics.c ../scene_context.c ../src/_graphics.c \
       $(wildcard ../src/2D/*.c) $(wildcard ../src/3D/*.c) \
       ../src/events/events.c ../src/math/tiny_math.c ../src/utils/utils.c \
       ../src/window/window.c ../src/window/display_backend.c \
       ../src/display/ssd1306.c

TESTS = test_main.c test_core.c test_display_backend.c test_ssd1306.c fixtures.c

all: run

$(BUILD)/tiny_tests: $(TESTS) $(CORE) *.h ../*.h ../src/*.h ../src/display/*.h
	@mkdir -p $(BUILD)
	$(CC) $(CFLAGS) $(SAN) $(DEFS) $(TESTS) $(CORE) -lm -o $@

$(BUILD)/tiny_alloc_tests: test_alloc.c $(CORE)
	@mkdir -p $(BUILD)
	$(CC) $(CFLAGS) $(DEFS) test_alloc.c ../graphics.c ../src/utils/utils.c ../src/math/tiny_math.c \
	    -Wl,--wrap=malloc -Wl,--wrap=calloc -Wl,--wrap=free -lm -o $@

run: $(BUILD)/tiny_tests $(BUILD)/tiny_alloc_tests
	./$(BUILD)/tiny_tests
	./$(BUILD)/tiny_alloc_tests

clean:
	rm -rf $(BUILD)

.PHONY: all run clean
