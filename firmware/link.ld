MEMORY
{
  FLASH (rx) : ORIGIN = 0x08001000, LENGTH = 0x1E000
  RAM  (rw)  : ORIGIN = 0x20000000, LENGTH = 0x1000
}
/* The variables stay in the first 4 KB. The stack has its own room above the loader's jump table
   (0x20001000...): it starts at 0x20002000 and grows down. Up to 6.7 it started at 0x20001000, right on
   top of the variables, with 412 bytes left - and it needs up to 560. */
_estack = 0x20002000;
ASSERT(_ebss <= 0x20001000, "variables reach the loader's jump table")
ENTRY(Reset_Handler)
SECTIONS
{
  .text : { KEEP(*(.vectors)) *(.text*) *(.rodata*) . = ALIGN(4); } > FLASH
  .ota : { . = ALIGN(4); __ota_start = .; KEEP(*(.ota)) . = ALIGN(4); __ota_end = .; } > FLASH
  /* offline map packs (UBM3) are spliced here by the web flasher: next 2 KB page after the image */
  __map_start = ALIGN(__ota_end, 0x800);
  .bss (NOLOAD) : { _sbss = .; *(.bss*) *(COMMON) . = ALIGN(4); _ebss = .; } > RAM
  /DISCARD/ : { *(.ARM.exidx*) *(.ARM.extab*) *(.comment) *(.ARM.attributes) *(.note*) *(.data*) }
}
