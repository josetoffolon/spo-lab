#include <assert.h>
#include <stdio.h>
#include "cfg.h"
#include "parser_module.h"

int main(void) {
    ParseResult resultado = parse_text("main(x) { while (x) { a = 1; } }");
    assert(resultado.root && resultado.root->child_count == 1);
    const ASTNode *funcion = resultado.root->children[0];
    const ASTNode *cuerpo = funcion->children[funcion->child_count - 1];

    GrafoFuncion grafo = {.funcion = funcion};
    int salida = agregar_bloque(&grafo, NULL);
    assert(salida != SIN_DESTINO);
    int entrada = construir_flujo(&grafo, cuerpo, salida);
    assert(entrada >= 0 && entrada < grafo.cantidad_bloques);

    const ASTNode *ciclo = cuerpo->children[0];
    assert(grafo.cantidad_bloques == 3);
    assert(grafo.bloques[entrada].operacion == ciclo->children[0]);
    int trabajo = grafo.bloques[entrada].siguiente;
    assert(trabajo >= 0 && trabajo < grafo.cantidad_bloques);
    assert(grafo.bloques[trabajo].operacion == ciclo->children[1]->children[0]);
    assert(grafo.bloques[trabajo].siguiente == entrada);
    assert(grafo.bloques[entrada].siguiente_falso == salida);

    liberar_grafo(&grafo);
    free_parse_result(&resultado);
    puts("CFG while: OK");
    return 0;
}
