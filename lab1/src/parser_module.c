#include "parser_module.h"
#include "parser.tab.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef void* yyscan_t;
typedef struct yy_buffer_state* YY_BUFFER_STATE;

int yylex_init_extra(ParseContext* ctx, yyscan_t* scanner);
int yylex_destroy(yyscan_t scanner);

YY_BUFFER_STATE yy_scan_string(
    const char* text,
    yyscan_t scanner
);

void yy_delete_buffer(
    YY_BUFFER_STATE buffer,
    yyscan_t scanner
);

void yyset_lineno(int line, yyscan_t scanner);

// --- Funciones de la lista de errores ---

ErrorList* error_list_create(void) {
    return calloc(1, sizeof(ErrorList));
}


void error_list_add(ErrorList* list, int line, const char* message) {
    if (list == NULL || message == NULL) {
        return;
    }

    ParseError* err = calloc(1, sizeof(ParseError));

    if (err == NULL) {
        return;
    }

    err->message = strdup(message);

    if (err->message == NULL) {
        free(err);
        return;
    }

    err->line = line;

    if (list->tail == NULL) {
        list->head = err;
        list->tail = err;
    } else {
        list->tail->next = err;
        list->tail = err;
    }

    list->count++;
}

void error_list_free(ErrorList* list) {
    if (list == NULL) return;

    ParseError* current = list->head;
    while (current != NULL) {
        ParseError* next = current->next;
        free(current->message);
        free(current);
        current = next;
    }
    free(list);
}

// --- Función principal del módulo (Requisito 3) ---

ParseResult parse_text(const char* text) {
    ParseResult result = {0};

    result.errors = error_list_create();

    if (result.errors == NULL) {
        return result;
    }

    if (text == NULL) {
        error_list_add(
            result.errors, 0,
            "El texto de entrada es nulo"
        );

        return result;
    }

    ParseContext ctx = {0};
    ctx.errors = result.errors;

    yyscan_t scanner = NULL;

    if (yylex_init_extra(&ctx, &scanner) != 0) {
        error_list_add(
            result.errors, 0,
            "No se pudo inicializar el lexer"
        );

        return result;
    }

    YY_BUFFER_STATE buffer = yy_scan_string(text, scanner);

    if (buffer == NULL) {
        yylex_destroy(scanner);

        error_list_add(
            result.errors, 0,
            "No se pudo crear el buffer"
        );

        return result;
    }

    yyset_lineno(1, scanner);

    int status = yyparse(scanner, &ctx);

    yy_delete_buffer(buffer, scanner);
    yylex_destroy(scanner);

    if (status != 0 || ctx.has_error || ctx.root == NULL) {
        free_ast(ctx.root);

        if (result.errors->count == 0) {
            error_list_add(
                result.errors, 0,
                "No se pudo completar el analisis"
            );
        }

        return result;
    }

    result.root = ctx.root;

    return result;
}

void free_parse_result(ParseResult* result) {
    if (result == NULL) {
        return;
    }

    free_ast(result->root);
    error_list_free(result->errors);

    result->root = NULL;
    result->errors = NULL;
}

// --- Exportación a DOT (Graphviz) ---

static void dot_print_escaped(
    FILE* out,
    const char* text
) {
    if (out == NULL || text == NULL) {
        return;
    }

    while (*text != '\0') {
        size_t length = strcspn(text, "\"\\\n\r\t");

        if (length > 0) {
            fwrite(text, 1, length, out);
            text += length;
        }

        if (*text == '\0') {
            break;
        }

        switch (*text) {
            case '"':
                fputs("\\\"", out);
                break;

            case '\\':
                fputs("\\\\", out);
                break;

            case '\n':
                fputs("\\n", out);
                break;

            case '\r':
                fputs("\\r", out);
                break;

            case '\t':
                fputs("\\t", out);
                break;
        }

        text++;
    }
}

static void dot_print_node(ASTNode* node, FILE* out, int* counter) {
    if (node == NULL) {
        return;
    }

    int node_id = (*counter)++;
    int show_value = 0;
    const char* label;

    switch (node->type) {
        case NODE_PROGRAM:
            label = "PROGRAM";
            break;

        case NODE_FUNC_DEF:
            label = "FUNC: ";
            show_value = 1;
            break;

        case NODE_VAR_DECL:
            label = "VAR_DECL";
            break;

        case NODE_IF:
            label = "IF";
            break;

        case NODE_WHILE:
            label = "WHILE";
            break;

        case NODE_DO_WHILE:
            label = "DO-WHILE";
            break;

        case NODE_BLOCK:
            label = "BLOCK";
            break;

        case NODE_FOR:
            label = "FOR";
            break;

        case NODE_RETURN:
            label = "RETURN";
            break;

        case NODE_VACIO:
            label = "VACIO";
            break;

        case NODE_BREAK:
            label = "BREAK";
            break;

        case NODE_BINARY_OP:
            label = "OP: ";
            show_value = 1;
            break;

        case NODE_UNARY_OP:
            label = "UNOP: ";
            show_value = 1;
            break;

        case NODE_CALL:
            label = "CALL";
            break;

        case NODE_INDEXER:
            label = "INDEX";
            break;

        case NODE_IDENTIFIER:
            label = "ID: ";
            show_value = 1;
            break;

        case NODE_LITERAL:
            label = "LIT: ";
            show_value = 1;
            break;

        case NODE_ARG_LIST:
            label = "ARG_LIST";
            break;

        case NODE_EXPR_LIST:
            label = "EXPR_LIST";
            break;

        case NODE_DECL_LIST:
            label = "DECL_LIST";
            break;

        case NODE_ARRAY_TYPE:
            label = "ARRAY_TYPE [";
            show_value = 1;
            break;

        default:
            label = "?";
            break;
    }

    fprintf(out, "  n%d [label=\"%s", node_id, label);

    if (show_value) {
        const char* value = node->value
            ? node->value : "?";

        dot_print_escaped(out, value);
    }

    if (node->type == NODE_ARRAY_TYPE) {
        fputs("D]", out);
    }

    fputs("\"];\n", out);

    for (int index = 0;
         index < node->child_count;
         index++) {

        int child_id = *counter;

        dot_print_node(
            node->children[index],
            out,
            counter
        );

        fprintf(
            out,
            "  n%d -> n%d;\n",
            node_id,
            child_id
        );
    }
}

void ast_to_dot(ASTNode* root, FILE* out) {
    if (root == NULL || out == NULL) return;
    fprintf(out, "digraph AST {\n");
    fprintf(out, "  node [shape=box, fontname=\"Helvetica\"];\n");
    int counter = 0;
    dot_print_node(root, out, &counter);
    fprintf(out, "}\n");
}