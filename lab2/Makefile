CC = gcc
CFLAGS = -g -Wall -Isrc -Ibuild
TARGET = build/parser
OBJS = build/parser.tab.o build/lex.yy.o build/ast.o build/parser_module.o build/cfg.o build/programa.o build/main.o

all: $(TARGET)

$(TARGET): $(OBJS)
	$(CC) $(CFLAGS) -o $@ $^

build/parser.tab.c build/parser.tab.h: src/parser.y
	@mkdir -p build
	bison -d -o build/parser.tab.c src/parser.y

build/lex.yy.c build/lex.yy.h: src/lexer.l build/parser.tab.h
	@mkdir -p build
	flex -o build/lex.yy.c src/lexer.l

build/%.o: build/%.c
	$(CC) $(CFLAGS) -c -o $@ $<

build/%.o: src/%.c
	$(CC) $(CFLAGS) -c -o $@ $<

clean:
	rm -rf build

TEST_OBJS = build/parser.tab.o \
           build/lex.yy.o \
           build/ast.o \
           build/parser_module.o

TEST_BINS = build/test_list_node \
           build/test_move_children \
           build/test_var_declaration \
           build/test_parser_module

TEST_OBJS += build/cfg.o
TEST_BINS += build/test_resultado_analisis build/test_cfg_for
TEST_BINS += build/test_cfg_while build/test_cfg_if build/test_cfg_do_while build/test_cfg_break

build/cfg.o build/programa.o build/main.o: src/programa.h src/cfg.h src/ast.h src/parser_module.h

build/test_%: tests/unit/test_%.c $(TEST_OBJS)
	$(CC) $(CFLAGS) -o $@ $^

test: $(TARGET) $(TEST_BINS)
	sh tests/run_tests.sh

.PHONY: all clean test