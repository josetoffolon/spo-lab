#define _POSIX_C_SOURCE 200809L
#include "generar.h"
#include "biblioteca.h"
#include <errno.h>
#include <stdarg.h>
#include <string.h>

enum { LIMITE_BANCO = 0xffff, BYTES_VALOR = 4 };
enum { TIPO_ENTERO, TIPO_BOOLEANO, TIPO_CARACTER, TIPO_CADENA };

typedef struct {
    const ResultadoAnalisis *programa;
    ImagenPrograma *imagen;
    ErrorList *errores;
    int fallo_interno;
    /* Función en curso. Los índices sobreviven a las ampliaciones de memoria. */
    const GrafoFuncion *grafo;
    size_t fragmento;
    const ASTNode **tipos;      /* Tipo declarado de cada variable, o NULL. */
    int etiquetas;
} Generador;

typedef struct { const char *texto, *mnemonico; } Correspondencia;

static const Correspondencia BINARIOS[] = {
    {"+", "sumar"}, {"-", "restar"}, {"*", "multiplicar"}, {"/", "dividir"}, {"%", "modulo"},
    {"&", "ybit"}, {"|", "obit"}, {"^", "xorbit"}, {"<<", "desplizq"}, {">>", "despder"},
    {"<", "menor"}, {"<=", "menorigual"}, {">", "mayor"}, {">=", "mayorigual"},
    {"==", "igual"}, {"!=", "distinto"}, {NULL, NULL}
};
static const Correspondencia UNARIOS[] = {
    {"-", "negativo"}, {"~", "negarbits"}, {"!", "negar"}, {NULL, NULL}
};
/* Funciones que se traducen a una sola instrucción. */
static const struct { const char *nombre, *mnemonico; int argumentos; } PRIMITIVAS[] = {
    {"longitud", "longitud", 1}, {"tipo", "tipo", 1}, {"entero", "entero", 1},
    {"caracter", "caracter", 1}, {"reservar", "reservar", 1},
    {"salida", "escribir", 1}, {"entrada", "leer", 0}
};
enum { CANTIDAD_PRIMITIVAS = sizeof PRIMITIVAS / sizeof PRIMITIVAS[0] };

static const char *mnemonico_de(const Correspondencia *tabla, const char *texto) {
    while (tabla->texto && strcmp(tabla->texto, texto)) tabla++;
    return tabla->mnemonico;
}

static char *formatear(const char *formato, va_list argumentos) {
    va_list copia;
    va_copy(copia, argumentos);
    int largo = vsnprintf(NULL, 0, formato, copia);
    va_end(copia);
    char *texto = largo < 0 ? NULL : malloc((size_t)largo + 1);
    if (texto) vsnprintf(texto, (size_t)largo + 1, formato, argumentos);
    return texto;
}

static char *unir(const char *funcion, const char *mensaje) {
    size_t largo = strlen(funcion) + strlen(mensaje) + sizeof ": ";
    char *texto = malloc(largo);
    if (texto) snprintf(texto, largo, "%s: %s", funcion, mensaje);
    return texto;
}

static void error_programa(Generador *g, const ASTNode *nodo, const char *formato, ...) {
    va_list argumentos;
    va_start(argumentos, formato);
    char *mensaje = formatear(formato, argumentos);
    va_end(argumentos);
    int antes = g->errores->count;
    char *completo = mensaje && g->grafo ? unir(g->grafo->funcion->value, mensaje) : NULL;
    if (completo || (mensaje && !g->grafo))
        error_list_add(g->errores, nodo ? nodo->linea : 0, completo ? completo : mensaje);
    if (g->errores->count == antes) g->fallo_interno = 1;
    free(completo);
    free(mensaje);
}

/* ---------- Emisión ---------- */

static Fragmento *actual(Generador *g) { return &g->imagen->fragmentos[g->fragmento]; }

static void abrir_grupo(Generador *g, const char *formato, ...) {
    va_list argumentos;
    va_start(argumentos, formato);
    char *nombre = formatear(formato, argumentos);
    va_end(argumentos);
    if (!nombre || !fragmento_agregar_grupo(actual(g), nombre)) g->fallo_interno = 1;
    free(nombre);
}

static InstruccionVM *emitir(Generador *g, const char *mnemonico) {
    Fragmento *f = actual(g);
    InstruccionVM *i = g->fallo_interno || !f->cantidad_grupos ? NULL
        : grupo_agregar_instruccion(&f->grupos[f->cantidad_grupos - 1], mnemonico);
    if (!i) g->fallo_interno = 1;
    return i;
}

