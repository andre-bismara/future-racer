; Future Racer - Super Nintendo version (65816, Mode 7). Assemble with ca65.
.p816
.smart -

.macpack longbranch
HORIZON   = 80
LINES     = 144
LAPS      = 3
SECTIONS  = 24            ; track sections per lap, 16384 progress units each
RIVALS    = 3

ST_TITLE  = 0
ST_COUNT  = 2
ST_RACE   = 4
ST_PAUSE  = 6
ST_FINISH = 8

B_B = $8000
B_Y = $4000
B_SELECT = $2000
B_START = $1000
B_LEFT = $0200
B_RIGHT = $0100
B_A = $0080
B_R = $0010

; one HDMA buffer: M7A is constant (ROM), M7Y and HOFS are rebuilt every frame
; Size of one indirection table: header bytes, 254 + 34 bytes of per-line data and a terminator.
TABSIZE = 3 + 1 + 254 + 1 + 34 + 1

; A8: switch the accumulator to 8 bits and tell the assembler.
.macro A8
  sep #$20
  .a8
.endmacro
; A16: switch the accumulator back to 16 bits.
.macro A16
  rep #$20
  .a16
.endmacro
; STAI: store an immediate byte in a register.
.macro STAI addr, value      ; 8-bit register write (A must be 8-bit)
  lda #value
  sta addr
.endmacro

; Direct-page variables: frame/input state, player, rivals, drawing scratch.
.zeropage
nmiflag:  .res 2
frame:    .res 2
pad:      .res 2
prev:     .res 2
hit:      .res 2
state:    .res 2
track:    .res 2
timer:    .res 2
ppos:     .res 4          ; player progress (32-bit)
speed:    .res 2
px_:      .res 2          ; lateral position in 1/16 map units (signed)
camz:     .res 2          ; forward position in the plane, 1/16 units
curve:    .res 2          ; signed, smoothed
sect:     .res 2          ; sections completed since the start
boost:    .res 2
boosting: .res 2
frames:   .res 2
secs:     .res 2
mins:     .res 2
ftime:    .res 6          ; finish time: frames, secs, mins
place:    .res 2
rpos:     .res 4*RIVALS
rx_:      .res 2*RIVALS
buf:      .res 2          ; HDMA buffer being built: 0 or TABSIZE
shown:    .res 2
m7x:      .res 2
oamx:     .res 2
mtick:    .res 2
beepn:    .res 2
spcn:     .res 2
tmp:      .res 2
tmp2:     .res 2
tmp3:     .res 2
tmp4:     .res 2
ptr:      .res 3
sx:       .res 2
sy:       .res 2
attr:     .res 2
lastskid: .res 2
ready:    .res 2

; Larger buffers: sprite table (OAM) and the double-buffered HDMA tables.
.bss
oam:      .res 544
tab_y:    .res TABSIZE*2
tab_h:    .res TABSIZE*2

.segment "CODE"
; reset: power-on entry. Switch to native mode, clear PPU and RAM, boot the sound chip,
; load graphics, show the title screen and enable NMI.
reset:
  sei
  clc
  xce
  rep #$38
  .a16
  .i16
  ldx #$1FFF
  txs
  lda #$0000
  tcd
  A8
  lda #0
  pha
  plb
  STAI $2100, $8F
  stz $4200
  stz $420B
  stz $420C
  ldx #$2101            ; clear PPU registers
@clr:
  stz a:$0000,x
  stz a:$0000,x
  inx
  cpx #$2134
  jne @clr
  stz $2133
  A16
  ldx #$1DFE            ; clear RAM below the stack
@ram:
  stz a:$0000,x
  dex
  dex
  jpl @ram
  jsr spc_boot
  jsr load_video
  jsr title_init
  jsr build_frame
  lda buf
  sta shown
  A8
  STAI $4200, $81       ; NMI + joypad auto read
  A16

; main: one iteration per frame. Wait for NMI, read the joypad (detecting new presses),
; update the game and sound, build the next frame and swap buffers.
main:
  lda nmiflag
@wait:
  wai
  cmp nmiflag
  jeq @wait
  lda pad
  sta prev
@joy:
  A8
  lda $4212
  and #1
  A16
  jne @joy
  lda $4218
  sta pad
  eor prev
  and pad
  sta hit
  inc frame
  jsr update
  jsr sound
  jsr build_frame
  lda buf               ; hand the finished buffer to the NMI
  sta shown
  eor #TABSIZE
  sta buf
  lda #1
  sta ready
  bra main

