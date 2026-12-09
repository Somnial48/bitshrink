# BitShrink 3: compresie fără pierderi care alege singură metoda

Aplicație de compresie **fără pierderi**, **fără metode greedy** și **fără codare Huffman**. Pentru fiecare fișier detectează tipul real, măsoară algoritmii potriviți pe conținutul lui și recomandă varianta cea mai bună. Se folosește ca un arhivator obișnuit: clic dreapta pe fișier, iar arhiva apare lângă el.

## Folosire, pe scurt

| Vreau să… | Fac așa |
| --- | --- |
| comprim un fișier sau un folder | clic dreapta → **Comprimă cu BitShrink**, sau îl trag peste iconița aplicației. Apare `nume.bshk` lângă original. |
| comprim mai multe fișiere într-una singură (ca .zip) | le selectez, clic dreapta → **Comprimă cu BitShrink** (macOS: Quick Actions; Windows: **Trimite către → BitShrink (o singură arhivă)**), sau în Arhivator **Comprimă într-o singură arhivă**. Apare `Arhivă.tar.bshk`, care se restaurează ca folder. |
| restaurez o arhivă | dublu-clic pe `.bshk` în Finder/Explorer. Fișierul (sau folderul) apare lângă arhivă. |
| văd ce e într-o arhivă, scot doar ce vreau | în aplicație, **dublu-clic pe arhivă**: o deschide ca în WinRAR. Intri în foldere, dublu-clic pe un fișier îl deschide, iar **Extrage** întreabă unde: *aici*, *într-un folder nou* sau *în alt folder…* |
| aleg numele arhivei, viteza sau o parolă | butonul **Comprimă** din aplicație: nume, *o singură arhivă / câte una*, comprimare *Rapidă / Normală / Maximă*, parolă |
| compar algoritmii | **Mai mult → Compară** din aplicație (partea tehnică stă ascunsă sub „Mai mult”). |

**Aplicația, ca WinRAR / 7-Zip:** bară cu butoane mari (*Comprimă*, *Extrage*, *Vezi conținutul*, *Testează*, *Informații*, *Ajutor*), adresa ca „Acasă › Documente › Proiect”, meniu de clic dreapta în listă (*Extrage aici*, *Extrage în „nume”*, *Comprimă în „nume.bshk”*…), scurtăturile Alt+A (comprimă) și Alt+E (extrage). La prima pornire, *Ajutor* explică totul în 3 pași; arhivele cu parolă cer parola singure.

Nimic nu este suprascris: dacă numele există, rezultatul devine `nume (2)`. Metoda este aleasă prin măsurători pe conținutul fișierului; fiecare arhivă este decomprimată și verificată înainte de a fi scrisă.

Meniul de clic dreapta și asocierea `.bshk` se adaugă din aplicație (butonul „Adaugă în meniul de clic dreapta”) sau cu `BitShrink --integreaza`; se scot cu `--dezintegreaza`. Totul se scrie doar în profilul utilizatorului, fără drepturi de administrator. Pe macOS integrarea adaugă două Quick Actions în Finder (clic dreapta → Quick Actions → „Comprimă cu BitShrink” / „Dezarhivează cu BitShrink”); pe Windows, aceleași două comenzi în meniul Explorer, plus „Trimite către → BitShrink (o singură arhivă)”, fiindcă Explorer pornește meniul de clic dreapta separat pentru fiecare fișier.

**Clic dreapta = cât mai rapid.** Acțiunea din meniu nu măsoară toți algoritmii: comprimă direct cu SCA 3 (cel mai bun pe toate tipurile compresibile măsurate; la foldere și la mai multe fișiere, cu antetele tar separate), apoi verifică SHA-256 și păstrează mărimea originală dacă e nevoie. Iese aceeași arhivă ca varianta cu măsurare, de 4–7 ori mai repede (codul proiectului: 2,4 s față de 9,2 s; 10 MB de poze: 0,95 s față de 6,7 s). Decide **asistentul** („mini AI”, k vecini învățați din 330 de fișiere măsurate, `scripts/antreneaza_asistent.py`): conținutul deja comprimat se stochează direct, iar imaginile și sunetul cu rânduri de lungime fixă primesc contextele 2D ale SCA (BMP −42,7%, WAV −9,3%). Vezi [docs/ALGORITMI.md](docs/ALGORITMI.md), secțiunea 11.1. În aplicație, Arhivatorul măsoară în continuare după obiectivul ales.

