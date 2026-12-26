#define _POSIX_C_SOURCE 200809L
#include "cfg.h"
#include <limits.h>
#include <stdint.h>
#include <string.h>

/* Las posiciones son relativas al marco de la llamada actual. */

typedef struct {
    FILE *codigo;
    const ResultadoAnalisis *programa;
    const char **variables;
    int cantidad;
    int literales[256];
    int total_literales;
} Listado;

static int posicion(Listado *lista, const char *nombre) {
    for (int i = 0; i < lista->cantidad; i++)
        if (strcmp(lista->variables[i], nombre) == 0) return i;
    if (lista->cantidad >= UINT16_MAX / 2) return -1;
    const char **nuevas = realloc(lista->variables, (lista->cantidad + 1) * sizeof *nuevas);
    if (!nuevas) return -1;
    lista->variables = nuevas;
    lista->variables[lista->cantidad] = nombre;
    return lista->cantidad++;
}

static const ASTNode *parametros(const ASTNode *funcion) {
    for (int i = 0; i < funcion->child_count; i++)
        if (funcion->children[i]->type == NODE_ARG_LIST) return funcion->children[i];
    return NULL;
}

static int expresion(Listado *lista, const ASTNode *nodo) {
    if (nodo->type == NODE_CALL && nodo->children[0]->type == NODE_IDENTIFIER) {
        const char *nombre = nodo->children[0]->value;
        const ASTNode *args = nodo->children[1];
        for (size_t i = 0; i < lista->programa->cantidad; i++) {
            const ASTNode *funcion = lista->programa->funciones[i].funcion;
            if (strcmp(funcion->value, nombre)) continue;
            const ASTNode *params = parametros(funcion);
            if (!params || args->child_count != params->child_count) {
                fprintf(stderr, "Numero incorrecto de argumentos para %s\n", nombre);
                return 0;
            }
            for (int j = 0; j < args->child_count; j++)
                if (!expresion(lista, args->children[j])) return 0;
            return fprintf(lista->codigo, "    llamar funcion%zu\n", i) > 0;
        }
        fprintf(stderr, "Funcion desconocida: %s\n", nombre);
        return 0;
    }
    if (nodo->type == NODE_IDENTIFIER) {
        int pos = posicion(lista, nodo->value);
        return pos >= 0 && fprintf(lista->codigo, "    leerlocal %d\n    leerlocal %d\n", 2 * pos, 2 * pos + 1) > 0;
    }
    if (nodo->type == NODE_LITERAL) {
        /* Cada valor ocupa dos bytes: contenido y tipo (0 entero, 1 booleano).
           Las constantes 0 y 1 se reservan al inicio del banco. */
        if (strcmp(nodo->value, "true") == 0 || strcmp(nodo->value, "false") == 0) {
            int valor = strcmp(nodo->value, "true") == 0;
            return fprintf(lista->codigo, "    constante %d\n    constante 1\n", valor) > 0;
        }
        char *fin;
        long valor = strtol(nodo->value, &fin, 10);
        if (fin == nodo->value || *fin || valor < 0 || valor > UINT8_MAX) return 0;
        int pos = 0;
        while (pos < lista->total_literales && lista->literales[pos] != valor) pos++;
        if (pos == lista->total_literales) lista->literales[lista->total_literales++] = (int)valor;
        return fprintf(lista->codigo, "    constante %d\n    constante 0\n", pos) > 0;
    }
    if (nodo->type == NODE_UNARY_OP && strcmp(nodo->value, "!") == 0)
        return expresion(lista, nodo->children[0]) &&
               fputs("    negartipada fallotipo\n", lista->codigo) >= 0;
    if (nodo->type == NODE_BINARY_OP) {
        const char *instruccion;
        if (strcmp(nodo->value, "+") == 0) instruccion = "sumatipada";
        else if (strcmp(nodo->value, "-") == 0) instruccion = "subtipada";
        else return 0;
        return expresion(lista, nodo->children[0]) && expresion(lista, nodo->children[1]) &&
               fprintf(lista->codigo, "    %s fallotipo\n", instruccion) > 0;
    }
    return 0;
}

