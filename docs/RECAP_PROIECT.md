# BitShrink: recapitularea completă a proiectului

> Document de lucru pentru echipă și pentru Claude Code. Conține toate cerințele din propunerea de proiect, starea fiecăreia, regulile, arhitectura, rezultatele și ideile de dezvoltare. Citiți-l împreună cu `CLAUDE.md` (reguli tehnice și arhitectura actuală) și `README.md`. Starea la zi a aplicației C, a SCA 3, a programului mic `bshk` și a găzduirii site-ului este în `README.md`, `docs/SCA.md`, `docs/PACHETE.md` și `docs/DEPLOY.md`.

---

## 1. Date generale (din propunere)

| Câmp | Valoare |
| --- | --- |
| Disciplina | APA, proiect de an, UTM |
| Departamentul | Ingineria Software |
| Programul de studii | Securitate Informațională |
| Echipa | 1. Avram Alexandru (SI-251) · 2. Bulai Constantin (SI-251) · 3. Ivasenco Alex (TI-251) |
| Tema | **Aplicația BitShrink**: un program de compresie |
| Fișierul propunerii | `Proiect an/Propunere_Proiect_010312 (1).docx` |

### Descrierea problemei (din propunere)
Pozele, videoclipurile și documentele mari umplu rapid spațiul de stocare. De multe ori depășesc limita permisă la trimiterea prin e-mail sau prin aplicații de mesagerie. Transferul lor necomprimat prin date mobile durează mult și consumă inutil abonamentul de internet.

### Scopul (din propunere)
Dezvoltarea unei aplicații software pentru compresia și decompresia datelor (text, imagine și video), care să reducă dimensiunea acestora **fără pierderea datelor**.

### Condiție suplimentară stabilită de echipă
**Nicio metodă greedy și nicio codare Huffman.** Toți algoritmii folosesc decizii optime sau globale (programare dinamică, drum minim, lookahead) sau modelare statistică (codare aritmetică).

---

## 2. Obiectivele din propunere: starea fiecăruia

| # | Obiectiv (din propunere) | Stare | Unde / ce lipsește |
| --- | --- | --- | --- |
| 1 | A elabora concepția sistemului informațional | ✅ gata | `docs/CONCEPTIE.md`: problemă, scop, utilizatori, cerințe funcționale și nefuncționale. |
| 2 | A stabili entitățile participante: utilizator, fișier text/imagine/video, arhivă comprimată, parametri de compresie | ✅ gata | `docs/CONCEPTIE.md`, secțiunea 2: tabelul entităților și diagrama de clase; desenate și pe site. |
| 3 | A modela funcțional platforma: diagrame de cazuri de utilizare și fluxuri de date | ✅ gata | `docs/CONCEPTIE.md`, secțiunea 3: cazuri de utilizare, DFD nivel 0 și 1, diagramă de secvență (Mermaid); desenate pe site, secțiunea „Proiectul”. |
| 4 | A proiecta arhitectura modulară a aplicației | ✅ gata | Arhitectură pe plugin-uri: `registry.py` + `algorithms/`, `transforms/`, `plugins/`; motorul `engine.py` e separat de interfață. |
| 5 | A elabora funcționalitatea de încărcare și selecție a fișierelor de intrare (text, imagini, video) | ✅ gata | Încărcare din bara laterală, detectarea automată a tipului, 7 seturi demo, eșantion configurabil, număr maxim de cadre video. |
| 6 | A implementa compresia/decompresia pentru text și fișiere generale (LZW, LZ77 sau RLE): dicționare de secvențe (LZW), referințe la subsecvențe anterioare (LZ77), codificarea repetițiilor consecutive (RLE) | ✅ gata, extins | **Toate trei**, în variante non-greedy: `lzw-fp` (flexible parsing), `lz77-opt` (parsing bit-optimal), `rle-opt` (programare dinamică). În plus: `arith` (codare aritmetică ordin 0/1/2) și transformările `bwt` + `mtf`. |
| 7 | A implementa compresia/decompresia pentru imagini (RLE pe canale de culoare), aplicat separat pe fiecare canal (R, G, B), eficient pentru zone uniforme | ✅ gata, extins | Imaginile sunt încărcate **planar** (canalele separate) și comprimate cu `rle-opt` sau orice alt algoritm. În plus: filtrele predictive `pred-sub`, `pred-up`, `pred-grad`. Restaurarea se face în PNG, identic pixel cu pixel. |
| 8 | A implementa compresia/decompresia pentru video: cadru de referință + diferențe față de cadrele următoare (Frame Differencing) | ✅ gata, cu limită | Transformarea `video-delta` (OpenCV). Restaurarea se face în FFV1 `.mkv` sau ca un folder de cadre PNG. **Limită**: lucrează pe cadrele decodate dintr-un MP4 care e deja comprimat cu pierderi (vezi secțiunea 3). |
| 9 | A elabora funcționalitatea de configurare a opțiunilor și parametrilor de compresie | ✅ gata | Fiecare plugin declară `Param(...)`, iar interfața generează controalele automat. Se pot compara mai multe valori deodată (ex. ordinul 0/1/2). Lanțurile de transformări se aleg manual sau din presetări. |
| 10 | A dezvolta interfața grafică (GUI) | ✅ gata | Aplicația de calculator (`desktop.py` + `bitshrink/service`): un singur ecran „trage fișierul”, plus tab-ul Compară; se folosește și din clic dreapta, ca un arhivator. Laboratorul Streamlit (`app.py`) rămâne pentru analiză. |
| 11 | A crea funcționalitatea de comparare și analiză înainte și după compresie: dimensiune inițială vs. finală, rată de compresie, timp de procesare | ✅ gata, extins | Dimensiune, %, rată x:1, biți/octet, timpi de comprimare și decomprimare, MB/s, entropia de ordin 0, frontiera Pareto, „cum gândește algoritmul”, benchmark pe mai multe fișiere, export CSV. |
| 12 | A testa sistemul și a valida integritatea datelor obținute în urma decompresiei | ✅ gata | SHA-256 verificat la fiecare rulare. `tests/test_plugins.py` testează automat toate plugin-urile; arhivele corupte sunt respinse. **De făcut**: raportul de testare pentru documentație. |