## Varianta mică: bshk

Doar comprimare și decomprimare, din linia de comandă, într-un singur executabil de ~300 KB (fără fereastră):
`bshk c fișier|folder`, `bshk x arhiva.bshk`, `bshk t`, `bshk l`. Se construiește cu `python scripts/build_mini.py`;
detalii în `docs/PACHETE.md`.

## Pornire

| Mod | Cum |
| --- | --- |
| Aplicație (pachet gata făcut) | macOS `.dmg`, Windows `…-Setup-windows-x64.exe`, Linux, **Android `.apk`**, vezi [docs/PACHETE.md](docs/PACHETE.md) |
| Aplicație, din sursă | `python3 scripts/build_app.py` (aplicația C) sau `python3 desktop.py` (versiunea Python, de referință) |
| Acțiune rapidă din terminal | `python3 desktop.py fisier` · `python3 desktop.py arhiva.bshk` (opțiuni: `--maxim`, `--rapid`, `--parola X`) |
| Linie de comandă completă | `python3 main.py analyze fisier` · `python3 main.py compress fisier --auto` |
| Laborator de analiză (Streamlit) | `python3 -m streamlit run app.py` |
| Site (prezentare + aplicația în browser) | `python3 scripts/gazduieste_site.py` → `site-gata/`, gata de tras în https://app.netlify.com/drop; sau `--publica netlify\|cloudflare\|vercel`, `--retea` pentru prezentări, GitHub Pages automat ([docs/DEPLOY.md](docs/DEPLOY.md)) |

Lansatoarele creează `.venv`, instalează dependențele și compilează nucleul C. Fără compilator, algoritmii de bază rulează în Python (același format, mai lent), iar `sca`, `cm-mix`, `lz-arith`, `pred-med` și `video-mc` nu sunt disponibili. După orice actualizare a surselor rulați `python3 scripts/build_native.py`; cu un nucleu vechi, aplicația pornește, dar anunță că SCA lipsește.

## Compararea algoritmilor

Tab-ul **Compară** din aplicație rulează toți algoritmii pe același eșantion (un fișier al vostru sau un set demonstrativ) și arată:

- **cursa**: o animație cu mărimea arhivei fiecărui algoritm pe măsură ce fișierul e parcurs, sau cu timpul de comprimare; cursorul oprește cursa în orice punct;
- **duelul**: doi algoritmi față în față, biți pe octet zonă cu zonă;
- **viteză față de compresie**, cu frontiera Pareto;
- **redarea deciziilor**: primii octeți colorați decizie cu decizie, cu costul fiecăreia;
- tabelul complet, cu export CSV.

Fiecare rezultat este comprimat, decomprimat și verificat. Aceleași vizualizări, cu date măsurate, sunt pe site-ul din `website/` (în aplicație: „Despre proiect”).

## Cum alege algoritmul

1. Tipul se detectează după conținut (peste 40 de formate), nu după extensie. Se citesc și structurile: rândul BMP, cadrul audio WAV, pagina SQLite, înregistrări de lungime fixă.
2. Candidații potriviți rulează pe date reale, fiecare fiind și decomprimat și verificat. Fișierele peste 2 MB se măsoară pe trei eșantioane, iar interfața marchează rezultatul ca estimat.
3. Alegerea urmează obiectivul: `maxim`, `echilibrat` sau `rapid`. Dacă nimic nu câștigă peste 1%, recomandarea este stocarea.

