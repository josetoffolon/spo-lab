CFLAGS = -std=c11 -Wall -Wextra -Werror
.PHONY: all test clean

all: build/test_maquina

build/test_maquina: src/maquina.c src/maquina.h tests/test_maquina.c
	@mkdir -p build
	$(CC) $(CFLAGS) -Isrc src/maquina.c tests/test_maquina.c -o $@

test: build/test_maquina
	./build/test_maquina

clean:
	rm -rf build
