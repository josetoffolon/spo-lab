#define _POSIX_C_SOURCE 200809L
#include <ctype.h>
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Emulador local: lee la descripción PDSL de la VM, ensambla el listado con
 * sus mnemónicos y lo ejecuta. Solo admite la parte de PDSL que usa VM21.
 * No sustituye a RemoteTasks, pero prueba el mismo archivo .pdsl sin red. */

enum { MAX_OPERANDOS = 4, LARGO_NOMBRE = 256, LARGO_ERROR = 1024 };

typedef struct { char nombre[LARGO_NOMBRE]; int bits; uint64_t valor; } Registro;
typedef struct { char nombre[LARGO_NOMBRE]; uint8_t *bytes; size_t cantidad, usado; } Banco;

typedef enum { EXP_NUMERO, EXP_REGISTRO, EXP_OPERANDO, EXP_MEMORIA, EXP_BINARIA } TipoExpresion;
typedef struct Expresion {
    TipoExpresion tipo;
    uint64_t numero;            /* Valor, índice o bytes por acceso. */
    int banco;
    char operador[3];
    struct Expresion *izquierda, *derecha;
} Expresion;

typedef struct Sentencia {
    Expresion *condicion;       /* NULL en una asignación. */
    Expresion *destino, *valor;
    struct Sentencia *entonces, *sino, *siguiente;
} Sentencia;

typedef struct {
    char nombre[LARGO_NOMBRE];
    unsigned codigo;
    char operandos[MAX_OPERANDOS][LARGO_NOMBRE];
    int cantidad;
    int con_mnemonico;
    Sentencia *cuerpo;
} Operacion;

typedef struct { char nombre[LARGO_NOMBRE]; size_t direccion; } Etiqueta;

typedef struct {
    Registro *registros; size_t cantidad_registros;
    Banco *bancos; size_t cantidad_bancos;
    Operacion *operaciones; size_t cantidad_operaciones;
    Etiqueta *etiquetas; size_t cantidad_etiquetas;
    size_t bits_operando;
    char error[LARGO_ERROR];    /* Vacío mientras todo va bien. */
} Vm;

typedef struct {
    const char *texto;
    char token[LARGO_NOMBRE];
    int linea;
    Vm *vm;
    const Operacion *actual;
} Lector;

static void fallar(Vm *vm, int linea, const char *mensaje, const char *detalle) {
    if (vm->error[0]) return;
    if (linea) snprintf(vm->error, sizeof vm->error, "linea %d: %s %s", linea, mensaje, detalle);
    else snprintf(vm->error, sizeof vm->error, "%s %s", mensaje, detalle);
}

/* Añade un elemento a cero; devuelve NULL sin memoria. */
static void *agregar(Vm *vm, void *arreglo, size_t *cantidad, size_t tamano) {
    void *actual;
    memcpy(&actual, arreglo, sizeof actual);
    char *nuevo = realloc(actual, (*cantidad + 1) * tamano);
    if (!nuevo) { fallar(vm, 0, "sin memoria", ""); return NULL; }
    actual = nuevo;
    memcpy(arreglo, &actual, sizeof actual);
    memset(nuevo + *cantidad * tamano, 0, tamano);
    return nuevo + (*cantidad)++ * tamano;
}

/* ---------- Lectura de la descripción PDSL ---------- */

static void saltar_blancos(Lector *l) {
    const char *t = l->texto;
    int seguir = 1;
    while (seguir) {
        if (isspace((unsigned char)*t)) { l->linea += *t == '\n'; t++; }
        else if (!strncmp(t, "//", 2)) t += strcspn(t, "\n");
        else if (!strncmp(t, "/*", 2)) {
            const char *fin = strstr(t + 2, "*/");
            fin = fin ? fin + 2 : t + strlen(t);
            for (; t < fin; t++) l->linea += *t == '\n';
        } else seguir = 0;
    }
    l->texto = t;
}

