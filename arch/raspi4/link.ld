ENTRY(_start)
PHDRS { text PT_LOAD FLAGS(5); ro PT_LOAD FLAGS(4); }
SECTIONS {
  . = 0x80000;
  .text : { KEEP(*(.text.boot)) *(.text .text.*) } :text
  .rodata : { *(.rodata .rodata.*) } :ro
  /DISCARD/ : { *(.comment .note* .eh_frame*) }
  ASSERT(. < 0x200000, "Pi bootstrap overlaps low identity text window")
  ASSERT(SIZEOF(.text) > 0, "missing Pi boot code")
}
