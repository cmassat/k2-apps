.p816
.a8
.i8

.import _main, zerobss
.importzp sp
.import _memory_position, _block_length, _io_buffer, _transfer_crc, _uart_length
.export _uart_read, _uart_write, _uart_receive, _copy_from_sram
.export _uart_guard_delay
.export _timer_start, _timer_update, _timer_show
.export _spi_control, _spi_exchange
.export _update_transfer_crc, _sector_crc
.export _display_init, _display_clear, _display_put, _display_newline
.export _display_line_position, _display_seek

.ifndef SD_SLOT
SD_SLOT = 0
.endif

UART_CTRL = $F01D80
UART_DATA = $F01D81
SPI_CTRL  = $F01D00 + SD_SLOT * $20
SPI_DATA  = SPI_CTRL + 1
TM1_CTRL  = $F01658           ; Timer 1 counts video frames
TM1_VALUE = $F01659
TM_ENABLE = $01
TM_CLEAR  = $02
TM_UP     = $08
FRAME_RATE = 60
TEXT      = $F04000
COLOR     = $F06000
COLS      = 80

.segment "ZEROPAGE"
memory_ptr: .res 3
screen_row: .res 2
screen_pos: .res 2
sd_crc: .res 2
uart_store: .res 1
crc32_seed: .res 4

.segment "STARTUP"
    sei
    clc
    xce
    cld
    rep #$30
    .a16
    .i16
    ldx #$0FFF
    txs
    lda #0
    tcd
    phk
    plb
    sep #$30
    .a8
    .i8

    lda $00
    ora #$08                   ; SRAM_EN
    sta $00
    lda $01
    ora #$10                   ; MOVE_IO
    sta $01

    lda #$FF
    sta $F0166C
    sta $F0166D
    sta $F0166E
    sta $F0166F

    stz sp
    lda #$0C                   ; cc65 software stack descends from $0C00
                               ; toward $0200, below the CPU stack
    sta sp+1
    jsr zerobss
    jsr init_crc16
    jsr init_crc32
    jsr _main
halt:
    wai
    bra halt

.segment "CODE"
.proc init_crc16
    rep #$30
    .a16
    .i16
    ldx #0
entry:
    txa
    xba
    ldy #8
bit_loop:
    asl a
    bcc next_bit
    eor #$1021
next_bit:
    dey
    bne bit_loop
    sep #$20
    .a8
    sta crc16_table,x
    xba
    sta crc16_table+$100,x
    rep #$20
    .a16
    inx
    cpx #256
    bne entry
    sep #$30
    .a8
    .i8
    rts
.endproc

.proc init_crc32
    rep #$30
    .a16
    .i16
    ldx #0
entry:
    txa
    sta crc32_seed
    stz crc32_seed+2
    ldy #8
bit_loop:
    lsr crc32_seed+2
    ror crc32_seed
    bcc next_bit
    lda crc32_seed
    eor #$8320
    sta crc32_seed
    lda crc32_seed+2
    eor #$EDB8
    sta crc32_seed+2
next_bit:
    dey
    bne bit_loop
    sep #$20
    .a8
    lda crc32_seed
    sta crc32_table,x
    lda crc32_seed+1
    sta crc32_table+$100,x
    lda crc32_seed+2
    sta crc32_table+$200,x
    lda crc32_seed+3
    sta crc32_table+$300,x
    rep #$20
    .a16
    inx
    cpx #256
    bne entry
    sep #$30
    .a8
    .i8
    rts
.endproc

; A counts 65536-poll intervals. Zero selects a short 8192-poll
; interval for the gap between AT commands during a transfer.
.proc uart_get
    .i16
    ldx #0
    cmp #0
    bne start
    ldx #$2000
    inc a
start:
    pha
poll:
    lda UART_CTRL
    and #$02
    beq ready
    dex
    bne poll
    pla
    dec a
    beq expired
    pha
    bra poll
ready:
    pla
    lda UART_DATA
    clc
    rts
expired:
    sec
    rts
.endproc
.i8

.proc _uart_read
    rep #$10
    .i16
    jsr uart_get
    sep #$10
    .i8
    bcs timeout
    ldx #0
    rts
timeout:
    lda #$FF
    tax
    rts
.endproc

.proc _uart_write
    rep #$10
    .i16
    ldx #0
    pha
poll:
    lda UART_CTRL
    and #$04
    bne ready
    dex
    bne poll
    pla
    lda #0
    bra done
ready:
    pla
    sta UART_DATA
    lda #1
done:
    sep #$10
    .i8
    rts