static void avanzar(Lector *l) {
    saltar_blancos(l);
    const char *t = l->texto;
    size_t n = 1;
    if (!*t) n = 0;
    else if (isalnum((unsigned char)*t) || *t == '_') {
        while (isalnum((unsigned char)t[n]) || t[n] == '_') n++;
    } else if (*t == '"') {
        n += strcspn(t + 1, "\"");
        n += t[n] == '"';
    } else if (strchr("<>=!", *t) && t[1] == '=') n = 2;
    else if ((*t == '<' || *t == '>') && t[1] == *t) n = 2;
    else if (*t == '.' && t[1] == '.') n = 2;
    if (n >= sizeof l->token) { fallar(l->vm, l->linea, "token demasiado largo", ""); n = 0; }
    memcpy(l->token, t, n);
    l->token[n] = 0;
    l->texto = t + n;
}

static int es(const Lector *l, const char *texto) { return !strcmp(l->token, texto); }

static void exigir(Lector *l, const char *texto) {
    if (!es(l, texto)) {
        char detalle[2 * LARGO_NOMBRE + 16];
        snprintf(detalle, sizeof detalle, "'%s' y hay '%s'", texto, l->token);
        fallar(l->vm, l->linea, "PDSL: se esperaba", detalle);
    }
    avanzar(l);
}

static uint64_t numero(Lector *l) {
    char *fin;
    int hexadecimal = l->token[0] == '0' && l->token[1] == 'x';
    uint64_t valor = strtoull(l->token, &fin, hexadecimal ? 16 : 10);
    if (fin == l->token || *fin) fallar(l->vm, l->linea, "PDSL: numero invalido", l->token);
    avanzar(l);
    return valor;
}

static void nombre(Lector *l, char destino[LARGO_NOMBRE]) {
    if (!isalpha((unsigned char)l->token[0])) fallar(l->vm, l->linea, "PDSL: nombre invalido", l->token);
    memcpy(destino, l->token, LARGO_NOMBRE);
    avanzar(l);
}

static void liberar_expresion(Expresion *e) {
    if (!e) return;
    liberar_expresion(e->izquierda);
    liberar_expresion(e->derecha);
    free(e);
}

static Expresion *nueva_expresion(Vm *vm, TipoExpresion tipo) {
    Expresion *e = calloc(1, sizeof *e);
    if (e) e->tipo = tipo;
    else fallar(vm, 0, "sin memoria", "");
    return e;
}

static int prioridad(const char *op) {
    static const char *const niveles[][5] = {
        {"|"}, {"^"}, {"&"}, {"==", "!="}, {"<", ">", "<=", ">="},
        {"<<", ">>"}, {"+", "-"}, {"*", "/", "%"}
    };
    for (size_t i = 0; i < sizeof niveles / sizeof niveles[0]; i++)
        for (int j = 0; j < 5 && niveles[i][j]; j++)
            if (!strcmp(op, niveles[i][j])) return (int)i + 1;
    return 0;
}

static Expresion *leer_expresion(Lector *l, int minima);

static int buscar_banco(const Vm *vm, const char *buscado) {
    for (size_t i = 0; i < vm->cantidad_bancos; i++)
        if (!strcmp(vm->bancos[i].nombre, buscado)) return (int)i;
    return -1;
}

static Expresion *primaria(Lector *l) {
    Vm *vm = l->vm;
    if (vm->error[0]) return NULL;
    if (es(l, "(")) {
        avanzar(l);
        Expresion *e = leer_expresion(l, 1);
        exigir(l, ")");
        return e;
    }
    if (isdigit((unsigned char)l->token[0])) {
        Expresion *e = nueva_expresion(vm, EXP_NUMERO);
        if (e) e->numero = numero(l);
        return e;
    }
    int banco = buscar_banco(vm, l->token);
    if (banco >= 0) {
        Expresion *e = nueva_expresion(vm, EXP_MEMORIA);
        if (!e) return NULL;
        avanzar(l);
        exigir(l, ":");
        e->banco = banco;
        e->numero = numero(l);
        if (e->numero < 1 || e->numero > 8) fallar(vm, l->linea, "PDSL: ancho de acceso invalido", "");
        exigir(l, "[");
        e->izquierda = leer_expresion(l, 1);
        exigir(l, "]");
        return e;
    }
    for (int i = 0; l->actual && i < l->actual->cantidad; i++)
        if (es(l, l->actual->operandos[i])) {
            Expresion *e = nueva_expresion(vm, EXP_OPERANDO);
            if (e) e->numero = (uint64_t)i;
            avanzar(l);
            return e;
        }
    for (size_t i = 0; i < vm->cantidad_registros; i++)
        if (es(l, vm->registros[i].nombre)) {
            Expresion *e = nueva_expresion(vm, EXP_REGISTRO);
            if (e) e->numero = i;
            avanzar(l);
            return e;
        }
    fallar(vm, l->linea, "PDSL: nombre desconocido", l->token);
    return NULL;
}