; ------------------------------------------------------------------ interrupt
; nmi: vertical blank handler. If a frame is ready, copy sprites by DMA, set the
; Mode 7 centre, point HDMA at the new tables and turn the screen on.
nmi:
  rep #$30
  .a16
  .i16
  pha
  phx
  phy
  phb
  phd
  lda #$0000
  tcd
  A8
  pha
  plb
  lda $4210
  A16
  lda ready
  jeq @skip
  stz ready
  A8
  stz $420C
  ; sprites
  stz $2102
  stz $2103
  STAI $4300, $00
  STAI $4301, $04
  ldx #oam
  stx $4302
  stz $4304
  ldx #544
  stx $4305
  STAI $420B, $01
  ; Mode 7 centre X
  lda m7x
  sta $211F
  lda m7x+1
  sta $211F
  ; HDMA pointers
  A16
  lda shown
  clc
  adc #tab_y
  sta $4322
  lda shown
  clc
  adc #tab_h
  sta $4332
  lda track
  asl
  tax
  lda f:sky_ptrs,x
  sta $4352
  A8
  STAI $420C, $3E
  STAI $2100, $0F
  A16
@skip:
  inc nmiflag
  pld
  plb
  ply
  plx
  pla
; irq: unused interrupts return immediately.
irq:
  rti

; ------------------------------------------------------------------ video setup
; load_video: upload the Mode 7 plane, sprite tiles and palettes, then configure
; the PPU and the five HDMA channels (called during forced blank).
load_video:
  .a16
  A8
  STAI $2115, $80
  stz $2116
  stz $2117
  STAI $4300, $01        ; Mode 7 plane (bank 1)
  STAI $4301, $18
  ldx #.loword(mode7_data)
  stx $4302
  STAI $4304, $01
  ldx #$8000
  stx $4305
  STAI $420B, $01
  ldx #$4000             ; sprite tiles
  stx $2116
  ldx #obj_tiles
  stx $4302
  stz $4304
  ldx #4096
  stx $4305
  STAI $420B, $01
  STAI $2121, 128        ; sprite palettes
  STAI $4300, $00
  STAI $4301, $22
  ldx #obj_pal
  stx $4302
  ldx #256
  stx $4305
  STAI $420B, $01
  STAI $2101, $02        ; sprites 8x8 / 16x16 at $4000
  STAI $2105, $07        ; Mode 7
  STAI $211A, $C0        ; outside the plane: tile 0
  STAI $212C, $10
  ; Mode 7 matrix: B = C = D = 0
  ldx #$211C
@m:
  stz a:$0000,x
  stz a:$0000,x
  inx
  cpx #$211F
  jne @m
  stz $2120
  stz $2120
  stz $210E
  stz $210E
  ; HDMA channels 1..5
  STAI $4310, $02
  STAI $4311, $1B        ; M7A
  ldx #m7a_table
  stx $4312
  stz $4314
  STAI $4320, $02
  STAI $4321, $20        ; M7Y
  stz $4324
  STAI $4330, $02
  STAI $4331, $0D        ; horizontal offset
  stz $4334
  STAI $4340, $00
  STAI $4341, $2C        ; layers: sprites only in the sky
  ldx #tm_table
  stx $4342
  stz $4344
  STAI $4350, $03
  STAI $4351, $21        ; sky gradient
  stz $4354
  A16
  rts

; load_theme: copy the selected track's colours into palette entries 1-8.
load_theme:               ; colours 1..8 of the current track (forced blank / vblank)
  .a16
  lda track
  asl
  tax
  lda f:theme_ptrs,x
  sta ptr
  A8
  stz ptr+2
  STAI $2121, 1
  ldy #0
@c:
  lda [ptr],y
  sta $2122
  iny
  cpy #16
  jne @c
  A16
  rts

; ------------------------------------------------------------------ sound
; spc_boot: upload the sound program to the SPC700 using the IPL boot handshake,
; then write the initial DSP register values.
spc_boot:
  .a16
  A8
@w1:
  ldx $2140
  cpx #$BBAA
  jne @w1
  ldx #$0200
  stx $2142
  STAI $2141, $01
  STAI $2140, $CC
@w2:
  cmp $2140
  jne @w2
  ldx #0
@send:
  lda f:spc_image,x
  sta $2141
  txa
  sta $2140
@ack:
  cmp $2140
  jne @ack
  inx
  cpx #SPC_LEN
  jne @send
  ldx #$0200
  stx $2142
  stz $2141
  txa
  lda #<SPC_LEN
  inc a
  sta $2140
@w3:
  cmp $2140
  jne @w3
  A16
  ldx #0
@init:
  lda f:dsp_init,x
  cmp #$FFFF
  jeq @done
  phx
  jsr dsp
  plx
  inx
  inx
  bra @init
@done:
  rts

; dsp: send one DSP register write to the sound driver and wait (with timeout) for the acknowledge.
dsp:                      ; A = value<<8 | register
  .a16
  sta $2140
  A8
  lda spcn
  inc a
  jne @nz
  inc a
