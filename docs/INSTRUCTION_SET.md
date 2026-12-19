# ParkISA Komut Seti

Bütün komutlar 32 bittir. Bit 31 en anlamlı bittir.

| Alan | Bitler |
|---|---|
| op | 31–26 |
| rd (CBxx'te ra) | 25–22 |
| rs1 (CBxx'te rb) | 21–18 |
| rs2 | 17–14 |
| rx (yalnızca CMIN) | 13–10 |
| imm18 / off18 | 17–0, işaretli |
| off26 | 25–0, işaretli |

## Biçimler

| Biçim | Dizilim | Yazım |
|---|---|---|
| N | op, 0×26 | `HALT` |
| R3 | op rd rs1 rs2, 0×14 | `ADD rd, rs1, rs2` |
| R2 | op rd rs1, 0×18 | `MOV rd, rs1` |
| C2 | op, 0×4, rs1 rs2, 0×14 | `CMP rs1, rs2` |
| I | op rd rs1 imm18 | `ADDI rd, rs1, imm` |
| LI | op rd, 0×4, imm18 | `LDI rd, imm` |
| M | op rd rs1 imm18 | `LOAD rd, [rs1+imm]` |
| MX | op rd rs1 imm18 | `LDX rd, [rs1*4+imm]` |
| J | op off26 | `BEQ etiket` |
| CB | op ra rb off18 | `CBLT ra, rb, etiket` |
| CM | op rd rs1 rs2 rx, 0×10 | `CMIN rd, rs1, rx, rs2` |

Ayrılmış bitler sıfır olmalıdır; değilse komut geçersizdir. `imm18` aralığı −131072…131071'dir. Dallanma ofseti kelime cinsindendir ve PC+4'e göredir.

## Bütün komutlar

Makine kodları çalışan assembler'ın çıktısıdır. Döngüler öngetirmesiz maliyettir.

| Komut | Kod | Biçim | Anlam | Örnek | Makine kodu | Döngü |
|---|---|---|---|---|---|---|
| NOP | 0x00 | N | — | `NOP` | `0x00000000` | 2 |
| HALT | 0x01 | N | durdu ← 1 | `HALT` | `0x04000000` | 2 |
| ADD | 0x02 | R3 | rd ← rs1 + rs2 | `ADD R1, R2, R3` | `0x0848C000` | 4 |
| SUB | 0x03 | R3 | rd ← rs1 − rs2 | `SUB R1, R2, R3` | `0x0C48C000` | 4 |
| AND | 0x04 | R3 | rd ← rs1 & rs2 | `AND R1, R2, R3` | `0x1048C000` | 4 |
| OR | 0x05 | R3 | rd ← rs1 &#124; rs2 | `OR R1, R2, R3` | `0x1448C000` | 4 |
| XOR | 0x06 | R3 | rd ← rs1 ^ rs2 | `XOR R1, R2, R3` | `0x1848C000` | 4 |
| NOT | 0x07 | R2 | rd ← ~rs1 | `NOT R1, R2` | `0x1C480000` | 4 |
| SHL | 0x08 | R3 | rd ← rs1 << (rs2 & 31) | `SHL R1, R2, R3` | `0x2048C000` | 4 |
| SHR | 0x09 | R3 | rd ← rs1 >> (rs2 & 31) (işaretsiz) | `SHR R1, R2, R3` | `0x2448C000` | 4 |
| ADDI | 0x0A | I | rd ← rs1 + imm18 | `ADDI R1, R1, 1` | `0x28440001` | 4 |
| ANDI | 0x0B | I | rd ← rs1 & imm18 | `ANDI R1, R2, 255` | `0x2C4800FF` | 4 |
| SHLI | 0x0C | I | rd ← rs1 << (imm18 & 31) | `SHLI R1, R2, 2` | `0x30480002` | 4 |
| SHRI | 0x0D | I | rd ← rs1 >> (imm18 & 31) | `SHRI R1, R2, 16` | `0x34480010` | 4 |
| MOV | 0x0E | R2 | rd ← rs1 | `MOV R1, R2` | `0x38480000` | 4 |
| LDI | 0x0F | LI | rd ← imm18 | `LDI R1, 42` | `0x3C40002A` | 4 |
| LOAD | 0x10 | M | rd ← MEM[rs1 + imm18] | `LOAD R1, [R2+16]` | `0x40480010` | 5 |
| STORE | 0x11 | M | MEM[rs1 + imm18] ← rd | `STORE R1, [R2+16]` | `0x44480010` | 4 |
| CMP | 0x12 | C2 | Z,N,V ← bayraklar(rs1 − rs2) | `CMP R1, R2` | `0x48048000` | 3 |
| JMP | 0x13 | J | PC ← PC + 4 + off26·4 | `JMP dongu` | `0x4C000001` | 3 |
| BEQ | 0x14 | J | Z=1 ise PC ← PC + 4 + off26·4 | `BEQ esit` | `0x50000001` | 3 |
| BNE | 0x15 | J | Z=0 ise PC ← PC + 4 + off26·4 | `BNE farkli` | `0x54000001` | 3 |
| BLT | 0x16 | J | N≠V ise PC ← PC + 4 + off26·4 | `BLT kucuk` | `0x58000001` | 3 |
| BGE | 0x17 | J | N=V ise PC ← PC + 4 + off26·4 | `BGE son` | `0x5C000001` | 3 |
| **LDX** (özel) | 0x20 | MX | rd ← MEM[rs1·4 + imm18] | `LDX R1, [R2*4+64]` | `0x80480040` | 5 |
| **STX** (özel) | 0x21 | MX | MEM[rs1·4 + imm18] ← rd | `STX R1, [R2*4+64]` | `0x84480040` | 4 |
| **CBEQ** (özel) | 0x22 | CB | ra = rb ise PC ← PC + 4 + off18·4 | `CBEQ R1, R2, esit` | `0x88480001` | 3 |
| **CBNE** (özel) | 0x23 | CB | ra ≠ rb ise PC ← PC + 4 + off18·4 | `CBNE R1, R0, atla` | `0x8C400001` | 3 |
| **CBLT** (özel) | 0x24 | CB | ra < rb ise PC ← PC + 4 + off18·4 | `CBLT R1, R2, dongu` | `0x90480001` | 3 |
| **CBGE** (özel) | 0x25 | CB | ra ≥ rb ise PC ← PC + 4 + off18·4 | `CBGE R1, R2, son` | `0x94480001` | 3 |
| **CMIN** (özel) | 0x26 | CM | rs1 < rd ise { rd ← rs1; rx ← rs2 } | `CMIN R5, R7, R6, R4` | `0x995D1800` | 3 / 5 |
| **BTEST** (özel) | 0x27 | R3 | rd ← (rs1 >> (rs2 & 31)) & 1 | `BTEST R1, R2, R3` | `0x9C48C000` | 4 |

## Elle kodlama

**`ADDI R2, R2, 1`**

```
op=0x0A  rd=2   rs1=2  imm18=1
001010   0010   0010   000000000000000001
0010 1000 1000 1000 0000 0000 0000 0001 = 0x28880001
```

**`BGE dongu`**, komut 0x0018'de, hedef 0x000C'de:

```
ofset = (0x0C - (0x18 + 4)) / 4 = -16 / 4 = -4
op=0x17  off26=-4
010111   11111111111111111111111100 = 0x5FFFFFFC
```

**`CMIN R5, R7, R6, R4`** (yazım sırası rd, rs1, rx, rs2; kodlama sırası rd, rs1, rs2, rx):

```
op=0x26  rd=5   rs1=7  rs2=4  rx=6   ayrılmış
100110   0101   0111   0100   0110   0000000000 = 0x995D1800
```

## Özel komutlar

Beş fikir, sekiz işlem kodu. Hiçbiri "en yakın yeri bul" gibi algoritmayı gizleyen bir komut değildir; her biri en fazla bir ALU işlemi ve bir bellek erişimi yapar.

### LDX, STX (0x20, 0x21): ölçekli indeksli erişim

- **Anlam:** adres = rs1 × 4 + imm18; LDX okur, STX yazar.
- **Yazmaçlar:** LDX rs1 okur, rd yazar. STX rs1 ve rd okur.
- **ALU ve kontrol:** toplama; ALUSrcA = A×4, ALUSrcB = IMM; LDX'te MemRead, RegWrite, WBSel=MEM; STX'te MemWrite.
- **Bellek:** bir veri erişimi. **Döngü:** 5 ve 4.
- **Base karşılığı:** `SHLI t, i, 2` + `LOAD/STORE [t+taban]`, 9 ve 8 döngü.
- **Neden:** `dist[i]`, `vis[i]`, `adjStart[u]` erişimleri programın en sık işidir. Bir geçici yazmaç da boşalır.
- **Sınır:** yalnızca 4 baytlık eleman; dizi tabanı derleme anında bilinmeli ve 18 bite sığmalı.

### CBEQ, CBNE, CBLT, CBGE (0x22–0x25): kaynaşık karşılaştırma ve dallanma

- **Anlam:** ra ile rb karşılaştırılır, koşul sağlanırsa dallanılır. Karşılaştırma işaretlidir.
- **Yazmaçlar:** iki okuma, yazma yok. Z, N, V **değişmez**.
- **ALU ve kontrol:** çıkarma; koşul durum yazmacından değil doğrudan ALU çıkışından alınır; Branch, PCSrc.
- **Bellek:** yok. **Döngü:** 3.
- **Base karşılığı:** `CMP` + `Bxx`, 6 döngü.
- **Sınır:** menzil 26 bit yerine 18 bit ofset.
- **Taşma:** koşul, CMP ile aynı Z, N, V değerlerinden hesaplanır (CBLT: N ≠ V, CBGE: N = V); `INT32_MIN` ile `1` karşılaştırılırken fark taşsa da sonuç doğrudur.

### CMIN (0x26): koşullu en küçük güncelleme

- **Anlam:** rs1 < rd ise rd ← rs1 ve rx ← rs2. Eşitlikte değişiklik yok; küçük numaralı yerin seçilmesi buna dayanır.
- **Yazmaçlar:** rs1, rd okunur; güncellemede ayrıca rs2 okunur, rd ve rx yazılır.
- **ALU ve kontrol:** çıkarma; WB'de WBSel=REGA, WB2'de WBSel=REGC.
- **Bellek:** yok. **Döngü:** 3 ya da 5.
- **Base karşılığı:** `CMP, BGE, MOV, MOV`: güncelleme varsa 14, yoksa 6 döngü.
- **Sınır:** süre veriye bağlıdır; yalnızca "küçükse" koşulu vardır.

### BTEST (0x27): bit sınama

- **Anlam:** rd ← (rs1 >> (rs2 mod 32)) & 1.
- **Yazmaçlar:** iki okuma, bir yazma. **ALU:** BITX işlemi. **Bellek:** yok. **Döngü:** 4.
- **Base karşılığı:** `SHR` + `ANDI`, 8 döngü.
- **Neden:** doluluk bilgisi 32 yer/kelime olarak paketlenince tek yerin durumunu okumak için.
- **Sınır:** ölçülen katkısı küçüktür (%0,9), çünkü yer taraması toplam işin küçük bölümüdür. Bit yazan eşi yoktur.

## Assembler kuralları

`;` veya `#` açıklama başlatır, etiket `ad:` biçimindedir, sayılar onluk, `0x` ya da negatif olabilir. Hata iletisi satır numarası içerir. Deneme: `build\parkflow.exe asm programs\toplam.pasm` ya da arayüzde İşlemci simülasyonu → Kendi assembly programını dene.
