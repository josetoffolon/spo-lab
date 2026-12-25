CFLAGS = -std=c11 -Wall -Wextra -Werror
.PHONY: all test clean

all: build/test_maquina build/vm21

build/test_maquina: src/maquina.c src/maquina.h tests/test_maquina.c
	@mkdir -p build
	$(CC) $(CFLAGS) -Isrc src/maquina.c tests/test_maquina.c -o $@

build/vm21: src/modulo.c src/maquina.c src/maquina.h
	@mkdir -p build
	$(CC) $(CFLAGS) -Isrc src/maquina.c src/modulo.c -o $@

test: build/test_maquina build/vm21
	./build/test_maquina
	./build/vm21 ensamblar ejemplos/resta.asm build/resta.bin
	./build/vm21 ejecutar build/resta.bin > build/resta.txt
	printf '2\n' | cmp - build/resta.txt
	@echo "Ensamblador y ejecucion binaria: OK"
	./build/vm21 ensamblar ejemplos/contador.asm build/contador.bin
	./build/vm21 ejecutar build/contador.bin > build/contador.txt
	printf '3\n2\n1\n0\n' | cmp - build/contador.txt
	@echo "Contador con saltos: OK"

clean:
	rm -rf build

# Reutilizar el parser y los bloques del laboratorio 2.
LAB2_OBJ = $(addprefix ../lab2/build/,parser.tab.o lex.yy.o ast.o parser_module.o cfg.o)
.PHONY: generar
generar:
	$(MAKE) -C ../lab2 -j1 all
	@mkdir -p build
	$(CC) $(CFLAGS) -I../lab2/src src/generar.c $(LAB2_OBJ) -o build/generar
