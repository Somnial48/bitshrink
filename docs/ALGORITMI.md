# Algoritmii BitShrink, explicați pas cu pas

Material pentru raportul extins al proiectului de an (APA, UTM, Securitate Informațională). Descrie fiecare algoritm și fiecare transformare din BitShrink: ideea, pașii, un exemplu lucrat, complexitatea, când funcționează bine și când nu. Exemplele din secțiunile 2–6 sunt **ieșiri reale** ale codului din proiect, nu calcule făcute de mână.

Reguli care se aplică tuturor algoritmilor:

1. **Fără pierderi.** Orice comprimare este urmată de o decomprimare și de o verificare SHA-256 (`engine.run`). O arhivă se scrie doar dacă datele restaurate sunt identice, octet cu octet.
2. **Fără metoda greedy.** Niciun algoritm nu alege „cea mai lungă potrivire” doar pentru că e cea mai lungă. Deciziile de segmentare se iau prin programare dinamică sau prin drum minim într-un graf, cu costuri exacte în biți.
3. **Fără codare Huffman.** Biții se scriu fie cu coduri fixe (gamma Elias, câmpuri de lățime fixă), fie cu codare aritmetică. Interdicția se aplică și la export: PNG cu `compress_level=0`, ZIP cu `ZIP_STORED`, pachete `.dmg` și `.exe` necomprimate.

---

## Cuprins

