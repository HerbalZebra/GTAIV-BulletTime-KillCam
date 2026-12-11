#!/bin/sh
# Builds GTAIV.BulletTime.asi (32-bit Windows DLL) with clang and lld.
# Ubuntu/Debian: sudo apt install clang lld llvm
set -e
cd "$(dirname "$0")"
llvm-dlltool -m i386 -d kernel32.def -l kernel32.lib -k
llvm-dlltool -m i386 -d user32.def -l user32.lib -k
clang++ -target i686-pc-windows-msvc -O2 -std=c++17 -ffreestanding -fno-builtin -fno-exceptions -fno-rtti \
    -fno-stack-protector -msse2 -c BulletTime.cpp -o BulletTime.obj -Wall -Wno-unused-function
lld-link /dll /nodefaultlib /entry:DllMain /machine:x86 /subsystem:windows /out:GTAIV.BulletTime.asi \
    BulletTime.obj kernel32.lib user32.lib /safeseh:no
echo "Built src/GTAIV.BulletTime.asi"
