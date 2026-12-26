#include <sys/stat.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "programa.h"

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
