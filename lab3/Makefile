CFLAGS = -std=c11 -Wall -Wextra -Werror
.PHONY: all test clean

all: build/test_maquina build/vm21 build/generar build/emulador

build/test_maquina: src/maquina.c src/maquina.h tests/test_maquina.c
	@mkdir -p build
	$(CC) $(CFLAGS) -Isrc src/maquina.c tests/test_maquina.c -o $@

build/vm21: src/modulo.c src/maquina.c src/maquina.h
	@mkdir -p build
	$(CC) $(CFLAGS) -Isrc src/maquina.c src/modulo.c -o $@

test: build/test_maquina build/vm21 test-programas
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

# Reutilizar los módulos del laboratorio 2: análisis, CFG y consola.
LAB2_OBJ = $(addprefix ../lab2/build/,parser.tab.o lex.yy.o ast.o parser_module.o cfg.o programa.o)
FUENTES = $(addprefix src/,principal.c generar.c imagen.c biblioteca.c)
CABECERAS = $(addprefix src/,generar.h imagen.h biblioteca.h)
PDSL = remotetasks/VM21.target.pdsl

.PHONY: generar lab2 test-programas ejecutar
lab2:
	$(MAKE) -C ../lab2 -j1 all

generar: build/generar
build/generar: $(FUENTES) $(CABECERAS) lab2
	@mkdir -p build
	$(CC) $(CFLAGS) -Isrc -I../lab2/src $(FUENTES) $(LAB2_OBJ) -o $@

build/emulador: src/emulador.c
	@mkdir -p build
	$(CC) $(CFLAGS) -O2 src/emulador.c -o $@

# make ejecutar F=ejemplos/contador.txt
ejecutar: build/generar build/emulador
	@test -n "$(F)" || { echo "Uso: make ejecutar F=programa.txt"; exit 1; }
	./build/generar -o build/programa.asm $(F)
	./build/emulador $(PDSL) build/programa.asm

test-programas: build/generar build/emulador
	sh tests/run_tests.sh
