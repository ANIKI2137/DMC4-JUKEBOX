#!/bin/sh
# Builds dsound.dll (32-bit) with LLVM: clang, lld-link, llvm-dlltool. No CRT, no external libraries.
set -e
for n in kernel32 user32 gdi32 winmm; do llvm-dlltool -m i386 -k -d imports/$n.def -l $n.lib; done
clang -target i686-pc-windows-msvc -O2 -msse2 -mstackrealign -ffreestanding -fno-builtin -fno-stack-protector -fms-extensions -c jukebox.c -o jukebox.obj   # add -DNO_BG to leave the background picture out
lld-link /dll /nodefaultlib /entry:DllMain@12 jukebox.obj kernel32.lib user32.lib gdi32.lib winmm.lib /out:dsound.dll /subsystem:windows /filealign:512
