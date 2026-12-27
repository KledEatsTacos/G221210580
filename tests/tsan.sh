#!/bin/sh
# tsan.sh - Senaryoları ThreadSanitizer altında kısa süre çalıştırır.
# deadlock denetimi kapalıdır: deney3 kilitleri bilerek zıt sırada alır.
PROG=$1
DIR=$(dirname "$0")
TMP=$(mktemp -d)
trap 'rm -rf "$TMP"' EXIT
export TSAN_OPTIONS="detect_deadlocks=0 halt_on_error=0 exitcode=66"
for s in ornek deney1 deney2 deney3 deney3_sirali deney4 deney5 ek_tampon_kilitlenmesi; do
    (
        sed "s/^t:[0-9]*/t:5/" "$DIR/../configs/$s.cfg" > "$TMP/$s.cfg"
        # setarch -R: adres rastgeleleştirmesi bazı çekirdeklerde TSan ile uyumsuzdur.
        if setarch -R "$PROG" "$TMP/$s.cfg" -l "$TMP/$s.log" > "$TMP/$s.txt" 2>&1; then
            echo "$s: yaris durumu yok"
        else
            echo "$s: SORUN VAR"; grep -A12 -m1 "WARNING\|FATAL\|HATALI" "$TMP/$s.txt"
            echo x >> "$TMP/failed"
        fi
    ) &
done
wait
[ ! -s "$TMP/failed" ]