static Expresion *leer_expresion(Lector *l, int minima) {
    Expresion *izquierda = primaria(l);
    int nivel;
    while (izquierda && !l->vm->error[0] && (nivel = prioridad(l->token)) >= minima && nivel) {
        Expresion *e = nueva_expresion(l->vm, EXP_BINARIA);
        if (!e) return izquierda;
        memcpy(e->operador, l->token, sizeof e->operador);
        avanzar(l);
        e->izquierda = izquierda;
        e->derecha = leer_expresion(l, nivel + 1);
        izquierda = e;
    }
    return izquierda;
}

static void liberar_sentencias(Sentencia *s) {
    while (s) {
        Sentencia *siguiente = s->siguiente;
        liberar_expresion(s->condicion);
        liberar_expresion(s->destino);
        liberar_expresion(s->valor);
        liberar_sentencias(s->entonces);
        liberar_sentencias(s->sino);
        free(s);
        s = siguiente;
    }
}

/* Lee sentencias hasta la llave de cierre, que también consume. */
static Sentencia *leer_bloque(Lector *l) {
    Sentencia *primera = NULL, **final = &primera;
    exigir(l, "{");
    while (!l->vm->error[0] && l->token[0] && !es(l, "}")) {
        Sentencia *s = calloc(1, sizeof *s);
        if (!s) { fallar(l->vm, 0, "sin memoria", ""); return primera; }
        *final = s;
        final = &s->siguiente;
        if (es(l, "if")) {
            avanzar(l);
            exigir(l, "(");
            s->condicion = leer_expresion(l, 1);
            exigir(l, ")");
            exigir(l, "then");
            s->entonces = leer_bloque(l);
            if (es(l, "else")) {
                avanzar(l);
                s->sino = leer_bloque(l);
            }
        } else {
            s->destino = primaria(l);
            if (s->destino && s->destino->tipo != EXP_REGISTRO && s->destino->tipo != EXP_MEMORIA)
                fallar(l->vm, l->linea, "PDSL: destino no asignable", "");
            exigir(l, "=");
            s->valor = leer_expresion(l, 1);
            exigir(l, ";");
        }
    }
    exigir(l, "}");
    return primera;
}

static void leer_operacion(Lector *l) {
    Vm *vm = l->vm;
    Operacion *op = agregar(vm, &vm->operaciones, &vm->cantidad_operaciones, sizeof *op);
    if (!op) return;
    nombre(l, op->nombre);
    exigir(l, "=");
    exigir(l, "{");
    if (strlen(l->token) != 8 || strspn(l->token, "01") != 8)
        fallar(vm, l->linea, "PDSL: se esperaba un codigo de 8 bits en", op->nombre);
    op->codigo = (unsigned)strtoul(l->token, NULL, 2);
    for (size_t i = 0; i + 1 < vm->cantidad_operaciones; i++)
        if (vm->operaciones[i].codigo == op->codigo) fallar(vm, l->linea, "PDSL: codigo repetido en", op->nombre);
    avanzar(l);
    while (es(l, ",") && !vm->error[0]) {
        avanzar(l);
        exigir(l, "direccion");
        exigir(l, "as");
        if (op->cantidad == MAX_OPERANDOS) fallar(vm, l->linea, "PDSL: demasiados operandos en", op->nombre);
        else nombre(l, op->operandos[op->cantidad++]);
    }
    exigir(l, "}");
    l->actual = op;
    op->cuerpo = leer_bloque(l);
    l->actual = NULL;
    exigir(l, ";");
}