.endproc

.proc _uart_guard_delay
    ; 64 * 65536 * 5 cycles, or about 1.66 seconds at 12.59 MHz.
    rep #$10
    .i16
    lda #64
    ldx #0
loop:
    dex
    bne loop
    dec a
    bne loop
    sep #$10
    .i8
    rts
.endproc

.proc load_memory_ptr
    lda _memory_position
    sta memory_ptr
    lda _memory_position+1
    sta memory_ptr+1
    lda _memory_position+2
    sta memory_ptr+2
    rts
.endproc

; Consume one +IPD payload. Store only when the caller validated the frame
; length against the remaining space in the destination.
.proc _uart_receive
    lsr a
    lda #0
    ror a
    sta uart_store
    jsr load_memory_ptr
    rep #$10
    .i16
    ldy #0
loop:
    lda #32
    jsr uart_get
    bcs failed
    bit uart_store
    bpl next
    sta [memory_ptr],y
next:
    iny
    cpy _uart_length
    bne loop
    lda #1
    bra done
failed:
    lda #0
done:
    sep #$10
    .i8
    rts
.endproc

.proc _copy_from_sram
    jsr load_memory_ptr
    rep #$10
    .i16
    ldy #0
loop:
    lda [memory_ptr],y
    sta _io_buffer,y
    iny
    cpy _block_length
    bne loop
    sep #$10
    .i8
    rts
.endproc

; Elapsed time counts Timer 1 start-of-frame ticks. display_init selects
; 60 Hz video, so 60 ticks make one second. Callers must update the timer
; at least once every 77 hours, before the 24-bit counter wraps.
.proc frame_sample
retry:
    lda TM1_VALUE
    sta frame_now
    lda TM1_VALUE+1
    sta frame_now+1
    lda TM1_VALUE+2
    sta frame_now+2
    lda TM1_VALUE              ; retry if a tick carried during the read
    cmp frame_now
    bne retry
    rts
.endproc

.proc _timer_start
    stz elapsed
    stz elapsed+1
    stz elapsed+2
    stz elapsed+3
    stz frame_accum
    stz frame_accum+1
    stz frame_accum+2
    lda #TM_CLEAR
    sta TM1_CTRL
    lda #TM_ENABLE | TM_UP
    sta TM1_CTRL
    jsr frame_sample
    lda frame_now
    sta frame_mark
    lda frame_now+1
    sta frame_mark+1
    lda frame_now+2
    sta frame_mark+2
    rts
.endproc

.proc _timer_update
    jsr frame_sample
    clc                        ; frame_accum += frame_now - frame_mark
    lda frame_accum
    adc frame_now
    sta frame_accum
    lda frame_accum+1
    adc frame_now+1
    sta frame_accum+1
    lda frame_accum+2
    adc frame_now+2
    sta frame_accum+2
    sec
    lda frame_accum
    sbc frame_mark
    sta frame_accum
    lda frame_accum+1
    sbc frame_mark+1
    sta frame_accum+1
    lda frame_accum+2
    sbc frame_mark+2
    sta frame_accum+2
    lda frame_now
    sta frame_mark
    lda frame_now+1
    sta frame_mark+1
    lda frame_now+2
    sta frame_mark+2
seconds:
    sec                        ; move each whole second into elapsed
    lda frame_accum
    sbc #FRAME_RATE
    tax
    lda frame_accum+1
    sbc #0
    tay
    lda frame_accum+2
    sbc #0
    bcc done
    sta frame_accum+2
    sty frame_accum+1
    stx frame_accum
    jsr add_second
    bra seconds
done:
    rts
.endproc

; Add one second to the BCD seconds, minutes, hours, and hundreds of hours.
.proc add_second
    sed
    clc
    lda elapsed
    adc #1
    cmp #$60
    bcc seconds_done
    lda #0                     ; carry stays set into minutes
seconds_done:
    sta elapsed
    lda elapsed+1
    adc #0
    cmp #$60
    bcc minutes_done
    lda #0
minutes_done:
    sta elapsed+1
    lda elapsed+2
    adc #0
    sta elapsed+2
    lda elapsed+3
    adc #0
    sta elapsed+3
    cld
    rts
.endproc

; Print the updated elapsed time as HH:MM:SS, widening hours past 99.
.proc _timer_show
    jsr _timer_update
    lda elapsed+3
    beq hours
    cmp #$10
    bcc hundreds
    jsr put_bcd
    bra hours
hundreds:
    jsr put_digit
