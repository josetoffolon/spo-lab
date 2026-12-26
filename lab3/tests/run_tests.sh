#!/bin/sh
# Compila cada programa, lo ejecuta con la descripción PDSL y compara la salida.
# Uso (desde lab3): sh tests/run_tests.sh
generar=./build/generar
emulador=./build/emulador
pdsl=remotetasks/VM21.target.pdsl
base=$(mktemp -d) || exit 1
trap 'rm -rf "$base"' EXIT
correctas=0
fallidas=0

informar() {
    if [ "$2" -eq 0 ]; then
        correctas=$((correctas + 1)); echo "[OK] $1"
    else
        fallidas=$((fallidas + 1)); echo "[FALLO] $1"
    fi
}

echo "=== Programas ejecutados en la VM21 ==="
: > "$base/trazas"
for fuente in tests/programas/*.txt; do
    nombre=$(basename "$fuente" .txt)
    entrada=/dev/null
    [ -f "tests/programas/$nombre.entrada" ] && entrada="tests/programas/$nombre.entrada"
    "$generar" -o "$base/programa.asm" "$fuente" &&
        "$emulador" --traza "$pdsl" "$base/programa.asm" < "$entrada" > "$base/salida" 2> "$base/traza" &&
        diff -u "tests/programas/$nombre.esperado" "$base/salida"
    informar "$nombre" "$?"
    awk '{ print $2 }' "$base/traza" | sort -u >> "$base/trazas"
done

# Preparación 1.c.iv: comprobar que funcionan todas las instrucciones.
sort -u "$base/trazas" > "$base/usadas"
sed -n 's/^ *instruction \([a-z]*\) =.*/\1/p' "$pdsl" | sort > "$base/definidas"
comm -23 "$base/definidas" "$base/usadas" > "$base/sin_usar"
[ -s "$base/definidas" ] && [ ! -s "$base/sin_usar" ]
informar "Se ejecutaron las $(wc -l < "$base/definidas" | tr -d ' ') instrucciones de la VM" "$?"
cat "$base/sin_usar"

echo "=== Errores detectados al compilar ==="
for fuente in tests/errores/*.txt; do
    nombre=$(basename "$fuente" .txt)
    "$generar" -o "$base/$nombre.asm" "$fuente" > "$base/salida" 2>&1
    [ "$?" -eq 2 ] && [ ! -e "$base/$nombre.asm" ] &&
        grep -Fq "$(cat "tests/errores/$nombre.esperado")" "$base/salida"
    estado=$?
    [ "$estado" -eq 0 ] || cat "$base/salida"
    informar "$nombre" "$estado"
done

echo "=== Consola ==="
printf 'main() { escribir(doble(21)); }\n' > "$base/a.txt"
printf 'doble(x) { return 2 * x; }\n' > "$base/b.txt"
"$generar" -o "$base/ab.asm" "$base/a.txt" "$base/b.txt" > /dev/null &&
    [ "$("$emulador" "$pdsl" "$base/ab.asm")" = 42 ] &&
    [ ! -e "$base/a.txt.main.dot" ]
informar "Varios archivos, sin grafos por defecto" "$?"
mkdir "$base/grafos"
"$generar" -o "$base/ab.asm" --cfg-dir "$base/grafos" "$base/a.txt" "$base/b.txt" > /dev/null &&
    [ -s "$base/grafos/a.txt.main.dot" ] && [ -s "$base/grafos/b.txt.doble.dot" ] &&
    [ "$(ls "$base/grafos" | wc -l)" -eq 3 ]
informar "Grafos opcionales" "$?"
"$generar" > /dev/null 2>&1
[ "$?" -eq 1 ]
informar "Faltan argumentos" "$?"

echo "Correctas: $correctas  Fallidas: $fallidas"
[ "$fallidas" -eq 0 ]