/* Comprueba que el mnemónico nombra los operandos en el orden de la instrucción. */
static void leer_mnemonico(Lector *l) {
    Vm *vm = l->vm;
    Operacion *op = NULL;
    for (size_t i = 0; i < vm->cantidad_operaciones; i++)
        if (es(l, vm->operaciones[i].nombre)) op = &vm->operaciones[i];
    if (!op) { fallar(vm, l->linea, "PDSL: mnemonico sin instruccion:", l->token); return; }
    op->con_mnemonico = 1;
    avanzar(l);
    exigir(l, "(");
    for (int i = 0; i < op->cantidad; i++) {
        if (i) exigir(l, ",");
        exigir(l, op->operandos[i]);
    }
    exigir(l, ")");
    if (l->token[0] == '"') avanzar(l);
    exigir(l, ";");
}

static void leer_pdsl(Vm *vm, const char *texto) {
    Lector l = {.texto = texto, .linea = 1, .vm = vm};
    avanzar(&l);
    exigir(&l, "architecture");
    avanzar(&l);
    exigir(&l, "{");
    while (!vm->error[0] && l.token[0] && !es(&l, "}")) {
        if (es(&l, "registers") || es(&l, "memory") || es(&l, "instructions") || es(&l, "mnemonics")) {
            avanzar(&l);
            exigir(&l, ":");
        } else if (es(&l, "storage")) {
            Registro *r = agregar(vm, &vm->registros, &vm->cantidad_registros, sizeof *r);
            avanzar(&l);
            if (!r) return;
            nombre(&l, r->nombre);
            exigir(&l, "[");
            r->bits = (int)numero(&l);
            if (r->bits < 1 || r->bits > 64) fallar(vm, l.linea, "PDSL: ancho invalido en", r->nombre);
            exigir(&l, "]");
            exigir(&l, ";");
        } else if (es(&l, "range")) {
            Banco *b = agregar(vm, &vm->bancos, &vm->cantidad_bancos, sizeof *b);
            avanzar(&l);
            if (!b) return;
            nombre(&l, b->nombre);
            exigir(&l, "[");
            uint64_t inicio = numero(&l);
            exigir(&l, "..");
            uint64_t final = numero(&l);
            exigir(&l, "]");
            if (inicio || final > UINT32_MAX) fallar(vm, l.linea, "PDSL: rango no admitido en", b->nombre);
            else {
                b->cantidad = (size_t)final + 1;
                b->bytes = calloc(b->cantidad, 1);
                if (!b->bytes) fallar(vm, 0, "sin memoria", "");
            }
            while (l.token[0] && !es(&l, "}")) avanzar(&l);
            exigir(&l, "}");
        } else if (es(&l, "encode")) {
            avanzar(&l);
            exigir(&l, "direccion");
            exigir(&l, "field");
            exigir(&l, "=");
            exigir(&l, "immediate");
            exigir(&l, "[");
            vm->bits_operando = (size_t)numero(&l);
            if (vm->bits_operando % 8 || vm->bits_operando > 32) fallar(vm, l.linea, "PDSL: operando no admitido", "");
            exigir(&l, "]");
            exigir(&l, ";");
        } else if (es(&l, "instruction")) {
            avanzar(&l);
            leer_operacion(&l);
        } else if (es(&l, "mnemonic")) {
            avanzar(&l);
            leer_mnemonico(&l);
        } else fallar(vm, l.linea, "PDSL: elemento no admitido", l.token);
    }
    exigir(&l, "}");
}

/* ---------- Ensamblado del listado ---------- */

static size_t tamano_operacion(const Vm *vm, const Operacion *op) {
    return 1 + (size_t)op->cantidad * vm->bits_operando / 8;
}

static int leer_operando(Vm *vm, int linea, const char *texto, int resolver, long limite, unsigned long *valor) {
    char *fin;
    errno = 0;
    long leido = strtol(texto, &fin, 0);
    if (fin != texto && !*fin) {
        *valor = (unsigned long)leido;
        if (!errno && leido >= 0 && leido <= limite) return 1;
        fallar(vm, linea, "operando fuera de rango:", texto);
        return 0;
    }
    *valor = 0;
    if (!resolver) return 1;
    for (size_t i = 0; i < vm->cantidad_etiquetas; i++)
        if (!strcmp(vm->etiquetas[i].nombre, texto)) {
            *valor = vm->etiquetas[i].direccion;
            return 1;
        }
    fallar(vm, linea, "etiqueta desconocida:", texto);
    return 0;
}

