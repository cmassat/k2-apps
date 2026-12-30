; The inner loops, for fast.h, which has the description. fast.c is the same in C.
;
; Data is near: in the bank that C keeps in DBR. Registers are 16-bit but where sep is.
              .extern _Dp, fast_bits, fast_edge, fast_out

LINE:         .equ    4000 + 16
ROW:          .equ    2600 + 24

              .section znear, bss
              .public fast_row, fast_line, fast_sums, fast_two0, fast_two1, fast_pair
              .public fast_width, fast_count, fast_plane, fast_masked, fast_opaque
              .public fast_ink, fast_left, fast_wide, fast_shift
              .public fast_color_too, fast_bit, fast_from, fast_step, fast_to
              .public fast_reds, fast_greens, fast_blues, fast_greys
fast_row:     .space  ROW
fast_line:    .space  LINE
fast_sums:    .space  2 * 320
fast_two0:    .space  2 * 256       ; by ink (3 bits), white or clear around it (1), pixels (4)
fast_two1:    .space  2 * 256
fast_pair:    .space  2 * 0x710     ; the light of two dots, by both
fast_width:   .space  2
fast_count:   .space  2
fast_plane:   .space  2
fast_masked:  .space  2
fast_opaque:  .space  2
fast_ink:     .space  2
fast_left:    .space  2
fast_wide:    .space  2
fast_shift:   .space  2
fast_color_too: .space 2
fast_bit:     .space  2
fast_from:    .space  2
fast_step:    .space  2
fast_to:      .space  2
fast_reds:    .space  30
fast_greens:  .space  30
fast_blues:   .space  30
fast_greys:   .space  30
at:           .space  2
table:        .space  2             ; in fast_two: 32 bytes for each ink and surrounding
use:          .space  2             ; the same, for this byte
bits:         .space  6             ; red, blue, yellow, mask; and what is read with the last
color:        .space  2
now:          .space  2
end:          .space  2
part:         .space  2
sum:          .space  2
red:          .space  2
green:        .space  2
blue:         .space  2
read:         .space  2             ; unpacking: how far in the block, and in what is made
made:         .space  2
token:        .space  2
bank:         .space  2

; void fast_white(void)
              .section farcode, text
              .public fast_white
fast_white:   lda     .near fast_width
              clc
              adc     ##15
              and     ##0xfff0
              beq     white_done
white_loop:   sec
              sbc     ##16
              tax
              stz     .near (fast_row+0),x
              stz     .near (fast_row+2),x
              stz     .near (fast_row+4),x
              stz     .near (fast_row+6),x
              stz     .near (fast_row+8),x
              stz     .near (fast_row+10),x
              stz     .near (fast_row+12),x
              stz     .near (fast_row+14),x
              txa
              bne     white_loop
white_done:   rtl

; void fast_mono(void)
              .section farcode, text
              .public fast_mono
fast_mono:    lda     long:fast_bits
              sta     dp:.tiny _Dp
              clc
              adc     .near fast_plane
              sta     dp:.tiny (_Dp+4)
              lda     long:(fast_bits+2)
              sta     dp:.tiny (_Dp+2)
              adc     ##0
              sta     dp:.tiny (_Dp+6)
              lda     .near fast_ink
              asl     a
              ora     .near fast_opaque
              asl     a
              asl     a
              asl     a
              asl     a
              asl     a
              sta     .near table
              sta     .near use
              ldx     ##0
              ldy     ##0
mono_byte:    lda     .near fast_masked
              beq     mono_plain
              lda     .near table
              sta     .near use
              lda     [.tiny (_Dp+4)],y
              and     ##255
              beq     mono_plain
              cmp     ##255
              bne     mono_mixed
              lda     .near table
              ora     ##32          ; white around it
              sta     .near use
mono_plain:   sty     .near at
              lda     [.tiny _Dp],y
              and     ##255
              beq     mono_none
              cmp     ##255
              beq     mono_all
              sta     .near bits
              and     ##0xf0
              lsr     a
              lsr     a
              lsr     a
              ora     .near use
              tay
              lda     .near fast_two0,y
              sta     .near (fast_line+0),x
              lda     .near fast_two1,y
              sta     .near (fast_line+2),x
              lda     .near bits
              and     ##0x0f
              asl     a
              ora     .near use
              tay
              lda     .near fast_two0,y
              sta     .near (fast_line+4),x
              lda     .near fast_two1,y
              bra     mono_last
