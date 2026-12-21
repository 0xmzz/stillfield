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
.balign 16
.balign 16
.global stillfield_sky152
.hidden stillfield_sky152
stillfield_sky152:
.incbin "sky152.bin"
.size stillfield_sky152, .-stillfield_sky152
.balign 16
.global stillfield_stars161
.hidden stillfield_stars161
stillfield_stars161:
.incbin "stars161.bin"
.size stillfield_stars161, .-stillfield_stars161
.balign 16
.global stillfield_tide164
.hidden stillfield_tide164
stillfield_tide164:
.incbin "tide164.bin"
.size stillfield_tide164, .-stillfield_tide164
.balign 16
.global stillfield_cove152
.hidden stillfield_cove152
stillfield_cove152:
.incbin "cove152.bin"
.size stillfield_cove152, .-stillfield_cove152
.balign 16
.global stillfield_swell152
.hidden stillfield_swell152
stillfield_swell152:
.incbin "swell152.bin"
.size stillfield_swell152, .-stillfield_swell152
.balign 16
.global stillfield_bank
.hidden stillfield_bank
.global stillfield_bank_end
.hidden stillfield_bank_end
stillfield_bank:
.incbin "pit144.bin"
stillfield_bank_end:
.balign 16
.global stillfield_timber
.hidden stillfield_timber
.global stillfield_timber_end
.hidden stillfield_timber_end
stillfield_timber:
.incbin "wood149.bin"
stillfield_timber_end:
.balign 16
.global stillfield_granite
.hidden stillfield_granite
stillfield_granite:
.incbin "granite144.bin"
.size stillfield_granite, .-stillfield_granite
.balign 16
.global stillfield_soil
.hidden stillfield_soil
stillfield_soil:
.incbin "soil144.bin"
.size stillfield_soil, .-stillfield_soil
.balign 32
.global stillfield_ember_matrix
.hidden stillfield_ember_matrix
stillfield_ember_matrix:
.incbin "ember_transport.bin"
.size stillfield_ember_matrix, .-stillfield_ember_matrix
.balign 16
.global stillfield_light150
.hidden stillfield_light150
stillfield_light150:
.incbin "light150.bin"
.size stillfield_light150, .-stillfield_light150
.balign 16
.global stillfield_weather151
.hidden stillfield_weather151
stillfield_weather151:
.incbin "weather151.bin"
.size stillfield_weather151, .-stillfield_weather151
.balign 16
.global stillfield_camp_motion
.hidden stillfield_camp_motion
.global stillfield_camp_motion_end
.hidden stillfield_camp_motion_end
stillfield_camp_motion:
#ifndef SF_NO_MOTION
.incbin "optional-motion.bin"
#endif
stillfield_camp_motion_end:
.balign 16
.global stillfield_split147
.hidden stillfield_split147
stillfield_split147:
.incbin "split147.bin"
.incbin "coal149.bin"
.balign 16
.global stillfield_flame147
.hidden stillfield_flame147
.global stillfield_flame147_end
.hidden stillfield_flame147_end
stillfield_flame147:
.incbin "flame147.bin"
stillfield_flame147_end:
.balign 16
.global stillfield_plume148
.hidden stillfield_plume148
.global stillfield_plume148_end
.hidden stillfield_plume148_end
stillfield_plume148:
#ifndef SF_NO_PLUME
.incbin "optional-plume.bin"
#endif
stillfield_plume148_end:
.balign 16
.global stillfield_spindrift154
.hidden stillfield_spindrift154
stillfield_spindrift154:
.incbin "spindrift154.bin"
.size stillfield_spindrift154, .-stillfield_spindrift154
.balign 16
.global stillfield_offshore155
.hidden stillfield_offshore155
stillfield_offshore155:
.incbin "offshore155.bin"
.size stillfield_offshore155, .-stillfield_offshore155
.section .rodata
.balign 16
.global sf156geo
.hidden sf156geo
sf156geo:
.incbin "coast156.bin"
.balign 16
.global sf156map
.hidden sf156map
sf156map:
.incbin "rock156.bin"
.balign 16
.global sf156contact
.hidden sf156contact
sf156contact:
.incbin "reef156.bin"
.section .note.GNU-stack,"",%progbits