@nz:
  sta spcn
  sta $2142
  ldx #2000
@w:
  cmp $2142
  jeq @ok
  dex
  jne @w
@ok:
  A16
  rts

; set pitch: A = pitch, X = voice register base
; set_pitch: write both pitch registers of the voice whose register base is in X.
set_pitch:
  .a16
  sta tmp4
  stx tmp3
  and #$00FF
  xba
  ora tmp3
  ora #$0002
  jsr dsp
  lda tmp4
  and #$FF00
  ora tmp3
  ora #$0003
  jmp dsp

; sound: per-frame audio. Engine pitch follows speed, music advances every 8 frames,
; and the effect voice is released when its timer ends.
sound:
  .a16
  ; voice 0: engine
  lda state
  cmp #ST_TITLE
  jeq @quiet
  cmp #ST_PAUSE
  jeq @quiet
  lda speed
  lsr
  clc
  adc #90
  ldx #$0000
  jsr set_pitch
  lda #$2000
  jsr dsp
  lda #$2001
  jsr dsp
  bra @music
@quiet:
  lda #$0000
  jsr dsp
  lda #$0001
  jsr dsp
@music:
  lda frame
  and #7
  jne @beep
  lda state
  cmp #ST_PAUSE
  jeq @beep
  inc mtick
  lda mtick
  and #63
  asl
  sta tmp2
  tax
  lda f:bass_tab,x
  ldx #$0010
  jsr set_pitch
  ldx tmp2
  lda f:lead_tab,x
  ldx #$0020
  jsr set_pitch
@beep:
  lda beepn
  jeq @r
  dec beepn
  jne @r
  lda #$085C             ; key off voice 3
  jsr dsp
@r:
  rts

; beep: play a short effect on voice 3 for 10 frames.
beep:                     ; A = pitch
  .a16
  ldx #$0030
  jsr set_pitch
  lda #$005C
  jsr dsp
  lda #$084C
  jsr dsp
  lda #10
  sta beepn
  rts

; ------------------------------------------------------------------ game
; title_init: reset the car and go to the title screen with the current track colours.
title_init:
  .a16
  stz state
  stz speed
  stz px_
  stz curve
  stz boosting
  A8
  STAI $2100, $8F
  stz $420C
  A16
  jsr load_theme
  rts

; start_race: reset player, timers and rivals, then start the countdown.
start_race:
  .a16
  stz ppos
  stz ppos+2
  stz speed
  stz px_
  stz curve
  stz sect
  stz frames
  stz secs
  stz mins
  stz boosting
  lda #100*4
  sta boost
  lda #RIVALS+1
  sta place
  ldx #0
  ldy #0
@r:
  lda f:rstart,x
  sta rpos,x
  stz rpos+2,x
  lda f:rlane,x
  phx
  tyx
  sta rx_,x
  plx
  inx
  inx
  inx
  inx
  iny
  iny
  cpy #RIVALS*2
  jne @r
  lda #180
  sta timer
  lda #ST_COUNT
  sta state
  lda #700
  jmp beep

; update: dispatch to the handler of the current state.
update:
  .a16
  ldx state
  jmp (states,x)
; Jump table indexed by state (ST_* values are even for this reason).
states:
  .word st_title, st_count, st_race, st_pause, st_finish

; st_title: scroll the road, pick a track with left/right, start with Start or B.
st_title:
  lda camz
  clc
  adc #96
  sta camz
  lda hit
  and #B_RIGHT
  jeq @left
  lda track
  inc a
  cmp #3
  jcc @set
  lda #0
  bra @set
@left:
  lda hit
  and #B_LEFT
  jeq @go
  lda track
  dec a
  jpl @set
  lda #2
@set:
  sta track
  A8
  STAI $2100, $8F
  stz $420C
  A16
  jsr load_theme
  lda #900
  jmp beep
@go:
  lda hit
  and #B_START|B_B
  jeq @r
  jmp start_race
@r:
  rts

; st_count: countdown with beeps at each second, then begin the race.
st_count:
  dec timer
  jeq @go
  lda timer
  cmp #120
  jeq @tick
  cmp #60
  jeq @tick
  rts
@tick:
  lda #700
  jmp beep
@go:
  lda #ST_RACE
  sta state
  lda #1800
  jmp beep

; st_pause: Start resumes, Select returns to the title.
st_pause:
  lda hit
  and #B_START
  jeq @sel
  lda #ST_RACE
  sta state
  rts
@sel:
  lda hit
  and #B_SELECT
  jeq @r
  jmp title_init
@r:
  rts

