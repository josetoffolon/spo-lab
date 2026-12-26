#include "cfg.h"
#include <limits.h>
#include <stdint.h>
#include <string.h>
#include <stdlib.h>

int agregar_bloque(GrafoFuncion *grafo, const ASTNode *operacion) {
    if (grafo == NULL || grafo->cantidad_bloques == INT_MAX) {
        return SIN_DESTINO;
    }

    int indice = grafo->cantidad_bloques;
    BloqueCFG *nuevos = realloc(grafo->bloques,
                                ((size_t)indice + 1) * sizeof *nuevos);

    if (nuevos == NULL) {
        return SIN_DESTINO;
    }

    grafo->bloques = nuevos;
    grafo->bloques[indice] = (BloqueCFG){operacion, SIN_DESTINO, SIN_DESTINO};
    grafo->cantidad_bloques++;

    return indice;
}

void liberar_grafo(GrafoFuncion *grafo) {
    if (grafo != NULL) {
        free(grafo->bloques);
        *grafo = (GrafoFuncion){0};
    }
}

static int recorrer_nodo(GrafoFuncion *grafo, const ASTNode *nodo,
                         int destino, int salida_ciclo, int salida_funcion) {
    if (grafo == NULL || nodo == NULL || destino < 0 ||
        destino >= grafo->cantidad_bloques) {
        return SIN_DESTINO;
    }

    if (nodo->type == NODE_BLOCK || nodo->type == NODE_EXPR_LIST) {
        int entrada = destino;

        for (int i = nodo->child_count - 1; i >= 0; i--) {
            entrada = recorrer_nodo(grafo, nodo->children[i], entrada, salida_ciclo, salida_funcion);

            if (entrada == SIN_DESTINO) {
                return SIN_DESTINO;
            }
        }

        return entrada;
    }

        if (nodo->type == NODE_IF) {
        int verdadero = recorrer_nodo(grafo, nodo->children[1], destino, salida_ciclo, salida_funcion);
        if (verdadero == SIN_DESTINO) {
            return SIN_DESTINO;
        }

        int falso = destino;
        if (nodo->child_count == 3) {
            falso = recorrer_nodo(grafo, nodo->children[2], destino, salida_ciclo, salida_funcion);
            if (falso == SIN_DESTINO) {
                return SIN_DESTINO;
            }
        }

        int condicion = agregar_bloque(grafo, nodo->children[0]);
        if (condicion != SIN_DESTINO) {
            grafo->bloques[condicion].siguiente = verdadero;
            grafo->bloques[condicion].siguiente_falso = falso;
        }

        return condicion;
    }

        if (nodo->type == NODE_WHILE || nodo->type == NODE_DO_WHILE) {
        int es_do_while = nodo->type == NODE_DO_WHILE;
        const ASTNode *nodo_cuerpo = nodo->children[es_do_while ? 0 : 1];
        const ASTNode *nodo_condicion = nodo->children[es_do_while ? 1 : 0];

        int condicion = agregar_bloque(grafo, nodo_condicion);
        if (condicion == SIN_DESTINO) {
            return SIN_DESTINO;
        }

        int cuerpo = recorrer_nodo(grafo, nodo_cuerpo, condicion, destino, salida_funcion);
        if (cuerpo == SIN_DESTINO) {
            return SIN_DESTINO;
        }

        grafo->bloques[condicion].siguiente = cuerpo;
        grafo->bloques[condicion].siguiente_falso = destino;

        return es_do_while ? cuerpo : condicion;
    }

    if (nodo->type == NODE_FOR) {
        const ASTNode *prueba = nodo->children[1];
        int condicion = agregar_bloque(grafo, prueba);
        if (condicion == SIN_DESTINO) return SIN_DESTINO;

        int paso = recorrer_nodo(grafo, nodo->children[2], condicion, destino, salida_funcion);
        if (paso == SIN_DESTINO) return SIN_DESTINO;
        int cuerpo = recorrer_nodo(grafo, nodo->children[3], paso, destino, salida_funcion);
        if (cuerpo == SIN_DESTINO) return SIN_DESTINO;

        grafo->bloques[condicion].siguiente = cuerpo;
        if (prueba->type != NODE_VACIO) {
            grafo->bloques[condicion].siguiente_falso = destino;
        }
        return recorrer_nodo(grafo, nodo->children[0], condicion, destino, salida_funcion);
    }

    if (nodo->type == NODE_RETURN) destino = salida_funcion;

    if (nodo->type == NODE_BREAK) {
        if (salida_ciclo == SIN_DESTINO) {
            error_list_add(grafo->errores, nodo->linea, "break fuera de un ciclo");
            return SIN_DESTINO;
        }
        destino = salida_ciclo;
    }

    switch (nodo->type) {
        case NODE_RETURN:
        case NODE_BREAK:
        case NODE_VAR_DECL:
        case NODE_BINARY_OP:
        case NODE_UNARY_OP:
        case NODE_CALL:
        case NODE_INDEXER:
        case NODE_IDENTIFIER:
        case NODE_LITERAL: {
            int bloque = agregar_bloque(grafo, nodo);

            if (bloque != SIN_DESTINO) {
                grafo->bloques[bloque].siguiente = destino;
            }

            return bloque;
        }

        default:
            return SIN_DESTINO;
    }
}

