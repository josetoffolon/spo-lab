#include "maquina.h"
#include <stdlib.h>
#include <stdio.h>
#include <inttypes.h>

const char *ejecutar(Maquina *maquina) {
    if (!maquina || !maquina->codigo || !maquina->cantidad_codigo ||
        (maquina->cantidad_constantes && !maquina->constantes) ||
        (maquina->cantidad_datos && !maquina->datos)) {
        return "Bancos de memoria invalidos";
    }

    /* Sin saltos, cada instruccion agrega como maximo un valor. */
    if (maquina->cantidad_codigo > SIZE_MAX / sizeof(Valor)) return "Codigo demasiado largo";
    Valor *pila = malloc(maquina->cantidad_codigo * sizeof *pila);
    if (!pila) return "Sin memoria";

    size_t altura = 0;
    int terminado = 0;
    const char *error = NULL;
    for (size_t pc = 0; pc < maquina->cantidad_codigo && !terminado && !error; pc++) {
        Instruccion instruccion = maquina->codigo[pc];
        size_t indice = instruccion.indice;
        switch (instruccion.operacion) {
            case CONSTANTE:
                if (indice >= maquina->cantidad_constantes) error = "Constante fuera de rango";
                else pila[altura++] = maquina->constantes[indice];
                break;
            case CARGAR:
                if (indice >= maquina->cantidad_datos) error = "Variable fuera de rango";
                else if (maquina->datos[indice].tipo == SIN_VALOR) error = "Variable sin valor";
                else pila[altura++] = maquina->datos[indice];
                break;
            case GUARDAR:
                if (indice >= maquina->cantidad_datos) error = "Variable fuera de rango";
                else if (!altura) error = "Pila vacia";
                else maquina->datos[indice] = pila[--altura];
                break;
            case RESTAR:
                if (altura < 2) error = "Faltan operandos";
                else if (pila[altura-2].tipo != ENTERO || pila[altura-1].tipo != ENTERO)
                    error = "RESTAR requiere dos enteros";
                else {
                    int64_t resta = (int64_t)pila[altura-2].numero - pila[altura-1].numero;
                    if (resta < INT32_MIN || resta > INT32_MAX) error = "Resta fuera de rango";
                    else {
                        altura--;
                        pila[altura-1].numero = (int32_t)resta;
                    }
                }
                break;
            case ESCRIBIR:
                if (!altura) error = "Pila vacia";
                else {
                    Valor puerto = pila[--altura];
                    if (printf("%" PRId32 "\n", puerto.numero) < 0) error = "Error de salida";
                }
                break;
            case FIN:
                terminado = 1;
                break;
            default:
                error = "Instruccion desconocida";
        }
    }
    free(pila);
    if (error) return error;
    return terminado ? NULL : "Falta FIN";
}