1. [Noțiuni comune](#1-noțiuni-comune)
2. [Stocare (`store`)](#2-stocare-store)
3. [RLE-optim (`rle-opt`)](#3-rle-optim-rle-opt)
4. [LZW-FP (`lzw-fp`)](#4-lzw-fp-lzw-fp)
5. [LZ77-optim (`lz77-opt`)](#5-lz77-optim-lz77-opt)
6. [Codare aritmetică (`arith`)](#6-codare-aritmetică-arith)
7. [LZ-aritmetic (`lz-arith`)](#7-lz-aritmetic-lz-arith)
8. [Context mixing (`cm-mix`)](#8-context-mixing-cm-mix)
9. [SCA, algoritmul echipei (`sca`)](#9-sca-algoritmul-echipei-sca)
10. [Transformările reversibile](#10-transformările-reversibile)
11. [Cum alege programul algoritmul](#11-cum-alege-programul-algoritmul)
12. [Comparație și concluzii](#12-comparație-și-concluzii)
13. [Bibliografie](#13-bibliografie)

---

## 1. Noțiuni comune

### 1.1 Ce înseamnă „a comprima fără pierderi”

Un compresor fără pierderi este o pereche de funcții `C` (comprimare) și `D` (decomprimare) cu proprietatea `D(C(x)) = x` pentru orice șir de octeți `x`. Nicio funcție nu poate micșora *toate* fișierele: există 2ⁿ fișiere de n biți și mai puține fișiere mai scurte. Un compresor câștigă pe datele **redundante** (text, tabele, jurnale, imagini necomprimate) și pierde câțiva octeți pe datele care arată aleator (JPEG, MP4, ZIP). De aceea BitShrink are mereu o plasă de siguranță: dacă arhiva ar ieși mai mare decât originalul, se încearcă alte variante, iar la nevoie datele se **stochează** neschimbate (secțiunea 11).

### 1.2 Entropia și costul unui simbol

Dacă un simbol apare cu probabilitatea `p`, numărul minim de biți necesari pentru el este **−log₂ p** (Shannon, 1948).

| Probabilitate | Cost minim |
| ---: | ---: |
| 1/2 | 1 bit |
| 1/256 (octet complet aleator) | 8 biți |
| 0,99 | 0,0145 biți |

Ultimul rând explică de ce codarea aritmetică este importantă: un simbol aproape sigur costă o **fracțiune** de bit. Un cod Huffman dă fiecărui simbol un număr întreg de biți, deci cel puțin 1 bit chiar și pentru simbolul cu probabilitatea 0,99.

### 1.3 Două familii de idei

| Familie | Ideea | Algoritmi BitShrink |
| --- | --- | --- |
| **Dicționar / copiere** | o bucată care s-a mai văzut se înlocuiește cu o referință la apariția anterioară | `rle-opt`, `lzw-fp`, `lz77-opt`, `lz-arith` |
| **Statistică / predicție** | se prezice următorul simbol, iar codarea aritmetică plătește −log₂ p pentru simbolul real | `arith`, `cm-mix` |
| **Hibrid** | cele două concurează pentru fiecare poziție, iar un arbitru alege | `sca` |

### 1.4 De ce nu greedy: parsarea ca drum minim

„Parsarea” este împărțirea datelor în bucăți (literali, repetări, copieri, fraze). Metoda greedy alege la fiecare poziție cea mai lungă bucată posibilă și merge mai departe. Este rapidă, dar poate fi oricât de departe de optim: o alegere bună acum poate bloca o alegere mult mai bună imediat după.

BitShrink tratează parsarea ca pe o **problemă de drum minim**:

- fiecare poziție `i` din date (0 … n) este un **nod**;
- fiecare mod de a coda bucata `data[i..j)` este o **muchie** `i → j`, iar ponderea ei este numărul exact de biți pe care îl costă;
- arhiva este **drumul de cost minim** de la nodul 0 la nodul n.

Graful este aciclic (muchiile merg doar înainte), deci drumul minim se calculează într-o singură trecere, prin programare dinamică: `cost[j] = min(cost[i] + pondere(i → j))`. Astfel e garantat optimul pentru modelul de costuri ales (Schuegraf & Heaps, 1974; Ferragina, Nitto & Venturini, 2013).

### 1.5 Formatul arhivei `.bshk` (v3)

Toți algoritmii scriu în același format:

```
"BSHK" (4 octeți) | versiunea (1) | indicatori (1, ex. „are parolă”) | lungimea antetului (4) | antet JSON | date comprimate | etichetă (32)
```

- **Antetul JSON** conține algoritmul (`key` + parametri), lanțul de transformări, numele fișierului, lungimea originalului și SHA-256 al originalului. Câmpurile cu valoare implicită nu se mai scriu (`engine.compact_header`), iar cititorul le completează la loc.
- **Eticheta** este un SHA-256 peste toată arhiva, inclusiv antetul. Cu parolă, eticheta este un HMAC-SHA-256 cu cheie derivată prin scrypt: detectează și o falsificare deliberată, nu doar o coruperea accidentală. Parola nu criptează conținutul.
- **Decodorul nu are încredere în date.** Fiecare algoritm declară `max_decoded`, ieșirea maximă teoretic posibilă pentru o lungime dată a datelor comprimate. O arhivă care declară mai mult este refuzată înainte de decomprimare (protecție contra „bombelor” de decomprimare). Decodoarele C sunt testate prin fuzzing cu AddressSanitizer și UBSan (`native/fuzz_core.c`).

### 1.6 Implementare: Python ca referință, C pentru viteză

Fiecare algoritm are o implementare Python lizibilă (`bitshrink/algorithms/*.py`) și o implementare C (`native/bitshrink_core.c`). Pentru `rle-opt`, `lzw-fp`, `lz77-opt` și `arith`, fluxul de biți produs de C este **identic** cu cel produs de Python, iar testele verifică asta. Algoritmii mari (`lz-arith`, `cm-mix`, `sca`) există doar în C, fiindcă în Python ar fi de sute de ori mai lenți.

---

## 2. Stocare (`store`)

**Ideea.** Datele se copiază neschimbate. Nu e un compresor, ci **linia de bază**: orice alt algoritm trebuie să iasă sub ea, altfel nu merită folosit.

**Pași.**
1. Comprimare: ieșirea = intrarea.
2. Decomprimare: se verifică faptul că lungimea e cea declarată în antet, apoi ieșirea = intrarea.

**Când se folosește.** Pe fișierele deja comprimate (JPEG, MP4, ZIP, DOCX), unde orice model ar adăuga câțiva octeți. Pe 256 KiB aleatori, arhiva `store` are 100,1% din original: doar antetul și eticheta.

**Complexitate:** O(n) timp, O(1) memorie suplimentară.

---

## 3. RLE-optim (`rle-opt`)

Fișier: `bitshrink/algorithms/rle_opt.py`, C: secțiunea „RLE optim”.

### 3.1 Ideea

Run-Length Encoding înlocuiește un șir de octeți identici cu „de câte ori + care octet”. Formatul este cel din PackBits:

| Antet `h` | Semnificație | Cost |
| --- | --- | --- |
| `h < 128` | urmează `h + 1` octeți literali (1 … 128) | 1 + k octeți |
| `h ≥ 128` | următorul octet se repetă de `h − 128 + 2` ori (2 … 129) | 2 octeți |

### 3.2 De ce nu greedy

Un RLE greedy codează **orice** repetare imediat ce o vede. Pe `AABAABAAB` produce `[AA][B][AA][B][AA][B]`, adică 3 × (2 + 2) = **12 octeți**, mai mult decât cei 9 originali. Un singur bloc literal ar costa doar 1 + 9 = 10 octeți. RLE-optim alege **segmentarea cu cost total minim** pe tot fișierul.

### 3.3 Algoritmul (programare dinamică de la dreapta la stânga)

Fie `cost[i]` = numărul minim de octeți pentru a coda sufixul `data[i..n)`, cu `cost[n] = 0`, și `run[i]` = câți octeți identici încep la poziția `i`.

```
cost[i] = min(  1 + min_{k=1..128}   ( k + cost[i+k] ),          // bloc literal de k octeți
                2 + min_{k=2..run[i]} ( cost[i+k] )   )          // bloc de repetare de k octeți
```

**Pașii:**
1. Se calculează `run[i]` de la dreapta la stânga: `run[i] = run[i+1] + 1` dacă `data[i] = data[i+1]`, altfel 1.
2. Pentru `i = n−1 … 0` se calculează `cost[i]` după formula de mai sus și se reține alegerea (tipul blocului și lungimea `k`).
3. Cele două minime sunt **minime pe ferestre glisante** (128 și 129 de poziții). Cu o coadă monotonă (deque) fiecare se calculează în O(1) amortizat, deci totul este **O(n)**, nu O(128·n).
4. Se pornește de la `i = 0` și se urmează alegerile reținute, scriind blocurile.

**Decodorul:** citește un antet; dacă `h < 128`, copiază `h + 1` octeți; altfel repetă următorul octet de `h − 126` ori. Se oprește cu eroare dacă un bloc e trunchiat sau dacă ieșirea depășește lungimea declarată.

### 3.4 Exemplu real

Intrare: `AAAAAAABCDAAB` (13 octeți).

| Pas | Bloc ales | Octeți scriși |
| --- | --- | --- |
| poziția 0 | repetare: `A` × 7 | `85 41` (0x85 = 128 + 5 → 5 + 2 = 7 repetări) |
| poziția 7 | literal de 6 octeți `BCDAAB` | `05 42 43 44 41 41 42` |

Rezultat: **9 octeți** în loc de 13. Perechea `AA` de la poziția 10 *nu* a fost codată ca repetare: ar fi rupt blocul literal în trei bucăți: `BCD` (1 + 3) + repetarea `AA` (2) + `B` (1 + 1) = 8 octeți, față de 7 pentru un singur bloc literal. Programarea dinamică vede acest lucru, iar un algoritm greedy nu.

### 3.5 Când e bun

Imagini cu zone uniforme, fișiere binare cu umplutură de zerouri. Pe text sau pe date obișnuite RLE nu ajută (100–101% din original), dar datorită optimului nu poate depăși originalul cu mai mult de 1 octet la 128.

**Complexitate:** O(n) timp, O(n) memorie.

---

## 4. LZW-FP (`lzw-fp`)

Fișier: `bitshrink/algorithms/lzw_fp.py`, C: secțiunea „LZW-FP”.

### 4.1 Ideea LZW (Welch, 1984)

LZW construiește un **dicționar de fraze** din datele deja văzute, fără să-l transmită: decodorul îl reconstruiește identic din codurile primite.

- La început, dicționarul are cele 256 de fraze de un octet (codurile 0 … 255).
- Se scrie codul unei fraze din dicționar. După fiecare frază, în dicționar intră **fraza anterioară + primul octet al frazei curente**.
- Codurile au lățime variabilă: `max(8, ⌈log₂(mărimea dicționarului)⌉)` biți, până la `max_bits` (implicit 16, adică 65.536 de fraze).

### 4.2 De ce nu greedy: flexible parsing

LZW clasic este greedy: ia mereu **cea mai lungă** frază din dicționar. Flexible parsing (Matias & Sahinalp, 1999) alege lungimea `l` care **maximizează cât de departe ajunge și fraza următoare**:

```
alege l ∈ {1 … L(i)} care maximizează  l + L(i + l)
```

unde `L(j)` este lungimea celei mai lungi fraze din dicționar care începe la poziția `j`. Este un lookahead de o frază. Dicționarul evoluează odată cu parsarea, deci metoda rămâne o euristică, nu un optim garantat: pe `bbbbabba` dă 6 fraze, iar minimul exact este 5. Decodorul este LZW standard, nemodificat.

### 4.3 Pașii

1. Dicționarul este un **trie**: fiecare frază este un nod, iar copiii unui nod sunt fraza + un octet. Căutarea lui `L(i)` coboară în trie octet cu octet.
2. La poziția `i` se adaugă în dicționar fraza anterioară + `data[i]`.
3. Se calculează `L = L(i)`. Pentru fiecare `l` de la `L` în jos se evaluează `l + L(i + l)` și se păstrează cel mai bun `l`. Căutarea se oprește devreme când `l + lungimea_maximă_din_dicționar` nu mai poate bate valoarea curentă.
4. Se scrie codul frazei `data[i .. i+l)` pe lățimea curentă de biți și se avansează cu `l`.

### 4.4 Exemplu real

Intrare: `abababab` (8 octeți).

| Poziția | Intră în dicționar | Fraza aleasă | Cod | Lățime |
| ---: | --- | --- | ---: | ---: |
| 0 | — | `a` | 97 | 8 biți |
| 1 | `ab` = 256 | `b` | 98 | 9 biți |
| 2 | `ba` = 257 | `ab` | 256 | 9 biți |
| 4 | `aba` = 258 | `aba` | 258 | 9 biți |
| 7 | `abab` = 259 | `b` | 98 | 9 biți |

5 fraze, 44 de biți → **6 octeți**: `61 31 40 20 46 20`. La poziția 2, alegerea între `a` și `ab`: `1 + L(3) = 1 + 2 = 3`, iar `2 + L(4) = 2 + 2 = 4`, deci câștigă `ab`.

Pe primii 11 KB din `docs/SCA.md`, LZW greedy produce 4.401 fraze, iar flexible parsing **4.336** (cu 1,5% mai puține), cu același decodor.

### 4.5 Când e bun

Text cu vocabular repetitiv. Pe date mixte e mai slab decât LZ77, fiindcă o frază nouă crește cu un singur octet la fiecare apariție. Este însă foarte rapid la decomprimare.

**Complexitate:** O(n · lungimea_frazei²) în cel mai rău caz, practic aproape liniar. Memorie: O(2^max_bits).

---

## 5. LZ77-optim (`lz77-opt`)

Fișier: `bitshrink/algorithms/lz77_opt.py`, C: secțiunea „LZ77 optim”.

### 5.1 Ideea LZ77 (Ziv & Lempel, 1977)

O bucată care a apărut deja în ultimii `2^window_bits` octeți (implicit 64 KiB) se înlocuiește cu o **copiere** `(lungime L, distanță D)`: „copiază L octeți începând cu D poziții în urmă”. Restul se scrie ca **literali**.

### 5.2 Codarea (fixă, fără Huffman)

| Jeton | Biți |
| --- | --- |
| literal | `0` + 8 biți ai octetului = **9 biți** |
| copiere | `1` + gamma Elias(L − 2) + 5 biți (clasa `s` = numărul de biți ai lui D) + (s − 1) biți ai lui D |

Lungimile sunt între 3 și 258. Codul gamma Elias scrie un număr `x ≥ 1` pe `2⌊log₂ x⌋ + 1` biți: lungimile scurte, mai frecvente, costă mai puțin.

### 5.3 De ce nu greedy: parsing bit-optimal

LZ77 greedy (ca în gzip) ia la fiecare poziție cea mai lungă copiere. LZ77-optim construiește graful din secțiunea 1.4:

- muchia `i → i+1` = literal, cost 9 biți;
- muchia `i → i+L` = copiere cu distanța `D`, cost `1 + gamma(L−2) + 5 + (s−1)` biți;
- arhiva = drumul de **cost minim în biți**.

Ca graful să nu explodeze, se păstrează doar **muchiile maximale**: pentru fiecare clasă de cost a lungimii (lungimile care costă același număr de biți în gamma) se reține lungimea maximă, realizată cu **cea mai mică distanță** (deci cea mai ieftină).

### 5.4 Pașii

1. **Căutarea candidaților.** Un tabel de dispersie pe primii 3 octeți și un lanț `prev[]` dau pozițiile anterioare cu același început. Se verifică cel mult `effort` (implicit 16) candidați, în ordinea distanței crescătoare. Lungimea potrivirii se măsoară prin căutare exponențială plus căutare binară.
2. **Relaxarea muchiilor.** Pentru fiecare candidat nou mai lung decât cel mai bun de până acum, se adaugă muchiile maximale ale fiecărei clase de lungime. Pentru fiecare muchie `i → j` cu cost `c`: `cost[j] = min(cost[j], cost[i] + c)`, reținând de unde s-a venit (`back_len`, `back_dist`).
3. **Accelerare.** Dacă o potrivire depășește `nice_len` (implicit 96), pozițiile din interiorul ei nu mai caută candidați noi; continuă aceeași copiere, scurtată.
4. **Reconstrucția drumului.** De la `n` înapoi, pe `back_len`, se obține lista de jetoane, care apoi se scriu în ordine.

### 5.5 Exemplu real

Intrare: `abcabcabcabcx` (13 octeți).

| Poziția | Jeton | Biți |
| ---: | --- | ---: |
| 0 | literal `a` | 9 |
| 1 | literal `b` | 9 |
| 2 | literal `c` | 9 |
| 3 | **copiere L = 9, D = 3** | 1 + 5 + 5 + 1 = 12 |
| 12 | literal `x` | 9 |

Total: 48 de biți → **6 octeți** (`30 98 8c 73 8a 78`). Copierea se **suprapune** cu ea însăși (D = 3 < L = 9): decodorul copiază octet cu octet, iar octeții abia scriși devin sursa următorilor. Așa un model de 3 octeți se repetă de câte ori e nevoie.

### 5.6 Când e bun

Cod sursă, pagini web, jurnale: oriunde se repetă bucăți lungi. Limita lui este codarea fixă. Un literal costă mereu 9 biți, chiar și o literă foarte frecventă. Această limită o elimină `lz-arith` (secțiunea 7).

**Complexitate:** O(n · effort · log L) timp, O(n) memorie. Drumul este optim **în graful candidaților găsiți**: cu `effort` mai mare graful e mai bogat și rezultatul mai bun.

---

## 6. Codare aritmetică (`arith`)

Fișier: `bitshrink/algorithms/arith.py`, C: secțiunile „range coder” și „aritmetic”.

### 6.1 Ideea

Nu există parsare deloc. Fiecare octet se scrie direct, plătind −log₂ p biți, unde `p` este probabilitatea pe care modelul o dă octetului real. Codarea aritmetică (Rissanen, 1976; Witten, Neal & Cleary, 1987) atinge acest cost **cu fracțiuni de bit**, ceea ce Huffman nu poate.

### 6.2 Cum lucrează codorul (range coder binar, ca în LZMA)

Codorul ține un interval `[low, low + range)` cu `range` pe 32 de biți.

1. Fiecare octet se descompune în **8 decizii binare**, de la bitul cel mai semnificativ. Deciziile formează un arbore binar cu 255 de noduri, iar fiecare nod are propria probabilitate `p` (a bitului 0), pe `prec_bits` biți (implicit 15).
2. Pentru un bit: `bound = (range >> prec_bits) · p`.
   - bit 0: `range = bound`;
   - bit 1: `low += bound`, `range −= bound`.
   Intervalul se îngustează proporțional cu probabilitatea bitului real: un bit probabil abia îl micșorează (cost mic), iar unul improbabil îl taie mult (cost mare).
3. **Adaptarea**: după fiecare bit, `p` se mută spre ce s-a întâmplat: `p += (1 − p) >> shift` la 0, `p −= p >> shift` la 1. Cu `shift = 5`, probabilitatea se mută cu 1/32 din distanța rămasă.
4. **Renormalizarea**: când `range < 2²⁴`, octetul de sus al lui `low` e sigur și se scrie la ieșire, apoi `low` și `range` se deplasează cu 8 biți. Un transport (carry) se propagă printr-un octet de cache.
5. La final se scriu 5 octeți, ca decodorul să aibă destulă precizie.

**Decodorul** ține același model, calculează același `bound` și compară `code` cu el ca să afle bitul. Modelul se actualizează identic, deci rămâne sincron cu codorul.

### 6.3 Modelul de context (ordinul)

| Ordin | Contextul | Tabele |
| --- | --- | --- |
| 0 | niciunul | 1 × 256 noduri |
| 1 | octetul anterior | 256 × 256 noduri |
| 2 | ultimii 2 octeți, dispersați | 2^ctx_bits × 256 noduri |

Cu ordinul 1, după `q` probabilitatea lui `u` crește repede, deci `u` devine ieftin.

### 6.4 Exemplu real

Intrare: `aaaaaaab`, ordinul 1. Costul fiecărui octet, din urma reală a codorului:

| Poziția | Octet | Cost (biți) | Explicație |
| ---: | --- | ---: | --- |
| 0 | `a` | 8,00 | context nou: toate probabilitățile sunt 1/2 |
| 1 | `a` | 8,00 | contextul „după a” este încă nou |
| 2 | `a` | 7,64 | contextul „după a” a învățat o dată |
| 3 | `a` | 7,31 | |
| 4 | `a` | 7,00 | |
| 5 | `a` | 6,70 | |
| 6 | `a` | 6,42 | costul scade cu fiecare repetare |
| 7 | `b` | 6,89 | surpriză: doar ultimul bit (a ≠ b) e scump |

Pe un șir atât de scurt, arhiva (12 octeți) iese mai mare decât intrarea: cei 5 octeți de final și primul octet de cache sunt un cost fix. Pe date reale costul fix devine neglijabil. Pe primii 11 KB din `docs/SCA.md`: ordinul 0 dă 7.117 octeți, ordinul 1 dă **6.724**, iar ordinul 2 dă 8.601 (prea multe contexte pentru prea puține date: modelul nu apucă să învețe).

### 6.5 Când e bun

Ca etapă finală după transformări (BWT → MTF → aritmetic, secțiunea 10) și pe date fără repetări lungi, dar cu distribuție neuniformă a octeților. Singur nu vede repetările de la distanță; pentru ele există `lz-arith`, `cm-mix` și `sca`.

**Complexitate:** O(8n) operații, memorie O(contexte × 256).

---

## 7. LZ-aritmetic (`lz-arith`)

C: secțiunea „LZ + aritmetic, parsing prin drum minim”; descriere în `bitshrink/algorithms/lz_arith.py`.

### 7.1 Ideea

Combină copierile din LZ77 cu codarea aritmetică adaptivă: jetoanele nu mai au lungimi fixe în biți, ci costă cât spune statistica lor. Seamănă ca format cu LZMA (7-Zip), dar parsarea este **drum minim iterat**, nu euristica lui LZMA.

### 7.2 Jetoanele

| Jeton | Ce înseamnă |
| --- | --- |
| literal | un octet, codat pe arborele de 8 biți; contextul = cei 3 biți de sus ai octetului anterior |
| copiere nouă | lungime (2 … 273) + distanță nouă |
| repetare de distanță | copiere de la **una dintre ultimele 3 distanțe** folosite (frecvent în tabele și structuri) |

Fiecare decizie este un bit adaptiv cu propriul context:
- „literal sau copiere?” și „copiere nouă sau repetare?” depind de tipul jetonului anterior;
- lungimea se codează în trei trepte: 8 valori mici, 8 medii, 256 mari;
- distanța = o „clasă” pe 6 biți (după lungime) + biți direcți + 4 biți de aliniere adaptivi.

### 7.3 Pașii

1. Datele se împart în blocuri de 512 KiB. Fereastra de căutare este de până la 2^window_bits (implicit 16 MiB).
2. **Prima trecere:** prețurile jetoanelor sunt estimări inițiale. Pentru fiecare poziție se caută candidații de copiere (cel mult `effort`, implicit 48) și se adaugă și muchiile de repetare pentru cele 3 distanțe recente. Se calculează drumul minim.
3. **Recalcularea prețurilor:** se numără de câte ori a apărut fiecare decizie pe drumul găsit. Din aceste frecvențe rezultă prețuri noi, de forma −log₂ p.
4. **Trecerea următoare:** același graf, cu prețurile noi, dă un drum nou. Se repetă de `passes` ori (implicit 2).
5. **Codarea:** drumul final se scrie cu range coderul adaptiv din secțiunea 6, cu toate contextele de mai sus.

Prețurile depind de drum, iar drumul de prețuri. Iterația este o metodă de punct fix, aceeași idee ca în compresoarele „optimal parsing” moderne.

### 7.4 Când e bun

Date cu repetări lungi și exacte: capturi de ecran, video cu panoramare, CSV cu coloane repetitive. Pe aceste date bate uneori și SCA (vezi tabelul din `docs/SCA.md`). Pe text bogat pierde în fața modelelor statistice, fiindcă literalii au un context slab (doar 3 biți).

**Complexitate:** O(passes · n · effort) la comprimare. Decomprimarea e foarte rapidă: un singur range decoder, fără graf.

---

## 8. Context mixing (`cm-mix`)

C: secțiunea „CM: context mixing”; descriere în `bitshrink/algorithms/cm_mix.py`. Este familia PAQ (Mahoney, 2005), în varianta proiectului.

### 8.1 Ideea

Nu se alege niciun model. **Toate** modelele prezic fiecare bit, iar o rețea neuronală mică, antrenată online pe chiar fișierul comprimat, decide cât să creadă fiecare model. Fiecare bit costă −log₂ p cu `p` dat de amestec. Nu există parsare și nu există niciun cod Huffman.

### 8.2 Modelele (contextele)

Pentru fiecare bit, fiecare context selectează un **contor de probabilitate** dintr-un tabel mare (2^mem_bits intrări, implicit 2²²), prin dispersia contextului împreună cu biții deja cunoscuți ai octetului curent:

| Context | Ce prinde |
| --- | --- |
| ordin 0 (doar biții deja văzuți ai octetului) | frecvența octeților |
| ordin 1, 2, 3, 4 (ultimii 1–4 octeți) | litere și silabe frecvente |
| ordin 6 (ultimii 4 + încă 2 octeți) | cuvinte și bucăți lungi |
| cuvântul curent (doar litere) + octetul anterior | text: vocabular |
| 5 contexte 2D (când `stride > 0`): sus, sus+stânga, gradientul `W + N − NW`, sus+dreapta-sus, `2N − NN` | imagini și tabele binare cu rânduri de lungime fixă |
| **modelul de potrivire** | caută ultima apariție a contextului curent și prezice că urmează același octet; propune doar bitul următor, nu copiază nimic |

### 8.3 Contorul de probabilitate

Fiecare intrare are o probabilitate pe 22 de biți și un număr de apariții `n`. Actualizarea este:

```
p ← p + (bit − p) · 1 / (n + 1,5)        (n plafonat: 127, 255 sau 1023)
```

La început contorul învață repede (media primelor apariții), apoi din ce în ce mai încet, deci devine stabil.

### 8.4 Amestecul (mixerul)

1. Fiecare probabilitate se transformă în domeniul logistic: `stretch(p) = ln(p / (1 − p))`. Rezultă un număr pozitiv dacă modelul crede în 1 și negativ dacă crede în 0, cu atât mai mare cu cât e mai sigur.
2. **Două rețele** calculează câte o sumă ponderată `Σ wᵢ · stretch(pᵢ)`. Ponderile primei rețele se aleg după biții deja văzuți ai octetului curent, iar ale celei de-a doua după octetul anterior.
3. Ieșirile trec prin `squash(x) = 1 / (1 + e⁻ˣ)` și se face media lor.
4. **Două etape APM** (adaptive probability maps) corectează probabilitatea în funcție de un context mic: una după biții octetului și starea potrivirii, alta după octetul anterior. Probabilitatea finală este `(2·p + APM₁ + APM₂) / 4`.
5. **Învățarea**, după ce bitul real `y` e cunoscut: `wᵢ ← wᵢ + η · (y − p) · stretch(pᵢ)`. Este coborârea pe gradient a costului −log₂ p, adică rețeaua învață exact să micșoreze arhiva.

### 8.5 Exemplu (intuitiv)

În textul `compresie fără pierderi`, după `pierde` următorul bit al lui `r` are mai multe surse de informație:
- ordinul 1 („după e”) dă poate p(r) ≈ 0,15;
- ordinul 4 („după erde”) dă p(r) ≈ 0,9;
- modelul de potrivire, dacă a mai văzut „pierderi”, dă p ≈ 0,97.

Mixerul a învățat că pe acest fișier ordinul 4 și potrivirea sunt de încredere, deci probabilitatea finală e aproape de 0,97, iar fiecare bit al lui `r` costă câteva sutimi de bit.

### 8.6 Când e bun

Aproape peste tot unde e redundanță: text, cod, baze de date, executabile, imagini (cu `stride`). Prețul este viteza: fiecare bit trece prin ~10–15 modele și două rețele, deci ~1 MB/s. Decomprimarea are aceeași viteză, fiindcă decodorul trebuie să ruleze același model.

**Fluxul `cm-mix` rămâne neschimbat** de la o versiune la alta (`use_rep = 0`), ca arhivele vechi să se citească.

---

## 9. SCA, algoritmul echipei (`sca`)

**SCA** vine de la **S**andu-**C**ostea-**A**lex și, totodată, de la **S**tatistic + **C**opiere + **A**rbitraj. Cod: `native/bitshrink_core.c` (secțiunile SCA și SCA 2), `bitshrink/algorithms/sca.py`; detalii și toate măsurătorile în [SCA.md](SCA.md). Este algoritmul implicit al aplicației.

### 9.1 Ideea

`cm-mix` prezice foarte bine, dar pe o repetare lungă exactă tot plătește puțin pentru fiecare bit. `lz-arith` copiază ieftin repetările lungi, dar are un model slab pentru literali. SCA le pune **să concureze pentru fiecare octet**, iar un drum minim alege, cu costuri exacte, unde câștigă fiecare.

### 9.2 Pașii

**S, predicția statistică.** Un model de context mixing (ca în secțiunea 8, extins) parcurge blocul și reține, pentru fiecare poziție `i`, costul exact al octetului: `cost_S(i) = −log₂ p(data[i])`.

**C, candidații de copiere.** Un lanț de dispersie dă, pentru fiecare poziție, locurile anterioare de unde se poate copia (cel mult `effort`, implicit 64). Se păstrează toate lungimile utile, fiecare cu cea mai mică distanță, nu doar cea mai lungă potrivire. Se adaugă și „repetarea ultimei distanțe”.

**A, arbitrajul (drum minim).**
1. Pozițiile blocului (1 MiB) sunt nodurile unui graf aciclic.
2. Muchia `i → i+1` = octet prezis statistic, cu ponderea `cost_S(i)`.
3. Muchia `i → i+L` = copiere, cu ponderea egală cu prețul jetonului: indicatorul „copiere”, lungimea și distanța, toate în biți adaptivi.
4. Se calculează drumul minim. Din drum se recalculează prețurile jetoanelor și se repetă (`passes`, implicit 3). Iterația se oprește mai devreme dacă o trecere câștigă sub 0,05%.
5. **Mai multe puncte de plecare.** Iterația poate rămâne într-un minim local, așa că pornește din trei seturi de prețuri. Pentru fiecare drum rezultat se **simulează codorul adaptiv** exact, iar câștigă drumul cel mai ieftin în biți reali. Printre candidați este mereu și drumul „numai predicție statistică”, deci SCA nu poate pierde în fața propriului model decât cu costul indicatoarelor (sub 0,001 biți pe octet).

**Codarea.** Indicatoarele, lungimile, distanțele și biții literalilor trec prin **același codor aritmetic binar**:

| Element | Codare |
| --- | --- |
| literal sau copiere | 1 bit adaptiv; context: tipul jetonului anterior × starea modelului de potrivire |
| copiere nouă sau repetarea ultimei distanțe | 1 bit adaptiv |
| lungime (2 … 2²⁰+1) | simbol pe 5 biți (arbore adaptiv) + mantisă |
| distanță | clasă pe 5 biți (după lungime) + biți direcți |
| octet literal | 8 biți, fiecare cu probabilitatea modelului statistic |

### 9.3 Cele două moduri

- **`maxim`** (implicit): modelul statistic învață din **toți** octeții, inclusiv din cei copiați. Costurile literalilor din graf sunt exacte, dar decodorul trebuie să ruleze modelul pe tot fișierul.
- **`rapid`**: modelul sare peste octeții copiați. Decomprimarea e de până la 10 ori mai rapidă pe date repetitive (video, jurnale), cu o arhivă cu ~1% mai mare.

### 9.4 Versiunile

| Versiune | Ce aduce |
| --- | --- |
| **SCA 1** | ideea S + C + A, un singur fir de execuție |
| **SCA 2** | model statistic reproiectat: contextele se citesc pe jumătăți de octet, într-o „găleată” de 64 de octeți (o linie de cache), deci 2 accese la memorie pe octet în loc de 8; trei rețele de amestec + un strat final + două APM; blocurile incompresibile (entropie > 7,95 biți/octet și fără copieri) se **stochează** direct, semnalate cu 1 bit; segmente de 4 MiB comprimate și decomprimate **în paralel**, cu rezultat identic indiferent de numărul de fire; de 4–5 ori mai rapid |
| **SCA 4** (opțională) | o rețea neuronală mică (model de limbaj pe octeți, în numere întregi) prezice octetul următor și intră ca încă o intrare în amestec: ideea „orice predictor + codare aritmetică = compresor”. +0,73% față de SCA 3, de ~4,6 ori mai lent; detalii în [SCA.md](SCA.md) |
| **SCA 3** (implicită) | trei contexte noi: octetul de deasupra (aceeași coloană a rândului anterior, pentru rânduri de lungimi diferite) + octetul anterior; octetul de deasupra + coloana; cuvântul anterior + cuvântul curent. Câștig: CSV −19,7%, JSON −12,3%, jurnale −2,3%, celelalte tipuri −0,4…1,3%, fără regresii |

Fluxul fiecărei versiuni începe cu numărul ei (1, 2 sau 3), iar versiunea e scrisă și în antetul arhivei. Arhivele vechi se citesc exact ca înainte, iar un decodor mai vechi refuză un flux mai nou în loc să producă date greșite.

### 9.5 Exemplu (intuitiv)

Într-un jurnal de server, linia `2026-11-22 10:15:03 GET /index.html 200` apare de multe ori, cu ora schimbată.
- Pe `GET /index.html 200`, copierea de la linia anterioară costă câțiva biți pentru 20 de octeți, deci câștigă muchia de copiere.
- Pe cifrele orei, care se schimbă, copierea nu se poate folosi. Modelul statistic știe însă că urmează o cifră și că minutele cresc, deci câștigă muchia „literal prezis”.

Drumul minim combină cele două la nivel de octet, ceea ce niciun algoritm pur nu poate face.

### 9.6 Măsurători (tipuri de fișiere des comprimate)

Procent din original, arhiva completă (cu antet), 256 KiB pe tip; din [ANALIZA_FISIERE.md](ANALIZA_FISIERE.md):

| Tip | SCA | Context mixing | LZ-aritmetic | LZ77-optim | Aritmetic |
| --- | ---: | ---: | ---: | ---: | ---: |
| Documente text | **29,4%** | 30,2% | 35,6% | 42,0% | 52,9% |
| Tabele CSV | **9,1%** | 12,8% | 19,9% | 29,2% | 33,5% |
| JSON | **3,5%** | 4,5% | 7,2% | 10,9% | 24,8% |
| Jurnale | **4,1%** | 4,8% | 7,6% | 11,6% | 32,4% |
| Cod sursă | **19,8%** | 20,4% | 24,3% | 29,6% | 45,8% |
| Baze de date SQLite | **20,3%** | 23,8% | 29,9% | 39,4% | 40,8% |
| Imagini BMP | **7,2%** | 8,5% | 8,9% | 15,2% | 9,8% |
| Executabile | **16,9%** | 18,4% | 20,8% | 30,3% | 38,9% |
| Deja comprimate | 100,1% | 100,4% | 101,4% | 112,3% | 100,9% |

SCA iese primul pe toate cele 10 tipuri compresibile. Pe datele deja comprimate, blocurile stocate îl țin la 100,1%, cât stocarea simplă.

**Prețul:** SCA comprimă cu ~0,7–2,8 MB/s, mai lent decât `cm-mix`. De aceea aplicația are obiectivul „rapid”, care alege algoritmi mai rapizi (secțiunea 11).

---

## 10. Transformările reversibile

O transformare nu comprimă singură. Ea **rearanjează** datele ca algoritmul care urmează să găsească mai multă redundanță. Fiecare are o inversă exactă, iar lanțul aplicat se scrie în antet (de exemplu `bwt → mtf → arith`).

| Transformare | Cheie | Ce face, pas cu pas | Pentru ce date |
| --- | --- | --- | --- |
| **Burrows-Wheeler** | `bwt` | se sortează toate rotațiile blocului și se păstrează ultima coloană + poziția originalului; caracterele cu context asemănător ajung alături (după „th” vine aproape mereu „e”). Tabloul de sufixe se construiește cu SA-IS în C, prin dublarea prefixelor în Python. | text, ca la bzip2 |
| **Move-To-Front** | `mtf` | o listă cu cei 256 de octeți; fiecare octet se înlocuiește cu poziția lui în listă, apoi e mutat în față. După BWT rezultă multe zerouri și valori mici. | după BWT |
| **Delta pe octeți** | `delta-octeti` | `y[i] = x[i] − x[i−1] (mod 256)`; inversa este suma cumulată | semnale care variază lent |
| **Delta cu pas** | `delta-stride` | `y[i] = x[i] − x[i−pas]` | audio, înregistrări de lungime fixă |
| **Predicție imagine** | `pred-sub`, `pred-up`, `pred-grad` | pixelul devine diferența față de vecinul din stânga / de sus / față de `stânga + sus − stânga_sus` | imagini |
| **Predictor MED** | `pred-med` | alege între stânga, sus și gradient după muchiile locale (predictorul din LOCO-I / JPEG-LS) | fotografii, degradeuri |
| **Decorelare de culoare** | `color-sub` | scade canalul verde din roșu și albastru | imagini RGB |
| **Diferențe între cadre** | `video-delta` | primul cadru întreg, apoi `cadru − cadru_anterior`; cu camera fixă apar multe zerouri | video, cameră fixă |
| **Compensare de mișcare** | `video-mc` | pentru fiecare bloc caută **exhaustiv** (nu greedy) deplasarea cu eroarea minimă față de cadrul anterior, apoi scrie vectorul + diferența | video cu mișcare |
| **Antete tar separate** | `tar-split` | mută antetele de 512 octeți, completările și înregistrările PAX ale unui tar la început și lipește conținutul fișierelor după ele; pe date care nu sunt tar ieșirea e identică cu intrarea | foldere (mai ales foto/video) |

**Exemplu `tar-split`:** un folder cu 25 MB de fotografii. Antetele tar (compresibile) stau între blocuri JPEG aleatoare. Fără transformare, arhiva ar avea +210 KB față de fișiere. Cu antetele grupate, SCA comprimă zona de antete și stochează direct blocurile aleatoare: diferența scade la **+2,6 KB**.

---

## 11. Cum alege programul algoritmul

Utilizatorul nu trebuie să cunoască algoritmii: aplicația îi alege singură (`bitshrink/advisor.py` și `detect.py`; în C, `bs_advisor.c`).

1. **Detecția tipului, după conținut:** „semnăturile” de la începutul fișierului (PNG, JPEG, ZIP, MP4, executabile…), testul de text (UTF-8/UTF-16), extensia doar ca indiciu, entropia pe un eșantion (biți/octet) și o eventuală **perioadă structurală** (`stride`: lățimea rândului unei imagini sau lungimea unei înregistrări fixe).
2. **Candidații:** pentru tipul detectat se pregătește o listă scurtă de configurații. De exemplu, pentru date generale: BWT → MTF → aritmetic, `lz-arith`, `cm-mix`, `sca`. Dacă există o perioadă: `delta-stride` + aritmetic, `cm-mix` și `sca` cu `stride`. Pentru imagini: predictorii (`pred-med`, `color-sub`) urmați de `cm-mix` / `lz-arith`. Pentru video: `video-delta` / `video-mc`. Pentru foldere: `sca + tar-split`.
3. **Măsurarea pe eșantioane:** fiecare candidat comprimă câteva bucăți din fișier. Se aleg cel mai mic rezultat (obiectivul `maxim`), cel mai bun raport mărime/timp (`echilibrat`) sau cel mai rapid (`rapid`). Și această alegere se face prin **măsurare**, nu după o regulă fixă.
4. **Comprimarea completă** cu candidatul ales și **verificarea SHA-256** prin decomprimare.
5. **Plasa de siguranță:** dacă arhiva iese mai mare decât originalul, se încearcă `sca + tar-split` (la foldere) și **stocarea**, iar rămâne cea mai mică variantă. O arhivă nu iese niciodată mai mare decât originalul cu mai mult decât antetul (~160–200 de octeți).

Programul mic `bshk` sare implicit peste pasul 3 și folosește decizia asistentului, de mai jos. Doar cu `-9` face măsurarea completă de mai sus.

### 11.1 Asistentul („mini AI”)

Măsurarea tuturor metodelor e exactă, dar costă timp. Asistentul (`bitshrink/asistent.py` = `bs_asistent_*` în `bs_advisor.c`) învață din experiență care metodă câștigă pe ce fel de date. Este un model de tip **k vecini cei mai apropiați** (k-NN):

1. **Antrenarea** (`scripts/antreneaza_asistent.py`): toate cele 9 metode sunt măsurate pe 330 de fișiere diferite: cod, documentație, biblioteci și executabile, fonturi, imagini, date JSON/CSV, baze de date, sunet, fișiere deja comprimate. Pentru fiecare fișier se păstrează doar 9 trăsături și costul relativ al fiecărei metode (la mie față de cea mai bună), nu conținutul.
2. **Trăsăturile**, calculate în câteva milisecunde pe 64 KiB (început + mijloc):
   - câți octeți distincți apar;
   - cât acoperă cei mai frecvenți 16 octeți;
   - proporția de zerouri și de text;
   - cât de des diferă puțin doi octeți vecini;
   - cât de des reapare o secvență de 4 octeți;
   - cât de des octetul urmează la fel ca data trecută după același octet;
   - dacă are rânduri de lungime fixă;
   - mărimea fișierului.
3. **Decizia**: se caută cele 7 fișiere de antrenare cele mai asemănătoare (distanță L1 ponderată), iar metodele se ordonează după suma costurilor lor relative la acești vecini.
4. **Numai numere întregi**: Python și C iau exact aceleași decizii (testat).

**Unde ajută:**
- **Analiza din aplicație**, la fișiere peste 256 KiB: se măsoară doar primele 2 metode propuse (3 la „Arhivă cât mai mică”) plus stocarea, cu 10–20% mai rapid și cu aceeași recomandare. Pe date lăsate deoparte la antrenare, prima metodă propusă e cea mai bună în 96% din cazuri (pierdere medie 0,02%), iar primele 2 o includ în 99%.
- **Acțiunea rapidă** (clic dreapta, `bshk`), fără nicio măsurare:
  - dacă la vecini stocarea iese la 0,5% de cea mai bună metodă, conținutul e deja comprimat și se stochează direct: un video de 3 MB în 0,04 s în loc de 0,35 s;
  - dacă fișierul are rânduri de lungime fixă, SCA primește lățimea rândului: imagini BMP cu 42,7% mai mici, sunet WAV cu 9,3%, executabile cu 4,3%.

Am încercat și măsurarea pe bucăți mai mici (3 × 128 KiB): analiza era de 2–3 ori mai rapidă, dar SCA și context mixing erau subestimate (la un CSV, 94 KB estimat față de 24 KB real), iar la un executabil s-ar fi ales o metodă cu 4,5% mai slabă. De aceea măsurarea rămâne pe tot fișierul, până la 2 MiB.

---

## 12. Comparație și concluzii

| Algoritm | Familie | Parsare | Codare | Viteză | Puncte tari |
| --- | --- | --- | --- | --- | --- |
| `store` | referință | — | — | maximă | fișiere deja comprimate |
| `rle-opt` | repetiții | optim prin programare dinamică, O(n) | coduri fixe | foarte mare | zone uniforme |
| `lzw-fp` | dicționar | flexible parsing (lookahead o frază) | coduri de lățime variabilă | mare | text repetitiv, decodare rapidă |
| `lz77-opt` | dicționar | drum minim bit-optimal | coduri fixe (gamma) | medie | cod, web, jurnale |
| `arith` | statistic | fără parsare | aritmetică | mare | etapă finală, distribuții neuniforme |
| `lz-arith` | dicționar + statistic | drum minim iterat | aritmetică | medie / decodare rapidă | repetări lungi exacte |
| `cm-mix` | statistic | fără parsare | aritmetică, amestec de modele | mică (~1 MB/s) | aproape orice date redundante |
| **`sca`** | **hibrid** | **drum minim cu costuri exacte, din mai multe starturi** | **aritmetică** | mică / medie (paralel) | **cel mai bun pe toate cele 10 tipuri compresibile** |

Pe primii 11 KB din `docs/SCA.md` (text real), toți algoritmii, în octeți:

| store | rle-opt | lzw-fp | lz77-opt | arith | lz-arith | cm-mix | **sca** |
| ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| 11.247 | 11.325 | 6.214 | 5.709 | 6.724 | 4.756 | 4.240 | **4.106** |

**Concluzii:**

1. **Renunțarea la greedy nu e doar o regulă, ci aduce câștig măsurabil.** Programarea dinamică și drumul minim garantează optimul pentru modelul de costuri ales (RLE, LZ77) sau îl apropie mult (LZW-FP: −1,5% fraze cu același decodor).
2. **Renunțarea la Huffman cere codare aritmetică**, care e și mai eficientă: simbolurile probabile costă fracțiuni de bit.
3. **Combinarea ideilor câștigă.** SCA nu inventează un model nou de la zero: pune copierea și predicția să concureze, iar un arbitru exact le alege. Rezultatul este cel mai bun pe toate tipurile compresibile măsurate.
4. **Limita teoretică rămâne:** datele deja comprimate nu mai pot fi micșorate. Comportamentul corect este să nu le mărească, iar BitShrink le păstrează la 100,1%.

---

## 13. Bibliografie

1. C. E. Shannon, „A Mathematical Theory of Communication”, *Bell System Technical Journal*, 1948.
2. J. Ziv, A. Lempel, „A Universal Algorithm for Sequential Data Compression”, *IEEE Trans. Information Theory*, 1977.
3. T. A. Welch, „A Technique for High-Performance Data Compression”, *IEEE Computer*, 1984.
4. Y. Matias, S. C. Sahinalp, „On the Optimality of Parsing in Dynamic Dictionary Based Data Compression”, *SODA*, 1999.
5. E. J. Schuegraf, H. S. Heaps, „A Comparison of Algorithms for Data Base Compression by Use of Fragments as Language Elements”, *Information Storage and Retrieval*, 1974.
6. P. Ferragina, I. Nitto, R. Venturini, „On the Bit-Complexity of Lempel-Ziv Compression”, *SIAM Journal on Computing*, 2013.
7. J. Rissanen, „Generalized Kraft Inequality and Arithmetic Coding”, *IBM Journal of R&D*, 1976.
8. I. H. Witten, R. M. Neal, J. G. Cleary, „Arithmetic Coding for Data Compression”, *Communications of the ACM*, 1987.
9. M. Mahoney, „Adaptive Weighing of Context Models for Lossless Data Compression”, Florida Tech. TR CS-2005-16, 2005 (familia PAQ).
10. M. Burrows, D. J. Wheeler, „A Block-sorting Lossless Data Compression Algorithm”, DEC SRC Research Report 124, 1994.
11. G. Nong, S. Zhang, W. H. Chan, „Two Efficient Algorithms for Linear Time Suffix Array Construction” (SA-IS), *IEEE Trans. Computers*, 2011.
12. M. J. Weinberger, G. Seroussi, G. Sapiro, „The LOCO-I Lossless Image Compression Algorithm” (predictorul MED), *IEEE Trans. Image Processing*, 2000.
13. D. Salomon, G. Motta, *Handbook of Data Compression*, ed. 5, Springer, 2010.
