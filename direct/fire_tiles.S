.section .rodata
.balign 16
.global stillfield_fire_tiles
.hidden stillfield_fire_tiles
.type stillfield_fire_tiles,%object
stillfield_fire_tiles:
.incbin "fire-tiles.bin"
.size stillfield_fire_tiles, .-stillfield_fire_tiles
.balign 16
.global stillfield_hearth
.hidden stillfield_hearth
.type stillfield_hearth,%object
stillfield_hearth:
.incbin "hearth.bin"
.size stillfield_hearth, .-stillfield_hearth
.section .note.GNU-stack,"",%progbits
