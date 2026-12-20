CC ?= gcc
CFLAGS ?= -std=gnu11 -O2 -g -Wall -Wextra
SRC := $(wildcard backend/*.c)
.PHONY: all clean test
all: build/watcher
build/watcher: $(SRC) $(wildcard backend/*.h)
	mkdir -p build
	$(CC) $(CFLAGS) $(SRC) -o $@
test: all
	python3 -m unittest discover -s tests -v
clean:
	rm -rf build
