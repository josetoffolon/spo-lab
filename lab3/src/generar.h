#ifndef GENERAR_H
#define GENERAR_H

#include "cfg.h"
#include "imagen.h"

/* Traduce los grafos de flujo a la imagen de la VM21. Exige una función main
 * sin argumentos y la función de errores de la biblioteca.
 *
 * monton: dirección de dram donde termina la pila y empiezan los arreglos.
 * Los errores del programa se añaden a errores con su línea; el módulo no
 * escribe mensajes. Devuelve 0 si la imagen es válida, 1 ante un fallo interno
 * y 2 ante errores del programa. El llamador siempre libera la imagen. */
int generar_imagen(const ResultadoAnalisis *programa, long monton,
                   ImagenPrograma *imagen, ErrorList *errores);

#endif