static void emitir_byte(Vm *vm, int banco, int linea, unsigned long byte) {
    Banco *b = &vm->bancos[banco];
    if (b->usado == b->cantidad) { fallar(vm, linea, "banco lleno:", b->nombre); return; }
    b->bytes[b->usado++] = (uint8_t)byte;
}

static void definir_etiqueta(Vm *vm, int linea, const char *texto, size_t direccion) {
    for (size_t i = 0; i < vm->cantidad_etiquetas; i++)
        if (!strcmp(vm->etiquetas[i].nombre, texto)) fallar(vm, linea, "etiqueta repetida:", texto);
    if (strlen(texto) >= LARGO_NOMBRE) fallar(vm, linea, "etiqueta demasiado larga:", "");
    if (vm->error[0]) return;
    Etiqueta *e = agregar(vm, &vm->etiquetas, &vm->cantidad_etiquetas, sizeof *e);
    if (!e) return;
    strcpy(e->nombre, texto);
    e->direccion = direccion;
}

static void ensamblar_linea(Vm *vm, int *banco, int linea, char *texto, int resolver) {
    char *resto;
    char *palabra = strtok_r(texto, " \t\r\n", &resto);
    if (!palabra) return;
    if (!strcmp(palabra, "[section")) {
        char *destino = strtok_r(NULL, " ,\t", &resto);
        *banco = destino ? buscar_banco(vm, destino) : -1;
        if (*banco < 0) fallar(vm, linea, "seccion desconocida:", destino ? destino : "");
        return;
    }
    if (*banco < 0) { fallar(vm, linea, "contenido fuera de una seccion:", palabra); return; }
    size_t largo = strlen(palabra);
    if (palabra[largo - 1] == ':') {
        palabra[largo - 1] = 0;
        if (!resolver) definir_etiqueta(vm, linea, palabra, vm->bancos[*banco].usado);
        palabra = strtok_r(NULL, " \t\r\n", &resto);
        if (!palabra) return;
    }
    if (!strcmp(palabra, "db")) {
        char *valor = strtok_r(NULL, ", \t\r\n", &resto);
        if (!valor) fallar(vm, linea, "db sin valores", "");
        for (; valor && !vm->error[0]; valor = strtok_r(NULL, ", \t\r\n", &resto)) {
            unsigned long byte;
            if (leer_operando(vm, linea, valor, resolver, UINT8_MAX, &byte)) emitir_byte(vm, *banco, linea, byte);
        }
        return;
    }
    const Operacion *op = NULL;
    for (size_t i = 0; i < vm->cantidad_operaciones; i++)
        if (vm->operaciones[i].con_mnemonico && !strcmp(vm->operaciones[i].nombre, palabra)) op = &vm->operaciones[i];
    if (!op) { fallar(vm, linea, "mnemonico desconocido:", palabra); return; }
    emitir_byte(vm, *banco, linea, op->codigo);
    for (int i = 0; i < op->cantidad; i++) {
        char *operando = strtok_r(NULL, ", \t\r\n", &resto);
        unsigned long valor;
        if (!operando) { fallar(vm, linea, "faltan operandos en", palabra); return; }
        if (!leer_operando(vm, linea, operando, resolver, (1L << vm->bits_operando) - 1, &valor)) return;
        for (size_t j = 0; j < vm->bits_operando / 8; j++) emitir_byte(vm, *banco, linea, (valor >> 8 * j) & 255);
    }
    if (strtok_r(NULL, " ,\t\r\n", &resto)) fallar(vm, linea, "sobran operandos en", palabra);
}

/* La primera pasada sitúa las etiquetas; la segunda resuelve los operandos. */
static void ensamblar(Vm *vm, FILE *listado) {
    char *texto = NULL;
    size_t capacidad = 0;
    for (int pasada = 0; pasada < 2 && !vm->error[0]; pasada++) {
        int banco = -1, linea = 0;
        for (size_t i = 0; i < vm->cantidad_bancos; i++) vm->bancos[i].usado = 0;
        rewind(listado);
        while (!vm->error[0] && getline(&texto, &capacidad, listado) >= 0) {
            texto[strcspn(texto, ";#")] = 0;
            ensamblar_linea(vm, &banco, ++linea, texto, pasada);
        }
        if (ferror(listado)) fallar(vm, 0, "error de lectura del listado", "");
    }
    free(texto);
}

