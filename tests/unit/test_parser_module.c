#include <assert.h>
#include <stdio.h>
#include "parser_module.h"

int main(void) {
    ParseResult valid = parse_text(
        "int main() { int number = 10; }"
    );

    assert(valid.root != NULL);
    assert(valid.errors != NULL);
    assert(valid.errors->count == 0);

    free_parse_result(&valid);

    puts("Valid source: OK");

    ParseResult invalid = parse_text(
        "int main() { int number = ; }"
    );

    assert(invalid.root == NULL);
    assert(invalid.errors != NULL);
    assert(invalid.errors->count > 0);

    free_parse_result(&invalid);

    puts("Invalid source: OK");

    ParseResult empty = parse_text("");

    assert(empty.root != NULL);
    assert(empty.errors != NULL);
    assert(empty.errors->count == 0);

    free_parse_result(&empty);

    puts("Empty source: OK");

    ParseResult null_source = parse_text(NULL);

    assert(null_source.root == NULL);
    assert(null_source.errors != NULL);
    assert(null_source.errors->count > 0);

    free_parse_result(&null_source);

    puts("Null source: OK");

    return 0;
}
