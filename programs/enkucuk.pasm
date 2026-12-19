; Dizinin en kucuk elemanini ve indeksini bulur (Enhanced: LDX, CMIN, CBLT).
        LDI  R1, 9
        STORE R1, [R0+0]
        LDI  R1, 4
        STORE R1, [R0+4]
        LDI  R1, 7
        STORE R1, [R0+8]
        LDI  R1, 2
        STORE R1, [R0+12]
        LDI  R5, 1000       ; en iyi deger
        LDI  R6, -1         ; en iyi indeks
        LDI  R4, 0          ; i
        LDI  R3, 4          ; eleman sayisi
dongu:  LDX  R7, [R4*4]     ; R7 = dizi[i]
        CMIN R5, R7, R6, R4 ; R7 < R5 ise R5 = R7, R6 = i
        ADDI R4, R4, 1
        CBLT R4, R3, dongu
        STORE R5, [R0+16]   ; 2
        STORE R6, [R0+20]   ; 3
        HALT
