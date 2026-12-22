/* Édition de liens d'un pilote : voir les adresses dans oic_plugin.h (test/test_build_plugin.py les compare). */
MEMORY {
  rodata (r)  : ORIGIN = 0x3DFC0000, LENGTH = 64K
  code   (rx) : ORIGIN = 0x43FC0000, LENGTH = 64K
  ram    (rw) : ORIGIN = 0x50001000, LENGTH = 2K
}
SECTIONS {
  .rodata : { KEEP(*(.oic_image)) *(.rodata .rodata.* .srodata .srodata.*) . = ALIGN(4); } > rodata
  .data : AT (LOADADDR(.rodata) + SIZEOF(.rodata)) { _data = .; *(.data .data.*) . = ALIGN(4); _data_end = .; } > ram
  .bss (NOLOAD) : { *(.bss .bss.* COMMON) . = ALIGN(4); _bss_end = .; } > ram
  _ram_src = LOADADDR(.data); _ram_addr = _data; _ram_init = _data_end - _data; _ram_total = _bss_end - _data;
  _code = ALIGN(LOADADDR(.data) + SIZEOF(.data), 16);
  .text (0x43FC0000 + (_code - 0x3DFC0000)) : AT (_code) { *(.literal .literal.*) *(.text .text.*) . = ALIGN(4); } > code
  _image_size = LOADADDR(.text) + SIZEOF(.text) - 0x3DFC0000;
  ASSERT(_image_size <= 0xFFC0, "pilote trop gros")
  /* Un constructeur C ou un pointeur calculé au démarrage ne s'exécuterait jamais. */
  .refused : { *(.init_array .init_array.* .ctors .ctors.* .init .fini) }
  ASSERT(SIZEOF(.refused) == 0, "un pilote n'a pas de code de démarrage")
  /DISCARD/ : { *(.xt.*) *(.xtensa.info) *(.comment) *(.eh_frame .eh_frame.*) }
}
