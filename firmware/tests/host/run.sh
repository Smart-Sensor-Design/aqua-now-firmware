#!/bin/sh
# Testes de host do firmware da estação: compilam com `cc`, sem placa e sem
# ESP-IDF, o código real de components/aquanow_core.
#
# Cada test_*.c vira um executável ligado a todos os src/*.c do componente.
# Erro de compilação conta como falha. Sai com código 1 se algum teste falhar.
#
# Uso: firmware/tests/host/run.sh
set -u
HERE=$(cd "$(dirname "$0")" && pwd)
CORE="$HERE/../../components/aquanow_core"
OUT="${TMPDIR:-/tmp}/aquanow-hosttest"
CC="${CC:-cc}"
FLAGS="-std=c11 -Wall -Wextra -Werror -O2"
mkdir -p "$OUT"

# Sem fontes ainda (componente só de cabeçalho), o glob vazio não pode quebrar.
SRCS=$(ls "$CORE"/src/*.c 2>/dev/null || true)

fail=0
for t in "$HERE"/test_*.c; do
    name=$(basename "$t" .c)
    # shellcheck disable=SC2086
    if $CC $FLAGS -I"$CORE/include" -I"$HERE" "$t" $SRCS -lm -o "$OUT/$name" 2>"$OUT/$name.log" \
        && "$OUT/$name" >"$OUT/$name.out" 2>&1; then
        echo "PASS $name"
    else
        echo "FALHA $name"
        cat "$OUT/$name.log" "$OUT/$name.out" 2>/dev/null | head -20
        fail=1
    fi
done
exit $fail