/* ---------- Ejecución ---------- */

static uint64_t recortar(uint64_t valor, int bits) {
    return bits >= 64 ? valor : valor & ((UINT64_C(1) << bits) - 1);
}

static uint8_t *celdas(Vm *vm, int banco, uint64_t direccion, uint64_t cantidad) {
    Banco *b = &vm->bancos[banco];
    if (direccion < b->cantidad && cantidad <= b->cantidad - direccion) return b->bytes + direccion;
    fallar(vm, 0, "acceso fuera del banco", b->nombre);
    return NULL;
}

static uint64_t evaluar(Vm *vm, const Expresion *e, const uint64_t *operandos) {
    if (e->tipo == EXP_NUMERO) return e->numero;
    if (e->tipo == EXP_REGISTRO) return vm->registros[e->numero].valor;
    if (e->tipo == EXP_OPERANDO) return operandos[e->numero];
    if (e->tipo == EXP_MEMORIA) {
        const uint8_t *p = celdas(vm, e->banco, evaluar(vm, e->izquierda, operandos), e->numero);
        uint64_t valor = 0;
        for (uint64_t i = e->numero; p && i > 0; i--) valor = valor << 8 | p[i - 1];
        return valor;
    }
    uint64_t a = evaluar(vm, e->izquierda, operandos), b = evaluar(vm, e->derecha, operandos);
    switch (e->operador[0]) {
        case '+': return a + b;
        case '-': return a - b;
        case '*': return a * b;
        case '&': return a & b;
        case '|': return a | b;
        case '^': return a ^ b;
        case '=': return a == b;
        case '!': return a != b;
        case '<': return e->operador[1] == '<' ? (b < 64 ? a << b : 0) : e->operador[1] ? a <= b : a < b;
        case '>': return e->operador[1] == '>' ? (b < 64 ? a >> b : 0) : e->operador[1] ? a >= b : a > b;
        default:
            if (!b) { fallar(vm, 0, "division por cero dentro de la VM", ""); return 0; }
            return e->operador[0] == '/' ? a / b : a % b;
    }
}

typedef struct { int ip, entrada, salida; } Puertos;

static void ejecutar_sentencias(Vm *vm, const Sentencia *s, const uint64_t *operandos, const Puertos *puertos) {
    for (; s && !vm->error[0]; s = s->siguiente) {
        if (s->condicion) {
            ejecutar_sentencias(vm, evaluar(vm, s->condicion, operandos) ? s->entonces : s->sino, operandos, puertos);
            continue;
        }
        /* Leer el puerto de entrada consume un byte; sin datos devuelve 0. */
        if (s->valor->tipo == EXP_REGISTRO && (int)s->valor->numero == puertos->entrada) {
            int byte = getchar();
            vm->registros[puertos->entrada].valor = byte == EOF ? 0 : (uint64_t)byte;
        }
        uint64_t valor = evaluar(vm, s->valor, operandos);
        if (s->destino->tipo == EXP_REGISTRO) {
            Registro *r = &vm->registros[s->destino->numero];
            r->valor = recortar(valor, r->bits);
            if ((int)s->destino->numero == puertos->salida && putchar((int)(r->valor & 255)) == EOF)
                fallar(vm, 0, "error de salida", "");
        } else {
            uint8_t *p = celdas(vm, s->destino->banco, evaluar(vm, s->destino->izquierda, operandos), s->destino->numero);
            for (uint64_t i = 0; p && i < s->destino->numero; i++) p[i] = (uint8_t)(valor >> 8 * i);
        }
    }
}

static int buscar_registro(Vm *vm, const char *buscado) {
    for (size_t i = 0; i < vm->cantidad_registros; i++)
        if (!strcmp(vm->registros[i].nombre, buscado)) return (int)i;
    fallar(vm, 0, "PDSL: falta el registro", buscado);
    return -1;
}

