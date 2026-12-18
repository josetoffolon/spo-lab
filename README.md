# Laboratorio 1 — Analizador sintáctico

**Asignatura:** Software de sistemas (Системное программное обеспечение)  
**Universidad:** ITMO  
**Variante:** 1

## 1. Descripción

El objetivo del laboratorio es desarrollar un analizador léxico y sintáctico para el lenguaje de la variante 1. El programa está implementado en C utilizando Flex y GNU Bison.

El analizador recibe un texto, comprueba su sintaxis y construye un árbol sintáctico abstracto (AST). Si el texto es válido, la aplicación guarda el árbol en un archivo DOT que puede visualizarse con Graphviz. Si se encuentra un error, la aplicación muestra el mensaje y la línea correspondiente.

El proyecto se centra en el análisis sintáctico. No ejecuta el código analizado ni realiza comprobaciones semánticas.

## 2. Requisitos

- Compilador de C (GCC o Clang).
- GNU Bison 3.x.
- Flex.
- Make.
- Graphviz (opcional, para visualizar los archivos DOT).

Para comprobar que las herramientas están disponibles:

```bash
gcc --version
bison --version
flex --version
make --version
dot -V
```

El proyecto se desarrolló y probó en macOS. Los comandos de compilación y pruebas están preparados para un entorno compatible con Unix.

## 3. Estructura del proyecto

```text
spo-lab/
├── src/
│   ├── ast.c
│   ├── ast.h
│   ├── lexer.l
│   ├── parser.y
│   ├── parser_module.c
│   ├── parser_module.h
│   └── main.c
├── tests/
│   ├── valid/
│   ├── invalid/
│   ├── expected/
│   ├── unit/
│   └── run_tests.sh
├── Makefile
├── .gitignore
└── README.md
```

El directorio `build/` se genera durante la compilación y contiene los ejecutables, los archivos generados por Bison y Flex y los resultados de las pruebas. No se guarda en Git.

## 4. Módulos principales

| Archivo | Responsabilidad |
| --- | --- |
| `lexer.l` | Reconoce identificadores, palabras reservadas, operadores y literales. |
| `parser.y` | Define la gramática, la precedencia de operadores y las acciones para construir el AST. |
| `ast.c` y `ast.h` | Crean los nodos, organizan sus hijos y liberan la memoria del árbol. |
| `parser_module.c` y `parser_module.h` | Proporcionan la interfaz del analizador, gestionan los errores y exportan el AST a DOT. |
| `main.c` | Lee el archivo de entrada, utiliza el analizador y guarda el resultado. |

El funcionamiento general es el siguiente:

```text
Archivo de entrada
        |
        v
  Flex (lexer)
        |
        v
  Bison (parser)
        |
        v
     ParseResult
      /       \
     AST      Errores
      |          |
     DOT       stderr
```

Cada nodo del AST contiene un tipo, un valor opcional y una lista dinámica de hijos. El lexer es reentrante y el parser utiliza un contexto propio para cada análisis.

## 5. Compilación

Desde la raíz del repositorio:

```bash
make
```

El ejecutable se genera en `build/parser`.

Para eliminar los archivos generados y volver a compilar:

```bash
make clean && make
```

## 6. Ejecución

El programa recibe dos argumentos: el archivo de entrada y el archivo DOT de salida.

```bash
./build/parser archivo_entrada.txt archivo_salida.dot
```

Ejemplo con una prueba incluida en el repositorio:

```bash
./build/parser tests/valid/test_suma.txt build/suma.dot
```

Contenido de `test_suma.txt`:

```c
int main() {
    int a = 10;
    int b = 20;
    int resultado = a + b;
}
```

Salida esperada:

```text
AST generado en: build/suma.dot
```

Para generar una imagen del árbol:

```bash
dot -Tsvg build/suma.dot -o build/suma.svg
```

En macOS se puede abrir la imagen con:

```bash
open build/suma.svg
```

Ejemplo de una entrada incorrecta:

```bash
./build/parser tests/invalid/test_syntax_error.txt build/error.dot
```

El programa muestra el error en `stderr` y devuelve el código `2`.

### Códigos de salida

