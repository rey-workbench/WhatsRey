#!/bin/sh
set -eu

find src tests -type f ! -name tokens_table.h -exec \
    awk 'FNR == 101 {print FILENAME ": melebihi 100 baris"; bad=1}
         END {exit bad}' {} +
awk 'FNR == 101 {print FILENAME ": melebihi 100 baris"; exit 1}' Makefile
