#define _POSIX_C_SOURCE 200809L
#include "cfg.h"
#include <limits.h>
#include <stdint.h>
#include <string.h>

/* La pila crece desde 0; las variables ocupan la mitad alta de dram. */
enum { BASE_VARIABLES = 32768 };

typedef struct {
    FILE *codigo;
    const char **variables;
    int cantidad;
    int literales[256];
    int total_literales;
} Listado;

static int posicion(Listado *lista, const char *nombre) {
    for (int i = 0; i < lista->cantidad; i++)
        if (strcmp(lista->variables[i], nombre) == 0) return BASE_VARIABLES + i;
    if (lista->cantidad == BASE_VARIABLES) return -1;
    const char **nuevas = realloc(lista->variables, (lista->cantidad + 1) * sizeof *nuevas);
    if (!nuevas) return -1;
    lista->variables = nuevas;
    lista->variables[lista->cantidad] = nombre;
    return BASE_VARIABLES + lista->cantidad++;
}

static int expresion(Listado *lista, const ASTNode *nodo) {
    if (nodo->type == NODE_IDENTIFIER) {
        int pos = posicion(lista, nodo->value);
        return pos >= 0 && fprintf(lista->codigo, "    cargar %d\n", pos) > 0;
    }
    if (nodo->type == NODE_LITERAL) {
        char *fin;
        long valor = strtol(nodo->value, &fin, 10);
        if (fin == nodo->value || *fin || valor < 0 || valor > UINT8_MAX) return 0;
        int pos = 0;
        while (pos < lista->total_literales && lista->literales[pos] != valor) pos++;
        if (pos == lista->total_literales) lista->literales[lista->total_literales++] = (int)valor;
        return fprintf(lista->codigo, "    constante %d\n", pos) > 0;
    }
    if (nodo->type == NODE_BINARY_OP && strcmp(nodo->value, "-") == 0)
        return expresion(lista, nodo->children[0]) && expresion(lista, nodo->children[1])
            && fputs("    sub\n", lista->codigo) >= 0;
    return 0;
}

static int sentencia(Listado *lista, const ASTNode *nodo) {
    if (nodo->type == NODE_BINARY_OP && strcmp(nodo->value, "=") == 0 &&
        nodo->children[0]->type == NODE_IDENTIFIER) {
        int pos = posicion(lista, nodo->children[0]->value);
        return pos >= 0 && expresion(lista, nodo->children[1]) &&
               fprintf(lista->codigo, "    guardar %d\n", pos) > 0;
    }
    if (nodo->type == NODE_CALL && nodo->children[0]->type == NODE_IDENTIFIER &&
        strcmp(nodo->children[0]->value, "escribir") == 0 && nodo->children[1]->child_count == 1)
        return expresion(lista, nodo->children[1]->children[0]) &&
               fputs("    escribir\n", lista->codigo) >= 0;
    return 0;
}

static int generar(Listado *lista, const GrafoFuncion *grafo) {
    FILE *codigo = lista->codigo;
    fprintf(codigo, "[section pram, code]\n    inicio\n    salto bloque%d\n", grafo->entrada);
    for (int i = grafo->cantidad_bloques - 1; i >= 0; i--) {
        const BloqueCFG *bloque = &grafo->bloques[i];
        fprintf(codigo, "bloque%d:\n", i);
        if (!bloque->operacion) {
            fputs("    fin\n", codigo);
            continue;
        }
        if (bloque->siguiente_falso != SIN_DESTINO) {
            if (!expresion(lista, bloque->operacion)) return 0;
            fprintf(codigo, "    saltocero bloque%d\n", bloque->siguiente_falso);
        } else if (bloque->operacion->type != NODE_BREAK && !sentencia(lista, bloque->operacion)) {
            return 0;
        }
        fprintf(codigo, "    salto bloque%d\n", bloque->siguiente);
    }
    return !ferror(codigo);
}

int main(int argc, char **argv) {
    if (argc != 3) {
        fprintf(stderr, "Uso: generar fuente.txt salida.asm\n");
        return 1;
    }
    FILE *entrada = fopen(argv[1], "rb");
    if (!entrada) { perror(argv[1]); return 1; }
    char *texto = NULL;
    size_t capacidad = 0;
    ssize_t n = getdelim(&texto, &capacidad, '\0', entrada);
    int valido = n > 0 && feof(entrada) && !ferror(entrada);
    fclose(entrada);
    if (!valido) { free(texto); fputs("Fuente vacia o invalida\n", stderr); return 1; }

    ArchivoFuente archivo = {.ruta = argv[1], .analisis = parse_text(texto)};
    free(texto);
    ResultadoAnalisis analisis = analizar_programa(&archivo, 1);
    Listado lista = {.codigo = tmpfile()};
    valido = lista.codigo && !analisis.estado && analisis.cantidad == 1;
    if (valido) {
        const ASTNode *funcion = analisis.funciones[0].funcion;
        valido = strcmp(funcion->value, "main") == 0;
        for (int i = 0; valido && i < funcion->child_count; i++)
            if (funcion->children[i]->type == NODE_ARG_LIST)
                valido = funcion->children[i]->child_count == 0;
    }
    if (valido) valido = generar(&lista, &analisis.funciones[0]);
    if (valido) valido = fseek(lista.codigo, 0, SEEK_SET) == 0;
    if (valido) {
        FILE *salida = fopen(argv[2], "wb");
        if (!salida) { perror(argv[2]); valido = 0; }
        else {
            if (lista.total_literales) fputs("[section cram, data]\n", salida);
            for (int i = 0; i < lista.total_literales; i++) fprintf(salida, "    db %d\n", lista.literales[i]);
            char buffer[4096];
            size_t leidos;
            while ((leidos = fread(buffer, 1, sizeof buffer, lista.codigo)) > 0 && valido)
                valido = fwrite(buffer, 1, leidos, salida) == leidos;
            if (ferror(lista.codigo) || ferror(salida)) valido = 0;
            if (fclose(salida)) valido = 0;
        }
    }
    if (!valido) fputs("No se pudo generar el listado: revise la fuente y las operaciones admitidas.\n", stderr);
    if (lista.codigo) fclose(lista.codigo);
    free(lista.variables);
    liberar_resultado_analisis(&analisis);
    free_parse_result(&archivo.analisis);
    return valido ? 0 : 1;
}
