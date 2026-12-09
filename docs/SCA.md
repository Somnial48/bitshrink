# SCA: algoritmul echipei (Sandu-Costea-Alex)

SCA înseamnă și **S**tatistic, **C**opiere, **A**rbitraj. Este un algoritm hibrid fără pierderi: un model statistic și un dicționar de copieri concurează pentru aceiași octeți, iar un drum de cost minim alege între ele. Nu are nicio decizie greedy și niciun cod Huffman.

Cod: `native/bitshrink_core.c` (secțiunea SCA), `bitshrink/algorithms/sca.py`. Cheia în arhive: `sca`.

## Cum lucrează

1. **S, modelul statistic.** Un model de context mixing (ordine 0–6, cuvinte, vecini 2D, model de potrivire) prezice fiecare bit. Pentru fiecare octet se reține costul exact, −log₂ p. În plus față de `cm-mix`, modelul are două *contexte de aliniere*: octetul aflat la ultima distanță de potrivire rămâne context și după o nepotrivire.
2. **C, candidații de copiere.** Pentru fiecare poziție, un lanț de dispersie găsește locurile anterioare de unde se poate copia. Se păstrează toate lungimile utile, cu cea mai mică distanță pentru fiecare, nu doar cea mai lungă potrivire.
3. **A, arbitrajul.** Pozițiile blocului sunt nodurile unui graf aciclic. Un octet prezis este muchia `i → i+1` cu costul de la pasul 1. O copiere de lungime `L` este muchia `i → i+L` cu prețul jetonului. Se calculează drumul minim, se actualizează prețurile jetoanelor din statistica drumului și se repetă (`passes`).
4. **Mai multe puncte de plecare.** Iterația de prețuri poate rămâne într-un minim local, așa că pornește din trei seturi de prețuri. Pentru fiecare drum rezultat se **simulează codorul adaptiv** și se obține costul exact; câștigă drumul cel mai ieftin. Printre candidați este mereu și drumul „numai predicție statistică”.
5. **Codarea.** Indicatoarele, lungimile, distanțele și biții octeților trec prin același codor aritmetic binar, cu probabilități adaptive.

## Formatul jetoanelor

| Element | Codare |
| --- | --- |
| literal sau copiere | 1 bit adaptiv; context: tipul jetonului anterior × starea modelului de potrivire (6 contexte) |
| copiere nouă sau repetarea ultimei distanțe | 1 bit adaptiv |
| lungime (2 … 2²⁰+1) | simbol pe 5 biți (arbore adaptiv); mantisă adaptivă până la 255, biți direcți peste |
| distanță | clasă pe 5 biți (arbore adaptiv, context după lungime) + biți direcți |
| octet literal | 8 biți, fiecare cu probabilitatea dată de modelul statistic |

## Două moduri

- **`maxim`** (implicit): modelul învață din toți octeții, și din cei copiați. Costurile literalilor din graf sunt exacte, deci SCA nu poate ieși mai slab decât propriul model statistic decât prin costul indicatoarelor (sub 0,001 biți pe octet).
- **`rapid`**: modelul sare peste octeții copiați. Decodarea e mult mai rapidă pe date repetitive, iar costurile literalilor sunt estimate.

## De ce nu e greedy și nu e Huffman

- Nicio copiere nu e aleasă pentru că e cea mai lungă. Fiecare alegere e o muchie cu preț, iar decizia o ia drumul minim pe tot blocul (1 MiB).
- Alegerea finală se face după costul exact, simulat, nu după o estimare locală.
- Nu există coduri cu număr întreg de biți: totul este codare aritmetică, fiecare bit costă −log₂ p.

## Rezultate măsurate

Octeți comprimați (fără antetul arhivei), Linux x86-64. Reproducere: tab-ul **Compară** din aplicație sau `python3 scripts/build_site.py`.