static void emitir_numero(Generador *g, const char *mnemonico, long numero) {
    InstruccionVM *i = emitir(g, mnemonico);
    if (i && !instruccion_agregar_numero(i, numero)) g->fallo_interno = 1;
}

static void emitir_destino(Generador *g, const char *mnemonico, const char *formato, ...) {
    va_list argumentos;
    va_start(argumentos, formato);
    char *etiqueta = formatear(formato, argumentos);
    va_end(argumentos);
    InstruccionVM *i = emitir(g, mnemonico);
    if (i && (!etiqueta || !instruccion_agregar_etiqueta(i, etiqueta))) g->fallo_interno = 1;
    free(etiqueta);
}

static long agregar_dato(Generador *g, const char *prefijo, const uint8_t *bytes, size_t tamano) {
    long direccion = imagen_agregar_dato(g->imagen, prefijo, bytes, tamano);
    if (direccion < 0) g->fallo_interno = 1;
    return direccion;
}

static void emitir_constante(Generador *g, uint32_t valor, int tipo) {
    uint8_t celda[BYTES_VALOR + 1];
    for (int i = 0; i < BYTES_VALOR; i++) celda[i] = (uint8_t)(valor >> 8 * i);
    celda[BYTES_VALOR] = (uint8_t)tipo;
    emitir_numero(g, "constante", agregar_dato(g, "valor", celda, sizeof celda));
}

/* ---------- Literales ---------- */

/* Copia el texto entre comillas y resuelve los escapes. Devuelve su longitud. */
static size_t interpretar_texto(const char *literal, uint8_t *destino) {
    static const char codigos[] = "nrt0", valores[] = "\n\r\t";  /* '\0' es el final de valores. */
    size_t fin = strlen(literal) - 1, largo = 0;
    for (size_t i = 1; i < fin; i++) {
        char c = literal[i];
        if (c == '\\' && i + 1 < fin) {
            c = literal[++i];
            const char *codigo = strchr(codigos, c);
            if (codigo) c = valores[codigo - codigos];
        }
        destino[largo++] = (uint8_t)c;
    }
    return largo;
}

static void literal(Generador *g, const ASTNode *nodo) {
    const char *texto = nodo->value;
    if (!strcmp(texto, "true") || !strcmp(texto, "false")) {
        emitir_constante(g, texto[0] == 't', TIPO_BOOLEANO);
        return;
    }
    if (texto[0] == '"' || texto[0] == '\'') {
        uint8_t *bytes = malloc(BYTES_VALOR + strlen(texto));
        if (!bytes) { g->fallo_interno = 1; return; }
        size_t largo = interpretar_texto(texto, bytes + BYTES_VALOR);
        if (texto[0] == '\'') emitir_constante(g, bytes[BYTES_VALOR], TIPO_CARACTER);
        else {
            for (int i = 0; i < BYTES_VALOR; i++) bytes[i] = (uint8_t)(largo >> 8 * i);
            emitir_constante(g, (uint32_t)agregar_dato(g, "cadena", bytes, BYTES_VALOR + largo), TIPO_CADENA);
        }
        free(bytes);
        return;
    }
    int base = 10;
    const char *cifras = texto;
    if (texto[0] == '0' && texto[1] && strchr("xXbB", texto[1])) {
        base = texto[1] == 'x' || texto[1] == 'X' ? 16 : 2;
        cifras += 2;
    }
    errno = 0;
    unsigned long long valor = strtoull(cifras, NULL, base);
    if (errno || valor > UINT32_MAX) error_programa(g, nodo, "el literal %s no cabe en 32 bits", texto);
    else emitir_constante(g, (uint32_t)valor, TIPO_ENTERO);
}

/* ---------- Variables ---------- */

static int buscar_variable(Generador *g, const char *nombre) {
    const Fragmento *f = actual(g);
    for (size_t i = 0; i < f->cantidad_variables; i++)
        if (!strcmp(f->variables[i], nombre)) return (int)i;
    return -1;
}

static void agregar_variable(Generador *g, const char *nombre, const ASTNode *tipo) {
    if (g->fallo_interno || buscar_variable(g, nombre) >= 0) return;
    Fragmento *f = actual(g);
    const ASTNode **tipos = realloc(g->tipos, (f->cantidad_variables + 1) * sizeof *tipos);
    if (tipos) g->tipos = tipos;
    if (!tipos || !fragmento_agregar_variable(f, nombre)) { g->fallo_interno = 1; return; }
    tipos[f->cantidad_variables - 1] = tipo;
}