static void ejecutar(Vm *vm, unsigned long long maximo, int traza) {
    Puertos puertos = {buscar_registro(vm, "ip"), buscar_registro(vm, "entrada"), buscar_registro(vm, "salida")};
    int codigo = buscar_banco(vm, "pram");
    if (codigo < 0) fallar(vm, 0, "PDSL: falta el banco", "pram");
    int terminado = 0;
    unsigned long long pasos = 0;
    while (!terminado && !vm->error[0]) {
        uint64_t ip = vm->registros[puertos.ip].valor;
        const uint8_t *p = ip < vm->bancos[codigo].usado ? celdas(vm, codigo, ip, 1) : NULL;
        const Operacion *op = NULL;
        for (size_t i = 0; p && i < vm->cantidad_operaciones && !op; i++)
            if (vm->operaciones[i].codigo == *p) op = &vm->operaciones[i];
        if (!op) {
            char detalle[32];
            snprintf(detalle, sizeof detalle, "%llu", (unsigned long long)ip);
            fallar(vm, 0, "instruccion invalida en la direccion", detalle);
            break;
        }
        uint64_t operandos[MAX_OPERANDOS] = {0};
        size_t ancho = vm->bits_operando / 8;
        p = celdas(vm, codigo, ip, tamano_operacion(vm, op));
        for (int i = 0; p && i < op->cantidad; i++)
            for (size_t j = ancho; j > 0; j--) operandos[i] = operandos[i] << 8 | p[1 + (size_t)i * ancho + j - 1];
        if (traza) {
            fprintf(stderr, "%5llu %s", (unsigned long long)ip, op->nombre);
            for (int i = 0; i < op->cantidad; i++) fprintf(stderr, " %llu", (unsigned long long)operandos[i]);
            fputc('\n', stderr);
        }
        terminado = !strcmp(op->nombre, "fin");
        ejecutar_sentencias(vm, op->cuerpo, operandos, &puertos);
        if (++pasos == maximo && !terminado) fallar(vm, 0, "limite de instrucciones alcanzado (use --pasos)", "");
    }
}

static char *leer_archivo(const char *ruta) {
    FILE *archivo = fopen(ruta, "rb");
    if (!archivo) { perror(ruta); return NULL; }
    char *texto = NULL;
    size_t capacidad = 0;
    ssize_t largo = getdelim(&texto, &capacidad, '\0', archivo);
    int valido = largo > 0 && feof(archivo) && !ferror(archivo);
    fclose(archivo);
    if (valido) return texto;
    fprintf(stderr, "%s: archivo vacio o invalido\n", ruta);
    free(texto);
    return NULL;
}

int main(int argc, char **argv) {
    unsigned long long maximo = 50000000ULL;
    int traza = 0, i = 1, valido = 1;
    for (; valido && i < argc && !strncmp(argv[i], "--", 2); i++) {
        if (!strcmp(argv[i], "--traza")) traza = 1;
        else if (!strcmp(argv[i], "--pasos") && i + 1 < argc) {
            char *fin;
            maximo = strtoull(argv[++i], &fin, 10);
            valido = !*fin && maximo > 0;
        } else valido = 0;
    }
    if (!valido || argc - i != 2) {
        fprintf(stderr, "Uso: %s [--traza] [--pasos N] VM21.target.pdsl programa.asm\n", argv[0]);
        return 1;
    }
    char *texto = leer_archivo(argv[i]);
    if (!texto) return 1;
    FILE *listado = fopen(argv[i + 1], "r");
    if (!listado) { perror(argv[i + 1]); free(texto); return 1; }

    Vm vm = {0};
    leer_pdsl(&vm, texto);
    if (!vm.error[0]) ensamblar(&vm, listado);
    if (!vm.error[0]) ejecutar(&vm, maximo, traza);
    fclose(listado);
    free(texto);
    if (fflush(stdout)) fallar(&vm, 0, "error de salida", "");
    if (vm.error[0]) fprintf(stderr, "Emulador: %s\n", vm.error);
    int estado = vm.error[0] != 0;

    for (size_t j = 0; j < vm.cantidad_operaciones; j++) liberar_sentencias(vm.operaciones[j].cuerpo);
    for (size_t j = 0; j < vm.cantidad_bancos; j++) free(vm.bancos[j].bytes);
    free(vm.operaciones);
    free(vm.bancos);
    free(vm.registros);
    free(vm.etiquetas);
    return estado;
}
