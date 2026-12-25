#define _POSIX_C_SOURCE 200809L
#include "maquina.h"
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* VM21, version 1. Cada registro ocupa cinco bytes:
   un codigo y un operando de 32 bits en orden little-endian. */
static const char firma[] = "VM21\1";
enum { DATO = 16, CONST_ENTERA, CONST_BOOLEANA };
static const struct {
    const char *nombre;
    unsigned char codigo;
    int con_operando;
} tabla[] = {
    {".dato", DATO, 0}, {".entero", CONST_ENTERA, 1}, {".booleano", CONST_BOOLEANA, 1},
    {"CONSTANTE", CONSTANTE, 1}, {"CARGAR", CARGAR, 1}, {"GUARDAR", GUARDAR, 1},
    {"RESTAR", RESTAR, 0}, {"FIN", FIN, 0}, {"ESCRIBIR", ESCRIBIR, 0}
};

static int ensamblar(FILE *entrada, FILE *binario) {
    if (fwrite(firma, 1, 5, binario) != 5) return 0;
    char *linea = NULL;
    size_t capacidad = 0, numero = 0;
    ssize_t largo;
    int correcto = 1;
    while (correcto && (largo = getline(&linea, &capacidad, entrada)) >= 0) {
        numero++;
        if (memchr(linea, 0, (size_t)largo)) { correcto = 0; break; }
        linea[strcspn(linea, "#")] = 0;
        char *nombre = strtok(linea, " \t\r\n");
        if (!nombre) continue;
        char *argumento = strtok(NULL, " \t\r\n");
        size_t i = 0, total = sizeof tabla / sizeof tabla[0];
        while (i < total && strcmp(nombre, tabla[i].nombre) != 0) i++;
        if (i == total || tabla[i].con_operando != (argumento != NULL) ||
            strtok(NULL, " \t\r\n")) { correcto = 0; break; }

        long valor = 0;
        unsigned char codigo = tabla[i].codigo;
        if (argumento) {
            char *fin;
            errno = 0;
            valor = strtol(argumento, &fin, 10);
            if (errno || *fin || valor < INT32_MIN || valor > INT32_MAX ||
                (codigo != CONST_ENTERA && valor < 0) ||
                (codigo == CONST_BOOLEANA && valor > 1)) { correcto = 0; break; }
        }
        uint32_t bits = (uint32_t)valor;
        unsigned char registro[] = {codigo, bits, bits >> 8, bits >> 16, bits >> 24};
        correcto = fwrite(registro, 1, 5, binario) == 5;
    }
    if (!correcto) fprintf(stderr, "Error al ensamblar la linea %zu\n", numero);
    free(linea);
    return correcto && feof(entrada) && !ferror(entrada);
}

static int procesar_modulo(FILE *archivo, int iniciar) {
    unsigned char registro[5];
    if (fseek(archivo, 0, SEEK_END)) return 0;
    long largo = ftell(archivo);
    if (largo < 10 || largo % 5 || fseek(archivo, 0, SEEK_SET) ||
        fread(registro, 1, 5, archivo) != 5 || memcmp(registro, firma, 5)) return 0;
    size_t cantidad = (size_t)(largo / 5 - 1);
    Instruccion *codigo = calloc(cantidad, sizeof *codigo);
    Valor *constantes = calloc(cantidad, sizeof *constantes);
    Valor *datos = calloc(cantidad, sizeof *datos);
    Maquina maquina = {codigo, 0, constantes, 0, datos, 0};
    int correcto = codigo && constantes && datos;
    for (size_t i = 0; correcto && i < cantidad; i++) {
        if (fread(registro, 1, 5, archivo) != 5) { correcto = 0; break; }
        uint32_t bits = 0;
        for (int j = 4; j >= 1; j--) bits = (bits << 8) | registro[j];
        unsigned char op = registro[0];
        if (op == CONST_ENTERA || op == CONST_BOOLEANA) {
            if (op == CONST_BOOLEANA && bits > 1) { correcto = 0; break; }
            int64_t valor = bits;
            if (bits > INT32_MAX) valor -= INT64_C(4294967296);
            constantes[maquina.cantidad_constantes++] = (Valor){
                op == CONST_ENTERA ? ENTERO : BOOLEANO, (int32_t)valor
            };
        } else if (op == DATO && !bits) {
            maquina.cantidad_datos++;
        } else if (op <= ESCRIBIR && (op <= GUARDAR || !bits)) {
            codigo[maquina.cantidad_codigo++] = (Instruccion){op, bits};
        } else correcto = 0;
    }
    if (!maquina.cantidad_codigo || codigo[maquina.cantidad_codigo - 1].operacion != FIN)
        correcto = 0;
    for (size_t i = 0; correcto && i < maquina.cantidad_codigo; i++) {
        Instruccion ins = codigo[i];
        if (ins.operacion == CONSTANTE) correcto = ins.indice < maquina.cantidad_constantes;
        if (ins.operacion == GUARDAR || ins.operacion == CARGAR)
            correcto = ins.indice < maquina.cantidad_datos;
    }
    if (correcto && iniciar) {
        const char *error = ejecutar(&maquina);
        if (error) { fprintf(stderr, "%s\n", error); correcto = 0; }
    }
    free(datos);
    free(constantes);
    free(codigo);
    return correcto;
}

int main(int argc, char **argv) {
    int crear = argc == 4 && strcmp(argv[1], "ensamblar") == 0;
    if (!crear && !(argc == 3 && strcmp(argv[1], "ejecutar") == 0)) {
        fprintf(stderr, "Uso: vm21 ensamblar fuente.asm salida.bin | vm21 ejecutar salida.bin\n");
        return 1;
    }
    FILE *entrada = fopen(argv[2], crear ? "r" : "rb");
    if (!entrada) { perror(argv[2]); return 1; }
    int correcto;
    if (crear) {
        FILE *temporal = tmpfile();
        correcto = temporal && ensamblar(entrada, temporal) && procesar_modulo(temporal, 0);
        if (correcto) {
            rewind(temporal);
            FILE *salida = fopen(argv[3], "wb");
            correcto = salida != NULL;
            unsigned char bloque[4096];
            size_t n;
            while (correcto && (n = fread(bloque, 1, sizeof bloque, temporal)) > 0)
                correcto = fwrite(bloque, 1, n, salida) == n;
            if (ferror(temporal)) correcto = 0;
            if (salida && fclose(salida)) correcto = 0;
        }
        if (temporal) fclose(temporal);
    } else correcto = procesar_modulo(entrada, 1);
    fclose(entrada);
    if (!correcto) fprintf(stderr, "No se pudo procesar el modulo\n");
    return correcto ? 0 : 1;
}
