;; Memory map for FreeDOS EDIT on Wildbits F256K2 (k2flat).
;; Uses unused graphics SRAM ($060000-$07FFFF) for extra code and built-in help,
;; since EDIT runs in native 80x60 text mode and does not use bitmap/sprite/tile RAM.
(define memories
  '((memory DirectPage (address (#x0100 . #x01ff)) (section registers ztiny))
    (memory Stack (address (#x1000 . #x1fff)) (section stack))
    (memory Boot (address (#x4000 . #x403f)) (section bootstub))
    (memory Low (address (#x4040 . #xbfff)) (section drvcode code))
    (memory Vector (address (#xfffc . #xfffd)) (section reset))
    ;; One memory per 64 KB bank so no function crosses a bank boundary.
    (memory Code1 (address (#x012000 . #x01ffff))
            (section farcode switch cfar chuge cdata data_init_table ihuge ifar inear idata))
    (memory Code2 (address (#x020000 . #x02ffff))
            (section farcode switch cfar chuge cdata data_init_table ihuge ifar inear idata))
    (memory Code3 (address (#x030000 . #x03ffff))
            (section farcode switch cfar chuge cdata data_init_table ihuge ifar inear idata))
    (memory Code4 (address (#x060000 . #x06ffff))
            (section farcode switch cfar chuge cdata data_init_table ihuge ifar inear idata))
    (memory Help (address (#x070000 . #x07ffff)) (section helpdata))
    ;; __near data: all in one bank, which C keeps in DBR
    (memory Near (address (#x108000 . #x10afff)) (section znear near))
    (memory Data (address (#x10b000 . #x17ffff))
            (section zhuge huge zfar far zdata data heap))
    (block stack (size #x1000))
    (block heap (size #x8000))
    (base-address _DirectPageStart DirectPage 0)
    (base-address _NearBaseAddress Near -32768)))
