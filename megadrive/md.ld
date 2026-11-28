OUTPUT_ARCH(m68k)
MEMORY { rom (rx) : ORIGIN = 0, LENGTH = 4M
         ram (rw) : ORIGIN = 0x00FF0000, LENGTH = 0xFC00 }
SECTIONS {
  .text : { KEEP(*(.vectors)) KEEP(*(.header)) *(.text*) *(.rodata*) . = ALIGN(2); } > rom
  .data : { _sdata = .; *(.data*) . = ALIGN(2); _edata = .; } > ram AT > rom
  _sidata = LOADADDR(.data);
  .bss (NOLOAD) : { *(.bss*) *(COMMON) } > ram
  /DISCARD/ : { *(.note*) *(.comment) *(.eh_frame) }
}