Legendă: ✅ gata · 🟡 parțial · 🔴 nefăcut.

---

## 2b. Adăugat în noiembrie (după prima recapitulare)

- **SCA (Sandu-Costea-Alex)**, algoritmul echipei: model statistic + copieri, arbitrate prin drum minim. Cel mai mic rezultat pe 6 din 10 seturi de test. Detalii și cifre: `docs/SCA.md`.
- **Tab-ul „Compară”** în aplicația web/desktop: cursă animată, duel, grafic viteză–compresie, redarea deciziilor, tabel sortabil cu export CSV (`bitshrink/lab.py`, `/api/lab`, `service/static/labview.js`).
- **Site de prezentare** în `website/`, cu date măsurate și aceleași vizualizări; servit de aplicație la `/despre/` și publicabil pe GitHub Pages (`.github/workflows/site.yml`).
- **Pachete pentru Windows, macOS și Linux**: fluxul de build atașează pachetele la *Releases* la fiecare tag `v*`. Pachetul Linux a fost construit și pornit cu succes; cele pentru Windows și macOS se construiesc pe GitHub Actions.
- **Obiectivele 1–3** din propunere: `docs/CONCEPTIE.md`.

De făcut de echipă: urcarea proiectului pe GitHub, completarea `website/config.js`, rularea fluxurilor, rescrierea propunerii .docx.

### Simplificare „ca un arhivator” (16 noiembrie)

- **Fără Docker.** `Dockerfile`, `deploy/` și `.dockerignore` au fost scoase din proiect; aplicația se instalează și rulează local. Pe internet se găzduiește doar site-ul static.
- **Acțiuni rapide** (`bitshrink/quick.py`): `desktop.py fisier` comprimă lângă original cu metoda recomandată, `desktop.py arhiva.bshk` restaurează lângă arhivă. Merg și folderele (împachetate într-un tar necomprimat, marcat, apoi comprimat). Nimic nu se suprascrie.
- **Integrare cu sistemul** (`bitshrink/integrate.py`): clic dreapta „Comprimă cu BitShrink” și asocierea `.bshk` pe Windows și Linux, doar în profilul utilizatorului; pe macOS prin `Info.plist` din pachet. Netestat încă pe Windows și macOS.
- **Un singur ecran** în aplicație: fișierul tras este comprimat automat, o arhivă `.bshk` este restaurată; măsurătorile stau sub „Vezi măsurătorile”, iar „Aleg eu metoda” readuce alegerea manuală.

