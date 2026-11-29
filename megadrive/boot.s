| Future Racer - Mega Drive startup: vector table, cartridge header, C runtime.
  .section .vectors,"a"
  .long 0x00FFFE00, _start
  .rept 22
  .long _fault
  .endr
  .long _ignore, _ignore, _ignore, _ignore      | spurious, levels 1-3
  .long _ignore, _ignore, _vblank, _ignore      | levels 4-7
  .rept 32
  .long _ignore
  .endr
  .section .header,"a"
  .ascii "SEGA MEGA DRIVE "
  .ascii "(C)AB   2026.NOV"
  .ascii "FUTURE RACER                                    "
  .ascii "FUTURE RACER                                    "
  .ascii "GM 00000000-00"
  .word 0                                       | checksum, patched by build.sh
  .ascii "J               "
  .long 0, 0x0001FFFF                           | ROM range, patched by build.sh
  .long 0x00FF0000, 0x00FFFFFF
  .ascii "            "
  .ascii "            "
  .ascii "                                        "
  .ascii "JUE             "
  .text
  .globl _start
| _start: unlocks video, clears RAM, copies initialised data and calls main
_start:
  move.w #0x2700, %sr
  move.b 0xA10001, %d0
  andi.b #0x0F, %d0
  beq.s 1f
  move.l #0x53454741, 0xA14000                  | "SEGA" for the TMSS lock
1:
  lea 0x00FF0000, %a0
  move.w #0x3F7F, %d0
2:
  clr.l (%a0)+
  dbra %d0, 2b
  lea _sidata, %a0
  lea _sdata, %a1
3:
  cmpa.l #_edata, %a1
  bcc.s 4f
  move.w (%a0)+, (%a1)+
  bra.s 3b
4:
  lea 0x00FFFE00, %sp
  jsr main
| _fault: halts on a CPU error
_fault:
  bra.s _fault
| _ignore: unused interrupts
_ignore:
  rte
| _vblank: counts frames
_vblank:
  addq.w #1, vblanks
  rte
