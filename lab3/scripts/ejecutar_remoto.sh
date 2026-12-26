#!/bin/bash
# Uso: bash lab3/scripts/ejecutar_remoto.sh lab3/ejemplos/programa.txt
set -euo pipefail

if [ "$#" -ne 1 ] || [ ! -f "$1" ]; then
    echo "Uso: $0 archivo_fuente.txt" >&2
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
traza="$carpeta/trace.txt"
definicion="$lab/remotetasks/VM21.target.pdsl"
"$lab/build/generar" "$fuente" "$listado"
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

ejecucion=$(iniciar ExecuteBinary definitionFile "$definicion" archName VM21 binaryFileToRun "$binario" codeRamBankName pram ipRegStorageName ip finishMnemonicName fin)
gestionar -g "$ejecucion" -r trace.txt -o "$traza"
if ! grep -Eq '> fin([[:space:]]|$)' "$traza"; then
    echo "La traza no confirma fin. Revisa ExecuteBinary $ejecucion." >&2
    exit 1
fi
grep -E '(tipo_salida|salida|error_tipo)[[:space:]]*:=|> fin([[:space:]]|$)' "$traza"
