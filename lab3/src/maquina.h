#ifndef MAQUINA_H
#define MAQUINA_H

#include <stddef.h>
#include <stdint.h>

typedef enum { SIN_VALOR, ENTERO, BOOLEANO } TipoValor;

typedef struct {
    TipoValor tipo;
    int32_t numero;
} Valor;

typedef enum { CONSTANTE, CARGAR, GUARDAR, RESTAR, FIN, ESCRIBIR, SALTAR, SALTAR_SI_FALSO } Operacion;

typedef struct {
    Operacion operacion;
    size_t indice;
} Instruccion;

/* Los tres bancos pertenecen al llamador, que inicializa los datos a cero. */
typedef struct {
    const Instruccion *codigo;
    size_t cantidad_codigo;
    const Valor *constantes;
    size_t cantidad_constantes;
    Valor *datos;
    size_t cantidad_datos;
} Maquina;

/* Devuelve NULL al llegar a FIN, o un mensaje de error. */
const char *ejecutar(Maquina *maquina);

#endif
