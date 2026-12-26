#ifndef IMAGEN_H
#define IMAGEN_H

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

/* Imagen de un programa para la VM21: datos del banco de constantes y
 * fragmentos de código con nombre. No depende del AST ni del CFG. */

enum { OPERANDOS_POR_INSTRUCCION = 2 };

typedef struct {
    char *etiqueta;   /* NULL si el operando es un número. */
    long numero;
} Operando;

typedef struct {
    char *mnemonico;
    Operando operandos[OPERANDOS_POR_INSTRUCCION];
    int cantidad_operandos;
} InstruccionVM;

/* Instrucciones consecutivas bajo una etiqueta (prólogo, bloque, epílogo...). */
typedef struct {
    char *nombre;
    InstruccionVM *instrucciones;
    size_t cantidad;
} GrupoInstrucciones;

typedef struct {
    char *nombre;
    GrupoInstrucciones *grupos;
    size_t cantidad_grupos;
    char **variables;           /* Argumentos y después locales, por posición. */
    size_t cantidad_argumentos;
    size_t cantidad_variables;
} Fragmento;

typedef struct {
    char *nombre;
    uint8_t *bytes;
    size_t tamano;
    size_t direccion;           /* Posición en el banco de constantes. */
} ElementoDato;

typedef struct {
    ElementoDato *datos;
    size_t cantidad_datos;
    size_t tamano_datos;
    Fragmento *fragmentos;
    size_t cantidad_fragmentos;
} ImagenPrograma;

/* Las funciones que añaden elementos copian los textos y devuelven 0 (o NULL)
 * si falta memoria. Los punteros devueltos valen hasta la siguiente adición. */
Fragmento *imagen_agregar_fragmento(ImagenPrograma *imagen, const char *nombre);
GrupoInstrucciones *fragmento_agregar_grupo(Fragmento *fragmento, const char *nombre);
int fragmento_agregar_variable(Fragmento *fragmento, const char *nombre);
InstruccionVM *grupo_agregar_instruccion(GrupoInstrucciones *grupo, const char *mnemonico);
int instruccion_agregar_numero(InstruccionVM *instruccion, long numero);
int instruccion_agregar_etiqueta(InstruccionVM *instruccion, const char *etiqueta);

/* Reutiliza un dato idéntico si ya existe. Devuelve su dirección o -1. */
long imagen_agregar_dato(ImagenPrograma *imagen, const char *prefijo, const uint8_t *bytes, size_t tamano);

int escribir_listado(FILE *archivo, const ImagenPrograma *imagen);
void liberar_imagen(ImagenPrograma *imagen);

#endif
