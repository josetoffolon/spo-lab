#define _POSIX_C_SOURCE 200809L
#include "imagen.h"
#include <stdlib.h>
#include <string.h>

/* Amplía un arreglo en un elemento sin inicializarlo. */
static void *ampliar(void *arreglo, size_t cantidad, size_t tamano) {
    if (cantidad >= SIZE_MAX / tamano - 1) return NULL;
    return realloc(arreglo, (cantidad + 1) * tamano);
}

Fragmento *imagen_agregar_fragmento(ImagenPrograma *imagen, const char *nombre) {
    Fragmento *nuevos = ampliar(imagen->fragmentos, imagen->cantidad_fragmentos, sizeof *nuevos);
    if (!nuevos) return NULL;
    imagen->fragmentos = nuevos;
    Fragmento *fragmento = &nuevos[imagen->cantidad_fragmentos];
    *fragmento = (Fragmento){.nombre = strdup(nombre)};
    if (!fragmento->nombre) return NULL;
    imagen->cantidad_fragmentos++;
    return fragmento;
}

GrupoInstrucciones *fragmento_agregar_grupo(Fragmento *fragmento, const char *nombre) {
    GrupoInstrucciones *nuevos = ampliar(fragmento->grupos, fragmento->cantidad_grupos, sizeof *nuevos);
    if (!nuevos) return NULL;
    fragmento->grupos = nuevos;
    GrupoInstrucciones *grupo = &nuevos[fragmento->cantidad_grupos];
    *grupo = (GrupoInstrucciones){.nombre = strdup(nombre)};
    if (!grupo->nombre) return NULL;
    fragmento->cantidad_grupos++;
    return grupo;
}

int fragmento_agregar_variable(Fragmento *fragmento, const char *nombre) {
    char **nuevas = ampliar(fragmento->variables, fragmento->cantidad_variables, sizeof *nuevas);
    if (!nuevas) return 0;
    fragmento->variables = nuevas;
    nuevas[fragmento->cantidad_variables] = strdup(nombre);
    if (!nuevas[fragmento->cantidad_variables]) return 0;
    fragmento->cantidad_variables++;
    return 1;
}

InstruccionVM *grupo_agregar_instruccion(GrupoInstrucciones *grupo, const char *mnemonico) {
    InstruccionVM *nuevas = ampliar(grupo->instrucciones, grupo->cantidad, sizeof *nuevas);
    if (!nuevas) return NULL;
    grupo->instrucciones = nuevas;
    InstruccionVM *instruccion = &nuevas[grupo->cantidad];
    *instruccion = (InstruccionVM){.mnemonico = strdup(mnemonico)};
    if (!instruccion->mnemonico) return NULL;
    grupo->cantidad++;
    return instruccion;
}

int instruccion_agregar_numero(InstruccionVM *instruccion, long numero) {
    if (instruccion->cantidad_operandos == OPERANDOS_POR_INSTRUCCION) return 0;
    instruccion->operandos[instruccion->cantidad_operandos++] = (Operando){.numero = numero};
    return 1;
}

int instruccion_agregar_etiqueta(InstruccionVM *instruccion, const char *etiqueta) {
    if (instruccion->cantidad_operandos == OPERANDOS_POR_INSTRUCCION) return 0;
    char *copia = strdup(etiqueta);
    if (!copia) return 0;
    instruccion->operandos[instruccion->cantidad_operandos++] = (Operando){.etiqueta = copia};
    return 1;
}