## 3. Probleme găsite în propunere și cum le tratăm

| Problemă | Explicație | Rezolvare propusă |
| --- | --- | --- |
| **Problema și soluția nu se potrivesc** | JPEG, HEIC, MP4, DOCX și PDF sunt deja comprimate. LZW/LZ77/RLE nu mai câștigă nimic pe ele (0–2%) și uneori măresc fișierul. Pe un MP4, compresia fără pierderi a cadrelor decodate dă un rezultat de zeci de ori mai mare decât MP4-ul. | Reformularea scopului (mai jos). Aplicația afișează deja un avertisment când arhiva depășește fișierul sursă. |
| RLE pe fotografii | Nu există repetiții consecutive, deci RLE mărește fișierul. | Filtre predictive înainte de RLE și comparația cu alți algoritmi direct în aplicație. |
| LZ77 fără codare entropică e slab | Perechile (distanță, lungime) se emit „brute”. | Coduri Elias gamma + clase de distanță + parsing bit-optimal; opțional LZ77 + codare aritmetică (idee). |
| Lipsește componenta de securitate | Programul este Securitate Informațională. | Implementat: SHA-256, limite contra „zip bomb”, validare strictă. Idee: criptare AES-GCM opțională. |
| Lipsesc stack-ul, rolurile, calendarul, criteriile, riscurile | Comisia le va cere. | Secțiunile 7–9 din acest document. |
| „Program minimalist” vs. 12 obiective | Contradicție în temă. | Eliminarea cuvântului „minimalist” sau înlocuirea lui cu „modular”. |
| Greșeli de formă | Departmentu → Departamentul; Informationala → Informațională; „Programul de studii :” → „Programul de studii:”; Aplicatie → Aplicația; „video),reducând” → „video), reducând”; „funcționalul” → „funcționalitatea”; „Pozele… mai mereu” → „Fotografiile… frecvent”; punct lipsă la finalul descrierii problemei. | De corectat în .docx. |

### Scopul reformulat (propunere pentru .docx)
> Dezvoltarea unei aplicații modulare pentru compresia și decompresia **fără pierderi** a datelor necomprimate (text, cod, tabele, imagini raster, cadre video) și pentru **compararea experimentală** a algoritmilor de compresie (RLE, LZW, LZ77, codare aritmetică), implementați **fără metode greedy și fără codare Huffman**. Aplicația asigură integritatea datelor prin sume de control SHA-256 și protecția la arhive malițioase.

---

## 4. Ce există acum: aplicația `BitShrink2/`

### Funcționalități
- **Interfață Streamlit cu 5 tab-uri:**
  1. Comparare algoritmi;
  2. Cum gândește fiecare algoritm;
  3. Benchmark pe mai multe fișiere;
  4. Comprimare / Decomprimare;
  5. Algoritmi & plugin-uri.
- **CLI:** `python3 main.py list | compare | compress | decompress`.
- **Arhiva `.bshk` v2:** antet JSON cu algoritmul, parametrii, lanțul de transformări, SHA-256 și metadatele.

### Arhitectura
```
app.py, main.py               interfețe (fără logică de compresie)
bitshrink/registry.py         Algorithm, Transform, Param, Segment, CompressResult + discover()
bitshrink/engine.py           Config, run, compare, pareto_front, format .bshk, verificare
bitshrink/media.py, demo.py   încărcare imagini/video, date demo
bitshrink/algorithms/         rle_opt, lzw_fp, lz77_opt, arith
bitshrink/transforms/         bwt_mtf, predictors, video_delta
plugins/                      _template_algoritm (punctul de plecare pentru un algoritm nou)
tests/test_plugins.py         testează automat orice plugin
```

### Algoritmii și de ce nu sunt greedy
| Cheie | Algoritm | Decizia non-greedy |
| --- | --- | --- |
| `rle-opt` | RLE-optim | Programare dinamică O(n) pe toate segmentările în blocuri de repetiție și blocuri literale. |
| `lzw-fp` | LZW-FP | Flexible parsing (lookahead de o frază); euristică, fără garanție de minim pe dicționarul dinamic. |
| `lz77-opt` | LZ77-optim | Drum minim în DAG cu costuri exacte în biți (Ferragina, Nitto, Venturini); muchii maximale. |
| `arith` | Aritmetic | Fără parsing; fiecare simbol costă −log₂ p biți (fracțiuni de bit). |
| `store` | Stocare | Referința de 100% din grafice. |