mono_all:     lda     .near use
              ora     ##30
              bra     mono_same
mono_none:    lda     .near use
mono_same:    tay
              lda     .near fast_two0,y
              sta     .near (fast_line+0),x
              sta     .near (fast_line+2),x
              sta     .near (fast_line+4),x
mono_last:    sta     .near (fast_line+6),x
              txa
              clc
              adc     ##8
              tax
              ldy     .near at
mono_next:    iny
              cpy     .near fast_count
              bcs     mono_done
              jmp     .kbank mono_byte
mono_done:    rtl

mono_mixed:   sta     .near (bits+1)    ; the mask
              sep     #0x20
              lda     [.tiny _Dp],y
              sta     .near bits
              sty     .near at
              ldy     ##8
mono_bit:     asl     .near bits
              bcs     mono_ink
              lda     #0
              asl     .near (bits+1)
              bcs     mono_put
              lda     #0xff
              bra     mono_put
mono_ink:     asl     .near (bits+1)
              lda     .near fast_ink
mono_put:     sta     .near fast_line,x
              inx
              dey
              bne     mono_bit
              rep     #0x20
              ldy     .near at
              bra     mono_next

; void fast_color(void)
              .section farcode, text
              .public fast_color
fast_color:   lda     long:fast_bits
              sta     dp:.tiny _Dp
              lda     long:(fast_bits+2)
              sta     dp:.tiny (_Dp+2)
              ldx     ##0
              ldy     ##0
color_byte:   sty     .near at
              lda     [.tiny _Dp],y
              sta     .near bits
              tya
              clc
              adc     .near fast_plane
              tay
              lda     [.tiny _Dp],y
              sta     .near (bits+1)
              tya
              clc
              adc     .near fast_plane
              tay
              lda     [.tiny _Dp],y
              sta     .near (bits+2)
              lda     .near fast_opaque
              beq     color_mask
              lda     ##255
              bra     color_have
color_mask:   lda     .near fast_masked
              beq     color_have
              tya
              clc
              adc     .near fast_plane
              tay
              lda     [.tiny _Dp],y
color_have:   sta     .near (bits+3)

              sep     #0x20         ; eight of one colour?
              lda     .near bits
              inc     a
              cmp     #2
              bcs     color_mixed
              lda     .near (bits+1)
              inc     a
              cmp     #2
              bcs     color_mixed
              lda     .near (bits+2)
              inc     a
              cmp     #2
              bcs     color_mixed
              lda     .near bits
              and     #4
              sta     .near color
              lda     .near (bits+1)
              and     #2
              tsb     .near color
              lda     .near (bits+2)
              and     #1
              ora     .near color
              bne     color_same
              lda     .near (bits+3)
              beq     color_clear
              cmp     #255
              bne     color_mixed
              lda     #0
              bra     color_same
color_clear:  lda     #255
color_same:   sta     .near (fast_line+0),x
              sta     .near (fast_line+1),x
              sta     .near (fast_line+2),x
              sta     .near (fast_line+3),x
              sta     .near (fast_line+4),x
              sta     .near (fast_line+5),x
              sta     .near (fast_line+6),x
              sta     .near (fast_line+7),x
              rep     #0x20
              txa
              clc
              adc     ##8
              tax
color_next:   ldy     .near at
              iny
              cpy     .near fast_count
              bcs     color_done
              jmp     .kbank color_byte
color_done:   rtl

color_mixed:  ldy     ##8
color_bit:    lda     #0
              asl     .near bits
              rol     a
              asl     .near (bits+1)
              rol     a
              asl     .near (bits+2)
              rol     a
              asl     .near (bits+3)    ; leaves A
              bcs     color_put
              cmp     #0
              bne     color_put
              lda     #255
color_put:    sta     .near fast_line,x
              inx
              dey
              bne     color_bit
              rep     #0x20
              bra     color_next

; void fast_runs(void)
              .section farcode, text
              .public fast_runs
fast_runs:    lda     long:fast_edge
              sta     dp:.tiny _Dp
              lda     long:(fast_edge+2)
              sta     dp:.tiny (_Dp+2)
              lda     [.tiny _Dp]
              clc
              adc     .near fast_left
              sta     .near now
              ldx     ##0
              sep     #0x20
run:          lda     .near fast_line,x
              cmp     #0xfe
              beq     runs_done