| Date | Mărime | SCA maxim | SCA rapid | Context mixing | LZ-aritmetic |
| --- | ---: | ---: | ---: | ---: | ---: |
| Cod sursă și documentație | 209.734 | **48.677** | 48.677 | 48.923 | 57.681 |
| Log de server web | 430.240 | **19.065** | 19.095 | 20.787 | 35.384 |
| CSV de la un senzor | 64.906 | 11.507 | 11.666 | 13.099 | **11.427** |
| Date aleatoare | 65.536 | 65.975 | 65.975 | 65.987 | 66.345 |
| Captură de ecran (pixeli) | 691.200 | 705 | 705 | 666 | **570** |
| Degradeu cu zgomot (pixeli) | 360.000 | **174.225** | 174.225 | 175.042 | 224.930 |
| Video cu o minge (cadre) | 1.382.400 | **42.907** | 43.160 | 46.612 | 47.045 |
| Video cu panoramare (cadre) | 1.152.000 | 78.534 | 74.989 | 85.046 | **74.032** |
| Text (licențe, 600 KB) | 600.000 | **58.082** | 58.420 | 58.883 | 71.391 |
| Executabil (1,5 MB) | 1.500.000 | **580.948** | 587.618 | 635.360 | 645.410 |

Ce arată tabelul:

- SCA are cel mai mic rezultat pe 6 din 10 seturi și e sub `cm-mix` pe 9 din 10.
- `lz-arith` câștigă pe date dominate de repetări lungi exacte (captură de ecran, panoramare) și, la limită, pe CSV.
- Prețul este viteza: SCA comprimă de 1,3–2 ori mai încet decât `cm-mix`. În modul `maxim` decomprimă la fel de încet ca el; în modul `rapid`, de până la 10 ori mai repede pe video.

## Viteza: verificarea în paralel cu comprimarea

Fiecare arhivă e verificată prin decomprimare completă înainte să fie scrisă. Înainte, verificarea pornea abia după comprimare și lua ~40% din timp. Acum, la fiecare segment SCA, un fir separat decodează fluxul **pe măsură ce codorul îl scrie**. Codorul publică cât din flux e definitiv la fiecare 32 KiB, iar decodorul așteaptă dacă ajunge prea aproape. La final, decodarea se compară octet cu octet cu originalul. Restul verificării rămâne neschimbat: antetul, eticheta SHA-256/HMAC, limitele, transformările inverse și SHA-256 al originalului (`bs_compress_verified`, `bs_archive_verify_known`). Fluxul nu se schimbă cu niciun bit (testat, plus ThreadSanitizer și fuzzing).

| Fișier | Înainte | Acum |
| --- | ---: | ---: |
| Text 3 MB | 6,60 s | **3,98 s** |
| Executabil 3,8 MB | 8,61 s | **5,08 s** |
| Bază de date SQLite 4 MB | 12,00 s | **7,19 s** |
| Date mixte 7 MB | 9,82 s | **5,82 s** |
| Text 10 MB (3 segmente) | 10,18 s | **8,03 s** |

(`bshk`, Apple M1. O parte din câștig vine și din compilarea lui `bshk` cu `-O2` în loc de `-Os`: +25%.)

**Ce am încercat și nu a meritat:**
- **Asamblare / SIMD scris de mână:** compilatorul folosește deja instrucțiunile NEON (`smlal`) în amestec. Restul sunt operații dependente bit după bit, deci nu există o buclă pe care asamblarea să o grăbească vizibil.
- **Flaguri de procesor** (`-mcpu=apple-m1`, `-O3`, LTO): același timp.
- **Tabele mai mici, care încap în cache:** același timp. Modelul e limitat de calcul, nu de memorie.
- **Segmente mai mici** (1 MiB, ca să lucreze mai multe nuclee): de 2 ori mai rapid, dar arhive mai mari cu 4,7% (text) până la 26% (executabile), pentru că fiecare segment își pierde contextul.

## SCA 4: rețea neuronală (opțional, experimental)

