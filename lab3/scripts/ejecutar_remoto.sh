#!/bin/bash
# Uso: bash lab3/scripts/ejecutar_remoto.sh lab3/ejemplos/programa.txt [entrada.txt]
set -euo pipefail

if [ "$#" -lt 1 ] || [ "$#" -gt 2 ] || [ ! -f "$1" ] || { [ "$#" -eq 2 ] && [ ! -f "$2" ]; }; then
    echo "Uso: $0 archivo_fuente.txt [entrada.txt]" >&2
    exit 1
fi
lab=$(cd "$(dirname "$0")/.." && pwd)
fuente=$(cd "$(dirname "$1")" && pwd)/$(basename "$1")
remoto=${REMOTETASKS_DIR:-"$HOME/Downloads/RemoteTasks"}
remoto=$(cd "$remoto" && pwd)
gestor="$remoto/Portable.RemoteTasks.Manager.exe"
if [ ! -r "$gestor" ] || [ ! -r "$remoto/ssl-cfg.yaml" ]; then
    echo "Revisa la carpeta RemoteTasks: $remoto" >&2
    exit 1
fi

make -C "$lab" generar
nombre=$(basename "$fuente")
carpeta=$(mktemp -d "$lab/build/${nombre%.*}.XXXXXX")
echo "Archivos de esta ejecución: $carpeta"
listado="$carpeta/programa.asm"
binario="$carpeta/programa.ptptb"
entrada="$carpeta/entrada.txt"
salida="$carpeta/stdout.txt"
definicion="$lab/remotetasks/VM21.target.pdsl"
if [ "$#" -eq 2 ]; then cat "$2" > "$entrada"; else echo > "$entrada"; fi
"$lab/build/generar" -o "$listado" "$fuente"
cd "$remoto"

# RemoteTasks admite estas dos variables para el acceso sin preguntas.
# Bash lee desde la terminal antes de capturar la salida de Mono.
usuario=${Portable_RemoteTasks_Manager_Login:-}
clave=${Portable_RemoteTasks_Manager_Password:-}
if [ -z "$usuario" ]; then
    printf 'Login de RemoteTasks: ' >/dev/tty
    IFS= read -r usuario </dev/tty
fi
if [ -z "$clave" ]; then
    printf 'Contraseña de RemoteTasks (entrada oculta): ' >/dev/tty
    IFS= read -r -s clave </dev/tty
    printf '\n' >/dev/tty
fi
if [ -z "$usuario" ] || [ -z "$clave" ]; then
    echo 'Falta el usuario o la contraseña.' >&2
    exit 1
fi

gestionar() {
    Portable_RemoteTasks_Manager_Login="$usuario" Portable_RemoteTasks_Manager_Password="$clave" \
        mono "$gestor" -sslcfg ssl-cfg.yaml "$@" </dev/null
}

iniciar() {
    local tarea=$1 respuesta id
    shift
    echo "Iniciando $tarea..." >&2
    respuesta=$(gestionar -w -id -s "$tarea" "$@") || {
        printf '%s\n' "$respuesta" >&2
        return 1
    }
    id=$(printf '%s\n' "$respuesta" | tr -d '\r' |
        grep -Ex '[[:xdigit:]]{8}(-[[:xdigit:]]{4}){3}-[[:xdigit:]]{12}') || {
        echo "RemoteTasks no devolvió el ID de $tarea." >&2
        printf '%s\n' "$respuesta" >&2
        return 1
    }
    echo "$tarea: $id" >&2
    printf '%s\n' "$id"
}

ensamblado=$(iniciar Assemble asmListing "$listado" definitionFile "$definicion" archName VM21)
gestionar -g "$ensamblado" -r out.ptptb -o "$binario"
if [ ! -s "$binario" ]; then
    echo "Sin binario. Consulta la tarea Assemble $ensamblado." >&2
    exit 1
fi

ejecucion=$(iniciar ExecuteBinaryWithInput stdinRegStName entrada stdoutRegStName salida inputFile "$entrada" definitionFile "$definicion" archName VM21 binaryFileToRun "$binario" codeRamBankName pram ipRegStorageName ip finishMnemonicName fin)
gestionar -g "$ejecucion" -r stdout.txt -o "$salida"
if [ ! -s "$salida" ]; then
    echo "Sin salida. Consulta la tarea ExecuteBinaryWithInput $ejecucion." >&2
    exit 1
fi
echo "Salida del programa:"
cat "$salida"