static int es_asignacion(const ASTNode *nodo) {
    return nodo->type == NODE_BINARY_OP && (!strcmp(nodo->value, "=") || !strcmp(nodo->value, "+="));
}

/* Una variable local nace al declararla o al asignarle un valor. */
static void reunir_variables(Generador *g, const ASTNode *nodo) {
    if (nodo->type == NODE_VAR_DECL) {
        const ASTNode *lista = nodo->children[1];
        for (int i = 0; i < lista->child_count; i++) {
            const ASTNode *variable = lista->children[i];
            agregar_variable(g, variable->value, nodo->children[0]);
            if (variable->child_count) reunir_variables(g, variable->children[0]);
        }
        return;
    }
    if (nodo->type == NODE_BINARY_OP && !strcmp(nodo->value, "=") && nodo->children[0]->type == NODE_IDENTIFIER)
        agregar_variable(g, nodo->children[0]->value, NULL);
    for (int i = 0; i < nodo->child_count; i++) reunir_variables(g, nodo->children[i]);
}

static int variable_definida(Generador *g, const ASTNode *nodo) {
    int posicion = buscar_variable(g, nodo->value);
    if (posicion < 0) error_programa(g, nodo, "la variable '%s' no esta definida", nodo->value);
    return posicion;
}

static void valor_inicial(Generador *g, const ASTNode *tipo) {
    if (tipo && tipo->type == NODE_LITERAL) {
        if (!strcmp(tipo->value, "bool")) { emitir_constante(g, 0, TIPO_BOOLEANO); return; }
        if (!strcmp(tipo->value, "char")) { emitir_constante(g, 0, TIPO_CARACTER); return; }
        if (!strcmp(tipo->value, "string")) {
            const uint8_t vacia[BYTES_VALOR] = {0};
            emitir_constante(g, (uint32_t)agregar_dato(g, "cadena", vacia, sizeof vacia), TIPO_CADENA);
            return;
        }
    }
    emitir_constante(g, 0, TIPO_ENTERO);
}

/* ---------- Expresiones: cada una deja exactamente un valor en la pila ---------- */

static const ASTNode *parametros(const ASTNode *funcion) {
    for (int i = 0; i < funcion->child_count; i++)
        if (funcion->children[i]->type == NODE_ARG_LIST) return funcion->children[i];
    return NULL;
}

static const GrafoFuncion *buscar_funcion(const ResultadoAnalisis *programa, const char *nombre) {
    for (size_t i = 0; i < programa->cantidad; i++)
        if (!strcmp(programa->funciones[i].funcion->value, nombre)) return &programa->funciones[i];
    return NULL;
}

static void expresion(Generador *g, const ASTNode *nodo);

static void llamada(Generador *g, const ASTNode *nodo) {
    const ASTNode *destino = nodo->children[0], *argumentos = nodo->children[1];
    if (destino->type != NODE_IDENTIFIER) {
        error_programa(g, nodo, "solo se puede llamar a una funcion por su nombre");
        return;
    }
    const char *mnemonico = NULL;
    int esperados = 0;
    for (int i = 0; i < CANTIDAD_PRIMITIVAS; i++)
        if (!strcmp(PRIMITIVAS[i].nombre, destino->value)) {
            mnemonico = PRIMITIVAS[i].mnemonico;
            esperados = PRIMITIVAS[i].argumentos;
        }
    if (!mnemonico) {
        const GrafoFuncion *funcion = buscar_funcion(g->programa, destino->value);
        if (!funcion) {
            error_programa(g, nodo, "la funcion '%s' no tiene definicion", destino->value);
            return;
        }
        esperados = parametros(funcion->funcion)->child_count;
    }
    if (argumentos->child_count != esperados) {
        error_programa(g, nodo, "'%s' espera %d argumento(s) y recibe %d",
                       destino->value, esperados, argumentos->child_count);
        return;
    }
    for (int i = 0; i < esperados; i++) expresion(g, argumentos->children[i]);
    if (mnemonico) emitir(g, mnemonico);
    else emitir_destino(g, "llamar", "%s_inicio", destino->value);
}

/* Apila el arreglo y el último índice; a[i, j] equivale a a[i][j]. */
static int direccion_elemento(Generador *g, const ASTNode *nodo) {
    const ASTNode *indices = nodo->children[1];
    if (!indices->child_count) {
        error_programa(g, nodo, "falta el indice del arreglo");
        return 0;
    }
    expresion(g, nodo->children[0]);
    for (int i = 0; i < indices->child_count; i++) {
        if (i) emitir(g, "leerelemento");
        expresion(g, indices->children[i]);
    }
    return 1;
}

