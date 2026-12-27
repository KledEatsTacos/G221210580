#!/bin/sh
# test.sh - Kısa doğruluk testleri. Kullanım: sh tests/test.sh ./uretici_tuketici
PROG=$1
DIR=$(dirname "$0")
TMP=$(mktemp -d)
trap 'rm -rf "$TMP"' EXIT
SURE=5   # her senaryonun süresi (sn)

fail() { echo "BASARISIZ: $1"; echo x >> "$TMP/failed"; }

# Bir senaryoyu kısaltılmış süreyle çalıştırıp günlüğünü bağımsız denetler.
# $1: senaryo adı, $2: beklenen kilitlenme (var/yok/farketmez)
scenario() {
    sed "s/^t:[0-9]*/t:$SURE/" "$DIR/../configs/$1.cfg" > "$TMP/$1.cfg"
    "$PROG" "$TMP/$1.cfg" -l "$TMP/$1.log" > "$TMP/$1.txt" 2>&1 || fail "$1: cikis kodu"
    check=$(awk -f "$DIR/log_dogrula.awk" "$TMP/$1.log") || fail "$1: gunluk denetimi: $check"
    count=$(sed -n 's/^Kilitlenme sayısı *: \([0-9]*\).*/\1/p' "$TMP/$1.txt")
    case $2 in
    var) [ "${count:-0}" -gt 0 ] || fail "$1: kilitlenme bekleniyordu" ;;
    yok) [ "${count:-1}" -eq 0 ] || fail "$1: $count yanlis kilitlenme alarmi" ;;
    esac
    echo "$1: kilitlenme=$count | $check"
}

# Hatalı yapılandırma reddedilmeli. $1: açıklama, $2: içerik, $3: beklenen ileti
reject() {
    printf "$2" > "$TMP/bad.cfg"
    if out=$("$PROG" "$TMP/bad.cfg" -l /dev/null 2>&1); then
        fail "ayristirici kabul etti: $1"
    elif ! echo "$out" | grep -q "$3"; then
        fail "ayristirici '$1' icin beklenmeyen ileti: $out"
    else
        echo "ayristirici reddetti: $1"
    fi
}

echo "== Senaryolar ($SURE sn, eszamanli) =="
scenario ornek yok &
scenario deney1 yok &
scenario deney2 yok &
scenario deney3 var &
scenario deney3_sirali yok &
scenario deney4 yok &
scenario deney5 yok &
scenario ek_tampon_kilitlenmesi var &
wait

echo "== Yapilandirma ayristiricisi =="
OK="A[5]\nt:1\nP1>A\nP2>A\nA>C1\nP1:5\nP2:5\n"
reject "suresi olmayan tuketici" "$OK" "sure tanimlanmamis"
reject "tanimsiz tampon" "${OK}C1:5\nZ>C2\nC2:5\n" "tamponu tanimlanmamis"
reject "uc is parcacigindan az" "A[5]\nt:1\nP1>A\nA>C1\nP1:5\nC1:5\n" "en az 3"
reject "sifir boyutlu tampon" "A[0]\n" "tamsayi bekleniyordu"
reject "sayi olmayan sure" "${OK}C1:abc\n" "tamsayi bekleniyordu"
reject "yinelenen baglanti" "${OK}C1:5\nP1>A\n" "zaten"
reject "calisma suresi yok" "A[5]\nP1>A\nP2>A\nA>C1\nP1:5\nP2:5\nC1:5\n" "calisma suresi"
reject "ayni tampona aktarim" "${OK}C1:5\nA>C2>A\nC2:5\n" "ayni tampona"
reject "anlamsiz satir" "merhaba\n" "anlasilamayan"

# CRLF satır sonları, boşluklar ve sıra dışı satırlar kabul edilmeli.
printf 'P1 > A // aciklama\r\nP2>A\r\nA>C1\r\n P1:5\r\nP2:5\r\nC1:5\r\nt:1\r\nA[5]\r\n' > "$TMP/crlf.cfg"
"$PROG" "$TMP/crlf.cfg" -l /dev/null > /dev/null 2>&1 && echo "ayristirici kabul etti: CRLF ve bosluklar" \
    || fail "CRLF/bosluk iceren dosya"

if [ -s "$TMP/failed" ]; then echo "SONUC: BASARISIZ"; exit 1; fi
echo "SONUC: BUTUN TESTLER BASARILI"
