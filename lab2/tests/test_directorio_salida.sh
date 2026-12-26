#!/bin/sh
set -eu
base=$(mktemp -d)
trap 'rm -rf "$base"' EXIT
mkdir -p "$base/a" "$base/b" "$base/mis grafos"
principal="$base/a/principal.txt"
utilidades="$base/b/utilidades.txt"
salida="$base/mis grafos"
printf '%s\n' 'main() { reducir(3); }' > "$principal"
printf '%s\n' 'reducir(x) {}' > "$utilidades"
./build/parser --cfg --out "$salida" "$utilidades" "$principal" > "$base/log"
test -s "$salida/principal.txt.main.dot"
test -s "$salida/utilidades.txt.reducir.dot"
grep -Fq '"main" -> "reducir"' "$salida/principal.txt.llamadas-global.dot"
test ! -e "$principal.main.dot"
test ! -e "$utilidades.reducir.dot"
test ! -e "$principal.llamadas-global.dot"
if ./build/parser --cfg --out "$base/inexistente" "$principal" > "$base/log" 2>&1; then
    exit 1
fi
