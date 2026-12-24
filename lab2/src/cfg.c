#include "cfg.h"
#include <limits.h>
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
                         int destino, int salida_ciclo) {
    if (grafo == NULL || nodo == NULL || destino < 0 ||
        destino >= grafo->cantidad_bloques) {
        return SIN_DESTINO;
    }

    if (nodo->type == NODE_BLOCK) {
        int entrada = destino;

        for (int i = nodo->child_count - 1; i >= 0; i--) {
            entrada = recorrer_nodo(grafo, nodo->children[i], entrada, salida_ciclo);

            if (entrada == SIN_DESTINO) {
                return SIN_DESTINO;
            }
        }

        return entrada;
    }

        if (nodo->type == NODE_IF) {
        int verdadero = recorrer_nodo(grafo, nodo->children[1], destino, salida_ciclo);
        if (verdadero == SIN_DESTINO) {
            return SIN_DESTINO;
        }

        int falso = destino;
        if (nodo->child_count == 3) {
            falso = recorrer_nodo(grafo, nodo->children[2], destino, salida_ciclo);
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

        int cuerpo = recorrer_nodo(grafo, nodo_cuerpo, condicion, destino);
        if (cuerpo == SIN_DESTINO) {
            return SIN_DESTINO;
        }

        grafo->bloques[condicion].siguiente = cuerpo;
        grafo->bloques[condicion].siguiente_falso = destino;

        return es_do_while ? cuerpo : condicion;
    }

        if (nodo->type == NODE_BREAK) {
        if (salida_ciclo == SIN_DESTINO) {
            error_list_add(grafo->errores, nodo->linea, "break fuera de un ciclo");
            return SIN_DESTINO;
        }
        destino = salida_ciclo;
    }

    switch (nodo->type) {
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
    return recorrer_nodo(grafo, nodo, destino, SIN_DESTINO);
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