; st_race: handle pause, run the race clock, update driving and rivals,
; and finish once all laps are done.
st_race:
  lda hit
  and #B_START
  jeq @run
  lda #ST_PAUSE
  sta state
  rts
@run:
  inc frames
  lda frames
  cmp #60
  jcc @drive
  stz frames
  inc secs
  lda secs
  cmp #60
  jcc @drive
  stz secs
  inc mins
@drive:
  jsr steer
  jsr throttle
  jsr advance
  jsr rivals
  lda sect
  cmp #SECTIONS*LAPS
  jcc @r
  lda frames
  sta ftime
  lda secs
  sta ftime+2
  lda mins
  sta ftime+4
  lda #ST_FINISH
  sta state
  stz timer
  stz boosting
  lda #1800
  jmp beep
@r:
  rts

; st_finish: slow the car, ease it to the centre and wait for Start.
st_finish:
  inc timer
  lda speed             ; coast to a gentle cruise
  cmp #121
  jcc @cr
  sec
  sbc #3
  sta speed
@cr:
  lda px_
  cmp #$8000
  ror
  cmp #$8000
  ror
  cmp #$8000
  ror
  cmp #$8000
  ror
  eor #$FFFF
  inc a
  clc
  adc px_
  sta px_
  jsr advance
  jsr rivals_move
  lda timer
  cmp #60
  jcc @r
  lda hit
  and #B_START
  jeq @r
  jmp title_init
@r:
  rts

; steer: move sideways from input, apply the curve's centrifugal force and
; stop at the walls, losing speed on a hard hit.
steer:
  .a16
  lda speed
  jeq @drift
  lda pad
  and #B_LEFT
  jeq @right
  lda px_
  sec
  sbc #44
  sta px_
@right:
  lda pad
  and #B_RIGHT
  jeq @drift
  lda px_
  clc
  adc #44
  sta px_
@drift:                  ; centrifugal force: curve * speed / 512
  lda curve
  jpl @pos
  eor #$FFFF
  inc a
@pos:
  A8
  sta $4202
  A16
  lda speed
  lsr
  lsr
  A8
  sta $4203
  A16
  nop
  nop
  nop
  lda $4216
  lsr
  lsr
  lsr
  lsr
  lsr
  lsr
  lsr
  ldx curve
  jmi @add
  eor #$FFFF
  inc a
@add:
  clc
  adc px_
  sta px_
  ; walls at +/-150 units (2400)
  jmi @neg
  cmp #2400
  jcc @r
  lda #2400
  bra @wall
@neg:
  cmp #.loword(-2400)
  jcs @r
  lda #.loword(-2400)
@wall:
  sta px_
  lda speed
  cmp #110
  jcc @r
  sec
  sbc #12
  sta speed
  lda frame
  sec
  sbc lastskid
  cmp #20
  jcc @r
  lda frame
  sta lastskid
  lda #350
  jmp beep
@r:
  rts

; throttle: boost use and recharge, accelerate/brake/coast, off-road penalty
; and speed limits.
throttle:
  .a16
  stz boosting
  lda pad
  and #B_A|B_R
  jeq @normal
  lda boost
  jeq @normal
  lda speed
  cmp #80
  jcc @normal
  inc boosting
  dec boost
  lda speed
  clc
  adc #6
  sta speed
@normal:
  lda boosting
  jne @pedal
  lda frame
  and #3
  jne @pedal
  lda boost
  cmp #400
  jcs @pedal
  inc boost
@pedal:
  lda pad
  and #B_B
  jeq @brake
  lda speed
  clc
  adc #2
  sta speed
  bra @limit
@brake:
  lda pad
  and #B_Y
  jeq @coast
  lda speed
  sec
  sbc #6
  sta speed
  bra @limit
@coast:
  dec speed
@limit:
  lda px_               ; rumble strips and ground slow the car
  jpl @abs
  eor #$FFFF
  inc a
@abs:
  cmp #1536
  jcc @max
  lda speed
  cmp #150
  jcc @max
  sec
  sbc #4
  sta speed
@max:
  lda speed
  jpl @top
  stz speed
  rts
@top:
  ldx #300
  lda boosting
  jeq @cmp
  ldx #400
@cmp:
  stx tmp
  lda speed
  cmp tmp
  jcc @r
  jeq @r
  cmp #401              ; never above the boost maximum
  jcc @slow
  lda #400
  sta speed
  rts
@slow:
  sec
  sbc #5
  cmp tmp
  jcs @store
  lda tmp
@store:
  sta speed
@r:
  rts

