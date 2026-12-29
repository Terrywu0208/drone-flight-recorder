# Test data

## bme280_vectors.csv — BME280 compensation reference vectors (for M1)

Columns: raw ADC inputs (`adc_p` 20-bit, `adc_t` 20-bit, `adc_h` 16-bit)
and expected compensated outputs: temperature in 0.01 °C, pressure in Pa
(whole), humidity in %RH × 1024.

Calibration (trim) values used for every row — the datasheet example set:
dig_T1=27504, dig_T2=26435, dig_T3=-1000; dig_P1=36477, dig_P2=-10685,
dig_P3=3024, dig_P4=2855, dig_P5=140, dig_P6=-7, dig_P7=15500,
dig_P8=-14600, dig_P9=6000; dig_H1=75, dig_H2=361, dig_H3=0, dig_H4=308,
dig_H5=0, dig_H6=30.

Provenance (honesty): the expected outputs were produced on 2026-12-30 by
Bosch's **official** BME280 driver (github.com/boschsensortec/BME280_driver,
master) compiled in its 64-bit integer mode and run end-to-end over a fake
register bus (`tools/bme280_vectors/oracle.c`, regenerate with
`tools/bme280_vectors/generate.sh`). They are not hand-computed. Two rows
sit on the driver's clamps (pressure 110000 Pa max, humidity 100 %RH max)
on purpose — clamping behaviour is part of the datasheet contract.

Tolerances for M1 host tests: temperature and humidity must match exactly
(the integer formulas are deterministic); pressure ±10 Pa (the datasheet
32-bit formula rounds differently from the driver's 64-bit path).
