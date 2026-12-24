#include <assert.h>
#include <stdio.h>
#include "cfg.h"
#include "parser_module.h"

int main(void) {
    ParseResult resultado = parse_text("main(x) { do { x = x - 1; } while (x); x = 7; }");
    assert(resultado.root && resultado.root->child_count == 1);
    const ASTNode *funcion = resultado.root->children[0];
    const ASTNode *cuerpo = funcion->children[funcion->child_count - 1];

    GrafoFuncion grafo = {.funcion = funcion};
    int salida = agregar_bloque(&grafo, NULL);
    assert(salida != SIN_DESTINO);
    int entrada = construir_flujo(&grafo, cuerpo, salida);
    assert(entrada >= 0 && entrada < grafo.cantidad_bloques);

    const ASTNode *ciclo = cuerpo->children[0];
    assert(grafo.bloques[entrada].operacion == ciclo->children[0]->children[0]);
    int condicion = grafo.bloques[entrada].siguiente;
    assert(condicion >= 0 && condicion < grafo.cantidad_bloques);
    assert(grafo.bloques[condicion].operacion == ciclo->children[1]);
    assert(grafo.bloques[condicion].siguiente == entrada);
    int posterior = grafo.bloques[condicion].siguiente_falso;
    assert(posterior >= 0 && posterior < grafo.cantidad_bloques);
    assert(grafo.bloques[posterior].operacion == cuerpo->children[1]);
    assert(grafo.bloques[posterior].siguiente == salida);

    liberar_grafo(&grafo);
    free_parse_result(&resultado);
    puts("CFG do-while: OK");
    return 0;
}