Pornește de la ideea din videoclipul 3Blue1Brown [„This algorithm changed how I think about compression” (Information theory, part 3)](https://www.youtube.com/watch?v=qbsb9DpdZ6s): **orice predictor devine compresor dacă îl legi la un codor aritmetic**. Fiecare simbol costă −log₂ p, deci un predictor mai bun (în video, un transformer de tip model de limbaj) înseamnă o arhivă mai mică. SCA lucra deja așa: predicție + codare aritmetică. SCA 4 îi adaugă un predictor neuronal.

**Cum lucrează rețeaua:**
1. Intrări: vectorii învățați (de 16 numere) ai ultimilor 4 octeți și ai cuvântului curent, plus două „memorii” ale textului recent: medii glisante ale vectorilor octeților, una scurtă (ultimii ~8 octeți) și una lungă (~64 de octeți). Este un model de limbaj pe octeți, ca în video, dar minuscul.
2. Un strat ascuns de 16 neuroni (tanh), apoi softmax pe cele 256 de valori posibile ale octetului următor.
3. Din distribuția octetului rezultă probabilitatea fiecărui bit: octeții care încep cu biții deja codați formează un interval, iar probabilitatea bitului e raportul a două sume pe acel interval.
4. Această probabilitate intră ca **încă o intrare în amestecul SCA**. Mixerul învață cât să creadă rețeaua, deci, dacă rețeaua greșește, ponderea ei scade.
5. Rețeaua învață **online**, pe chiar fișierul comprimat: după fiecare octet, un pas de gradient pe entropia încrucișată. Decodorul face exact aceiași pași, deci nu se transmite nicio pondere.

**Totul în numere întregi (virgulă fixă).** Rețelele obișnuite folosesc virgulă mobilă, care poate rotunji diferit pe procesoare și compilatoare diferite: o arhivă făcută pe Mac nu s-ar mai decomprima pe Windows. Aici tanh vine din tabelul `squash` existent, exponențiala dintr-o recurență pe întregi, iar ponderile și gradienții sunt în Q12. Verificat: o arhivă SCA 4 făcută pe macOS (ARM, 64 de biți) se decomprimă identic în WebAssembly (32 de biți, alt compilator), iar rezultatul nu depinde de numărul de fire.

**Măsurat** (200 KB din fiecare tip, mod `maxim`, Apple Silicon):

| Date | SCA 3 | SCA 4 | câștig |
| --- | ---: | ---: | ---: |
| Text (documentație) | 29.159 | 29.019 | 0,48% |
| Cod C | 31.582 | 31.334 | 0,79% |
| Cod Python | 40.944 | 40.736 | 0,51% |
| CSV | 19.779 | 19.741 | 0,19% |
| Executabil | 79.483 | 78.692 | 1,00% |
| JS / CSS | 42.445 | 42.105 | 0,80% |
| **Total** | 243.392 | 241.627 | **0,73%**, de ~4,6 ori mai lent |

Ce am încercat: 32 și 64 de neuroni au ieșit mai slab decât 16 (învață mai greu online), vectori de 24 n-au ajutat, ratele de învățare mai mari au ajutat până la un punct, iar memoria textului recent a adus +0,1%.

**Concluzie.** Peste un model de context mixing deja puternic, o rețea mică aduce sub 1%. Câștigurile mari din video vin din modele cu milioane de parametri (cmix, NNCP, modele de limbaj), care comprimă cu câțiva KB/s. De aceea SCA 3 rămâne implicit, iar SCA 4 se alege cu `versiune: 4`. Recomandarea îl măsoară automat doar la obiectivul „Arhivă cât mai mică”. Fluxul SCA 4 începe cu octetul 4, iar un decodor mai vechi îl refuză.

## SCA 3 (versiunea implicită)

Același nucleu ca SCA 2 (segmente paralele, drum minim, blocuri stocate); doar modelul statistic are trei contexte în plus,
alese după tehnicile compresoarelor cu amestec de contexte (familia PAQ): modele de coloană pentru tabele și un model de
cuvinte. Nicio decizie de parsare nu se schimbă: drumul minim rămâne singurul care alege, deci tot fără greedy.

| Context nou | Ce prinde |
| --- | --- |
| octetul de deasupra (aceeași coloană a rândului anterior) + octetul anterior | CSV, jurnale, cod indentat: rânduri de lungimi diferite, unde pasul fix al SCA 2 nu se aplică |
| octetul de deasupra + coloana | câmpuri aliniate, JSON formatat |
| cuvântul anterior + cuvântul curent | text: perechi de cuvinte frecvente |

Fluxul SCA 3 începe cu octetul 3 (SCA 2 cu 2), iar versiunea e scrisă în antetul arhivei: arhivele SCA 1 și SCA 2 se citesc
exact ca înainte, iar un decodor SCA 2 refuză un flux SCA 3 în loc să producă date greșite.

Măsurat pe cele 11 tipuri de fișiere din `docs/ANALIZA_FISIERE.md` (mod maxim; mai mic = mai bine):

| Tip | SCA 2 | SCA 3 | câștig |
| --- | ---: | ---: | ---: |
| Tabele CSV | 29 513 | 23 713 | 19,7% |
| JSON | 10 316 | 9 044 | 12,3% |
| Jurnale | 11 068 | 10 812 | 2,3% |
| Baze de date (SQLite) | 53 909 | 53 210 | 1,3% |
| Pagini web | 19 407 | 19 202 | 1,1% |
| Cod sursă | 52 376 | 51 836 | 1,0% |
| Imagini BMP | 18 919 | 18 731 | 1,0% |
| Executabile | 45 028 | 44 668 | 0,8% |
| Documente text | 17 646 | 17 534 | 0,6% |
| Sunet WAV | 210 597 | 209 748 | 0,4% |
| Deja comprimate | 262 443 | 262 443 | 0 |
| **Total** | 731 222 | 720 941 | **1,4%** |

Niciun tip nu iese mai prost; timpul crește cu ~4%. Datele CSV, JSON și jurnale sunt generate (structură reală, conținut
aleator), deci câștigul pe fișiere reale poate fi mai mic; pe text și cod reale câștigul e 0,6–1%.

## SCA 2

Aceeași idee (S, C, A), cu motorul refăcut pentru viteză. Arhivele SCA 1 se citesc în continuare: antetul lor nu are parametrul `versiune`, iar motorul îl completează cu 1.

**Ce s-a schimbat:**

1. **Modelul statistic citește contextele pe jumătăți de octet.** O „găleată” de 64 de octeți (o linie de cache) ține toate cele 15 noduri ale unei jumătăți de octet, cu o semnătură contra coliziunilor și două locuri alternative. Rezultă 2 accese la memorie pe octet și context, nu 8. Ordinul 0 și ordinul 1 sunt tabele directe.
2. **Trei rețele de amestec** (după biții octetului curent, după octetul anterior și după starea potrivirii), unite de un strat final învățat, apoi **două etape APM**. A doua e indexată direct cu octetul anterior, nu prin dispersie: e mai rapidă cu 40% și comprimă puțin mai bine decât varianta cu trei etape dispersate.
3. **Blocurile incompresibile** (entropie peste 7,95 biți pe octet și fără copieri) se stochează direct, semnalate printr-un singur bit, fără să ruleze modelul. Datele aleatoare, JPEG-urile și ZIP-urile trec cu ~20 MB/s în loc de 0,5 MB/s.
4. **Drumul minim se oprește** când o trecere câștigă sub 0,05%. Punctele de plecare suplimentare rulează doar dacă blocul are copieri.
5. **Paralelism, cu rezultat identic** indiferent de numărul de fire:
   - în fiecare segment, un fir caută copierile și rulează modelul pentru blocul următor, cât timp firul principal calculează drumul minim și scrie blocul curent;
   - segmentele de 4 MiB se comprimă **și se decomprimă** în paralel. Numărul de fire depinde de nuclee și de un buget de ~1,5 GiB de memorie, cu cel mult 8.
6. **Modul `rapid`** folosește mai puține contexte, iar decodorul nu rulează modelul pe octeții copiați. Pe date repetitive (video, loguri) decomprimarea e de câteva ori mai rapidă.

Fluxul începe cu `0x02` și log₂ al mărimii segmentului, urmate de numărul de segmente și de lungimile fiecăruia (varint). Fiecare segment este un flux aritmetic propriu, cu un bit „bloc stocat” la începutul fiecărui bloc de 1 MiB.

**Măsurat** (Apple Silicon, nucleul C, octeți comprimați fără antetul arhivei):

| Date | Mărime | SCA 1 | SCA 2 `maxim` | SCA 2 `rapid` |
| --- | ---: | ---: | ---: | ---: |
| Cod sursă și documentație | 274.860 | 62.097 | **61.108** | 61.737 |
| Log de server web | 430.240 | 19.065 | **18.630** | 18.986 |
| CSV de la un senzor | 64.906 | 11.507 | **11.240** | 11.768 |
| Date aleatoare | 65.536 | 65.975 | **65.549** | 65.549 |
| Degradeu cu zgomot (pixeli) | 360.000 | 174.225 | **171.200** | 173.209 |
| Video cu o minge (cadre) | 1.382.400 | 42.907 | **42.521** | 42.968 |
| Cod Python (16 MiB) | 16.777.216 | **1.733.157** | 1.736.686 | 1.780.893 |
| Cod binar, bibliotecă (12 MiB) | 12.582.912 | 3.611.982 | **3.560.734** | 3.739.088 |

| Viteză (MB/s, comprimare / decomprimare) | SCA 1 | SCA 2 `maxim` | SCA 2 `rapid` |
| --- | --- | --- | --- |
| Fișierele mici de mai sus (un singur segment) | 0,46 / 0,70 | 0,71 / 1,21 | 0,76 / 2,30 |
| Cod Python, 16 MiB | 0,54 / 1,08 | **2,77 / 5,12** | 2,57 / 5,73 |
| Cod binar, 12 MiB | 0,42 / 0,69 | **1,78 / 2,69** | 1,59 / 4,16 |
| Video (date repetitive) | 0,36 / 0,56 | 0,65 / 1,14 | 1,01 / **12,8** |

Pe fișierele mari, SCA 2 este de 4–5 ori mai rapid, cu o compresie mai bună sau egală. Excepția e codul Python de 16 MiB, unde segmentele pierd 0,2% din copierile dintre ele. Pe un singur segment câștigul e de ~1,5×: un model de context mixing de calitate rămâne la ~1,5 MB/s pe nucleu, la fel ca lpaq sau zpaq. Pentru mai mult ar trebui renunțat la compresie.

## Parametri

| Parametru | Implicit | Rol |
| --- | --- | --- |
| `mod` | `maxim` | `maxim` sau `rapid` |
| `mem_bits` | 22 | mărimea tabelelor modelului statistic |
| `stride` | 0 | lățimea rândului pentru contextele 2D (imagini) |
| `effort` | 64 | candidați de copiere verificați pe poziție |
| `passes` | 3 | recalculări ale drumului minim |
| `versiune` | 3 | 4: plus rețeaua neuronală (experimental, mai lent); 3: plus coloane de tabel și perechi de cuvinte; 2: motorul paralel; 1: fluxul inițial (arhivele vechi) |

## Testare

`tests/test_core.py` verifică reversibilitatea în ambele moduri, că SCA nu e mai slab decât `cm-mix` cu mai mult de 1% și că fluxurile corupte nu produc depășiri. `native/fuzz_core.c` rulează decodoarele SCA 1 și SCA 2 pe fluxuri mutate, cu AddressSanitizer și UBSan. `tests/test_sca2.py` verifică reversibilitatea pe cazuri limită și pe mai multe segmente, că fluxul este identic cu 1 fir și cu N fire, că arhivele SCA 1 vechi se citesc și că SCA 2 nu comprimă mai prost decât SCA 1.
