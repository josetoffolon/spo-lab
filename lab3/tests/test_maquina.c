#include "maquina.h"
#include <assert.h>
#include <stdio.h>

int main(void) {
    const Valor constantes[] = {{ENTERO, 3}, {ENTERO, 1}, {BOOLEANO, 1}};
    Valor datos[2] = {0};
    const Instruccion codigo[] = {
        {CONSTANTE, 0}, {CONSTANTE, 1}, {RESTAR, 0}, {GUARDAR, 0},
        {CARGAR, 0}, {GUARDAR, 1}, {CONSTANTE, 2}, {GUARDAR, 0}, {FIN, 0}
    };
    Maquina maquina = {codigo, sizeof codigo / sizeof codigo[0], constantes, 3, datos, 2};
    assert(ejecutar(&maquina) == NULL);
    assert(datos[1].tipo == ENTERO && datos[1].numero == 2);
    puts("Resta en pila: 3 - 1 = 2");
    assert(datos[0].tipo == BOOLEANO && datos[0].numero == 1);
    puts("Cambio de tipo: entero a booleano OK");

    const Instruccion invalido[] = {{CARGAR, 0}, {CONSTANTE, 1}, {RESTAR, 0}, {FIN, 0}};
    maquina.codigo = invalido;
    maquina.cantidad_codigo = sizeof invalido / sizeof invalido[0];
    assert(ejecutar(&maquina) != NULL);
    puts("Resta con booleano: error detectado");
    return 0;
}