Pentru fiecare fișier puteți păstra recomandarea sau alege orice altă metodă din clasament.

**Două moduri de restaurare.** Implicit, fișierul revine identic octet cu octet. Pentru imagini și video există și modul „pixeli”: comprimă imaginea sau cadrele decodate și restaurează pixeli identici, într-un fișier PNG sau MKV nou, nu originalul. Un MP4 sau JPEG e deja comprimat cu pierderi, deci în modul octeți câștigul e mic, iar decodat ocupă mult mai mult; aplicația arată ambele cifre.

## Algoritmi

| Cheie | Metodă | De ce nu e greedy și nu e Huffman |
| --- | --- | --- |
| `sca` | **SCA (Sandu-Costea-Alex)**, algoritmul echipei: model statistic + copieri, vezi [docs/SCA.md](docs/SCA.md) | drum minim între predicție și copiere, ales după costul exact; totul codat aritmetic |
| `cm-mix` | context mixing: ordine 0–6, cuvinte, vecini 2D, predicție de potrivire, amestec logistic | nu există parsare; fiecare bit costă −log₂ p |
| `lz-arith` | LZ cu repetări de distanță + codare aritmetică adaptivă | drum minim recalculat cu prețuri actualizate |
| `lz77-opt` | LZ77 cu coduri Elias gamma | drum minim în graful candidaților |
| `lzw-fp` | LZW cu flexible parsing | lookahead de o frază; euristică, fără garanție de minim pe dicționar dinamic |
| `rle-opt` | RLE | programare dinamică, optim exact |
| `arith` | codare aritmetică adaptivă ordin 0/1/2 | fără parsare |
| `store` | stocare | fără decizii |

Transformări: `bwt` (SA-IS), `mtf`, `pred-sub/up/grad/med`, `color-sub`, `delta-octeti`, `delta-stride`, `video-delta`, `video-mc` (căutare exhaustivă pe bloc). Niciuna nu folosește Huffman; exportul PNG/ZIP folosește blocuri stocate, ca să nu intre Deflate. În modul pixeli, *citirea* unui JPEG/PNG existent decodează formatul acestuia cu Pillow/OpenCV.

Nucleul C (`native/bitshrink_core.c`) produce pentru algoritmii de bază exact aceleași fluxuri ca implementările Python, verificat în teste.

## Arhitectura

```
desktop.py, main.py, app.py   aplicație (și acțiuni rapide pe fișiere), CLI, laborator Streamlit
native/                       nucleul C și fuzzerul decodoarelor
bitshrink/
  registry.py                 clase de bază, descoperirea plugin-urilor
  engine.py                   lanțuri, format .bshk v3, verificare, comparare
  detect.py, advisor.py       detectarea tipului, recomandarea măsurată
  lab.py                      compararea pentru animații: curbe și decizii
  media.py, demo.py           imagini, video, date demonstrative
  algorithms/, transforms/    plugin-uri incluse
  service/                    API FastAPI, joburi izolate, interfața web
plugins/                      plugin-uri externe (dezactivate în serviciu)
website/                      site-ul de prezentare (static); date generate de scripts/build_site.py
docs/                         CONCEPTIE.md (obiectivele 1-3, diagrame), SCA.md, DEPLOY.md, PACHETE.md,
                              ANALIZA_FISIERE.md, ALGORITMI.md (fiecare algoritm pas cu pas, pentru raport),
                              RECAP_PROIECT.md (cerintele din propunere si starea lor)
```

**Un algoritm nou = un singur fișier**: copiați `plugins/_template_algoritm.py`, decomentați `@register_algorithm`, implementați `compress` / `decompress`.

## Securitate

