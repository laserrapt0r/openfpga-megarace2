#!/bin/bash
# SPDX-License-Identifier: GPL-3.0-or-later
# Pocket-Programm bauen: ELF=name.elf tools/pocket.sh [Zusatzschalter], z. B. -DSKRIPT=1 -DMESSEN -DKI; -DCPU laesst die Grafikeinheit weg
# tools/pocket.sh --sim ORDNER AUSGABE [qsim-Optionen]: Lauf im Simulator (QSIM=<Programm>, MHZ=48 entspricht im Rennen etwa dem Geraet)
set -euo pipefail
cd "$(dirname "$0")/.."; . tools/umgebung.sh; SDK="$OPENFPGA_SDK"
D=("${DOCKER[@]}" run --rm --network none --cpus=3 --memory=2g --memory-swap=2g -u "$(id -u):$(id -g)" -e HOME=/tmp)
if [ "${1:-}" = --sim ]; then
  Q="$(realpath "${QSIM:?}")"; SP="$(realpath "$2")"; mkdir -p "$3/ppm"; rm -f "$3/console.log" "$3"/ppm/k*.ppm; AUS="$(realpath "$3")"; shift 3
  exec "${D[@]}" -v "$PWD":/b:ro -v "$Q":/qsim:ro -v "$SP":/spiel:ro -v "$AUS":/aus -e QSIM_CLOCK_MHZ="${MHZ:-60}" -e QSIM_LAX_SVC=1 -e QSIM_KFLIP_PPM="/aus/ppm:${PPM_MS:-1000}" -e QSIM_DATA_DIR=/spiel -w /aus -e ELF="${ELF:-megarace2.elf}" "$IMAGE" \
    sh -c '/qsim /b/build/$ELF --out /aus --data-dir /spiel --app /b/tools/megarace2.app "$@" > /aus/out.txt 2> /aus/err.txt; echo "qsim rc=$?"; tail -n 3 /aus/err.txt' qsim "$@"
fi
mkdir -p build; set -- "$@"
"${D[@]}" -v "$PWD":/b -v "$SDK":/sdk:ro -w /b -e ELF="${ELF:-megarace2.elf}" -e X="$*" "$IMAGE" sh -c '
  S=/sdk/src/sdk; M=$S/musl; A="-march=rv32imafc -mabi=ilp32f"
  riscv64-unknown-elf-gcc $A -O2 -g -Wall -Wno-misleading-indentation -Wno-unused-result -fno-strict-aliasing -ffunction-sections -fdata-sections -fno-tree-loop-distribute-patterns \
    -nostdinc -I$S/include -isystem $M/include $X -nostdlib -static -T $S/app.ld -L$M/lib -Wl,--gc-sections -Wl,--no-warn-rwx-segments \
    -o build/$ELF $M/lib/crt1.o $M/lib/crti.o $(ls src/*.c) pocket/main.c pocket/bild.c pocket/lesen.c pocket/sichern.c $S/of_init.c -Wl,--start-group -lc -lm -lgcc -Wl,--end-group $M/lib/crtn.o && riscv64-unknown-elf-size build/$ELF'
