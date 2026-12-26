#ifndef PROGRAMA_H
#define PROGRAMA_H

#include "cfg.h"

/* Operaciones de consola compartidas por los laboratorios 2 y 3. */

/* Lee y analiza archivo->ruta. Devuelve 0, 1 (fallo interno) o 2 (error de
 * sintaxis) e informa del problema en stderr. El llamador libera el análisis. */
int analizar_archivo(ArchivoFuente *archivo);

void print_errors(ErrorList *errors);

/* Guarda un DOT por función y el grafo global de llamadas. Con directorio NULL
 * los deja junto a cada fuente. Devuelve 0 si todo se escribió. */
int exportar_programa_cfg(const ResultadoAnalisis *resultado, const char *base,
                          const char *directorio);

#endif