; advance: move forward, count track sections, refill boost on a new lap
; and ease the curve towards the current section's value.
advance:                  ; move forward and follow the track curve
  .a16
  lda camz
  sec
  sbc speed
  sta camz
  lda ppos
  clc
  adc speed
  sta ppos
  lda ppos+2
  adc #0
  sta ppos+2
  lda ppos              ; sections = ppos >> 14
  asl
  lda ppos+2
  rol
  sta tmp
  lda ppos
  asl
  asl
  lda tmp
  rol
  cmp sect
  jeq @curve
  sta sect
  lda #SECTIONS
  sta tmp
  lda sect
@mod:
  cmp tmp
  jcc @m
  sec
  sbc tmp
  bra @mod
@m:
  cmp #0
  jne @curve
  lda sect
  cmp #SECTIONS*LAPS
  jcs @curve
  lda #400
  sta boost
  lda #1500
  jsr beep
@curve:
  lda sect
@mod2:
  cmp #SECTIONS
  jcc @m2
  sec
  sbc #SECTIONS
  bra @mod2
@m2:
  sta tmp
  lda track
  asl
  tax
  lda f:curve_ptrs,x
  sta ptr
  A8
  stz ptr+2
  ldy tmp
  lda [ptr],y
  A16
  and #$00FF
  cmp #$0080
  jcc @s
  ora #$FF00
@s:
  sec
  sbc curve
  jeq @r
  jmi @down
  inc curve
  rts
@down:
  dec curve
@r:
  rts

; rivals_move: advance each rival at its fixed pace (faster on later tracks).
rivals_move:
  .a16
  ldx #0
  ldy #0
@r:
  lda f:rtop,x
  clc
  adc track
  adc track
  adc track
  adc track
  clc
  adc rpos,x
  sta rpos,x
  lda rpos+2,x
  adc #0
  sta rpos+2,x
  inx
  inx
  inx
  inx
  cpx #RIVALS*4
  jne @r
  rts

; rivals: move rivals, work out the player's place and handle collisions.
rivals:
  .a16
  jsr rivals_move
  lda #1
  sta place
  ldx #0
  ldy #0
@r:
  lda rpos,x
  sec
  sbc ppos
  sta tmp
  lda rpos+2,x
  sbc ppos+2
  sta tmp4
  jmi @behind
  inc place
@behind:
  ; collision when the distance is within +/-512 and the cars overlap sideways
  lda tmp
  clc
  adc #512
  sta tmp2
  lda tmp4
  adc #0                ; carry from the low word
  jne @next
  lda tmp2
  cmp #1024
  jcs @next
  phx
  tyx
  lda px_
  sec
  sbc rx_,x
  plx
  sta tmp3
  clc
  adc #576
  cmp #1152
  jcs @next
  lda tmp               ; only slow down when running into the car ahead
  jmi @next
  cmp #512
  jcs @next
  lda tmp3
  jmi @pushl
  lda px_
  clc
  adc #96
  bra @push
@pushl:
  lda px_
  sec
  sbc #96
@push:
  sta px_
  lda speed
  cmp #180
  jcc @next
  sec
  sbc #50
  sta speed
  phx
  phy
  lda #350
  jsr beep
  ply
  plx
@next:
  inx
  inx
  inx
  inx
  iny
  iny
  cpy #RIVALS*2
  jne @r
  rts

; ------------------------------------------------------------------ drawing
; sprite: sx, sy, A = tile, attr; X flag in tmp4 selects 16x16
; sprite: append one sprite to the OAM buffer (does nothing when it is full).
sprite:
  .a16
  ldx oamx
  cpx #512
  jcs @r
  sta tmp3
  A8
  lda sx
  sta oam,x
  lda sy
  sta oam+1,x
  lda tmp3
  sta oam+2,x
  lda attr
  sta oam+3,x
  A16
  lda tmp4
  jeq @next
  txa                   ; high table: 2 bits per sprite, set the size bit
  lsr
  lsr
  pha
  and #3
  tay
  pla
  lsr
  lsr
  sta tmp3              ; byte index
  tyx
  A8
  lda f:sizebits,x
  ldx tmp3
  ora oam+512,x
  sta oam+512,x
  A16
@next:
  lda oamx
  clc
  adc #4
  sta oamx
@r:
  rts

; print zero-terminated string: X = address, sx, sy, attr
; print: draw a string with one sprite per character; spaces only advance.
print:
  .a16
  stx ptr
  A8
  stz ptr+2
  A16
  stz tmp4
  ldy #0
@c:
  lda [ptr],y
  and #$00FF
  jeq @r
  sec
  sbc #32
  jeq @sp
  phy
  jsr sprite
  ply
@sp:
  lda sx
  clc
  adc #7
  sta sx
  iny
  bra @c
@r:
  rts

; TEXT: set position and palette, then print a string.
.macro TEXT str, x_, y_, pal_
  lda #x_
  sta sx
  lda #y_
  sta sy
  lda #($30 | (pal_ << 1))
  sta attr
  ldx #str
  jsr print
