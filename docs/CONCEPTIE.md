# Concepția sistemului BitShrink

Document pentru obiectivele 1–3 din propunerea de proiect: concepția sistemului, entitățile participante și modelarea funcțională. Diagramele sunt scrise în Mermaid (GitHub și VS Code le desenează direct); aceleași diagrame apar desenate pe site, în secțiunea „Proiectul”.

## 1. Concepția sistemului informațional

**Problema.** Pozele, videoclipurile și documentele mari umplu rapid spațiul de stocare și depășesc des limita de la e-mail sau mesagerie. Trimise necomprimat prin date mobile, durează mult și consumă abonamentul.

**Scopul.** O aplicație pentru compresia și decompresia datelor (text, imagine, video) care reduce dimensiunea fără pierderea datelor.

**Condiția echipei.** Nicio metodă greedy și nicio codare Huffman.

**Utilizatori.** Persoana care vrea fișiere mai mici; studentul sau cercetătorul care compară algoritmi; dezvoltatorul care adaugă un algoritm.

### Cerințe funcționale

| Nr. | Cerință | Unde |
| --- | --- | --- |
| F1 | Încărcarea unuia sau mai multor fișiere de orice tip | aplicația web/desktop, CLI |
| F2 | Detectarea tipului din conținut | `bitshrink/detect.py` |
| F3 | Compresie fără pierderi pentru text și fișiere generale (LZW, LZ77, RLE și altele) | `bitshrink/algorithms/` |
| F4 | Compresie pentru imagini, pe canale de culoare | `media.py`, `transforms/predictors.py`, `advanced.py` |
| F5 | Compresie pentru video: cadru de referință și diferențe | `transforms/video_delta.py`, `video-mc` |
| F6 | Alegerea metodei și a parametrilor; recomandare măsurată | `advisor.py`, interfața |
| F7 | Decompresie cu verificarea integrității | `engine.decompress` |
| F8 | Compararea algoritmilor: mărime inițială și finală, rată, timp | tab-ul „Compară”, `bitshrink/lab.py` |
| F9 | Adăugarea unui algoritm fără modificarea interfeței | `registry.py`, `plugins/` |

### Cerințe nefuncționale

| Nr. | Cerință |
| --- | --- |
| N1 | Restaurare identică bit cu bit, verificată cu SHA-256 la fiecare rulare |
| N2 | Fără greedy și fără Huffman, inclusiv la export (PNG și ZIP fără Deflate) |
| N3 | Rulează pe Windows, macOS și Linux; ca aplicație locală, serviciu web și linie de comandă |
| N4 | Rezistență la arhive ostile: antet validat, limite de mărime, decodoare testate prin fuzzing |
| N5 | Fișierele rămân pe calculatorul utilizatorului în aplicația desktop |

## 2. Entitățile participante

| Entitate | Atribute | În cod |
| --- | --- | --- |
| Utilizator | obiectiv (maxim, echilibrat, rapid), parolă opțională | interfața |
| Fișier de intrare | nume, tip (text, imagine, video), mărime, octeți sau pixeli, metadate | `engine.Source` |
| Parametri de compresie | algoritm, valori, lanț de transformări | `engine.Config`, `registry.Param` |
| Arhivă comprimată | antet (algoritm, lanț, mărime, SHA-256), date, etichetă | formatul `.bshk` v3 |
| Rezultat | mărime, procent, timpi, verificare, decizii | `engine.RunResult` |
| Algoritm / transformare | cheie, nume, familie, parametri | `registry.Algorithm`, `Transform` |

```mermaid
classDiagram
  class Utilizator { obiectiv; parola }
  class Fisier { nume; tip; marime; continut }
  class Parametri { algoritm; valori; lant }
  class Arhiva { antet; date; eticheta_SHA256 }
  class Rezultat { marime; procent; timpi; verificat }
  class Algoritm { cheie; familie; comprima(); decomprima() }
  class Transformare { cheie; inainte(); inapoi() }
  Utilizator "1" --> "*" Fisier : incarca
  Utilizator --> Parametri : alege
  Fisier --> Arhiva : comprimare
  Parametri --> Arhiva : descrisi in antet
  Arhiva --> Fisier : restaurare
  Parametri --> Algoritm
  Parametri --> "*" Transformare
  Arhiva --> Rezultat : masurat
```

