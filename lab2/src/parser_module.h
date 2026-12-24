#ifndef PARSER_MODULE_H
#define PARSER_MODULE_H

#include <stdio.h>
#include "ast.h"

// Estructura de error (lista enlazada simple)
typedef struct ParseError {
    int line;
    char* message;
    struct ParseError* next;
} ParseError;

typedef struct {
    ParseError* head;
    ParseError* tail;
    int count;
} ErrorList;

// Contexto de parseo: es el "estado" que se pasa al parser puro
typedef struct {
    ASTNode* root;       // Raíz del AST resultante
    ErrorList* errors;   // Lista de errores
    int has_error;       // Bandera de error
} ParseContext;

// --- Funciones de la lista de errores ---
ErrorList* error_list_create(void);
// Resultado del analisis sintactico.
typedef struct {
    ASTNode* root;
    ErrorList* errors;
} ParseResult;
void error_list_add(ErrorList* list, int line, const char* message);
void error_list_free(ErrorList* list);

// --- Interfaz principal del módulo ---
// Recibe texto, devuelve el AST (o NULL si falla) y llena la lista de errores
ParseResult parse_text(const char* text);
void free_parse_result(ParseResult* result);

// --- Función para exportar el AST a formato DOT (Graphviz) ---
// La incluimos aquí porque es parte del módulo (opcional)
void ast_to_dot(ASTNode* root, FILE* out);
void dot_print_node(const ASTNode* node, FILE* out, int* counter);

#endif