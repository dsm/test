#!/bin/sh
# 4 RM zaman senkronu simulasyonunu derler (Linux, gcc, binutils).
set -e
cd "$(dirname "$0")"
S=..
OUT=build
mkdir -p $OUT
gcc -std=c99 -O2 -fno-stack-protector -fno-pic -I$S -c $S/scheduler.c -o $OUT/scheduler.o
gcc -std=c99 -O2 -fno-stack-protector -fno-pic -I$S -c $S/tsync.c     -o $OUT/tsync.o
gcc -std=c99 -O2 -fno-stack-protector -fno-pic -I$S -c $S/tasks_init.c -o $OUT/tasks_init.o
ld -r -o $OUT/node.o $OUT/scheduler.o $OUT/tsync.o $OUT/tasks_init.o
for i in 0 1 2 3; do objcopy --prefix-symbols=n${i}_ $OUT/node.o $OUT/node$i.o; done
gcc -O2 -fno-pic -no-pie sim_tsync.c $OUT/node0.o $OUT/node1.o $OUT/node2.o $OUT/node3.o -lm -o $OUT/sim_tsync
echo "derlendi: $OUT/sim_tsync"
