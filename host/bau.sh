#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
cd "$(dirname "$0")/.." && mkdir -p build && ${CC:-gcc} -std=gnu11 -O2 -g -Wall -Wextra -Wno-misleading-indentation $* -o build/mr2 host/main.c src/dos.c src/hw.c src/ton.c src/spiel.c src/vorab.c src/platte.c src/interp.c src/dec.c src/tastatur.c -lm