.endmacro

; digit: draw one digit and advance the cursor.
digit:                    ; A = 0..9
  .a16
  clc
  adc #16
  stz tmp4
  jsr sprite
  lda sx
  clc
  adc #7
  sta sx
  rts

; num2: draw a two-digit number using the hardware divider.
num2:                     ; two digits of A (0..99)
  .a16
  sta $4204
  A8
  STAI $4206, 10
  A16
  .repeat 8
  nop
  .endrepeat
  lda $4214
  pha
  lda $4216
  sta tmp2
  pla
  jsr digit
  lda tmp2
  jmp digit

; show_time: draw a time as minutes:seconds.hundredths.
show_time:                ; X -> frames, secs, mins ; at sx, sy
  .a16
  phx
  lda a:4,x
  jsr digit
  lda #':' - 32
  stz tmp4
  jsr sprite
  lda sx
  clc
  adc #5
  sta sx
  plx
  phx
  lda a:2,x
  jsr num2
  lda #'.' - 32
  stz tmp4
  jsr sprite
  lda sx
  clc
  adc #5
  sta sx
  plx
  lda a:0,x             ; frames to hundredths: f * 5 / 3
  sta tmp
  asl
  asl
  clc
  adc tmp
  sta $4204
  A8
  STAI $4206, 3
  A16
  .repeat 8
  nop
  .endrepeat
  lda $4214
  jmp num2

; hud: draw lap, position, speed and the boost bar.
hud:
  .a16
  TEXT s_lap, 8, 8, 0
  lda sect
  ldx #1
@lap:
  cmp #SECTIONS
  jcc @l
  sec
  sbc #SECTIONS
  inx
  bra @lap
@l:
  cpx #LAPS+1
  jcc @ok
  ldx #LAPS
@ok:
  txa
  jsr digit
  TEXT s_of3, 43, 8, 0
  TEXT s_pos, 8, 19, 5
  lda place
  jsr digit
  TEXT s_of4, 43, 19, 5
  lda #200
  sta sx
  lda #8
  sta sy
  lda #$30
  sta attr
  ldx #frames           ; frames, secs, mins are consecutive
  jsr show_time
  lda #200
  sta sx
  lda #208
  sta sy
  lda speed
  sta $4204
  A8
  STAI $4206, 100
  A16
  .repeat 8
  nop
  .endrepeat
  lda $4216
  pha
  lda $4214
  jsr digit
  pla
  jsr num2
  TEXT s_kmh, 224, 208, 6
  TEXT s_boost, 8, 200, 6
  lda #8
  sta sx
  lda #210
  sta sy
  lda boost
  lsr
  lsr
  lsr
  lsr
  lsr                   ; 0..12 blocks
  jeq @r
  sta tmp
@bar:
  lda #'-' - 32
  stz tmp4
  jsr sprite
  lda sx
  clc
  adc #6
  sta sx
  dec tmp
  jne @bar
@r:
  rts

; car sprite: sx = centre, sy = bottom, tmp = screen line below the horizon, attr
; car: draw a car at one of three sizes depending on distance (32x32, 16x16 or 8x8).
car:
  .a16
  lda tmp
  cmp #60
  jcc @mid
  lda sx
  sec
  sbc #16
  sta sx
  lda sy
  sec
  sbc #32
  sta sy
  lda #1
  sta tmp4
  lda #$40
  jsr sprite
  lda sx
  clc
  adc #16
  sta sx
  lda #1
  sta tmp4
  lda #$42
  jsr sprite
  lda sy
  clc
  adc #16
  sta sy
  lda #1
  sta tmp4
  lda #$62
  jsr sprite
  lda sx
  sec
  sbc #16
  sta sx
  lda #1
  sta tmp4
  lda #$60
  jmp sprite
@mid:
  cmp #22
  jcc @far
  lda sx
  sec
  sbc #8
  sta sx
  lda sy
  sec
  sbc #16
  sta sy
  lda #1
  sta tmp4
  lda #$44
  jmp sprite
@far:
  lda sx
  sec
  sbc #4
  sta sx
  lda sy
  sec
  sbc #8
  sta sy
  stz tmp4
  lda #$46
  jmp sprite

; draw_rivals: project each visible rival onto the road and draw it.
draw_rivals:              ; nearest first would matter only on overlap; the leader is drawn last
  .a16
  ldy #0
@r:
  phy
  tya
  asl
  tax
  lda rpos,x
  sec
  sbc ppos
  sta tmp
  lda rpos+2,x
  sbc ppos+2
  jeq @ahead
  jmp @next