run_scan:     inx
              cmp     .near fast_line,x
              beq     run_scan
              sta     .near color
              sta     .near (color+1)
              rep     #0x20
              txa
              asl     a
              tay
              lda     [.tiny _Dp],y
              clc
              adc     .near fast_left
              sta     .near end
              ldy     .near now
              sta     .near now
              lda     .near color
              cmp     ##0xffff
              beq     run_over      ; clear
              tya
              clc
              adc     ##16
              cmp     .near end
              bcc     run_long
              beq     run_long
run_short:    lda     .near color
              sep     #0x20
              cpy     .near end
              bcs     run_next
run_dot:      sta     .near fast_row,y
              iny
              cpy     .near end
              bcc     run_dot
run_next:     bra     run
run_over:     sep     #0x20
              bra     run
runs_done:    rep     #0x20
              rtl

run_long:     sta     .near part            ; where 16 more end
              lda     .near color
              sta     .near (fast_row+0),y
              sta     .near (fast_row+2),y
              sta     .near (fast_row+4),y
              sta     .near (fast_row+6),y
              sta     .near (fast_row+8),y
              sta     .near (fast_row+10),y
              sta     .near (fast_row+12),y
              sta     .near (fast_row+14),y
              ldy     .near part
              tya
              clc
              adc     ##16
              cmp     .near end
              bcc     run_long
              beq     run_long
              bra     run_short

; void fast_sum(void)
              .section farcode, text
              .public fast_sum
fast_sum:     lda     .near fast_wide
              asl     a
              sta     .near end
              ldx     ##0
              stz     .near at
sum_loop:     lda     .near fast_row,x
              ora     .near (fast_row+1),x
              beq     sum_white
              lda     .near fast_row,x
              asl     a
              tay
              lda     .near fast_pair,y
              sta     .near sum
              lda     .near (fast_row+2),x
              and     ##255
              asl     a
              tay
              lda     .near fast_pair,y     ; with a white one
              sec
              sbc     ##0x0c63
              clc
              adc     .near sum
              bra     sum_add
sum_white:    lda     ##0x2529              ; RGB(9, 9, 9)
              clc
sum_add:      ldy     .near at
              adc     .near fast_sums,y
              sta     .near fast_sums,y
              inx
              inx
              inx
              iny
              iny
              sty     .near at
              cpy     .near end
              bcc     sum_loop
              rtl

; void fast_put(void)
              .section farcode, text
              .public fast_put
fast_put:     lda     long:fast_out
              sta     dp:.tiny _Dp
              lda     long:(fast_out+2)
              sta     dp:.tiny (_Dp+2)
              ldy     ##0
put_loop:     tya
              asl     a
              tax
              lda     .near fast_sums,x
              stz     .near fast_sums,x
              cmp     ##0x6f7b              ; ALL_WHITE
              beq     put_white
              sta     .near sum
              and     ##31
              sta     .near blue
              lda     .near (sum+1)
              and     ##0x7c
              lsr     a
              lsr     a
              sta     .near red
              lda     .near sum
              lsr     a
              lsr     a
              lsr     a
              lsr     a
              lsr     a
              and     ##31
              cmp     .near red
              bne     put_color
              cmp     .near blue
              bne     put_color
              tax
              lda     .near fast_greys,x
              bra     put_it
put_color:    tax
              lda     .near fast_greens,x
              ldx     .near red
              clc
              adc     .near fast_reds,x
              ldx     .near blue
              clc
              adc     .near fast_blues,x
              bra     put_it
put_white:    lda     .near (fast_greys+27)
put_it:       sep     #0x20
              sta     [.tiny _Dp],y
              rep     #0x20
              iny
              cpy     .near fast_wide
              bcc     put_loop
              rtl

; void fast_unpack(void)
; _Dp points so that the same Y is good for what is copied and, from _Dp+4, for where to.
              .section farcode, text
              .public fast_unpack
fast_unpack:  lda     long:fast_out
              sta     dp:.tiny (_Dp+4)
              lda     long:(fast_out+2)
              sta     dp:.tiny (_Dp+6)
              stz     .near read
              stz     .near made
unpack_token: lda     long:fast_bits
              sta     dp:.tiny _Dp
              lda     long:(fast_bits+2)
              sta     dp:.tiny (_Dp+2)
              ldy     .near read
              lda     [.tiny _Dp],y
              iny
              and     ##255
              sta     .near token
              lsr     a
              lsr     a
              lsr     a
              lsr     a
              beq     unpack_old
              cmp     ##15
              bne     unpack_new
