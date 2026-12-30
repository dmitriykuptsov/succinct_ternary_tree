# Validate and aggregate the simulator's raw CSV files. One experiment per file.
BEGIN {
    FS = ","
    split("binary ternary succinct dense", variants, " ")
    print "experiment,variant,rounds,bytes,mean_us,median_us,p95_us,tst_bytes_over_bytes,mean_over_tst"
}
function reject(message) {
    print FILENAME ":" FNR ": " message > "/dev/stderr"
    failed = 1
    exit 1
}
function report(    i, v, n, median, baseline, ratio) {
    if (rows % 4 || !rows) reject("incomplete round")
    n = rows / 4
    baseline = sum["ternary"]
    for (i = 1; i <= 4; i++) {
        v = variants[i]
        median = (times[v, int((n+1)/2)] + times[v, int(n/2)+1]) / 2
        ratio = baseline ? sprintf("%.4f", sum[v]/baseline) : "NA"
        printf "%s,%s,%d,%d,%.6f,%.6f,%.6f,%.4f,%s\n", name, v, n, bytes[v], \
            sum[v]/n, median, times[v, n-int(n/20)], bytes["ternary"]/bytes[v], \
            ratio
        sum[v] = 0
    }
    rows = 0
}
FNR == 1 {
    if (NR > 1) report()
    if (NF != 21 || $10 != "variant" || $11 != "elapsed_ns") reject("unexpected header")
    name = FILENAME
    sub(/^.*\//, "", name)
    sub(/\.csv$/, "", name)
    next
}
{
    v = $10
    meta = $1 FS $2 FS $3 FS $4 FS $5 FS $6 FS $7
    if (!rows) first = meta
    if (NF != 21 || meta != first || $3 <= 0 || $4 > $3 || $11 < 0)
        reject("inconsistent run metadata or time")
    if ($8 != int(rows/4)+1 || $9 != rows%4+1 || v != variants[($8+$9-2)%4+1])
        reject("unexpected round, position or variant")
    size = 0
    for (i = 13; i <= 21; ++i) size += $i
    if (size != $12 || ($8 > 1 && size != bytes[v])) reject("byte count mismatch")
    bytes[v] = size
    us = $11 / ($3 * 1000)
    sum[v] += us
    j = $8
    while (j > 1 && times[v, j-1] > us) {
        times[v, j] = times[v, j-1]
        j--
    }
    times[v, j] = us
    rows++
}
END { if (!failed) report() }