static int sentencia(Listado *lista, const ASTNode *nodo) {
    if (nodo->type == NODE_BINARY_OP && strcmp(nodo->value, "=") == 0 &&
        nodo->children[0]->type == NODE_IDENTIFIER) {
        int pos = posicion(lista, nodo->children[0]->value);
        return pos >= 0 && expresion(lista, nodo->children[1]) &&
               fprintf(lista->codigo, "    ponlocal %d\n    ponlocal %d\n", 2 * pos + 1, 2 * pos) > 0;
    }
    if (nodo->type == NODE_CALL && nodo->children[0]->type == NODE_IDENTIFIER &&
        strcmp(nodo->children[0]->value, "escribir") == 0 && nodo->children[1]->child_count == 1)
        return expresion(lista, nodo->children[1]->children[0]) &&
               fputs("    mostrartipo\n    escribir\n", lista->codigo) >= 0;
    if (nodo->type == NODE_CALL)
        return expresion(lista, nodo) && fputs("    descartar\n    descartar\n", lista->codigo) >= 0;
    return 0;
}

static int generar(Listado *lista, size_t id) {
    const GrafoFuncion *grafo = &lista->programa->funciones[id];
    const ASTNode *args = parametros(grafo->funcion);
    FILE *codigo = lista->codigo;
    lista->cantidad = 0;
    if (!args || args->child_count > UINT16_MAX / 2) return 0;
    for (int i = 0; i < args->child_count; i++)
        if (posicion(lista, args->children[i]->value) != i) return 0;
    for (int i = grafo->cantidad_bloques - 1; i >= 0; i--) {
        const BloqueCFG *bloque = &grafo->bloques[i];
        fprintf(codigo, "f%zub%d:\n", id, i);
        if (!bloque->operacion) {
            fputs("    constante 0\n    constante 0\n    volverpar\n", codigo);
            continue;
        }
        if (bloque->operacion->type == NODE_RETURN) {
            const ASTNode *valor = bloque->operacion->children[0];
            if (valor->type == NODE_VACIO) fputs("    constante 0\n    constante 0\n", codigo);
            else if (!expresion(lista, valor)) return 0;
            fputs("    volverpar\n", codigo);
            continue;
        }
        if (bloque->siguiente_falso != SIN_DESTINO) {
            if (!expresion(lista, bloque->operacion)) return 0;
            fprintf(codigo, "    descartar\n    saltocero f%zub%d\n", id, bloque->siguiente_falso);
        } else if (bloque->operacion->type != NODE_BREAK && !sentencia(lista, bloque->operacion)) {
            return 0;
        }
        fprintf(codigo, "    salto f%zub%d\n", id, bloque->siguiente);
    }
    /* Al terminar el cuerpo ya conocemos el numero de variables locales. */
    fprintf(codigo, "funcion%zu:\n    entrar %d\n", id, 2 * args->child_count);
    for (int j = args->child_count; j < lista->cantidad; j++) fputs("    constante 0\n    constante 0\n", codigo);
    fprintf(codigo, "    salto f%zub%d\n", id, grafo->entrada);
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
    Listado lista = {.codigo = tmpfile(), .programa = &analisis, .literales = {0, 1}, .total_literales = 2};
    size_t principal = 0;
    while (!analisis.estado && principal < analisis.cantidad &&
           strcmp(analisis.funciones[principal].funcion->value, "main")) principal++;
    valido = lista.codigo && !analisis.estado && principal < analisis.cantidad;
    if (valido) {
        const ASTNode *args = parametros(analisis.funciones[principal].funcion);
        valido = args && args->child_count == 0;
        fprintf(lista.codigo, "[section pram, code]\n    inicio\n    llamar funcion%zu\n    fin\n", principal);
    }
    for (size_t i = 0; valido && i < analisis.cantidad; i++)
        valido = generar(&lista, i);
    if (valido) valido = fputs("fallotipo:\n    fin\n", lista.codigo) >= 0;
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
