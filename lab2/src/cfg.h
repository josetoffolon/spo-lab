#ifndef CFG_H
#define CFG_H

#include "ast.h"
#include "parser_module.h"

/* Los destinos son índices en el arreglo de bloques. */
enum {
    SIN_DESTINO = -1 
};

typedef struct {
    const ASTNode *operacion;
    int siguiente;       /* Camino único, o verdadero si hay condición. */
    int siguiente_falso; /* Solo se usa cuando hay una condición. */
} BloqueCFG;

typedef struct {
    const char *archivo;
    const ASTNode *funcion;
    BloqueCFG *bloques;
    int cantidad_bloques;
    ErrorList *errores;
} GrafoFuncion;

int agregar_bloque(GrafoFuncion *grafo, const ASTNode *operacion);
void liberar_grafo(GrafoFuncion *grafo);
int construir_flujo(GrafoFuncion *grafo, const ASTNode *nodo, int destino);
int escribir_cfg_dot(FILE *archivo, const GrafoFuncion *grafo, int entrada);

#endif
