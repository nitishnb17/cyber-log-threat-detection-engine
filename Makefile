# Cybersecurity Log Threat Detection Engine - build file (C17, gcc/clang, no dependencies)
CC      ?= gcc
CFLAGS  ?= -std=c17 -O2 -Wall -Wextra -Wpedantic
override CFLAGS += -Iinclude -D__USE_MINGW_ANSI_STDIO=1
LDLIBS  += -lm

LIB_SRC := $(wildcard src/*.c) $(wildcard src/algos/*.c)
LIB_SRC := $(filter-out src/main.c,$(LIB_SRC))
LIB_OBJ := $(patsubst %.c,build/%.o,$(LIB_SRC))

.PHONY: all test bench demo data asan clean help gui win win-test
all: build/engine build/datagen

build/%.o: %.c $(wildcard include/*.h)
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c $< -o $@

build/engine: build/src/main.o $(LIB_OBJ)
	$(CC) $(CFLAGS) $^ -o $@ $(LDLIBS)

build/datagen: build/tools/datagen.o $(LIB_OBJ)
	$(CC) $(CFLAGS) $^ -o $@ $(LDLIBS)

build/test_runner: tests/test_main.c $(LIB_OBJ)
	$(CC) $(CFLAGS) -Itests $^ -o $@ $(LDLIBS)

test: build/test_runner
	./build/test_runner

# sanitizer build + full test suite (catches memory errors)
asan:
	$(MAKE) clean
	$(MAKE) CFLAGS="-std=c17 -O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer -Wall -Wextra -Wpedantic" test

bench: build/engine
	./build/engine bench all small --csv docs/bench_small.csv --json docs/bench_small.json

demo: build/engine
	./build/engine scenario all --csv docs/demo_results.csv --json docs/demo_results.json

data: build/datagen
	./build/datagen 1000 1 shuffled > data/sample_events_small.csv
	./build/datagen 20000 2 shuffled > data/sample_events_medium.csv
	./build/datagen 5000 3 equal > data/sample_events_adversarial.csv
	@echo "large dataset (1e6 events): ./build/datagen 1000000 4 > data/sample_events_large.csv"

clean:
	rm -rf build
	@mkdir -p build

help:
	@echo "targets: all test asan bench demo data clean"

# ---------------------------------------------------------------- Windows GUI (Win32, pure C)
# On Windows (MSYS2 / MinGW-w64 shell):   make gui      -> build/engine_gui.exe
# On Linux with mingw-w64 installed:      make win      -> bin/engine_gui.exe, bin/engine.exe, bin/datagen.exe
WINDRES ?= windres
GUI_LIBS = -mwindows -lcomctl32 -lcomdlg32 -lgdi32 -luser32 -lm

gui: build/engine_gui.exe
build/engine_gui.exe: gui/gui_main.c gui/app.rc gui/app.manifest $(LIB_SRC) $(wildcard include/*.h)
	@mkdir -p build
	$(WINDRES) gui/app.rc -O coff -o build/app_res.o
	$(CC) $(CFLAGS) -static gui/gui_main.c $(LIB_SRC) build/app_res.o -o $@ $(GUI_LIBS)

WCC = x86_64-w64-mingw32-gcc
WRC = x86_64-w64-mingw32-windres
WFLAGS = -std=c17 -O2 -Wall -Wextra -Wpedantic -D__USE_MINGW_ANSI_STDIO=1 -Iinclude -static
win: $(LIB_SRC) gui/gui_main.c src/main.c tools/datagen.c gui/app.rc gui/app.manifest
	@mkdir -p bin build/win
	$(WRC) gui/app.rc -O coff -o build/win/app_res.o
	$(WCC) $(WFLAGS) gui/gui_main.c $(filter-out src/cli.c,$(LIB_SRC)) src/cli.c build/win/app_res.o -o bin/engine_gui.exe $(GUI_LIBS)
	$(WCC) $(WFLAGS) src/main.c $(LIB_SRC) -o bin/engine.exe -lm
	$(WCC) $(WFLAGS) tools/datagen.c $(LIB_SRC) -o bin/datagen.exe -lm

# runs the windows test-suite under Wine (needs wine64; optional check of the Windows build from Linux)
win-test: win
	$(WCC) $(WFLAGS) $(LIB_SRC) tests/test_main.c -o build/test_runner.exe -lm
	wine64 build/test_runner.exe | tail -1