| Código | Significado |
| --- | --- |
| `0` | Análisis correcto y archivo DOT generado. |
| `1` | Error de argumentos, lectura, escritura o inicialización de la lista de errores. |
| `2` | No se pudo completar el análisis correctamente. |

## 7. Interfaz del analizador

El módulo se puede utilizar desde otro programa en C sin depender de `main.c`.

```c
typedef struct {
    ASTNode* root;
    ErrorList* errors;
} ParseResult;

ParseResult parse_text(const char* text);
void free_parse_result(ParseResult* result);
```

Ejemplo de uso:

```c
#include "parser_module.h"

ParseResult result = parse_text("int main() { int number = 10; }");

if (result.root != NULL && result.errors != NULL &&
    result.errors->count == 0) {
    ast_to_dot(result.root, stdout);
}

free_parse_result(&result);
```

El fragmento anterior debe utilizarse dentro de una función. `root` contiene el árbol si el análisis es correcto. `errors` contiene la lista de errores y puede ser `NULL` si falla su reserva de memoria. El llamador debe utilizar `free_parse_result()` para liberar los recursos.

## 8. Construcciones del lenguaje

El analizador reconoce:

- Tipos básicos: `bool`, `byte`, `int`, `uint`, `long`, `ulong`, `char` y `string`.
- Tipos personalizados y arreglos de una o varias dimensiones.
- Firmas y definiciones de funciones, con tipo de retorno opcional y argumentos tipados o no tipados.
- Declaraciones e inicialización de variables, incluyendo varias variables separadas por comas.
- Bloques, `if-else`, `while`, `do-while` y `break`.
- Expresiones aritméticas, lógicas, relacionales y bit a bit, asignaciones y operadores unarios.
- Llamadas a funciones y acceso a elementos de arreglos.
- Literales decimales, hexadecimales, binarios, booleanos, caracteres y cadenas.

Se utiliza un parser GLR porque existe un conflicto conocido entre `expr` y `typeRef` cuando un identificador está seguido por `[` (tipo de arreglo o indexador). La directiva `%expect-rr 1` documenta este conflicto esperado; no lo elimina.

## 9. Pruebas

Para ejecutar todas las pruebas:

```bash
make test
```

| Tipo de prueba | Cantidad | Superadas |
| --- | ---: | ---: |
| Entradas válidas | 32 | 32 |
| Entradas incorrectas | 9 | 9 |
| Ejecutables de pruebas unitarias | 4 | 4 |
| Pruebas de línea de comandos | 4 | 4 |
| **Total** | **49** | **49** |

Ocho pruebas comparan los árboles DOT con los archivos de referencia de `tests/expected/`. Los resultados de cada entrada se guardan en `build/test-results/`.

### Validación de memoria

También se ejecutaron las 49 pruebas con AddressSanitizer y UndefinedBehaviorSanitizer sin errores reportados.

```bash
make clean
make test CC=clang CFLAGS="-g -O1 -Wall -Isrc -Ibuild -fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer"
```

La versión instalada de Apple Clang no admitía `ASAN_OPTIONS=detect_leaks=1`. Para comprobar las fugas se utilizó la herramienta `leaks` de macOS, con una compilación normal:

```bash
make clean && make test
leaks -atExit -- ./build/parser tests/valid/test_functions.txt build/functions.dot
```

Se realizaron 45 comprobaciones con `leaks` (41 archivos de entrada y 4 ejecutables de pruebas unitarias). No se detectaron fugas en estas ejecuciones.

Estos resultados corresponden a los casos probados; no garantizan la ausencia de defectos para todas las entradas posibles.

## 10. Limitaciones

- El análisis normalmente se detiene al encontrar el primer error sintáctico.
- Las declaraciones de variables requieren al menos un identificador, aunque la definición de lista del enunciado admite una lista vacía.
- Los literales de carácter admiten secuencias de escape; esta regla no coincide exactamente con la expresión regular del enunciado.
- No se realizan comprobaciones semánticas, como la compatibilidad de tipos o la declaración previa de variables.

## 11. Herramientas utilizadas

C, Flex, GNU Bison, Make, Graphviz y Git.
