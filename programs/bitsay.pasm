; Paketli doluluk kelimesinde bos (1) bitleri sayar (Enhanced: BTEST).
        LDI  R1, 0xB5       ; 1011 0101 -> 5 bos yer
        LDI  R2, 0          ; bit numarasi
        LDI  R3, 8
        LDI  R4, 0          ; sayac
dongu:  BTEST R5, R1, R2
        ADD  R4, R4, R5
        ADDI R2, R2, 1
        CBLT R2, R3, dongu
        STORE R4, [R0]      ; 5
        HALT