### Rezultate măsurate
| Date | Cel mai bun | Observație |
| --- | --- | --- |
| Text 60 KB | BWT → MTF → Aritmetic: 29,6% | LZ77-optim 33,6%; LZW-FP 44,7%; Aritmetic O1 48,6%; RLE 95,1% |
| Text 300 KB | LZ77-optim | cu 7% mai puțini biți decât LZ77 greedy cu același format |
| Captură de ecran PNG | ~3% din pixeli | totuși mai mare decât PNG-ul sursă |
| Video sintetic (24 cadre) | ~6% din cadre | cu diferențe între cadre |
| Date aleatoare | ~100,6% | incompresibile, cum era de așteptat |

### Limite
- Python pur, deci lent: în jur de 0,1–2 MB/s. LZW-FP e cel mai lent pe zone uniforme.
- Pe surse deja comprimate (JPEG, MP4), arhiva iese mai mare decât sursa.
- Aplicația rulează pe Mac (macOS, Apple Silicon); pe Windows și Linux pachetele se construiesc prin GitHub Actions.

---

## 5. Idei de dezvoltare (prioritizate)

### A. Necesare pentru predare
1. Rularea pe Mac: `.venv`, `pytest`, `streamlit run app.py`, plus `.vscode/launch.json`.
2. Rescrierea propunerii .docx (scop, corecturi, secțiunile 7–9).
3. Diagramele (obiectivul 3): Use Case, DFD 0/1, diagrama de clase, secvența comprimare/decomprimare.
4. Raportul de testare: tabelul de teste, capturi, rezultatele SHA-256.
5. Prezentarea pentru susținere: problema → de ce nu greedy → demo live → rezultate.

### B. Algoritmi noi (ca plugin-uri, fără a modifica `app.py`)
- **LZ77 + codare aritmetică** (stil LZMA): parsing optimal cu prețuri date de modelul adaptiv. Probabil cel mai bun raport.
- **PPM** (Prediction by Partial Matching) sau **context mixing** simplu: amestecul a 2–3 modele de context.
- **LZ78 cu flexible parsing**, pentru comparația directă LZ78 vs. LZW.
- **Re-Pair / gramatici** (atenție: Re-Pair clasic e greedy; de discutat o variantă optimizată).
- **Parsing optimal pe blocuri** cu partiționare optimă prin programare dinamică (Ferragina et al.).
- **Referințe externe** (doar pentru comparație, marcate clar): zlib, bz2, lzma din biblioteca standard Python. Folosesc Huffman sau greedy, deci apar numai ca termen de comparație.

### C. Securitate (specific programului SI)
- **Criptare opțională AES-GCM** după compresie (biblioteca `cryptography`, cheie derivată din parolă cu PBKDF2/scrypt). Ordinea contează: întâi compresia, apoi criptarea.
- **Model de amenințări** în raport: arhive malițioase, „zip bomb”, alterare, atacuri de tip CRIME/BREACH (compresie + criptare + date controlate de atacator).
- **Fuzzing** al decodoarelor cu arhive aleatoare sau mutate (hypothesis / atheris).
- **Semnătură digitală** opțională a arhivei (Ed25519).

### D. Performanță și utilizare
- Numba sau Cython pentru LZ77 și codarea aritmetică; rularea comparațiilor în procese paralele.
- Procesarea pe blocuri (streaming) pentru fișiere mari.
- Raport PDF/HTML exportabil din tab-ul de comparare.
- Corpusuri standard pentru benchmark: Canterbury, Calgary, Silesia.
- Distribuire ca aplicație desktop (PyInstaller / Briefcase) sau publicare pe Streamlit Community Cloud.

---

## 6. Conținut propus pentru diagrame (obiectivul 3)

**Actori:** Utilizator (student / cercetător), Dezvoltator de plugin.

