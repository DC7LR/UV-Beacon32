#!/bin/sh
# Build UV-Beacon32 for the Baofeng UV-32 (same toolchain as WaveX: clang + lld + llvm-objcopy;
# libgcc from gcc-arm-none-eabi supplies software divide / float for the Cortex-M0).
#   Debian/Ubuntu: sudo apt install clang lld llvm gcc-arm-none-eabi
set -e
cd "$(dirname "$0")"
mkdir -p ../bin obj
CF="--target=thumbv6m-none-eabi -mcpu=cortex-m0 -mthumb -mfloat-abi=soft -Oz -ffreestanding -nostdlib -fno-builtin -fno-jump-tables -fno-unwind-tables -fno-asynchronous-unwind-tables -fomit-frame-pointer -Wall -Wextra -Wno-unused-function -Wno-unused-variable -Wno-unused-parameter -Werror -ffunction-sections -fdata-sections -fno-inline -Iwavex -I."
LIBGCC=$(ls /usr/lib/gcc/arm-none-eabi/*/thumb/v6-m/nofp/libgcc.a | head -1)
python3 ../tools/mkhelp.py ub32.c ub_help.h
clang $CF -c ub32.c -o obj/ub32.o
clang $CF -c core/ub_core.c -o obj/ub_core.o
clang $CF -c wavex/start.S -o obj/start.o
for o in obj/ub32.o obj/ub_core.o; do   # the linker script drops .data (no copy-down at start): there must be none
  if llvm-size -A $o | awk '$1 ~ /^\.data/ && $2 > 0 { bad = 1 } END { exit bad }'; then :; else echo "$o has initialised data"; exit 1; fi
done
# v0.44: link-time optimisation over both C files (the plain objects above are only for the .data check);
# -u keeps the memcpy/memset family that ub32_a.h defines, the code generator calls them after LTO
clang $CF -flto -c ub32.c -o obj/ub32.lto.o
clang $CF -flto -c core/ub_core.c -o obj/ub_core.lto.o
KEEPU="-u __aeabi_memcpy -u __aeabi_memcpy4 -u __aeabi_memcpy8 -u __aeabi_memset -u __aeabi_memset4 -u __aeabi_memclr -u __aeabi_memclr4 -u __aeabi_memclr8 -u memcpy -u memset -u memmove -u __aeabi_memmove"
ld.lld -T link.ld --gc-sections --icf=safe $KEEPU -Map=obj/fw.map -o obj/fw.elf obj/start.o obj/ub32.lto.o obj/ub_core.lto.o "$LIBGCC"
llvm-objcopy -O binary obj/fw.elf ../bin/uv-beacon32.bin
# the BLE updater runs from RAM while flash is rewritten: it must not call out of its own section
if llvm-objdump -d --section=.ota obj/fw.elf | grep -E '\sbl\s' >/dev/null; then echo "ota_run calls out of .ota"; exit 1; fi
n=$(wc -c < ../bin/uv-beacon32.bin)
bss=$(llvm-nm -S --size-sort obj/fw.elf >/dev/null; llvm-size -A obj/fw.elf | awk '$1==".bss"{print $2}')
echo "uv-beacon32.bin: $n bytes, $(( (n + 1023) / 1024 )) of 120 blocks (flash limit 122880 bytes at 0x08001000)"
echo "RAM variables (.bss): $bss of 4096 bytes (0x20000000-0x20000FFF); stack below 0x20002000; buffers 0x20002000-0x200037FF"
[ "$n" -le 122880 ] || { echo "too big for the radio"; exit 1; }
[ "$bss" -le 4096 ] || { echo "variables too big"; exit 1; }
w=$(od -An -tx4 -N4 ../bin/uv-beacon32.bin | tr -d ' ')
echo "initial SP word: 0x$w"
