# log_dogrula.awk - Günlüğü baştan oynatarak senkronizasyonu bağımsız denetler.
#
#  1. Karşılıklı dışlama: kilit yalnızca boştayken alınır, yalnızca sahibi bırakır.
#  2. Kritik bölge: öğe ekleme/çıkarma yalnızca kilit sahibi tarafından yapılır.
#  3. FIFO: çıkarılan öğe her zaman tampondaki en eski öğedir (kayıp/çift öğe yok).
#  4. Doluluk günlüktekiyle aynıdır ve kapasiteyi aşmaz.
function fail(msg) { printf "satir %d: %s: %s\n", NR, msg, $0; if (++errors > 10) exit }
/^\[ *[0-9.]+\]/ {
    sub(/^\[[^]]*\] */, "")
    if ($1 == "KILIT-AL") {
        r = substr($3, 3)
        if (owner[r] != "") fail("kilit " owner[r] " tarafindan tutuluyor")
        owner[r] = $2; locks++
    } else if ($1 == "KILIT-BRK") {
        r = substr($3, 3)
        if (owner[r] != $2) fail("kilidi sahibi olmayan birakti")
        owner[r] = ""
    } else if ($1 == "URETIM" || $1 == "TUKETIM") {
        b = $3
        if (owner[b] != $2) fail("kilit tutulmadan tampona erisildi")
        if ($1 == "URETIM") { queue[b, tail[b]++] = $5; puts++ }
        else {
            if (queue[b, head[b] + 0] != $5) fail("FIFO sirasi bozuk")
            delete queue[b, head[b]++]; gets++
        }
        split(substr($6, 2), n, /[\/)]/)
        if (n[1] != tail[b] - head[b]) fail("doluluk uyusmuyor")
        if (n[1] + 0 > n[2] + 0 || n[1] < 0) fail("kapasite asildi")
    }
}
END {
    if (puts == 0 || locks == 0) { print "gunlukte olay yok"; errors++ }
    printf "%d kilit alma, %d ekleme, %d cikarma denetlendi: %s\n", locks, puts, gets,
           errors ? "HATALI" : "DOGRU"
    exit errors > 0
}
