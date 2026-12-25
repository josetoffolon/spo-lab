#include "cfg.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

int main(void) {
    ArchivoFuente archivo = {
        .ruta = "for.txt",
        .analisis = parse_text("main() { for (i=0; i<10; i+=2) {"
                               " if (a) return i; if (b) break; } despues(); }")
    };
    assert(archivo.analisis.root);
    ResultadoAnalisis resultado = analizar_programa(&archivo, 1);
    assert(resultado.estado == 0 && resultado.cantidad == 1);
    GrafoFuncion *grafo = &resultado.funciones[0];
    BloqueCFG *bloques = grafo->bloques;
    int inicio = grafo->entrada;
    int condicion = bloques[inicio].siguiente;
    int despues = bloques[condicion].siguiente_falso;
    int primera_rama = bloques[condicion].siguiente;
    int retorno = bloques[primera_rama].siguiente;
    int segunda_rama = bloques[primera_rama].siguiente_falso;
    int salto = bloques[segunda_rama].siguiente;
    int paso = bloques[segunda_rama].siguiente_falso;

    assert(strcmp(bloques[inicio].operacion->value, "=") == 0);
    assert(strcmp(bloques[condicion].operacion->value, "<") == 0);
    assert(strcmp(bloques[paso].operacion->value, "+=") == 0);
    assert(bloques[paso].siguiente == condicion);
    assert(bloques[salto].operacion->type == NODE_BREAK);
    assert(bloques[salto].siguiente == despues);
    assert(bloques[despues].operacion->type == NODE_CALL);
    assert(bloques[retorno].operacion->type == NODE_RETURN);
    assert(bloques[retorno].siguiente == bloques[despues].siguiente);
    assert(bloques[bloques[retorno].siguiente].operacion == NULL);

    liberar_resultado_analisis(&resultado);
    free_parse_result(&archivo.analisis);
    puts("CFG for, break y return: OK");
    return 0;
}
