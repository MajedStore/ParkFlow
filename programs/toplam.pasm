; 1 + 2 + ... + 5 toplamini hesaplar ve bellege yazar.
; Yalnizca ParkISA Base komutlari kullanir; iki mimaride de calisir.
        LDI  R1, 0          ; toplam = 0
        LDI  R2, 1          ; i = 1
        LDI  R3, 5          ; n = 5
dongu:  ADD  R1, R1, R2     ; toplam += i
        ADDI R2, R2, 1      ; i++
        CMP  R3, R2         ; n - i
        BGE  dongu          ; n >= i ise devam
        LDI  R4, 0x2000     ; Base'de veri alaninin baslangici
        STORE R1, [R4]      ; sonuc = 15
        HALT