/* Con con_valor = 0 no se conserva en la pila el valor asignado. */
static void asignacion(Generador *g, const ASTNode *nodo, int con_valor) {
    const ASTNode *destino = nodo->children[0], *valor = nodo->children[1];
    int acumula = !strcmp(nodo->value, "+=");
    if (destino->type == NODE_IDENTIFIER) {
        int posicion = variable_definida(g, destino);
        if (acumula) emitir_numero(g, "leerlocal", posicion);
        expresion(g, valor);
        if (acumula) emitir(g, "sumar");
        if (con_valor) emitir(g, "duplicar");
        emitir_numero(g, "ponlocal", posicion);
    } else if (destino->type == NODE_INDEXER) {
        if (!direccion_elemento(g, destino)) return;
        if (acumula) {
            emitir(g, "duplicarpar");
            emitir(g, "leerelemento");
        }
        expresion(g, valor);
        if (acumula) emitir(g, "sumar");
        emitir(g, "ponelemento");
        if (!con_valor) emitir(g, "descartar");
    } else error_programa(g, nodo, "solo se puede asignar a una variable o a un elemento");
}

/* && y || no evalúan el segundo operando si el primero decide. */
static void logica(Generador *g, const ASTNode *nodo) {
    const char *f = g->grafo->funcion->value;
    int es_y = !strcmp(nodo->value, "&&"), id = g->etiquetas++;
    expresion(g, nodo->children[0]);
    emitir_destino(g, "saltocero", "%s_l%d_%s", f, id, es_y ? "falso" : "derecho");
    if (!es_y) {
        emitir_destino(g, "salto", "%s_l%d_cierto", f, id);
        abrir_grupo(g, "%s_l%d_derecho", f, id);
    }
    expresion(g, nodo->children[1]);
    emitir_destino(g, "saltocero", "%s_l%d_falso", f, id);
    abrir_grupo(g, "%s_l%d_cierto", f, id);
    emitir_constante(g, 1, TIPO_BOOLEANO);
    emitir_destino(g, "salto", "%s_l%d_final", f, id);
    abrir_grupo(g, "%s_l%d_falso", f, id);
    emitir_constante(g, 0, TIPO_BOOLEANO);
    abrir_grupo(g, "%s_l%d_final", f, id);
}

static void expresion(Generador *g, const ASTNode *nodo) {
    const char *mnemonico;
    switch (nodo->type) {
        case NODE_LITERAL:
            literal(g, nodo);
            break;
        case NODE_IDENTIFIER:
            emitir_numero(g, "leerlocal", variable_definida(g, nodo));
            break;
        case NODE_CALL:
            llamada(g, nodo);
            break;
        case NODE_INDEXER:
            if (direccion_elemento(g, nodo)) emitir(g, "leerelemento");
            break;
        case NODE_UNARY_OP:
            expresion(g, nodo->children[0]);
            mnemonico = mnemonico_de(UNARIOS, nodo->value);
            if (mnemonico) emitir(g, mnemonico);
            else error_programa(g, nodo, "operador '%s' no admitido", nodo->value);
            break;
        case NODE_BINARY_OP:
            mnemonico = mnemonico_de(BINARIOS, nodo->value);
            if (es_asignacion(nodo)) asignacion(g, nodo, 1);
            else if (!strcmp(nodo->value, "&&") || !strcmp(nodo->value, "||")) logica(g, nodo);
            else if (mnemonico) {
                expresion(g, nodo->children[0]);
                expresion(g, nodo->children[1]);
                emitir(g, mnemonico);
            } else error_programa(g, nodo, "operador '%s' no admitido", nodo->value);
            break;
        default:
            error_programa(g, nodo, "expresion no admitida");
    }
}

/* ---------- Bloques y funciones ---------- */

static void operacion(Generador *g, const ASTNode *nodo) {
    if (nodo->type == NODE_BREAK || nodo->type == NODE_VACIO) return;
    if (nodo->type == NODE_VAR_DECL) {
        const ASTNode *lista = nodo->children[1];
        for (int i = 0; i < lista->child_count; i++) {
            const ASTNode *variable = lista->children[i];
            if (!variable->child_count) continue;
            expresion(g, variable->children[0]);
            emitir_numero(g, "ponlocal", variable_definida(g, variable));
        }
    } else if (es_asignacion(nodo)) asignacion(g, nodo, 0);
    else {
        expresion(g, nodo);
        emitir(g, "descartar");
    }
}

