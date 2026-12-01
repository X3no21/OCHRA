# Characterization of the raw SRAM (RTC slow), 2026-09-04

25 valid readings, all from power-on reset, 32768 cells per reading (4 KB).
Firmware: main/main.c   Analysis: analyse.py   Raw logs: data/boots/

valid readings: 25    cells per reading: 32768

=== per-cell stability ===
  always 0        :  13019  (39.73%)
  always 1        :  13046  (39.81%)
  unanimous (all) :  26065  (79.54%)
  unstable        :   6703  (20.46%)
  global bias towards 1: 50.10%

=== noise between pairs of readings (whole array, unfiltered) ===
  pairs: 300   mean BER 5.86%   min 5.49%   max 6.12%   p95 6.05%

=== distribution of the per-cell error rate ===
      0%:  26065  (79.54%)
     <5%:   1520  ( 4.64%)
    <20%:   2103  ( 6.42%)
    <40%:   2050  ( 6.26%)
   >=40%:   1030  ( 3.14%)
  mean over cells: 4.02%