unpack_more:  sta     .near part
              lda     [.tiny _Dp],y
              iny
              and     ##255
              cmp     ##255
              bne     unpack_last
              clc
              adc     .near part
              bra     unpack_more
unpack_last:  clc
              adc     .near part
unpack_new:   sta     .near part            ; so many from the block
              tya
              clc
              adc     dp:.tiny _Dp
              tax
              lda     ##0
              adc     dp:.tiny (_Dp+2)
              sta     .near bank
              tya
              clc
              adc     .near part
              sta     .near read
              txa
              sec
              sbc     .near made
              sta     dp:.tiny _Dp
              lda     .near bank
              sbc     ##0
              sta     dp:.tiny (_Dp+2)
              ldy     .near made
              lda     .near part
              lsr     a
              tax
              bcc     new_even
              sep     #0x20
              lda     [.tiny _Dp],y
              sta     [.tiny (_Dp+4)],y
              rep     #0x20
              iny
new_even:     txa
              beq     new_done
new_words:    lda     [.tiny _Dp],y
              sta     [.tiny (_Dp+4)],y
              iny
              iny
              dex
              bne     new_words
new_done:     sty     .near made
              cpy     .near fast_count
              bcc     unpack_match
              rtl
unpack_match: lda     long:fast_bits
              sta     dp:.tiny _Dp
              lda     long:(fast_bits+2)
              sta     dp:.tiny (_Dp+2)
              ldy     .near read
unpack_old:   lda     [.tiny _Dp],y
              iny
              iny
              tax                           ; how far back
              lda     .near token
              and     ##15
              cmp     ##15
              bne     old_have
old_more:     sta     .near part
              lda     [.tiny _Dp],y
              iny
              and     ##255
              cmp     ##255
              bne     old_last
              clc
              adc     .near part
              bra     old_more
old_last:     clc
              adc     .near part
old_have:     clc
              adc     ##4
              sta     .near part
              sty     .near read
              stx     .near bank
              lda     dp:.tiny (_Dp+4)
              sec
              sbc     .near bank
              sta     dp:.tiny _Dp
              lda     dp:.tiny (_Dp+6)
              sbc     ##0
              sta     dp:.tiny (_Dp+2)
              ldy     .near made
              cpx     ##1
              beq     old_same
              lda     .near part
              lsr     a
              tax
              bcc     old_words
              sep     #0x20
              lda     [.tiny _Dp],y
              sta     [.tiny (_Dp+4)],y
              rep     #0x20
              iny
old_words:    lda     [.tiny _Dp],y
              sta     [.tiny (_Dp+4)],y
              iny
              iny
              dex
              bne     old_words
old_done:     sty     .near made
              cpy     .near fast_count
              bcs     unpack_done
              jmp     .kbank unpack_token
unpack_done:  rtl

old_same:     lda     [.tiny _Dp],y         ; one byte again and again
              sep     #0x20
              ldx     .near part
same_byte:    sta     [.tiny (_Dp+4)],y
              iny
              dex
              bne     same_byte
              rep     #0x20
              bra     old_done

; void fast_or(void)
              .section farcode, text
              .public fast_or
fast_or:      lda     long:fast_bits
              sta     dp:.tiny _Dp
              lda     long:(fast_bits+2)
              sta     dp:.tiny (_Dp+2)
              lda     long:fast_out
              sta     dp:.tiny (_Dp+4)
              lda     long:(fast_out+2)
              sta     dp:.tiny (_Dp+6)
              lda     .near fast_count
              inc     a
              lsr     a
              beq     or_done
              tax                           ; words
              ldy     ##0
              lda     .near fast_shift
              beq     or_plain
              bmi     or_left
              cmp     ##1
              beq     or_right
              lda     dp:.tiny _Dp          ; from the byte before
              bne     or_low
              dec     dp:.tiny (_Dp+2)
or_low:       dec     dp:.tiny _Dp
              txa
              asl     a
              sta     .near end
or_byte:      lda     [.tiny _Dp],y
              xba
              ldx     .near fast_shift
or_shift:     lsr     a
              dex
              bne     or_shift
              and     ##255
              ora     [.tiny (_Dp+4)],y
              sta     [.tiny (_Dp+4)],y
              iny
              cpy     .near end
              bcc     or_byte
