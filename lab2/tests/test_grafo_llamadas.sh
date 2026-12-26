#!/bin/sh
set -eu
# El ejecutable se invoca desde lab2, igual que en tests/run_tests.sh.
carpeta=$(mktemp -d)
trap 'rm -rf "$carpeta"' EXIT
mkdir "$carpeta/principal" "$carpeta/utilidades"
principal="$carpeta/principal/principal.txt"
utilidades="$carpeta/utilidades/utilidades.txt"

printf '%s\n' 'reducir(x);' 'main() { reducir(aux()); reducir(3); }' > "$principal"
printf '%s\n' 'aux() {}' 'reducir(x) { if (x) reducir(x - 1); }' 'aislada() {}' > "$utilidades"

./build/parser --cfg "$utilidades" "$principal" > "$carpeta/salida"
grafo="$principal.llamadas-global.dot"
test -s "$principal.main.dot"
test -s "$utilidades.reducir.dot"
test ! -e "$principal.reducir.dot"
test ! -e "$utilidades.llamadas-global.dot"
grep -Fqx 'strict digraph Llamadas {' "$grafo"
grep -Fqx '  "main" -> "reducir";' "$grafo"
grep -Fqx '  "main" -> "aux";' "$grafo"
grep -Fqx '  "reducir" -> "reducir";' "$grafo"
grep -Fqx '  "aislada";' "$grafo"