@ahead:
  lda tmp               ; depth in map units = 74 + diff / 16
  lsr
  lsr
  lsr
  lsr
  clc
  adc #74
  cmp #2040
  jcs @next
  lsr
  lsr
  lsr
  tax
  lda f:line_of_z,x
  and #$00FF
  sta tmp               ; n
  ply
  phy
  ; screen x = 128 - bend + (rx - px) * n / 144
  tyx
  lda rx_,x
  sec
  sbc px_
  sta tmp2
  jpl @abs
  eor #$FFFF
  inc a
@abs:
  lsr
  lsr
  lsr
  lsr
  cmp #255
  jcc @m
  lda #255
@m:
  A8
  sta $4202
  lda tmp
  sta $4203
  A16
  nop
  nop
  nop
  lda $4216
  sta $4204
  A8
  STAI $4206, 144
  A16
  .repeat 8
  nop
  .endrepeat
  lda $4214
  ldx tmp2
  jpl @side
  eor #$FFFF
  inc a
@side:
  clc
  adc #128
  sta sx
  ldx tmp
  jsr bend_at           ; A = road shift at line n
  sta tmp3
  lda sx
  sec
  sbc tmp3
  sta sx
  cmp #16
  jcc @next
  cmp #240
  jcs @next
  lda tmp
  clc
  adc #HORIZON
  sta sy
  ply
  phy
  tyx
  lda f:rattr,x
  sta attr
  jsr car
@next:
  ply
  iny
  iny
  cpy #RIVALS*2
  jeq @done
  jmp @r
@done:
  rts

; X = n (0..144); returns signed horizontal shift of the road for that line
; bend_at: curve-dependent horizontal road shift for one scanline.
bend_at:
  .a16
  A8
  lda f:bend_tab,x
  sta $4202
  A16
  lda curve
  jpl @p
  eor #$FFFF
  inc a
@p:
  A8
  sta $4203
  A16
  nop
  nop
  nop
  lda $4216
  lsr
  lsr
  lsr
  lsr
  lsr
  lsr
  ldx curve
  jpl @neg
  rts                   ; left bend: positive shift
@neg:
  eor #$FFFF
  inc a
  rts

; build_road: fill the HDMA tables with the Mode 7 centre and per-line
; horizontal offset and depth, producing the pseudo-3D road.
build_road:
  .a16
  ; centre X of the plane = 512 + px
  lda px_
  cmp #$8000
  ror
  cmp #$8000
  ror
  cmp #$8000
  ror
  cmp #$8000
  ror
  clc
  adc #512
  sta m7x
  sec
  sbc #128
  sta sx                ; base horizontal offset
  lda camz
  lsr
  lsr
  lsr
  lsr
  sta sy                ; forward position
  ldx buf
  A8
  lda #HORIZON
  sta tab_y,x
  sta tab_h,x
  lda #$FF              ; 127 individual lines
  sta tab_y+3,x
  sta tab_h+3,x
  lda #$91              ; 17 more
  sta tab_y+258,x
  sta tab_h+258,x
  stz tab_y+293,x
  stz tab_h+293,x
  A16
  stz tab_y+1,x
  stz tab_h+1,x
  txa
  clc
  adc #4
  sta tmp               ; write offset
  ldy #0                ; line index 0..143 (n = index + 1)
@line:
  cpy #127
  jne @go
  inc tmp               ; skip the second header byte
@go:
  tyx
  inx
  jsr bend_at
  clc
  adc sx
  and #$1FFF
  ldx tmp
  sta tab_h,x
  tya
  asl
  tax
  lda sy
  sec
  sbc f:depth_tab,x
  and #$03FF
  ldx tmp
  sta tab_y,x
  inc tmp
  inc tmp
  iny
  cpy #LINES
  jne @line
  rts

; build_frame: hide all sprites, build the road, then draw the screen for the
; current state (title, HUD, messages, player and rivals).
build_frame:
  .a16
  ; park all sprites below the screen
  ldx #0
@clr:
  lda #$F000
  sta oam,x
  stz oam+2,x
  inx
  inx
  inx
  inx
  cpx #512
  jne @clr
  ldx #0
@hi:
  stz oam+512,x
  inx
  inx
  cpx #32
  jne @hi
  stz oamx
  jsr build_road
  lda state
  jne @race
  TEXT s_title, 86, 24, 6
  TEXT s_sub, 79, 36, 7
  lda track
  asl
  tax
  lda f:name_ptrs,x
  tax
  phx
  lda #93
  sta sx
  lda #56
  sta sy
  lda #$30
  sta attr
  plx
  jsr print
  TEXT s_arrows, 58, 68, 5
  lda frame
  and #32
  jeq @help
  TEXT s_press, 90, 130, 5
@help:
  TEXT s_help1, 51, 184, 0
  TEXT s_help2, 51, 196, 6
  rts
