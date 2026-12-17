/* nRF52840: 1 MB flash @0x0, 256 KB RAM @0x20000000.
 * RAM layout (low -> high): .data .bss .noinit | heap -> ... <- stack.
 * Stack region is fixed at STACK_SIZE so peak usage can be read by
 * scanning the painted region from its low end. */
MEMORY
{
  FLASH (rx)  : ORIGIN = 0x00000000, LENGTH = 1024K
  RAM   (rwx) : ORIGIN = 0x20000000, LENGTH = 256K
}

STACK_SIZE = 64K;
HEAP_SIZE  = 128K;

ENTRY(Reset_Handler)

SECTIONS
{
  .isr_vector : { KEEP(*(.isr_vector)) } > FLASH
  .text : { *(.text*) *(.rodata*) . = ALIGN(4); } > FLASH
  .ARM.exidx : { *(.ARM.exidx*) } > FLASH
  _sidata = LOADADDR(.data);

  .data : { _sdata = .; *(.data*) . = ALIGN(4); _edata = .; } > RAM AT > FLASH
  .bss (NOLOAD) : { _sbss = .; *(.bss*) *(COMMON) . = ALIGN(4); _ebss = .; } > RAM
  .noinit (NOLOAD) : { *(.noinit*) . = ALIGN(8); } > RAM

  .heap (NOLOAD) : { _sheap = .; . += HEAP_SIZE; _eheap = .; } > RAM

  .stack ORIGIN(RAM) + LENGTH(RAM) - STACK_SIZE (NOLOAD) :
  { _sstack = .; . += STACK_SIZE; _estack = .; } > RAM

  ASSERT(_eheap <= _sstack, "heap overlaps stack")
}
