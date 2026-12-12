#include "ast.h"
#include <stdio.h>
#include <string.h>
#include <limits.h>
#include <stdint.h>



// Crea un nodo genérico. Duplica el valor para que el nodo sea dueño de su memoria.
ASTNode* create_node(NodeType type, const char* value) {


    ASTNode* node = calloc(1, sizeof(ASTNode));

    if (node == NULL) {
        return NULL;
    }

    node->type = type;

    if (value != NULL) {
        node->value = strdup(value);

        if (node->value == NULL) {
            free(node);
            return NULL;
        }
    }

    return node;
}

// Crea un nodo con hasta tres hijos opcionales.
static ASTNode* create_node_with_children(
    NodeType type,
    const char* value,
    ASTNode* first,
    ASTNode* second,
    ASTNode* third
) {
    ASTNode* node = create_node(type, value);

    if (node == NULL) {
        return NULL;
    }

    ASTNode* children[] = {
        first, second, third
    };

    int count = 0;

    for (int index = 0; index < 3; index++) {
        if (children[index] != NULL) {
            count++;
        }
    }

    if (count > 0) {
        node->children = malloc(
            count * sizeof(ASTNode*)
        );

        if (node->children == NULL) {
            free_ast(node);
            return NULL;
        }

        for (int index = 0; index < 3; index++) {
            if (children[index] != NULL) {
                node->children[node->child_count++] =
                    children[index];
            }
        }
    }

    return node;
}


// Crea un nodo binario (ej. una operación a + b)
ASTNode* create_binary_node(NodeType type, char* op, ASTNode* left,ASTNode* right) {

    if (left == NULL) {
        return NULL;
    }

    return create_node_with_children(
        type, op, left, right, NULL
    );
}

// Añade un hijo a un nodo padre (realloc dinámico, no hay tamaño máximo)
int add_child(ASTNode* parent, ASTNode* child) {
    if (parent == NULL || child == NULL) {
        return 0;
    }


    ASTNode** new_children = realloc(
        parent->children,
        sizeof(ASTNode*) * (parent->child_count + 1)
    );

    if (new_children == NULL) {
        return 0;
    }

    parent->children = new_children;
    parent->children[parent->child_count] = child;
    parent->child_count++;

    return 1;
}


ASTNode* create_postfix_node( NodeType type, ASTNode* first, ASTNode* second) {

    if (type != NODE_CALL &&
        type != NODE_INDEXER) {
        return NULL;
    }

    if (first == NULL || second == NULL) {
        return NULL;
    }

    return create_node_with_children(
        type, NULL, first, second, NULL
    );
}


// Libera recursivamente todo el árbol (evita fugas de memoria)
void free_ast(ASTNode* node) {
    if (node == NULL) {
        return;
    }

    for (int index = 0;
         index < node->child_count;
         index++) {

        free_ast(node->children[index]);
    }

    free(node->children);
    free(node->value);
    free(node);
}

int move_children(ASTNode* destination, ASTNode* source) {
    if (destination == NULL || source == NULL ||
        destination == source) {
        return 0;
    }

    if (destination->child_count < 0 ||
        source->child_count < 0) {
        return 0;
    }

    size_t dst_count = (size_t)destination->child_count;
    size_t src_count = (size_t)source->child_count;

    if (src_count == 0) {
        return 1;
    }

    if (src_count > (size_t)INT_MAX - dst_count) {
        return 0;
    }

    size_t total = dst_count + src_count;

    if (total > SIZE_MAX / sizeof(ASTNode*)) {
        return 0;
    }

    ASTNode** resized = realloc(
        destination->children,
        total * sizeof(ASTNode*)
    );

    if (resized == NULL) {
        return 0;
    }

    destination->children = resized;

    memcpy(
        destination->children + dst_count,
        source->children,
        src_count * sizeof(ASTNode*)
    );

    destination->child_count = (int)total;

    // La propiedad de todos los hijos pasa al destino.
    free(source->children);
    source->children = NULL;
    source->child_count = 0;

    return 1;
}

ASTNode* create_control_node( NodeType type, ASTNode* first, ASTNode* second, ASTNode* third) {

    if (type != NODE_IF &&
        type != NODE_WHILE &&
        type != NODE_DO_WHILE) {
        return NULL;
    }

    if (first == NULL || second == NULL) {
        return NULL;
    }

    return create_node_with_children(
        type, NULL, first, second, third
    );
}

ASTNode* create_function_signature(const char* name, ASTNode* return_type, ASTNode* args) {

    if (name == NULL) {
        return NULL;
    }

    return create_node_with_children(
        NODE_FUNC_DEF,
        name,
        return_type,
        args,
        NULL
    );
}


ASTNode* create_list_node(
    NodeType type,
    ASTNode* first_child
) {
    ASTNode* list = create_node(type, NULL);

    if (list == NULL) {
        return NULL;
    }

    if (first_child != NULL) {
        if (!add_child(list, first_child)) {
            free_ast(list);
            return NULL;
        }
    }

    return list;
}

ASTNode* create_var_declaration(ASTNode* type, const char* first_name, ASTNode* initializer, ASTNode* additional_declarations) {
    
    if (type == NULL || first_name == NULL) {
        return NULL;
    }

    if (additional_declarations != NULL) {
        if (additional_declarations->type != NODE_DECL_LIST ||
            additional_declarations->child_count < 0) {
            return NULL;
        }

        if (additional_declarations->child_count > 0 &&
            additional_declarations->children == NULL) {
            return NULL;
        }
    }

    ASTNode* first = create_node(
        NODE_IDENTIFIER, first_name
    );

    if (first == NULL) {
        return NULL;
    }

    ASTNode* declarations = create_list_node(
        NODE_DECL_LIST, first
    );

    if (declarations == NULL) {
        free_ast(first);
        return NULL;
    }

    ASTNode* declaration = create_node_with_children(
        NODE_VAR_DECL, NULL, type, declarations, NULL
    );

    if (declaration == NULL) {
        free_ast(declarations);
        return NULL;
    }

    if (initializer != NULL &&
        !add_child(first, initializer)) {
        goto fail;
    }

    if (additional_declarations != NULL) {
        if (!move_children(declarations,
                           additional_declarations)) {
            goto fail;
        }

        free_ast(additional_declarations);
    }

    return declaration;

fail:
    // Los argumentos originales siguen siendo del llamador.
    declaration->children[0] = NULL;
    first->child_count = 0;

    free_ast(declaration);

    return NULL;
}

int append_variable_declaration(ASTNode* list, const char* name, ASTNode* initializer) {
    if (list == NULL ||
        list->type != NODE_DECL_LIST ||
        name == NULL) {
        return 0;
    }

    ASTNode* variable = create_node(
        NODE_IDENTIFIER, (char*)name
    );

    if (variable == NULL) {
        return 0;
    }

    if (initializer != NULL) {
        if (!add_child(variable, initializer)) {
            free_ast(variable);
            return 0;
        }
    }

    if (!add_child(list, variable)) {
        // No liberar initializer, porque sigue
        // perteneciendo al llamador.
        if (initializer != NULL) {
            variable->child_count = 0;
        }

        free_ast(variable);
        return 0;
    }

    return 1;
}