- **Integritate:** eticheta SHA-256 acoperă toată arhiva, inclusiv antetul; conținutul e verificat separat după restaurare.
- **Autenticitate (cu parolă):** HMAC-SHA-256 cu cheie derivată prin scrypt. SHA-256 simplu detectează coruperea, dar nu și o falsificare deliberată. Parola nu criptează conținutul.
- **Arhive ostile:** antet validat strict, numele curățate de căi, dimensiunile declarate comparate cu maximul teoretic al fiecărui algoritm.
- **Decodoarele C:** toate citirile și scrierile sunt verificate; fuzzing cu ASan și UBSan.

## Rezultate

Reproducere: `python3 scripts/benchmark.py`. Date generate determinist, Apple Silicon, procentele includ antetul arhivei.

| Date | Marime | Configuratie | % din original | Comprimare | Decomprimare | Verificat |
| --- | ---: | --- | ---: | ---: | ---: | :---: |
| Log de server web (text repetitiv) | 430,240 | Context mixing | 4.91% | 0.364 s | 0.313 s | da |
| Log de server web (text repetitiv) | 430,240 | BWT → MTF → Context mixing | 5.77% | 0.298 s | 0.265 s | da |
| Log de server web (text repetitiv) | 430,240 | BWT → MTF → Aritmetic | 6.30% | 0.017 s | 0.020 s | da |
| CSV senzor temperatura (numeric) | 64,906 | LZ-aritmetic | 18.20% | 0.026 s | 0.001 s | da |
| CSV senzor temperatura (numeric) | 64,906 | Context mixing | 20.72% | 0.060 s | 0.056 s | da |
| CSV senzor temperatura (numeric) | 64,906 | BWT → MTF → Context mixing | 22.73% | 0.048 s | 0.051 s | da |
| Date aleatoare (incompresibile) | 65,536 | Aritmetic | 101.14% | 0.001 s | 0.003 s | da |
| Date aleatoare (incompresibile) | 65,536 | Context mixing | 101.22% | 0.125 s | 0.131 s | da |
| Date aleatoare (incompresibile) | 65,536 | RLE-optim | 101.27% | 0.000 s | 0.000 s | da |
| Imagine: captura de ecran | 691,200 | LZ-aritmetic | 0.15% | 0.418 s | 0.001 s | da |
| Imagine: captura de ecran | 691,200 | Context mixing | 0.16% | 0.684 s | 0.656 s | da |
| Imagine: captura de ecran | 691,200 | pred. stanga → LZ-aritmetic | 0.17% | 0.636 s | 0.002 s | da |
| Imagine: degradeu cu zgomot (tip foto) | 360,000 | pred. stanga → Context mixing | 48.65% | 0.658 s | 0.607 s | da |
| Imagine: degradeu cu zgomot (tip foto) | 360,000 | Context mixing | 48.74% | 0.674 s | 0.712 s | da |
| Imagine: degradeu cu zgomot (tip foto) | 360,000 | pred. MED → Context mixing | 49.21% | 0.593 s | 0.614 s | da |
| Video: minge in miscare (24 cadre) | 1,382,400 | Context mixing | 3.40% | 2.612 s | 2.671 s | da |
| Video: minge in miscare (24 cadre) | 1,382,400 | LZ-aritmetic | 3.43% | 0.750 s | 0.002 s | da |
| Video: minge in miscare (24 cadre) | 1,382,400 | Δ cadre → Context mixing | 4.19% | 0.865 s | 0.922 s | da |
| Video: camera care se misca (20 cadre) | 1,152,000 | LZ-aritmetic | 6.46% | 0.185 s | 0.004 s | da |
| Video: camera care se misca (20 cadre) | 1,152,000 | Context mixing | 7.42% | 3.017 s | 3.111 s | da |
| Video: camera care se misca (20 cadre) | 1,152,000 | LZ77-optim | 9.65% | 0.027 s | 0.000 s | da |

## Teste

```bash
python3 scripts/build_native.py
python3 -m pip install -r requirements-dev.txt
python3 -m pytest tests
cc -std=c99 -g -O1 -fsanitize=address,undefined native/fuzz_core.c -o /tmp/fz -lm && /tmp/fz 8000
```
