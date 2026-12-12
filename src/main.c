#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include "parser_module.h"

// Lee el contenido completo del archivo.
static char* read_file_block(const char* filename) {
    FILE* file = fopen(filename, "rb");

    if (file == NULL) {
        return NULL;
    }

    if (fseek(file, 0, SEEK_END) != 0) {
        fclose(file);
        return NULL;
    }

    long size = ftell(file);

    if (size < 0 || (uintmax_t)size >= SIZE_MAX) {
        fclose(file);
        return NULL;
    }

    rewind(file);

    char* buffer = malloc((size_t)size + 1);

    if (buffer == NULL) {
        fclose(file);
        return NULL;
    }

    size_t read_bytes = fread(
        buffer, 1, (size_t)size, file
    );

    int read_error = ferror(file);

    fclose(file);

    if (read_error || read_bytes != (size_t)size) {
        free(buffer);
        return NULL;
    }

    // El analizador recibe una cadena de texto.
    if (memchr(buffer, '\0', read_bytes) != NULL) {
        free(buffer);
        return NULL;
    }

    buffer[read_bytes] = '\0';

    return buffer;
}

// Muestra los errores del analizador.
static void print_errors(ErrorList* errors) {
    if (errors == NULL || errors->count == 0) {
        return;
    }

    fprintf(stderr,
        "Se encontraron %d error(es):\n",
        errors->count
    );

    ParseError* current = errors->head;

    while (current != NULL) {
        fprintf(stderr,
            "  [Linea %d] %s\n",
            current->line,
            current->message
        );

        current = current->next;
    }
}

// Guarda el arbol en formato DOT.
static int write_dot(
    ASTNode* root,
    const char* filename
) {
    FILE* file = fopen(filename, "w");

    if (file == NULL) {
        return 0;
    }

    ast_to_dot(root, file);

    int write_error = ferror(file);
    int close_result = fclose(file);

    return !write_error && close_result == 0;
}

int main(int argc, char** argv) {
    if (argc != 3) {
        fprintf(stderr,
            "Uso: %s <archivo_entrada> <archivo_salida.dot>\n",
            argv[0]
        );

        return 1;
    }

    char* source = read_file_block(argv[1]);

    if (source == NULL) {
        fprintf(stderr,
            "Error: no se pudo leer '%s'\n",
            argv[1]
        );

        return 1;
    }

    ParseResult result = parse_text(source);

    free(source);

    int exit_code = 0;

    if (result.errors == NULL) {
        fprintf(stderr,
            "Error: no se pudo crear la lista de errores\n"
        );

        exit_code = 1;

    } else if (result.root == NULL ||
               result.errors->count > 0) {

        print_errors(result.errors);

        if (result.errors->count == 0) {
            fprintf(stderr,
                "Error: no se pudo completar el analisis\n"
            );
        }

        exit_code = 2;

    } else if (!write_dot(result.root, argv[2])) {
        fprintf(stderr,
            "Error: no se pudo escribir '%s'\n",
            argv[2]
        );

        exit_code = 1;

    } else {
        printf("AST generado en: %s\n", argv[2]);
    }

    free_parse_result(&result);

    return exit_code;
}