int construir_flujo(GrafoFuncion *grafo, const ASTNode *nodo, int destino) {
    return recorrer_nodo(grafo, nodo, destino, SIN_DESTINO, destino);
}

int escribir_cfg_dot(FILE *archivo, const GrafoFuncion *grafo, int entrada) {
    if (archivo == NULL || grafo == NULL || entrada < 0 ||
        entrada >= grafo->cantidad_bloques) {
        return 0;
    }

    fputs("digraph CFG {\n  inicio [label=\"Inicio\", shape=oval];\n", archivo);
    fprintf(archivo, "  inicio -> b%d;\n", entrada);

    int contador_ast = 0;

    for (int i = 0; i < grafo->cantidad_bloques; i++) {
        const BloqueCFG *bloque = &grafo->bloques[i];
        int condicion = bloque->siguiente_falso != SIN_DESTINO;

        if (bloque->operacion == NULL) {
            fprintf(archivo, "  b%d [label=\"Salida\", shape=oval];\n", i);
            continue;
        }

        fprintf(archivo, "  b%d [label=\"%s %d\", shape=%s];\n", i,
                condicion ? "Condicion" : "Bloque", i,
                condicion ? "diamond" : "box");

        /* Línea punteada entre el bloque y su árbol de operaciones. */
        fprintf(archivo, "  b%d -> n%d [style=dotted, arrowhead=none];\n",
                i, contador_ast);
        dot_print_node(bloque->operacion, archivo, &contador_ast);

        if (condicion) {
            fprintf(archivo, "  b%d -> b%d [label=\"V\"];\n",
                    i, bloque->siguiente);
            fprintf(archivo, "  b%d -> b%d [label=\"F\"];\n",
                    i, bloque->siguiente_falso);
        } else if (bloque->siguiente != SIN_DESTINO) {
            fprintf(archivo, "  b%d -> b%d;\n", i, bloque->siguiente);
        }
    }

    fputs("}\n", archivo);
    return !ferror(archivo);
}


ResultadoAnalisis analizar_programa(const ArchivoFuente *archivos, size_t cantidad) {
    ResultadoAnalisis resultado = {0};
    size_t capacidad = 0;
    for (size_t i = 0; i < cantidad; i++) {
        if (!archivos || !archivos[i].ruta || !archivos[i].analisis.root) {
            resultado.estado = 1;
            return resultado;
        }
        size_t elementos = (size_t)archivos[i].analisis.root->child_count;
        if (elementos > SIZE_MAX / sizeof(GrafoFuncion) - capacidad) {
            resultado.estado = 1;
            return resultado;
        }
        capacidad += elementos;
    }
    if (capacidad == 0) return resultado;
    resultado.funciones = calloc(capacidad, sizeof *resultado.funciones);
    if (!resultado.funciones) {
        resultado.estado = 1;
        return resultado;
    }

    for (size_t i = 0; i < cantidad; i++) {
        const ASTNode *raiz = archivos[i].analisis.root;
        for (int j = 0; j < raiz->child_count; j++) {
            const ASTNode *funcion = raiz->children[j];
            if (funcion->type != NODE_FUNC_DEF || funcion->child_count == 0) continue;
            const ASTNode *cuerpo = funcion->children[funcion->child_count - 1];
            if (cuerpo->type != NODE_BLOCK) continue;

            size_t indice = resultado.cantidad++;
            GrafoFuncion *grafo = &resultado.funciones[indice];
            grafo->funcion = funcion;
            grafo->archivo = archivos[i].ruta;
            grafo->entrada = SIN_DESTINO;
            grafo->errores = error_list_create();
            if (!grafo->errores) {
                resultado.estado = 1;
                return resultado;
            }
            size_t k = 0;
            while (k < indice && strcmp(resultado.funciones[k].funcion->value, funcion->value) != 0) k++;
            if (k < indice) {
                error_list_add(grafo->errores, funcion->linea, "función duplicada");
            } else {
                int salida = agregar_bloque(grafo, NULL);
                grafo->entrada = construir_flujo(grafo, cuerpo, salida);
            }
            if (grafo->entrada == SIN_DESTINO) {
                if (grafo->errores->count == 0) {
                    resultado.estado = 1;
                    return resultado;
                }
                resultado.estado = 2;
            }
        }
    }
    return resultado;
}

void liberar_resultado_analisis(ResultadoAnalisis *resultado) {
    if (!resultado) return;
    for (size_t i = 0; i < resultado->cantidad; i++) {
        error_list_free(resultado->funciones[i].errores);
        liberar_grafo(&resultado->funciones[i]);
    }
    free(resultado->funciones);
    *resultado = (ResultadoAnalisis){0};
}
