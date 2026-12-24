#define _POSIX_C_SOURCE 200809L
#include <unistd.h>
#include "cfg.h"
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include "parser_module.h"

// Lee el contenido completo del archivo.
static char* read_file_block(const char* filename) {
    FILE* file = fopen(filename, "rb");

    if (file == NULL) {
        return NULL;
    }

    if (fseek(file, 0, SEEK_END) != 0) {
        fclose(file);
        return NULL;
    }

    long size = ftell(file);

    if (size < 0 || (uintmax_t)size >= SIZE_MAX) {
        fclose(file);
        return NULL;
    }

    rewind(file);

    char* buffer = malloc((size_t)size + 1);

    if (buffer == NULL) {
        fclose(file);
        return NULL;
    }

    size_t read_bytes = fread(
        buffer, 1, (size_t)size, file
    );

    int read_error = ferror(file);

    fclose(file);

    if (read_error || read_bytes != (size_t)size) {
        free(buffer);
        return NULL;
    }

    // El analizador recibe una cadena de texto.
    if (memchr(buffer, '\0', read_bytes) != NULL) {
        free(buffer);
        return NULL;
    }

    buffer[read_bytes] = '\0';

    return buffer;
}

// Muestra los errores del analizador.
static void print_errors(ErrorList* errors) {
    if (errors == NULL || errors->count == 0) {
        return;
    }

    fprintf(stderr,
        "Se encontraron %d error(es):\n",
        errors->count
    );

    ParseError* current = errors->head;

    while (current != NULL) {
        fprintf(stderr,
            "  [Linea %d] %s\n",
            current->line,
            current->message
        );

        current = current->next;
    }
}

// Guarda el arbol en formato DOT.
static int write_dot(ASTNode* root, const char* filename) {
    FILE* file = fopen(filename, "w");

    if (file == NULL) {
        return 0;
    }

    ast_to_dot(root, file);

    int write_error = ferror(file);
    int close_result = fclose(file);

    return !write_error && close_result == 0;
}

/* Guarda un CFG al lado del archivo fuente. */
static int guardar_cfg(const GrafoFuncion *grafo, int entrada) {
    const char *nombre = grafo->funcion->value;
    int longitud = snprintf(NULL, 0, "%s.%s.dot", grafo->archivo, nombre);
    if (longitud < 0) return 0;

    char *ruta = malloc((size_t)longitud + 1);
    if (ruta == NULL) return 0;
    sprintf(ruta, "%s.%s.dot", grafo->archivo, nombre);

    char *temporal = malloc((size_t)longitud + sizeof ".XXXXXX");
    if (temporal == NULL) {
        free(ruta);
        return 0;
    }
    sprintf(temporal, "%s.XXXXXX", ruta);
    int descriptor = mkstemp(temporal);
    int correcto = 0;
    if (descriptor >= 0) {
        FILE *archivo = fdopen(descriptor, "w");
        if (archivo != NULL) {
            correcto = escribir_cfg_dot(archivo, grafo, entrada);
            if (fclose(archivo) != 0) correcto = 0;
            if (correcto) correcto = rename(temporal, ruta) == 0;
        } else {
            close(descriptor);
        }
        if (!correcto) remove(temporal);
    }
    if (correcto) printf("CFG generado en: %s\n", ruta);
    else fprintf(stderr, "Error al escribir %s\n", ruta);
    free(temporal);
    free(ruta);
    return correcto;
}

static int exportar_funciones(ParseResult *resultado, const char *ruta) {
    for (int i = 0; i < resultado->root->child_count; i++) {
        const ASTNode *funcion = resultado->root->children[i];
        if (funcion->type != NODE_FUNC_DEF || funcion->child_count == 0) continue;

        const ASTNode *cuerpo = funcion->children[funcion->child_count - 1];
        if (cuerpo->type != NODE_BLOCK) continue; /* Prototipo sin cuerpo. */

        for (int j = 0; j < i; j++) {
            const ASTNode *anterior = resultado->root->children[j];
            if (anterior->type == NODE_FUNC_DEF && anterior->child_count > 0 &&
                anterior->children[anterior->child_count - 1]->type == NODE_BLOCK &&
                strcmp(anterior->value, funcion->value) == 0) {
                fprintf(stderr, "%s: función duplicada: %s\n", ruta, funcion->value);
                return 2;
            }
        }
        GrafoFuncion grafo = {.archivo = ruta, .funcion = funcion, .errores = resultado->errors};
        int salida = agregar_bloque(&grafo, NULL);
        int entrada = construir_flujo(&grafo, cuerpo, salida);
        if (entrada == SIN_DESTINO) {
            liberar_grafo(&grafo);
            if (resultado->errors->count > 0) {
                fprintf(stderr, "%s (%s): ", ruta, funcion->value);
                print_errors(resultado->errors);
                return 2;
            }
            fprintf(stderr, "%s: no se pudo construir el CFG de %s\n", ruta, funcion->value);
            return 1;
        }
        int correcto = guardar_cfg(&grafo, entrada);
        liberar_grafo(&grafo);
        if (!correcto) return 1;
    }
    return 0;
}

typedef struct {
    const char *ruta;
    ParseResult analisis;
} ArchivoFuente;

static int analizar_archivo(ArchivoFuente *archivo) {
    char *texto = read_file_block(archivo->ruta);
    if (texto == NULL) {
        fprintf(stderr, "Error: no se pudo leer '%s'\n", archivo->ruta);
        return 1;
    }

    archivo->analisis = parse_text(texto);
    free(texto);

    if (archivo->analisis.errors == NULL) {
        fprintf(stderr, "%s: no se pudo crear la lista de errores\n", archivo->ruta);
        return 1;
    }
    if (archivo->analisis.root == NULL || archivo->analisis.errors->count > 0) {
        fprintf(stderr, "%s: ", archivo->ruta);
        if (archivo->analisis.errors->count > 0)
            print_errors(archivo->analisis.errors);
        else
            fputs("no se pudo completar el análisis\n", stderr);
        return 2;
    }
    return 0;
}

int main(int argc, char **argv) {
    int modo_cfg = argc > 1 && strcmp(argv[1], "--cfg") == 0;
    if (argc < 3 || (!modo_cfg && argc != 3)) {
        fprintf(stderr, "Uso: %s entrada salida.dot\n", argv[0]);
        fprintf(stderr, "  o: %s --cfg archivo1 [archivo2 ...]\n", argv[0]);
        return 1;
    }

    int cantidad = modo_cfg ? argc - 2 : 1;
    ArchivoFuente *archivos = calloc((size_t)cantidad, sizeof *archivos);
    if (archivos == NULL) {
        fputs("Memoria insuficiente\n", stderr);
        return 1;
    }

    int estado = 0;
    int leidos = 0;
    for (int i = 0; i < cantidad && estado == 0; i++) {
        archivos[i].ruta = modo_cfg ? argv[i + 2] : argv[1];
        estado = analizar_archivo(&archivos[i]);
        leidos++;
    }

    for (int i = 0; i < cantidad && estado == 0; i++) {
        if (modo_cfg) {
            estado = exportar_funciones(&archivos[i].analisis, archivos[i].ruta);
        } else if (write_dot(archivos[i].analisis.root, argv[2])) {
            printf("AST generado en: %s\n", argv[2]);
        } else {
            fprintf(stderr, "Error: no se pudo escribir '%s'\n", argv[2]);
            estado = 1;
        }
    }

    for (int i = 0; i < leidos; i++) {
        free_parse_result(&archivos[i].analisis);
    }
    free(archivos);
    return estado;
}