/* Orden topológico: postorden inverso desde la entrada, sin contar los arcos
 * que cierran ciclos. Devuelve la cantidad de bloques alcanzables. */
static int ordenar(const GrafoFuncion *grafo, int *orden, int *pila, char *visitas) {
    int altura = 0, restantes = grafo->cantidad_bloques;
    pila[altura++] = grafo->entrada;
    while (altura) {
        int bloque = pila[altura - 1];
        /* El camino falso va primero: así el verdadero queda justo detrás. */
        int destinos[] = {grafo->bloques[bloque].siguiente_falso, grafo->bloques[bloque].siguiente};
        int hijo = SIN_DESTINO;
        while (visitas[bloque] < 2 && hijo == SIN_DESTINO) {
            hijo = destinos[(int)visitas[bloque]++];
            /* Un bloque en la pila o terminado ya tiene su marca de entrada. */
            if (hijo != SIN_DESTINO && (visitas[hijo] || hijo == bloque)) hijo = SIN_DESTINO;
        }
        if (hijo != SIN_DESTINO) pila[altura++] = hijo;
        else {
            orden[--restantes] = bloque;
            altura--;
        }
    }
    int cantidad = grafo->cantidad_bloques - restantes;
    memmove(orden, orden + restantes, (size_t)cantidad * sizeof *orden);
    return cantidad;
}

static void bloques(Generador *g, const int *orden, int cantidad) {
    const char *nombre = g->grafo->funcion->value;
    int cierre = 0;     /* El bloque de salida se emite al final, junto al epílogo. */
    for (int i = 0; i < cantidad; i++) {
        const BloqueCFG *bloque = &g->grafo->bloques[orden[i]];
        if (!bloque->operacion) { cierre = 1; continue; }
        int j = i + 1;
        while (j < cantidad && !g->grafo->bloques[orden[j]].operacion) j++;
        int contiguo = j < cantidad ? orden[j] : SIN_DESTINO;

        abrir_grupo(g, "%s_b%d", nombre, orden[i]);
        if (bloque->operacion->type == NODE_RETURN) {
            const ASTNode *valor = bloque->operacion->children[0];
            if (valor->type == NODE_VACIO) emitir_constante(g, 0, TIPO_ENTERO);
            else expresion(g, valor);
            emitir_destino(g, "salto", "%s_fin", nombre);
            cierre = 1;
            continue;
        }
        if (bloque->siguiente_falso != SIN_DESTINO) {
            expresion(g, bloque->operacion);
            emitir_destino(g, "saltocero", "%s_b%d", nombre, bloque->siguiente_falso);
        } else operacion(g, bloque->operacion);
        /* Un grupo nunca queda vacío: dos etiquetas seguidas serían ambiguas. */
        const Fragmento *f = actual(g);
        int vacio = f->cantidad_grupos && !f->grupos[f->cantidad_grupos - 1].cantidad;
        if (vacio || bloque->siguiente != contiguo) emitir_destino(g, "salto", "%s_b%d", nombre, bloque->siguiente);
    }
    if (!cierre) return;
    /* Llegar al final sin return equivale a devolver 0. */
    for (int i = 0; i < cantidad; i++)
        if (!g->grafo->bloques[orden[i]].operacion) {
            abrir_grupo(g, "%s_b%d", nombre, orden[i]);
            emitir_constante(g, 0, TIPO_ENTERO);
        }
    abrir_grupo(g, "%s_fin", nombre);
    emitir(g, "volver");
}