@race:
  jsr hud
  lda state
  cmp #ST_COUNT
  jne @pause
  lda #124
  sta sx
  lda #50
  sta sy
  lda #$3A
  sta attr
  lda timer
  clc
  adc #59
  sta $4204
  A8
  STAI $4206, 60
  A16
  .repeat 8
  nop
  .endrepeat
  lda $4214
  jsr digit
  jmp @cars
@pause:
  cmp #ST_PAUSE
  jne @finish
  TEXT s_paused, 107, 50, 0
  TEXT s_menu, 76, 64, 5
  jmp @cars
@finish:
  cmp #ST_FINISH
  jne @go
  lda place
  cmp #1
  jne @lost
  TEXT s_win, 100, 40, 5
  bra @res
@lost:
  TEXT s_finish, 103, 40, 5
@res:
  TEXT s_time, 82, 56, 0
  ldx #ftime
  jsr show_time
  jmp @cars
@go:
  lda mins
  jne @cars
  lda secs
  jne @cars
  TEXT s_go, 118, 50, 6
@cars:
  ; the player sits in front of everything else
  lda #128
  sta sx
  lda #196
  sta sy
  lda pad
  and #B_LEFT
  jeq @r1
  dec sx
  dec sx
@r1:
  lda pad
  and #B_RIGHT
  jeq @r2
  inc sx
  inc sx
@r2:
  lda #124
  sta tmp
  lda #$32
  sta attr
  jsr car
  jmp draw_rivals

; ------------------------------------------------------------------ data
; m7a_table: constant per-line Mode 7 horizontal scale.
m7a_table:
  .byte HORIZON
  .word 256
  .byte $FF
  .incbin "m7a.bin", 0, 254
  .byte $91
  .incbin "m7a.bin", 254, 34
  .byte 0
; tm_table: show only sprites above the horizon, then switch the layers for the road.
tm_table:
  .byte HORIZON, $10, 1, $11, 0
sizebits: .byte $02, $08, $20, $80
dsp_init:                 ; register in the low byte, value in the high byte
  .word $206C, $005C, $7F0C, $7F1C, $002C, $003C, $004D, $003D, $002D, $035D
  .word $0100, $0101, $0104, $0005, $7F07                 ; voice 0 engine (saw)
  .word $2210, $2211, $0014, $0015, $7F17                 ; voice 1 bass (square)
  .word $1220, $1221, $0024, $0025, $7F27                 ; voice 2 lead
  .word $3030, $3031, $0034, $0035, $7F37                 ; voice 3 beeps
  .word $0002, $0003, $0012, $0013, $0022, $0023, $0032, $0033
  .word $074C, $FFFF
rstart:   .dword 4000, 9000, 14000
rlane:    .word .loword(-768), 0, 768, 0, 0, 0
rtop:     .word 232, 0, 249, 0, 266, 0
rattr:    .word $34, $36, $38
sky_ptrs:   .word sky0, sky1, sky2
theme_ptrs: .word theme0, theme1, theme2
curve_ptrs: .word curves0, curves1, curves2
name_ptrs:  .word s_t0, s_t1, s_t2
s_title:  .byte "FUTURE RACER",0
s_sub:    .byte "SUPER EDITION",0
s_t0:     .byte "NEON CITY",0
s_t1:     .byte "SOLAR DUNES",0
s_t2:     .byte "ICE ORBIT",0
s_arrows: .byte "<  LEFT / RIGHT  >",0
s_press:  .byte "PRESS START",0
s_help1:  .byte "B: GAS    Y: BRAKE",0
s_help2:  .byte "A OR R: BOOST",0
s_lap:    .byte "LAP ",0
s_of3:    .byte "/3",0
s_pos:    .byte "POS ",0
s_of4:    .byte "/4",0
s_kmh:    .byte "KMH",0
s_boost:  .byte "BOOST",0
s_paused: .byte "PAUSED",0
s_menu:   .byte "SELECT: MENU",0
s_win:    .byte "YOU WIN!",0
s_finish: .byte "FINISH!",0
s_time:   .byte "TIME ",0
s_go:     .byte "GO!",0
.include "assets.inc"

; Second ROM bank: holds the Mode 7 plane data.
.segment "BANK1"
mode7_data: .incbin "mode7.bin"

; Cartridge header.
.segment "HEADER"
  .byte "FUTURE RACER         "   ; 21 characters
  .byte $20, $00, $06, $00, $01, $33, $00
  .word $FFFF, $0000
; Interrupt vectors.
.segment "VECTORS"
  .word irq, irq, irq, nmi, 0, irq          ; native
  .word 0, 0
  .word irq, 0, irq, irq, reset, irq        ; emulation
