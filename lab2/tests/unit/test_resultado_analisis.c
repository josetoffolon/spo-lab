#include "cfg.h"
#include <assert.h>
#include <string.h>
#include <stdio.h>

/* Construimos dos AST pequeños para probar directamente la interfaz del módulo. */
int main(void) {
    ASTNode salto = {.type=NODE_BREAK, .linea=7};
    ASTNode cuerpo = {.type=NODE_BLOCK};
    ASTNode invalido = {.type=NODE_BLOCK, .children=(ASTNode*[]){&salto}, .child_count=1};
    ASTNode principal = {.type=NODE_FUNC_DEF, .value="main", .children=(ASTNode*[]){&cuerpo}, .child_count=1};
    ASTNode auxiliar = {.type=NODE_FUNC_DEF, .value="aux", .children=(ASTNode*[]){&cuerpo}, .child_count=1};
    ASTNode raiz_a = {.type=NODE_PROGRAM, .children=(ASTNode*[]){&principal}, .child_count=1};
    ASTNode raiz_b = {.type=NODE_PROGRAM, .children=(ASTNode*[]){&auxiliar}, .child_count=1};
    ArchivoFuente archivos[] = {
        {.ruta="a.txt", .analisis.root=&raiz_a}, {.ruta="b.txt", .analisis.root=&raiz_b}
    };
    ResultadoAnalisis r = analizar_programa(archivos, 2);
    assert(r.estado == 0 && r.cantidad == 2);
    for (size_t i = 0; i < r.cantidad; i++) {
        GrafoFuncion *g = &r.funciones[i];
        assert(g->funcion == archivos[i].analisis.root->children[0]);
        assert(strcmp(g->archivo, archivos[i].ruta) == 0);
        assert(g->entrada >= 0 && g->entrada < g->cantidad_bloques);
        assert(g->bloques[g->entrada].operacion == NULL && g->errores->count == 0);
    }
    liberar_resultado_analisis(&r);

    auxiliar.children[0] = &invalido;
    r = analizar_programa(archivos, 2);
    assert(r.estado == 2 && r.cantidad == 2);
    assert(r.funciones[0].errores->count == 0);
    assert(r.funciones[1].entrada == SIN_DESTINO);
    assert(strcmp(r.funciones[1].archivo, "b.txt") == 0);
    assert(r.funciones[1].errores->count == 1);
    assert(r.funciones[1].errores->head->line == 7);
    assert(strcmp(r.funciones[1].errores->head->message, "break fuera de un ciclo") == 0);
    liberar_resultado_analisis(&r);
    assert(!r.funciones && r.cantidad == 0);
    puts("Resultado del análisis en memoria: OK");
    return 0;
}
