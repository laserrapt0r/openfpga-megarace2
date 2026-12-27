# SPDX-License-Identifier: GPL-3.0-or-later
# Am PC ohne Fenster: make -> build/mr2 (siehe docs/ENTWICKLUNG.md). Der Pocket-Bau laeuft ueber tools/pocket.sh
build/mr2: $(wildcard src/*.c src/*.h) host/main.c
	host/bau.sh