hours:
    lda elapsed+2
    jsr put_bcd
    lda #':'
    jsr _display_put
    lda elapsed+1
    jsr put_bcd
    lda #':'
    jsr _display_put
    lda elapsed
    jmp put_bcd
.endproc

.proc put_bcd
    pha
    lsr a
    lsr a
    lsr a
    lsr a
    jsr put_digit
    pla
    and #$0F
.endproc
.proc put_digit
    ora #'0'
    jmp _display_put
.endproc

.proc _spi_control
    sta SPI_CTRL
    rts
.endproc

; Reflected CRC32 as used by zlib. Process block_length bytes in bank 0.
; The split table holds the four bytes of each entry at a common X index.
.proc _update_transfer_crc
    sta memory_ptr
    stx memory_ptr+1
    rep #$10
    .i16
    ldy #0
loop:
    lda (memory_ptr),y
    eor _transfer_crc
    rep #$20
    .a16
    and #$00FF
    tax
    sep #$20
    .a8
    lda _transfer_crc+1
    eor crc32_table,x
    sta _transfer_crc
    lda _transfer_crc+2
    eor crc32_table+$100,x
    sta _transfer_crc+1
    lda _transfer_crc+3
    eor crc32_table+$200,x
    sta _transfer_crc+2
    lda crc32_table+$300,x
    sta _transfer_crc+3
    iny
    cpy _block_length
    bne loop
    sep #$10
    .i8
    rts
.endproc

; SD data packets use CRC16-CCITT with initial value zero.
.proc _sector_crc
    sta memory_ptr
    stx memory_ptr+1
    stz sd_crc
    stz sd_crc+1
    rep #$10
    .i16
    ldy #0
loop:
    lda (memory_ptr),y
    eor sd_crc+1
    rep #$20
    .a16
    and #$00FF
    tax
    sep #$20
    .a8
    lda sd_crc
    eor crc16_table+$100,x
    sta sd_crc+1
    lda crc16_table,x
    sta sd_crc
    iny
    cpy #512
    bne loop
    sep #$10
    .i8
    ldx sd_crc+1
    rts
.endproc

.proc _spi_exchange
    rep #$10
    .i16
    ldx #0
    pha
idle:
    lda SPI_CTRL
    bpl start
    dex
    bne idle
    pla
    bra timeout
start:
    pla
    ldx #0
    sta SPI_DATA
    ; Give BUSY time to rise before the first sample.
    .repeat 6
        nop
    .endrepeat
poll:
    lda SPI_CTRL
    bpl ready
    dex
    bne poll
timeout:
    sep #$10
    .i8
    lda #$FF
    tax
    rts
ready:
    sep #$10
    .i8
    lda SPI_DATA
    ldx #0
    rts
.endproc

.proc _display_init
    lda #0
    sta $F01300                ; use the standard text matrix
    sta $F01001                ; 640x480, 8x8 text
    sta $F01004                ; border off
    rep #$10
    .i16
    ldx #0
font:
    lda font_data,x
    sta $F02100,x
    inx
    cpx #95 * 8
    bne font
    sep #$10
    .i8
    lda #1
    sta $F01000                ; enable text
    jmp _display_clear
.endproc

.proc _display_clear
    stz screen_row
    stz screen_row+1
    stz screen_pos
    stz screen_pos+1
    rep #$10
    .i16
    ldx #0
clear:
    lda #$20
    sta TEXT,x
    lda #$70
    sta COLOR,x
    inx
    cpx #COLS * 60
    bne clear
    sep #$10
    .i8
    rts
.endproc

.proc _display_put
    rep #$10
    .i16
    ldx screen_pos
    sta TEXT,x
    inx
    stx screen_pos
    sep #$10
    .i8
    rts
.endproc

.proc _display_line_position
    lda screen_row
    ldx screen_row+1
    rts
.endproc

.proc _display_seek
    sta screen_pos
    stx screen_pos+1
    rts
.endproc

.proc _display_newline
    rep #$20
    .a16
    lda screen_row
    clc
    adc #COLS
    sta screen_row
    sta screen_pos
    sep #$20
    .a8
    rts
.endproc

.segment "RODATA"
; Display strings use printable ASCII. Leave other glyphs to the firmware.
font_data: .incbin "font.fnt", 32 * 8, 95 * 8

.segment "BSS"
crc16_table: .res 512
crc32_table: .res 1024
frame_now: .res 3          ; latest Timer 1 sample
frame_mark: .res 3         ; previous Timer 1 sample
frame_accum: .res 3        ; frames not yet counted as seconds
elapsed: .res 4            ; BCD seconds, minutes, hours