static void funcion(Generador *g, const GrafoFuncion *grafo) {
    const char *nombre = grafo->funcion->value;
    const ASTNode *argumentos = parametros(grafo->funcion);
    size_t total = (size_t)grafo->cantidad_bloques;
    int *orden = malloc(total * sizeof *orden), *pila = malloc(total * sizeof *pila);
    char *visitas = calloc(total, 1);
    if (!orden || !pila || !visitas || !imagen_agregar_fragmento(g->imagen, nombre)) g->fallo_interno = 1;
    else {
        g->grafo = grafo;
        g->fragmento = g->imagen->cantidad_fragmentos - 1;
        g->etiquetas = 0;
        for (int i = 0; i < CANTIDAD_PRIMITIVAS; i++)
            if (!strcmp(PRIMITIVAS[i].nombre, nombre))
                error_programa(g, grafo->funcion, "'%s' es una funcion reservada", nombre);
        for (int i = 0; i < argumentos->child_count; i++) {
            const ASTNode *argumento = argumentos->children[i];
            if (buscar_variable(g, argumento->value) >= 0)
                error_programa(g, argumento, "el argumento '%s' esta repetido", argumento->value);
            agregar_variable(g, argumento->value, NULL);
        }
        actual(g)->cantidad_argumentos = actual(g)->cantidad_variables;
        reunir_variables(g, grafo->funcion->children[grafo->funcion->child_count - 1]);

        /* Prólogo: fija el marco y apila las variables locales. */
        abrir_grupo(g, "%s_inicio", nombre);
        emitir_numero(g, "entrar", (long)actual(g)->cantidad_argumentos);
        for (size_t i = actual(g)->cantidad_argumentos; i < actual(g)->cantidad_variables; i++)
            valor_inicial(g, g->tipos[i]);
        int cantidad = ordenar(grafo, orden, pila, visitas);
        if (grafo->bloques[orden[0]].operacion == NULL && cantidad > 1)
            emitir_destino(g, "salto", "%s_b%d", nombre, grafo->entrada);
        bloques(g, orden, cantidad);
    }
    free(orden);
    free(pila);
    free(visitas);
}

/* Marca como usadas las funciones que alcanza nodo, también a través de otras. */
static void marcar_usadas(const ResultadoAnalisis *programa, const ASTNode *nodo, char *usadas) {
    if (nodo->type == NODE_CALL && nodo->children[0]->type == NODE_IDENTIFIER) {
        const GrafoFuncion *destino = buscar_funcion(programa, nodo->children[0]->value);
        if (destino && !usadas[destino - programa->funciones]) {
            usadas[destino - programa->funciones] = 1;
            marcar_usadas(programa, destino->funcion, usadas);
        }
    }
    for (int i = 0; i < nodo->child_count; i++) marcar_usadas(programa, nodo->children[i], usadas);
}

static void arranque(Generador *g, long monton) {
    if (!imagen_agregar_fragmento(g->imagen, "arranque")) { g->fallo_interno = 1; return; }
    g->fragmento = g->imagen->cantidad_fragmentos - 1;
    abrir_grupo(g, "arranque");
    InstruccionVM *i = emitir(g, "inicio");
    if (i && (!instruccion_agregar_numero(i, monton) || !instruccion_agregar_etiqueta(i, "fallo")))
        g->fallo_interno = 1;
    emitir_destino(g, "llamar", "main_inicio");
    emitir(g, "fin");
    abrir_grupo(g, "fallo");
    emitir(g, "recuperar");
    emitir_destino(g, "llamar", "%s_inicio", BIBLIOTECA_ERROR);
    emitir(g, "fin");
}

int generar_imagen(const ResultadoAnalisis *programa, long monton, ImagenPrograma *imagen, ErrorList *errores) {
    Generador g = {.programa = programa, .imagen = imagen, .errores = errores};
    const GrafoFuncion *principal = buscar_funcion(programa, "main");
    const GrafoFuncion *informe = buscar_funcion(programa, BIBLIOTECA_ERROR);
    int previos = errores->count;
    if (!principal) error_programa(&g, NULL, "falta la funcion main");
    else if (parametros(principal->funcion)->child_count)
        error_programa(&g, principal->funcion, "main no admite argumentos");
    char *usadas = calloc(programa->cantidad + 1, 1);
    if (!usadas || !informe) g.fallo_interno = 1;
    else {
        arranque(&g, monton);
        usadas[informe - programa->funciones] = 1;
        marcar_usadas(programa, informe->funcion, usadas);
        /* Las funciones del usuario se traducen siempre: así se revisan todas. */
        for (size_t i = 0; i < programa->cantidad; i++)
            if (strcmp(programa->funciones[i].archivo, BIBLIOTECA_RUTA)) {
                usadas[i] = 1;
                marcar_usadas(programa, programa->funciones[i].funcion, usadas);
            }
        for (size_t i = 0; i < programa->cantidad && !g.fallo_interno; i++)
            if (usadas[i]) funcion(&g, &programa->funciones[i]);
    }
    g.grafo = NULL;
    if (imagen->tamano_datos > LIMITE_BANCO) error_programa(&g, NULL, "las constantes no caben en su banco");
    free(usadas);
    free(g.tipos);
    return g.fallo_interno ? 1 : errores->count > previos ? 2 : 0;
}
