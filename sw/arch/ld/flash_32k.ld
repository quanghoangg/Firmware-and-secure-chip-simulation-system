OUTPUT_ARCH(riscv)
ENTRY(_start)

/* 32 KB (Bank 0) image: leaves Bank 1 (0x20008000..0x2000FFFF) free for
 * runtime Flash controller erase/program operations. */
MEMORY
{
  IMAGE (rx) : ORIGIN = 0x20000000, LENGTH = 0x8000
  SRAM  (rw) : ORIGIN = 0x10000000, LENGTH = 0x4000
}

SECTIONS
{
  .vectors ORIGIN(IMAGE) : {
    KEEP(*(.vectors))
  } > IMAGE

  /* Place the vector table before the startup code at ORIGIN(IMAGE) + 0x80. */
  .text ORIGIN(IMAGE) + 0x80 : {
    KEEP(*(.text.startup))
    *(.text .text.*)
    *(.rodata .rodata.* .srodata .srodata.*)
  } > IMAGE

  .data : ALIGN(4) {
    __data_start = .;
    PROVIDE(__global_pointer$ = . + 0x800);
    *(.data .data.* .sdata .sdata.*)
    . = ALIGN(4);
    __data_end = .;
  } > SRAM AT> IMAGE
  __data_load = LOADADDR(.data);

  .bss (NOLOAD) : ALIGN(4) {
    __bss_start = .;
    *(.bss .bss.* .sbss .sbss.* COMMON)
    . = ALIGN(4);
    __bss_end = .;
  } > SRAM

  __stack_top = ORIGIN(SRAM) + LENGTH(SRAM);
  ASSERT(__stack_top - __bss_end >= 1024, "Insufficient SRAM for stack")
}
