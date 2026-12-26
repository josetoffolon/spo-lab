# Laboratorio 3 — Generación de código para la VM21

Variante 21: **tipado dinámico**, **máquina de pila**, tres bancos de memoria:
`pram` (código), `cram` (constantes) y `dram` (datos).

## Cómo probarlo

Requisitos: GCC o Clang, Make, Flex y Bison 3.x (en macOS, el de Homebrew).
Desde `lab3`:

```bash
make test
```

```bash
make ejecutar F=ejemplos/funciones.txt
```

El segundo comando compila el programa y lo ejecuta en el emulador local, que
interpreta `remotetasks/VM21.target.pdsl`. Para seguir cada instrucción:

```bash
./build/emulador --traza remotetasks/VM21.target.pdsl build/programa.asm
```

En RemoteTasks (pide usuario y contraseña; `REMOTETASKS_DIR` indica la carpeta
del gestor si no está en `~/Downloads/RemoteTasks`):

```bash
bash scripts/ejecutar_remoto.sh ejemplos/funciones.txt
```

El emulador admite solo la parte de PDSL que usa VM21 y no sustituye la
comprobación en RemoteTasks.

## Generador

```text
build/generar -o salida.asm [--cfg | --cfg-dir directorio] [--monton N] fuente1 [fuente2 ...]
```

- `--cfg` guarda los grafos junto a las fuentes; `--cfg-dir`, en un directorio.
- `--monton` es la dirección de `dram` donde acaba la pila y empiezan los arreglos.
- Estado de salida: 0 correcto, 1 fallo interno o de uso, 2 error del programa.

| Archivo | Contenido |
|---|---|
| `src/imagen.[ch]` | Imagen del programa: datos, instrucciones, grupos y fragmentos; escritura del listado |
| `src/generar.[ch]` | CFG del laboratorio 2 → imagen |
| `src/biblioteca.[ch]` | Funciones de apoyo, escritas en el propio lenguaje |
| `src/principal.c` | Programa de consola |
| `src/emulador.c` | Emulador local de la descripción PDSL |
| `src/maquina.*`, `src/modulo.c` | Primer prototipo de la máquina, con otro formato de ensamblador |

Cada función produce `f_inicio` (prólogo), un grupo `f_bN` por bloque del CFG en
orden topológico (postorden inverso) y `f_fin` (epílogo).

## Modelo de la máquina

Un valor ocupa 5 bytes: 32 bits de contenido y una etiqueta de tipo.

| Etiqueta | Tipo | Contenido |
|---|---|---|
| 0 | entero | 32 bits con signo |
| 1 | booleano | 0 o 1 |
| 2 | carácter | un byte |
| 3 | cadena | dirección en `cram`: longitud (4 bytes) y texto |
| 4 | arreglo | dirección en `dram`: longitud (4 bytes) y celdas de 5 bytes |

En `dram`, la pila de valores crece desde 0, el montón desde `N` y los enlaces
de retorno bajan desde el final. La memoria de los arreglos no se recupera.

## Lenguaje admitido

- El tipo de una variable es el del último valor asignado. El tipo declarado solo
  fija su valor inicial. Las variables pertenecen a la función, no al bloque.
- La aritmética acepta enteros y caracteres, y da un entero. `!` exige un booleano.
  `&`, `|` y `^` aceptan también dos booleanos. `&&` y `||` evalúan en cortocircuito.
- `a[i, j]` equivale a `a[i][j]`. Una función sin `return` devuelve 0.
- `long` y `ulong` se aceptan en el texto, pero los enteros son siempre de 32 bits.

| Función | Uso |
|---|---|
| `escribir(x)`, `imprimir(x)` | Muestra cualquier valor, con o sin salto de línea |
| `leer()` | Lee un entero de la entrada |
| `arreglo(n)`, `longitud(x)` | Crea un arreglo de ceros; longitud de arreglo o cadena |
| `tipo(x)`, `entero(x)`, `caracter(x)` | Etiqueta de tipo y conversiones |
| `salida(c)`, `entrada()` | Un carácter por los puertos de la VM |

Errores de ejecución: tipos incompatibles, división por cero, índice fuera de
rango, memoria agotada y pila agotada. El programa los muestra y termina.

## Pruebas

`tests/programas` contiene fuentes con su salida esperada; `tests/errores`,
programas que deben rechazarse con su mensaje. `make test` comprueba además que
los programas ejecutan todas las instrucciones de la VM.
