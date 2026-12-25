#define _POSIX_C_SOURCE 200809L
#include <unistd.h>
#include <sys/stat.h>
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

/* Conserva la ruta fuente por defecto; con --out usa solo el nombre del archivo. */
static char *ruta_dot(const char *directorio, const char *fuente, const char *nombre) {
    const char *barra = strrchr(fuente, '/');
    const char *base = directorio && barra ? barra + 1 : fuente;
    const char *prefijo = directorio ? directorio : "";
    const char *separador = directorio ? "/" : "";
    int largo = snprintf(NULL, 0, "%s%s%s.%s.dot", prefijo, separador, base, nombre);
    if (largo < 0) return NULL;
    char *ruta = malloc((size_t)largo + 1);
    if (ruta) snprintf(ruta, (size_t)largo + 1, "%s%s%s.%s.dot", prefijo, separador, base, nombre);
    return ruta;
}

static int guardar_cfg(const GrafoFuncion *grafo, int entrada, const char *directorio) {
    char *ruta = ruta_dot(directorio, grafo->archivo, grafo->funcion->value);
    if (ruta == NULL) return 0;
    char *temporal = malloc(strlen(ruta) + sizeof ".XXXXXX");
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

/* Los identificadores del lenguaje solo contienen letras, dígitos y "_". */
static void escribir_llamadas(FILE *archivo, const char *origen, const ASTNode *nodo) {
    if (nodo == NULL) return;
    if (nodo->type == NODE_CALL && nodo->child_count > 0) {
        const ASTNode *destino = nodo->children[0];
        if (destino->type == NODE_IDENTIFIER) {
            fprintf(archivo, "  \"%s\" -> \"%s\";\n", origen, destino->value);
        }
    }
    for (int i = 0; i < nodo->child_count; i++) {
        escribir_llamadas(archivo, origen, nodo->children[i]);
    }
}

static int exportar_programa_cfg(const ResultadoAnalisis *resultado, const char *base,
                                 const char *directorio) {
    for (size_t i = 0; i < resultado->cantidad; i++) {
        const GrafoFuncion *grafo = &resultado->funciones[i];
        if (strcmp(grafo->funcion->value, "main") == 0) base = grafo->archivo;
    }

    /* El guion evita colisiones con el DOT de una función llamada "llamadas". */
    char *ruta = ruta_dot(directorio, base, "llamadas-global");
    char *temporal = ruta ? malloc(strlen(ruta) + sizeof ".XXXXXX") : NULL;
    int estado = 1;
    if (ruta && temporal) {
        sprintf(temporal, "%s.XXXXXX", ruta);
        int descriptor = mkstemp(temporal);
        if (descriptor >= 0) {
            FILE *salida = fdopen(descriptor, "w");
            if (salida) {
                fputs("strict digraph Llamadas {\n", salida);
                estado = 0;
                for (size_t i = 0; i < resultado->cantidad && estado == 0; i++) {
                    const GrafoFuncion *grafo = &resultado->funciones[i];
                    if (!guardar_cfg(grafo, grafo->entrada, directorio)) {
                        estado = 1;
                        break;
                    }
                    fprintf(salida, "  \"%s\";\n", grafo->funcion->value);
                    for (int j = 0; j < grafo->cantidad_bloques; j++) {
                        escribir_llamadas(salida, grafo->funcion->value, grafo->bloques[j].operacion);
                    }
                }
                fputs("}\n", salida);
                if (ferror(salida) && estado == 0) estado = 1;
                if (fclose(salida) != 0 && estado == 0) estado = 1;
                if (estado == 0 && rename(temporal, ruta) != 0) estado = 1;
            } else {
                close(descriptor);
            }
            if (estado != 0) remove(temporal);
        }
        if (estado == 0) printf("Grafo de llamadas en: %s\n", ruta);
    }
    if (estado == 1) fputs("No se pudo completar la exportación de los grafos\n", stderr);
    free(temporal);
    free(ruta);
    return estado;
}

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
    const char *directorio = NULL;
    int primero = 2;
    if (modo_cfg && argc > 2 && strcmp(argv[2], "--out") == 0) {
        primero = 4;
        if (argc >= 5) {
            directorio = argv[3];
            struct stat datos;
            if (stat(directorio, &datos) != 0 || !S_ISDIR(datos.st_mode)) {
                fprintf(stderr, "Directorio de salida inválido: %s\n", directorio);
                return 1;
            }
        }
    }
    if ((modo_cfg && argc <= primero) || argc < 3 || (!modo_cfg && argc != 3)) {
        fprintf(stderr, "Uso: %s entrada salida.dot\n", argv[0]);
        fprintf(stderr, "  o: %s --cfg [--out directorio] archivo1 [archivo2 ...]\n", argv[0]);
        return 1;
    }

    int cantidad = modo_cfg ? argc - primero : 1;
    ArchivoFuente *archivos = calloc((size_t)cantidad, sizeof *archivos);
    if (archivos == NULL) {
        fputs("Memoria insuficiente\n", stderr);
        return 1;
    }

    int estado = 0;
    int leidos = 0;
    for (int i = 0; i < cantidad && estado == 0; i++) {
        archivos[i].ruta = modo_cfg ? argv[i + primero] : argv[1];
        estado = analizar_archivo(&archivos[i]);
        leidos++;
    }

    if (estado == 0) {
        if (modo_cfg) {
            ResultadoAnalisis resultado = analizar_programa(archivos, (size_t)cantidad);
            estado = resultado.estado;
            if (estado == 0) {
                estado = exportar_programa_cfg(&resultado, archivos[0].ruta, directorio);
            } else {
                for (size_t i = 0; i < resultado.cantidad; i++) {
                    GrafoFuncion *grafo = &resultado.funciones[i];
                    if (grafo->errores && grafo->errores->count > 0) {
                        fprintf(stderr, "%s (%s): ", grafo->archivo, grafo->funcion->value);
                        print_errors(grafo->errores);
                    }
                }
                if (estado == 1) fputs("No se pudo completar el análisis CFG\n", stderr);
            }
            liberar_resultado_analisis(&resultado);
        } else if (write_dot(archivos[0].analisis.root, argv[2])) {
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
