; Position-independent code copied to $1FFF00. The C validator checks every
; segment before calling here. After the first byte is copied this code may
; no longer use any File Manager code, data or stack frames.
              .cpu "65816"
              .autsiz
              * = $1fff00

hdr           = $40
dst           = $44
src           = $48
remaining           = $4c
width         = $50

pgz_handoff:
              sei
              cld
              rep     #$30
              lda     #0
              tcd

next_block:
              rep     #$20
              lda     [hdr]
              sta     dst
              ldy     #2
              lda     [hdr],y
              and     #$00ff
              sta     dst+2
              ldy     width
              lda     [hdr],y
              sta     remaining
              iny
              iny
              lda     [hdr],y
              and     #$00ff
              sta     remaining+2
              ora     remaining
              beq     enter_program

              lda     width
              asl     a
              clc
              adc     hdr
              sta     src
              lda     hdr+2
              adc     #0
              sta     src+2

              lda     src
              clc
              adc     remaining
              sta     hdr
              lda     src+2
              adc     remaining+2
              sta     hdr+2

              sep     #$20
              ldy     #0
full_bank:
              lda     remaining+2
              beq     tail
copy_bank:
              lda     [src],y
              sta     [dst],y
              iny
              bne     copy_bank
              inc     src+2
              inc     dst+2
              dec     remaining+2
              bra     full_bank
tail:
              ldx     remaining
              beq     next_block
copy_tail:
              lda     [src],y
              sta     [dst],y
              iny
              dex
              bne     copy_tail
              bra     next_block

enter_program:
              ; Use a fresh bank-zero stack and data bank. Like FoenixMgr,
              ; enter low-bank programs in emulation, far entries in native.
              ldx     #$01ff
              txs
              sep     #$20
              lda     #0
              pha
              plb
              lda     dst+2
              bne     native_entry
              sec
              xce
              jmp     [dst]
native_entry:
              sep     #$30
              jmp     [dst]
