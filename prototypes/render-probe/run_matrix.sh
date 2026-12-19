#!/bin/sh
# Runs the full measurement matrix (one process per configuration) and appends to a CSV.
# usage: run_matrix.sh <path-to-binary> [seconds] [csv]
# The window must be visible and not covered; do not touch the Mac while it runs.
BIN=${1:?path to the SQN Render Probe binary}
SEC=${2:-20}
CSV=${3:-results.csv}
for path in sw cg gl; do
  for size in 960x600 1440x900; do
    for scale in 1 1.5 2; do
      "$BIN" --path $path --size $size --scale $scale --seconds "$SEC" --csv "$CSV" | grep -E "^render probe|fps|paint\(\)|gate"
    done
  done
done
# Headroom: uncapped (every display refresh) at 200 %.
for path in sw cg gl; do
  for size in 960x600 1440x900; do
    "$BIN" --path $path --size $size --scale 2 --hz 0 --seconds "$SEC" --csv "$CSV" | grep -E "^render probe|fps|paint\(\)"
  done
done
