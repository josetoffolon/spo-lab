#include "biblioteca.h"
#include "generar.h"
#include "programa.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

/* Límites de la frontera pila/montón; ambos lados necesitan espacio. */
enum { MONTON_PREDEFINIDO = 16384, MONTON_MINIMO = 256, MONTON_MAXIMO = 32767 };

typedef struct {
    const char *salida, *directorio_cfg;
    int con_cfg;
    long monton;
    char **fuentes;
    int cantidad;
} Opciones;

static int leer_opciones(int argc, char **argv, Opciones *o) {
    *o = (Opciones){.monton = MONTON_PREDEFINIDO};
    int i = 1;
    for (; i < argc && argv[i][0] == '-'; i++) {
        if (!strcmp(argv[i], "--cfg")) { o->con_cfg = 1; continue; }
        if (i + 1 == argc) return 0;
        const char *opcion = argv[i++];
        if (!strcmp(opcion, "-o")) o->salida = argv[i];
        else if (!strcmp(opcion, "--cfg-dir")) {
            struct stat datos;
            o->con_cfg = 1;
            o->directorio_cfg = argv[i];
            if (stat(argv[i], &datos) || !S_ISDIR(datos.st_mode)) {
                fprintf(stderr, "Directorio inválido: %s\n", argv[i]);
                return 0;
            }
        } else if (!strcmp(opcion, "--monton")) {
            char *fin;
            o->monton = strtol(argv[i], &fin, 10);
            if (*fin || o->monton < MONTON_MINIMO || o->monton > MONTON_MAXIMO) {
                fprintf(stderr, "--monton debe estar entre %d y %d\n", MONTON_MINIMO, MONTON_MAXIMO);
                return 0;
            }
        } else return 0;
    }
    o->fuentes = argv + i;
    o->cantidad = argc - i;
    return o->salida && o->cantidad > 0;
}

static int guardar_listado(const char *ruta, const ImagenPrograma *imagen) {
    FILE *archivo = fopen(ruta, "w");
    if (!archivo) { perror(ruta); return 1; }
    int correcto = escribir_listado(archivo, imagen);
    if (fclose(archivo)) correcto = 0;
    if (correcto) return 0;
    fprintf(stderr, "Error al escribir %s\n", ruta);
    return 1;
}

static void mostrar_errores_analisis(const ResultadoAnalisis *resultado) {
    for (size_t i = 0; i < resultado->cantidad; i++) {
        const GrafoFuncion *grafo = &resultado->funciones[i];
        if (!grafo->errores || !grafo->errores->count) continue;
        fprintf(stderr, "%s (%s): ", grafo->archivo, grafo->funcion->value);
        print_errors(grafo->errores);
    }
}

/* Los grafos se exportan sin la biblioteca, que ocupa el final del resultado. */
static int exportar_grafos(const ResultadoAnalisis *resultado, const Opciones *o) {
    ResultadoAnalisis usuario = *resultado;
    while (usuario.cantidad && !strcmp(usuario.funciones[usuario.cantidad - 1].archivo, BIBLIOTECA_RUTA))
        usuario.cantidad--;
    return exportar_programa_cfg(&usuario, o->fuentes[0], o->directorio_cfg);
}

static int compilar(const ArchivoFuente *archivos, const Opciones *o) {
    ResultadoAnalisis resultado = analizar_programa(archivos, (size_t)o->cantidad + 1);
    ImagenPrograma imagen = {0};
    ErrorList *errores = error_list_create();
    int estado = errores ? resultado.estado : 1;
    if (estado == 2) mostrar_errores_analisis(&resultado);
    if (!estado && o->con_cfg) estado = exportar_grafos(&resultado, o);
    if (!estado) {
        estado = generar_imagen(&resultado, o->monton, &imagen, errores);
        print_errors(errores);
    }
    if (!estado) estado = guardar_listado(o->salida, &imagen);
    if (estado == 1) fputs("No se pudo completar la generación\n", stderr);
    error_list_free(errores);
    liberar_imagen(&imagen);
    liberar_resultado_analisis(&resultado);
    return estado;
}

int main(int argc, char **argv) {
    Opciones o;
    if (!leer_opciones(argc, argv, &o)) {
        fprintf(stderr, "Uso: %s -o salida.asm [--cfg | --cfg-dir directorio] [--monton N] fuente1 [fuente2 ...]\n", argv[0]);
        return 1;
    }
    ArchivoFuente *archivos = calloc((size_t)o.cantidad + 1, sizeof *archivos);
    if (!archivos) { fputs("Memoria insuficiente\n", stderr); return 1; }

    int estado = 0;
    for (int i = 0; i < o.cantidad && !estado; i++) {
        archivos[i].ruta = o.fuentes[i];
        estado = analizar_archivo(&archivos[i]);
    }
    if (!estado) {
        archivos[o.cantidad].ruta = BIBLIOTECA_RUTA;
        archivos[o.cantidad].analisis = parse_text(BIBLIOTECA_FUENTE);
        estado = compilar(archivos, &o);
    }
    for (int i = 0; i <= o.cantidad; i++) free_parse_result(&archivos[i].analisis);
    free(archivos);
    return estado;
}
