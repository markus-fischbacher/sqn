#!/bin/sh
# Renders the listening material for the damping of the band-limited waves into build/hoermappe-wellen/.
set -e
root=$(cd "$(dirname "$0")/../.." && pwd)
cmake -S "$root/core" -B "$root/build/coreonly" -G Ninja >/dev/null
cmake --build "$root/build/coreonly" -j 5 --target sqn_wave_hoermappe
exec "$root/build/coreonly/sqn_wave_hoermappe" "$root/build/hoermappe-wellen"
