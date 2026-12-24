#include <assert.h>
#include <stdio.h>
#include "cfg.h"
#include "parser_module.h"

static void probar_break_anidado(void) {
    ParseResult resultado = parse_text("main(x, y) { while (x) { do { if (y) break; } while (y); x = x - 1; } }");
    assert(resultado.root && resultado.root->child_count == 1);
    const ASTNode *funcion = resultado.root->children[0];
    const ASTNode *cuerpo = funcion->children[funcion->child_count - 1];

    GrafoFuncion grafo = {.funcion = funcion};
    int salida = agregar_bloque(&grafo, NULL);
    assert(salida != SIN_DESTINO);
    int entrada = construir_flujo(&grafo, cuerpo, salida);
    assert(entrada >= 0 && entrada < grafo.cantidad_bloques);

    const ASTNode *externo = cuerpo->children[0];
    const ASTNode *asignacion = externo->children[1]->children[1];
    assert(grafo.bloques[entrada].operacion == externo->children[0]);
    int saltos = 0;
    for (int i = 0; i < grafo.cantidad_bloques; i++) {
        const ASTNode *operacion = grafo.bloques[i].operacion;
        if (operacion && operacion->type == NODE_BREAK) {
            int destino = grafo.bloques[i].siguiente;
            assert(destino >= 0 && destino < grafo.cantidad_bloques);
            assert(grafo.bloques[destino].operacion == asignacion);
            assert(grafo.bloques[destino].siguiente == entrada);
            saltos++;
        }
    }
    assert(saltos == 1);

    liberar_grafo(&grafo);
    free_parse_result(&resultado);
    puts("CFG break anidado: OK");
}

static void probar_break_fuera_de_ciclo(void) {
    ParseResult resultado = parse_text("main() { break; }");
    assert(resultado.root && resultado.root->child_count == 1);
    const ASTNode *funcion = resultado.root->children[0];
    const ASTNode *cuerpo = funcion->children[funcion->child_count - 1];

    GrafoFuncion grafo = {.funcion = funcion};
    int salida = agregar_bloque(&grafo, NULL);
    assert(salida != SIN_DESTINO);
    int entrada = construir_flujo(&grafo, cuerpo, salida);

    assert(entrada == SIN_DESTINO);

    liberar_grafo(&grafo);
    free_parse_result(&resultado);
    puts("CFG break fuera de ciclo: OK");
}

int main(void) {
    probar_break_anidado();
    probar_break_fuera_de_ciclo();
    return 0;
}
