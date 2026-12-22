/* Default files seeded onto the virtual SD by sd_mount(). */
	.section .rodata

	.balign 16
	.global nyx_res_pak_start
	.global nyx_res_pak_end
nyx_res_pak_start:
	.incbin "nyx/resources/res.pak"
nyx_res_pak_end:

	.balign 16
	.global nyx_icon_switch_start
	.global nyx_icon_switch_end
nyx_icon_switch_start:
	.incbin "nyx/resources/icon_switch.bmp"
nyx_icon_switch_end:

	.balign 16
	.global nyx_icon_payload_start
	.global nyx_icon_payload_end
nyx_icon_payload_start:
	.incbin "nyx/resources/icon_payload.bmp"
nyx_icon_payload_end:

	.global nyx_ipl_ini_start
	.global nyx_ipl_ini_end
nyx_ipl_ini_start:
	.incbin "bdk/board/tegra239/hekate_ipl.ini"
nyx_ipl_ini_end:
