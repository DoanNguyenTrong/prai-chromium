#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")"
out=$(cd "$1" && pwd)
target=--target=armv7a-linux-androideabi21
for f in bionic fortify locale media;do
    clang "$target" -std=c11 -Os -fPIC -fno-builtin -fstack-protector-strong -U_FORTIFY_SOURCE \
        -Wall -Wextra -Werror -c "$f.c" -o "$out/$f.o"
done
lib=$(clang "$target" -print-libgcc-file-name)
cd "$out"
llvm-ar x "$lib" emutls.c.o
clang "$target" -shared -nostartfiles -Wl,-soname,libprjb.so,--hash-style=sysv,-z,relro,-z,now,-z,max-page-size=4096,-z,noseparate-code \
   -Wl,--no-undefined -o libprjb.so bionic.o fortify.o locale.o media.o emutls.c.o -landroid -llog -lm -lc
