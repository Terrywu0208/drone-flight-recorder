#!/bin/sh
# Regenerate tests/data/bme280_vectors.csv using Bosch's official driver
# as the compensation oracle (see tests/data/README.md for provenance).
# Requires: curl, gcc. Downloads the driver into a temp dir; nothing is
# vendored into this repo.
set -e
cd "$(dirname "$0")"
TMP=$(mktemp -d)
for f in bme280.c bme280.h bme280_defs.h; do
    curl -sO --output-dir "$TMP" "https://raw.githubusercontent.com/boschsensortec/BME280_driver/master/$f"
done
gcc -std=c11 -DBME280_64BIT_ENABLE -I"$TMP" -I. -o "$TMP/oracle" oracle.c "$TMP/bme280.c"
"$TMP/oracle" | awk -F, 'NR==1{print "adc_p,adc_t,adc_h,temp_c_x100,press_pa,hum_rh_x1024"; next} {printf "%s,%s,%s,%s,%d,%s\n", $1,$2,$3,$4, ($5+50)/100, $6}' \
    > ../../tests/data/bme280_vectors.csv
rm -rf "$TMP"
echo "regenerated tests/data/bme280_vectors.csv"
