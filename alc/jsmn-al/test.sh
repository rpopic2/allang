#!/usr/bin/env bash

cd "$(dirname "$0")"

echo "==> Building alc..."
if ! ../make.sh; then
    echo "FATAL: build failed"
    exit 1
fi
echo ""

PASS=0
FAIL=0
FAIL_NAMES=()

for AL_FILE in tests/*.al; do
    NAME="${AL_FILE%.*}"
    printf "  %-30s" "$AL_FILE"

    ALC_OUT=$(../alc "$AL_FILE" 2>&1)
    if [ $? -ne 0 ]; then
        printf "FAIL (alc)\n"
        ((FAIL++))
        FAIL_NAMES+=("$AL_FILE (alc: $(echo "$ALC_OUT" | grep "error"))")
        continue
    fi

    if [ ! -f "$NAME" ]; then
        printf "FAIL (no executable)\n"
        ((FAIL++))
        FAIL_NAMES+=("$AL_FILE (no executable emitted)")
        continue
    fi

    "./$NAME" >/dev/null 2>&1
    RUN_EXIT=$?
    if [ $RUN_EXIT -ne 0 ]; then
        CASE=$((RUN_EXIT / 10))
        CHECK=$((RUN_EXIT % 10))
        if [ $CHECK -eq 0 ]; then
            WHAT="return value"
        else
            WHAT="token $((CHECK - 1))"
        fi
        printf "FAIL (case_%d: %s)\n" $CASE "$WHAT"
        ((FAIL++))
        FAIL_NAMES+=("$AL_FILE (case_$CASE: $WHAT, exit $RUN_EXIT)")
    else
        printf "PASS\n"
        ((PASS++))
    fi
done

echo ""
echo "Results: $PASS passed, $FAIL failed"

if [ ${#FAIL_NAMES[@]} -gt 0 ]; then
    echo "Failed:"
    for F in "${FAIL_NAMES[@]}"; do
        echo "  - $F"
    done
    exit 1
fi
