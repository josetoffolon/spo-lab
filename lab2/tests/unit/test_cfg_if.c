#include <assert.h>
#include <stdio.h>
#include "cfg.h"
#include "parser_module.h"

static void probar_if(void) {
    ParseResult resultado = parse_text("main(x) { if (x) a = 1; b = 3; }");
    assert(resultado.root && resultado.root->child_count == 1);
    const ASTNode *funcion = resultado.root->children[0];
    const ASTNode *cuerpo = funcion->children[funcion->child_count - 1];

    GrafoFuncion grafo = {.funcion = funcion};
    int salida = agregar_bloque(&grafo, NULL);
    assert(salida != SIN_DESTINO);
    int entrada = construir_flujo(&grafo, cuerpo, salida);
    assert(entrada >= 0 && entrada < grafo.cantidad_bloques);

    const ASTNode *sentencia = cuerpo->children[0];
    assert(grafo.bloques[entrada].operacion == sentencia->children[0]);
    int verdadero = grafo.bloques[entrada].siguiente;
    int falso = grafo.bloques[entrada].siguiente_falso;
    assert(verdadero >= 0 && verdadero < grafo.cantidad_bloques);
    assert(falso >= 0 && falso < grafo.cantidad_bloques);
    assert(grafo.bloques[verdadero].operacion == sentencia->children[1]);
    int posterior = grafo.bloques[verdadero].siguiente;
    assert(posterior >= 0 && posterior < grafo.cantidad_bloques);
    assert(grafo.bloques[posterior].operacion == cuerpo->children[1]);
    assert(grafo.bloques[posterior].siguiente == salida);
    assert(falso == posterior);

    liberar_grafo(&grafo);
    free_parse_result(&resultado);
    puts("CFG if: OK");
}

static void probar_if_else(void) {
    ParseResult resultado = parse_text("main(x) { if (x) a = 1; else a = 2; b = 3; }");
    assert(resultado.root && resultado.root->child_count == 1);
    const ASTNode *funcion = resultado.root->children[0];
    const ASTNode *cuerpo = funcion->children[funcion->child_count - 1];

    GrafoFuncion grafo = {.funcion = funcion};
    int salida = agregar_bloque(&grafo, NULL);
    assert(salida != SIN_DESTINO);
    int entrada = construir_flujo(&grafo, cuerpo, salida);
    assert(entrada >= 0 && entrada < grafo.cantidad_bloques);

    const ASTNode *sentencia = cuerpo->children[0];
    assert(grafo.bloques[entrada].operacion == sentencia->children[0]);
    int verdadero = grafo.bloques[entrada].siguiente;
    int falso = grafo.bloques[entrada].siguiente_falso;
    assert(verdadero >= 0 && verdadero < grafo.cantidad_bloques);
    assert(falso >= 0 && falso < grafo.cantidad_bloques);
    assert(grafo.bloques[verdadero].operacion == sentencia->children[1]);
    int posterior = grafo.bloques[verdadero].siguiente;
    assert(posterior >= 0 && posterior < grafo.cantidad_bloques);
    assert(grafo.bloques[posterior].operacion == cuerpo->children[1]);
    assert(grafo.bloques[posterior].siguiente == salida);
    assert(grafo.bloques[falso].operacion == sentencia->children[2]);
    assert(grafo.bloques[falso].siguiente == posterior);

    liberar_grafo(&grafo);
    free_parse_result(&resultado);
    puts("CFG if-else: OK");
}

int main(void) {
    probar_if();
    probar_if_else();
    return 0;
}