long imagen_agregar_dato(ImagenPrograma *imagen, const char *prefijo, const uint8_t *bytes, size_t tamano) {
    for (size_t i = 0; i < imagen->cantidad_datos; i++) {
        const ElementoDato *dato = &imagen->datos[i];
        /* El prefijo distingue la clase: una cadena no se confunde con un valor. */
        if (dato->tamano == tamano && !strncmp(dato->nombre, prefijo, strlen(prefijo)) &&
            !memcmp(dato->bytes, bytes, tamano)) return (long)dato->direccion;
    }
    ElementoDato *nuevos = ampliar(imagen->datos, imagen->cantidad_datos, sizeof *nuevos);
    if (!nuevos) return -1;
    imagen->datos = nuevos;
    int largo = snprintf(NULL, 0, "%s%zu", prefijo, imagen->cantidad_datos);
    ElementoDato dato = {
        .nombre = malloc((size_t)largo + 1), .bytes = malloc(tamano),
        .tamano = tamano, .direccion = imagen->tamano_datos
    };
    if (!dato.nombre || !dato.bytes) {
        free(dato.nombre);
        free(dato.bytes);
        return -1;
    }
    snprintf(dato.nombre, (size_t)largo + 1, "%s%zu", prefijo, imagen->cantidad_datos);
    memcpy(dato.bytes, bytes, tamano);
    nuevos[imagen->cantidad_datos++] = dato;
    imagen->tamano_datos += tamano;
    return (long)dato.direccion;
}

int escribir_listado(FILE *archivo, const ImagenPrograma *imagen) {
    fputs("[section cram, data]\n", archivo);
    for (size_t i = 0; i < imagen->cantidad_datos; i++) {
        const ElementoDato *dato = &imagen->datos[i];
        fprintf(archivo, "; %s: direccion %zu\n    db ", dato->nombre, dato->direccion);
        for (size_t j = 0; j < dato->tamano; j++)
            fprintf(archivo, "%s%u", j ? ", " : "", dato->bytes[j]);
        fputc('\n', archivo);
    }
    fputs("[section pram, code]\n", archivo);
    for (size_t i = 0; i < imagen->cantidad_fragmentos; i++) {
        const Fragmento *fragmento = &imagen->fragmentos[i];
        fprintf(archivo, "; ---- %s ----\n", fragmento->nombre);
        for (size_t j = 0; j < fragmento->cantidad_variables; j++)
            fprintf(archivo, "; %s %zu: %s\n", j < fragmento->cantidad_argumentos ? "argumento" : "local",
                    j, fragmento->variables[j]);
        for (size_t j = 0; j < fragmento->cantidad_grupos; j++) {
            const GrupoInstrucciones *grupo = &fragmento->grupos[j];
            fprintf(archivo, "%s:\n", grupo->nombre);
            for (size_t k = 0; k < grupo->cantidad; k++) {
                const InstruccionVM *instruccion = &grupo->instrucciones[k];
                fprintf(archivo, "    %s", instruccion->mnemonico);
                for (int n = 0; n < instruccion->cantidad_operandos; n++) {
                    const Operando *operando = &instruccion->operandos[n];
                    fputs(n ? ", " : " ", archivo);
                    if (operando->etiqueta) fputs(operando->etiqueta, archivo);
                    else fprintf(archivo, "%ld", operando->numero);
                }
                fputc('\n', archivo);
            }
        }
    }
    return !ferror(archivo);
}

void liberar_imagen(ImagenPrograma *imagen) {
    if (!imagen) return;
    for (size_t i = 0; i < imagen->cantidad_datos; i++) {
        free(imagen->datos[i].nombre);
        free(imagen->datos[i].bytes);
    }
    for (size_t i = 0; i < imagen->cantidad_fragmentos; i++) {
        Fragmento *fragmento = &imagen->fragmentos[i];
        for (size_t j = 0; j < fragmento->cantidad_grupos; j++) {
            GrupoInstrucciones *grupo = &fragmento->grupos[j];
            for (size_t k = 0; k < grupo->cantidad; k++) {
                for (int n = 0; n < grupo->instrucciones[k].cantidad_operandos; n++)
                    free(grupo->instrucciones[k].operandos[n].etiqueta);
                free(grupo->instrucciones[k].mnemonico);
            }
            free(grupo->instrucciones);
            free(grupo->nombre);
        }
        for (size_t j = 0; j < fragmento->cantidad_variables; j++) free(fragmento->variables[j]);
        free(fragmento->variables);
        free(fragmento->grupos);
        free(fragmento->nombre);
    }
    free(imagen->datos);
    free(imagen->fragmentos);
    *imagen = (ImagenPrograma){0};
}
