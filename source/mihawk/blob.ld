SECTIONS { . = 0; .text : { *(.text.entry) *(.text.pad) *(.text .text.*) } .rodata : { *(.rodata .rodata.*) } /DISCARD/ : { *(.comment) *(.note*) *(.eh_frame*) } }
