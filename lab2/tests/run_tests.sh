#!/bin/sh

cd "$(dirname "$0")/.." || exit 1

passed=0
failed=0

output_dir="build/test-results"

mkdir -p "$output_dir" || exit 1

# Registra el resultado de una prueba.
report() {
    if [ "$2" -eq 0 ]; then
        echo "[OK] $1"
        passed=$((passed + 1))
    else
        echo "[ERROR] $1"
        failed=$((failed + 1))
    fi
}

echo "=== Valid source files ==="

for file in tests/valid/*.txt
do
    name=$(basename "$file" .txt)
    output="$output_dir/$name.dot"
    expected="tests/expected/$name.expected"

    rm -f "$output"

    ./build/parser "$file" "$output" \
        > "$output_dir/$name.stdout" \
        2> "$output_dir/$name.stderr"

    status=$?

    if [ "$status" -ne 0 ] || [ ! -s "$output" ]; then
        report "$name" 1
    elif [ -f "$expected" ] &&
         ! diff -q "$expected" "$output"; then
        report "$name" 1
    else
        report "$name" 0
    fi
done

echo ""
echo "=== Invalid source files ==="

for file in tests/invalid/*.txt
do
    name=$(basename "$file" .txt)
    output="$output_dir/$name.dot"

    rm -f "$output"

    ./build/parser "$file" "$output" \
        > "$output_dir/$name.stdout" \
        2> "$output_dir/$name.stderr"

    status=$?

    if [ "$status" -eq 2 ] &&
       [ ! -e "$output" ] &&
       [ ! -s "$output_dir/$name.stdout" ] &&
       [ -s "$output_dir/$name.stderr" ]; then
        report "$name" 0
    else
        report "$name" 1
    fi
done

echo ""
echo "=== Unit tests ==="

for file in tests/unit/*.c
do
    name=$(basename "$file" .c)

    "./build/$name"

    report "$name" "$?"
done

echo ""
echo "=== Command line tests ==="

./build/parser > /dev/null 2>&1

status=$?
[ "$status" -eq 1 ]
report "Missing arguments" "$?"

./build/parser "$output_dir/not_found.txt" \
    "$output_dir/output.dot" > /dev/null 2>&1

status=$?
[ "$status" -eq 1 ]
report "Missing input file" "$?"

./build/parser tests/valid/test_functions.txt \
    "$output_dir/missing_directory/output.dot" \
    > /dev/null 2>&1

status=$?
[ "$status" -eq 1 ]
report "Invalid output directory" "$?"

printf 'int main() {}\000invalid' \
    > "$output_dir/null_byte.txt"

./build/parser "$output_dir/null_byte.txt" \
    "$output_dir/null_byte.dot" > /dev/null 2>&1

status=$?
[ "$status" -eq 1 ]
report "Null byte in source" "$?"

echo ""
sh tests/test_grafo_llamadas.sh
report "Grafo global de llamadas" "$?"

sh tests/test_directorio_salida.sh
report "Directorio de salida CFG" "$?"

echo "=========================="
echo "Total: $((passed + failed))"
echo "Passed: $passed"
echo "Failed: $failed"
echo "=========================="

if [ "$failed" -gt 0 ]; then
    exit 1
fi

exit 0