or_done:      rtl

or_plain:     lda     [.tiny _Dp],y
              ora     [.tiny (_Dp+4)],y
              sta     [.tiny (_Dp+4)],y
              iny
              iny
              dex
              bne     or_plain
              rtl

or_right:     clc                           ; the carry goes from word to word
right_word:   lda     [.tiny _Dp],y
              xba
              ror     a
              xba
              ora     [.tiny (_Dp+4)],y
              sta     [.tiny (_Dp+4)],y
              iny
              iny
              dex
              bne     right_word
              rtl

or_left:      txa
              asl     a
              tay
              clc
left_word:    dey
              dey
              lda     [.tiny _Dp],y
              xba
              rol     a
              xba
              ora     [.tiny (_Dp+4)],y
              sta     [.tiny (_Dp+4)],y
              dex
              bne     left_word
              rtl

; void fast_column(void)
; Words are read and written, though bytes are meant: the next pixel mends the one after.
              .section farcode, text
              .public fast_column
fast_column:  lda     long:fast_bits
              sta     dp:.tiny _Dp
              lda     long:(fast_bits+2)
              sta     dp:.tiny (_Dp+2)
              lda     .near fast_plane      ; the mask, or with three planes the last of them
              ldy     .near fast_color_too
              beq     column_far
              asl     a
column_far:   clc
              adc     dp:.tiny _Dp
              sta     dp:.tiny (_Dp+4)
              lda     dp:.tiny (_Dp+2)
              adc     ##0
              sta     dp:.tiny (_Dp+6)
              lda     .near fast_count
              sta     .near part
              ldx     .near fast_to
              cpy     ##0
              bne     column_color
              ldy     .near fast_from
column_mono:  lda     [.tiny _Dp],y
              and     .near fast_bit
              bne     mono_is_ink
              lda     .near fast_opaque
              bne     mono_is_white
              lda     .near fast_masked
              beq     mono_is_clear
              lda     [.tiny (_Dp+4)],y
              and     .near fast_bit
              bne     mono_is_white
mono_is_clear: lda    ##255
              bra     mono_is
mono_is_white: lda    ##0
              bra     mono_is
mono_is_ink:  lda     .near fast_ink
mono_is:      sta     .near fast_line,x
              inx
              tya
              clc
              adc     .near fast_step
              tay
              dec     .near part
              bne     column_mono
              rtl

column_color: lda     .near fast_step
              sec
              sbc     .near fast_plane
              sta     .near sum
              ldy     .near fast_from
color_pixel:  stz     .near color
              lda     [.tiny _Dp],y
              and     .near fast_bit
              beq     no_red
              lda     ##4
              sta     .near color
no_red:       lda     [.tiny (_Dp+4)],y
              and     .near fast_bit
              beq     no_yellow
              inc     .near color
no_yellow:    tya
              clc
              adc     .near fast_plane
              tay
              lda     [.tiny _Dp],y
              and     .near fast_bit
              beq     no_blue
              lda     .near color
              ora     ##2
              bra     color_is
no_blue:      lda     .near color
              bne     color_is
              lda     .near fast_opaque
              bne     color_white
              lda     .near fast_masked
              beq     color_none
              lda     [.tiny (_Dp+4)],y
              and     .near fast_bit
              bne     color_white
color_none:   lda     ##255
              bra     color_is
color_white:  lda     ##0
color_is:     sta     .near fast_line,x
              inx
              tya
              clc
              adc     .near sum
              tay
              dec     .near part
              bne     color_pixel
              rtl

; void fast_flip(void)
              .section farcode, text
              .public fast_flip
fast_flip:    ldy     .near fast_count
              tya
              lsr     a
              beq     flip_done
              sta     .near part
              ldx     ##0
              dey
              sep     #0x20
flip_pixel:   lda     .near fast_line,x
              pha
              lda     .near fast_line,y
              sta     .near fast_line,x
              pla
              sta     .near fast_line,y
              inx
              dey
              cpx     .near part
              bcc     flip_pixel
              rep     #0x20
flip_done:    rtl

; unsigned fast_run(unsigned x)
              .section farcode, text
              .public fast_run
fast_run:     tax
              sep     #0x20
              lda     .near fast_row,x
run_on:       inx
              cmp     .near fast_row,x
              beq     run_on
              rep     #0x20
              txa
              rtl