**Cazuri de utilizare:**
- Încarcă fișier / alege date demo
- Configurează algoritmii, parametrii și lanțul de transformări
- Rulează comparația
- Vizualizează rezultatele: grafice, Pareto, „cum gândește”
- Rulează benchmark pe mai multe fișiere
- Comprimă și descarcă `.bshk`
- Decomprimă și verifică integritatea (SHA-256)
- Exportă CSV
- Adaugă / reîncarcă un plugin (Dezvoltator)

**DFD nivel 0:**
- Utilizator → [fișier, configurație] → **BitShrink** → [arhivă `.bshk`, fișier restaurat, rapoarte] → Utilizator.

**DFD nivel 1:**
1. Încărcare și detectare tip
2. Transformări (BWT/MTF/predicție/delta cadre)
3. Codare (algoritm)
4. Împachetare `.bshk` + SHA-256
5. Decodare + verificare
6. Analiză / statistici

Depozite de date: registrul de plugin-uri, istoricul sesiunii.

**Entități:**
- Utilizator
- Fișier sursă (nume, tip, dimensiune, date brute, metadate)
- Configurație (algoritm, parametri, lanț)
- Arhivă comprimată (antet, payload, SHA-256)
- Rezultat comparație (dimensiune, timpi, verificare, segmente)
- Plugin (algoritm / transformare)

---

## 7. Stack tehnologic
Python ≥ 3.10 · NumPy · Pillow · OpenCV (video) · Streamlit (GUI) · Plotly (grafice) · pandas · pytest. Plugin-urile sunt Python simplu, descoperite automat.

## 8. Împărțirea rolurilor (propunere)
| Membru | Responsabilități |
| --- | --- |
| Avram Alexandru | Arhitectură, motor (`engine`, `registry`), LZ77-optim, codare aritmetică, integrare și GUI |
| Bulai Constantin | RLE-optim, LZW-FP, BWT/MTF, testare (pytest, fuzzing), raport de testare |
| Ivasenco Alex | Imagini (canale + predictori), video (frame differencing), securitate (AES-GCM, model de amenințări), diagrame UML/DFD |

## 9. Calendar orientativ (de ajustat la termenele reale)
| Etapă | Livrabil |
| --- | --- |
| 1 | Propunerea corectată, concepția, diagramele (obiectivele 1–3) |
| 2 | Algoritmii de bază + format arhivă + teste (obiectivele 4–8, 12) — **gata în cod** |
| 3 | GUI + comparare + parametri (obiectivele 9–11) — **gata în cod** |
| 4 | Extensii: LZ77 + aritmetic, AES-GCM, optimizări |
| 5 | Raport final, prezentare, demo |

## 10. Criterii de succes măsurabile
- 100% din testele de reversibilitate trec: decomprimarea reproduce fișierul bit cu bit, verificat prin SHA-256.
- Pe text, cel mai bun algoritm atinge o rată comparabilă cu gzip: țintă ≤ 35% din original pe corpusul de test.
- LZ77-optim folosește mai puțini biți decât varianta greedy cu același format: măsurat ≈ 7%.
- Aplicația respinge 100% din arhivele corupte sau malițioase din setul de teste.
- Un algoritm nou se adaugă printr-un singur fișier, fără modificarea interfeței.

## 11. Riscuri
| Risc | Atenuare |
| --- | --- |
| Viteză mică în Python | Eșantionare în UI; Numba/Cython; procese paralele |
| Comisia observă problema JPEG/MP4 | Scopul reformulat + avertismentul din aplicație + explicația în raport |
| Video: dependența de OpenCV / codecuri | Restaurarea cade automat pe cadre PNG |
| Mediul Python pe Mac (versiune veche) | Python 3.11+ de pe python.org; `.venv` creat de lansator |

## 12. Bibliografie de bază
- Storer & Szymanski, *Data compression via textual substitution*, JACM 1982
- Matias & Sahinalp, *On the optimality of parsing in dynamic dictionary based data compression*, SODA 1999
- Ferragina, Nitto, Venturini, *On the bit-complexity of Lempel–Ziv compression*, SIAM J. Comput. 2013
- Witten, Neal, Cleary, *Arithmetic coding for data compression*, CACM 1987
- Duda, *Asymmetric numeral systems*, arXiv:1311.2540
- Burrows & Wheeler, *A block-sorting lossless data compression algorithm*, DEC SRC 124, 1994
- Raportul de cercetare „Compresie fără greedy”: https://claude.ai/artifact/DBX2iiKSe63ocGnDrzReYP