## 3. Modelarea funcțională

### Cazuri de utilizare

```mermaid
flowchart LR
  U([Utilizator]) --> A(Incarca fisiere)
  U --> B(Alege obiectivul, metoda si parametrii)
  U --> C(Comprima si descarca arhiva)
  U --> D(Restaureaza si verifica o arhiva)
  U --> E(Compara algoritmii: cursa, duel, decizii)
  U --> F(Exporta rezultatele CSV)
  Dev([Dezvoltator]) --> G(Adauga un algoritm ca plugin)
  C -. include .-> V(Verificare SHA-256)
  D -. include .-> V
```

### Fluxul de date, nivelul 0

```mermaid
flowchart LR
  U([Utilizator]) -- fisier, parametri --> S[[BitShrink]]
  S -- arhiva .bshk, fisier restaurat, comparatii --> U
```

### Fluxul de date, nivelul 1

```mermaid
flowchart LR
  F[/Fisier/] --> P1(1 Detectarea tipului)
  P1 --> P2(2 Transformari reversibile)
  P2 --> P3(3 Codare cu algoritmul ales)
  P3 --> P4(4 Impachetare: antet + SHA-256)
  P4 --> AR[/Arhiva .bshk/]
  AR --> P5(5 Decodare)
  P5 --> P6(6 Verificare)
  P6 --> R[/Fisier restaurat/]
  P3 -. marimi, timpi, decizii .-> P7(7 Comparare si recomandare)
  P6 -. rezultat verificare .-> P7
  REG[(Registrul de algoritmi)] --> P3
  REG --> P5
```

### Secvența unei comprimări

```mermaid
sequenceDiagram
  actor U as Utilizator
  participant I as Interfata
  participant A as Advisor
  participant E as Engine
  participant G as Algoritm
  U->>I: fisier + obiectiv
  I->>A: analizeaza
  A->>E: ruleaza candidatii pe continut
  E->>G: comprima, decomprima
  G-->>E: flux + statistici
  E-->>A: marimi, timpi, verificat
  A-->>I: clasament + recomandare
  U->>I: Comprima
  I->>E: run(config)
  E-->>I: arhiva verificata
  I-->>U: descarcare .bshk
```

## 4. Corespondența cu obiectivele din propunere

| # | Obiectiv | Stare | Unde |
| --- | --- | --- | --- |
| 1 | Concepția sistemului informațional | gata | acest document |
| 2 | Entitățile participante | gata | secțiunea 2 |
| 3 | Modelarea funcțională: cazuri de utilizare și fluxuri de date | gata | secțiunea 3 |
| 4 | Arhitectura modulară | gata | `registry.py`, `engine.py`, plugin-uri |
| 5 | Încărcarea și selecția fișierelor | gata | aplicația, CLI |
| 6 | Text și fișiere generale: LZW, LZ77, RLE | gata | `lzw-fp`, `lz77-opt`, `rle-opt`, plus `lz-arith`, `arith`, `cm-mix`, `sca` |
| 7 | Imagini: RLE pe canale de culoare | gata | modul pixeli, canale separate, predictori |
| 8 | Video: cadru de referință și diferențe | gata | `video-delta`, `video-mc` |
| 9 | Opțiuni și parametri de compresie | gata | obiectiv, metodă, `Param` |
| 10 | Interfața grafică | gata | aplicație Windows/macOS/Linux, serviciu web, laborator Streamlit |
| 11 | Comparare înainte și după | gata | tab-ul „Compară”, `lab.py` |
| 12 | Testare și integritate | gata | `tests/`, SHA-256, `native/fuzz_core.c` |
