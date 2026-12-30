#!/bin/sh
# Build UV-Beacon32 for the Baofeng UV-32 (EN + DE compile-time variants).
set -e
cd "$(dirname "$0")"
mkdir -p ../bin obj
CF_BASE="--target=thumbv6m-none-eabi -mcpu=cortex-m0 -mthumb -mfloat-abi=soft -Oz -ffreestanding -nostdlib -fno-builtin -fno-jump-tables -fno-unwind-tables -fno-asynchronous-unwind-tables -fomit-frame-pointer -Wall -Wextra -Wno-unused-function -Wno-unused-variable -Wno-unused-parameter -Werror -ffunction-sections -fdata-sections -fno-inline -Iwavex -I."
if [ "${UV_FIXED_GEO:-0}" = 1 ]; then CF_BASE="$CF_BASE -DUB_FIXED_GEO=1"; fi
LIBGCC=${LIBGCC:-$(ls /usr/lib/gcc/arm-none-eabi/*/thumb/v6-m/nofp/libgcc.a | head -1)}
KEEPU="-u __aeabi_memcpy -u __aeabi_memcpy4 -u __aeabi_memcpy8 -u __aeabi_memset -u __aeabi_memset4 -u __aeabi_memclr -u __aeabi_memclr4 -u __aeabi_memclr8 -u memcpy -u memset -u memmove -u __aeabi_memmove"
python3 ../tools/packfonts.py
python3 ../tools/packicons.py
python3 ../tools/mkhelp.py ub32.c ub_help.h

build_one() {
  lang="$1"
  defs="$2"
  out="../bin/uv-beacon32-${lang}.bin"
  CF="$CF_BASE $defs"
  clang $CF -c ub32.c -o obj/ub32_${lang}.o
  clang $CF -c core/ub_core.c -o obj/ub_core_${lang}.o
  clang $CF -c wavex/start.S -o obj/start.o
  for o in obj/ub32_${lang}.o obj/ub_core_${lang}.o; do
    if llvm-size -A $o | awk '$1 ~ /^\.data/ && $2 > 0 { bad = 1 } END { exit bad }'; then :; else echo "$o has initialised data"; exit 1; fi
  done
  clang $CF -flto -c ub32.c -o obj/ub32_${lang}.lto.o
  clang $CF -flto -c core/ub_core.c -o obj/ub_core_${lang}.lto.o
  ld.lld -T link.ld --gc-sections --icf=safe $KEEPU -Map=obj/fw_${lang}.map -o obj/fw_${lang}.elf obj/start.o obj/ub32_${lang}.lto.o obj/ub_core_${lang}.lto.o "$LIBGCC"
  llvm-objcopy -O binary obj/fw_${lang}.elf "$out"
  if llvm-objdump -d --section=.ota obj/fw_${lang}.elf | grep -E '\sbl\s' >/dev/null; then echo "ota_run calls out of .ota ($lang)"; exit 1; fi
  n=$(wc -c < "$out")
  bss=$(llvm-size -A obj/fw_${lang}.elf | awk '$1==".bss"{print $2}')
  echo "uv-beacon32-${lang}.bin: $n / 122880 bytes ($(( n * 100 / 122880 ))%), $(( (n + 1023) / 1024 ))/120 blocks | .bss: $bss / 4096 bytes ($(( bss * 100 / 4096 ))%)"
  [ "$n" -le 122880 ] || { echo "too big for the radio ($lang)"; exit 1; }
  [ "$bss" -le 4096 ] || { echo "variables too big ($lang)"; exit 1; }
}

build_one en ""
build_one de "-DUB_LANG_DE=1"
cp ../bin/uv-beacon32-en.bin ../bin/uv-beacon32.bin
cp obj/fw_en.elf obj/fw.elf
cp obj/fw_en.map obj/fw.map
w=$(od -An -tx4 -N4 ../bin/uv-beacon32.bin | tr -d ' ')
echo "initial SP word: 0x$w"
