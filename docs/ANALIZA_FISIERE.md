# Analiza: tipurile de fisiere comprimate cel mai des

Masurat pe 2026-11-22 (Darwin arm64) cu `python scripts/analiza_fisiere.py`. Fiecare esantion are 256 KiB; fiecare cifra este marimea arhivei `.bshk` (cu antet si eticheta) ca procent din original, dupa o decomprimare verificata SHA-256. Mai mic = mai bine.

Documentele, textul si codul sursa provin din proiect (continut real); restul este generat determinist cu structura fisierelor reale. „Deja comprimate” este simulat cu octeti aleatori: asa arata, pentru orice compresor, continutul unui JPEG, MP4, ZIP sau DOCX.

| Tip de fisier | Exemple | Cel mai bun | Aritmetic | Context mixing | LZ77-optim | LZ-aritmetic | LZW-FP | RLE-optim | SCA | Stocare (referinta) |
| --- | --- | --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| Documente text | scrisori, referate, notițe, documentație (.txt, .md, conținutul unui .docx) | SCA | 52.9% | 30.2% | 42.0% | 35.6% | 50.9% | 100.6% | **29.4%** | 100.3% |
| Tabele (CSV / export Excel) | rapoarte, extrase bancare, liste de persoane | SCA | 33.5% | 12.8% | 29.2% | 19.9% | 37.6% | 100.8% | **9.1%** | 100.1% |
| Date de aplicație (JSON) | răspunsuri de API, setări, exporturi din aplicații | SCA | 24.8% | 4.5% | 10.9% | 7.2% | 26.2% | 83.6% | **3.5%** | 100.1% |
| Jurnale (log-uri de server) | loguri web, de aplicație și de sistem, arhivate zilnic | SCA | 32.4% | 4.8% | 11.6% | 7.6% | 22.9% | 100.8% | **4.1%** | 100.1% |
| Pagini web (HTML, CSS, JS) | site-uri salvate, proiecte front-end | SCA | 50.6% | 21.7% | 30.1% | 25.2% | 46.0% | 99.3% | **21.0%** | 100.2% |
| Cod sursă | proiecte de programare (C, Python) | SCA | 45.8% | 20.4% | 29.6% | 24.3% | 41.2% | 93.6% | **19.8%** | 100.1% |
| Baze de date (SQLite) | agende, baze de date ale aplicațiilor de pe telefon și PC | SCA | 40.8% | 23.8% | 39.4% | 29.9% | 46.5% | 98.3% | **20.3%** | 100.1% |
| Imagini necomprimate (BMP) | capturi de ecran, scanări | SCA | 9.8% | 8.5% | 15.2% | 8.9% | 32.2% | 100.8% | **7.2%** | 100.1% |
| Sunet necomprimat (WAV) | înregistrări audio, mesaje vocale brute | SCA | 94.8% | 83.8% | 104.6% | 89.8% | 115.8% | 100.8% | **80.0%** | 100.1% |
| Programe (executabile) | aplicații, biblioteci, instalatoare | SCA | 38.9% | 18.4% | 30.3% | 20.8% | 40.3% | 98.8% | **16.9%** | 100.1% |
| Deja comprimate (JPEG, MP4, ZIP, DOCX) | simulate cu octeți aleatori: fișierele deja comprimate arată exact așa | Stocare (referinta) | 100.9% | 100.4% | 112.3% | 101.4% | 127.6% | 100.9% | 100.1% | **100.1%** |

## Ce reiese

- **Documente text**: SCA ajunge la 29.4% din original (se micsoreaza de 3.4 ori).
- **Tabele (CSV / export Excel)**: SCA ajunge la 9.1% din original (se micsoreaza de 11.0 ori).
- **Date de aplicație (JSON)**: SCA ajunge la 3.5% din original (se micsoreaza de 29.0 ori).
- **Jurnale (log-uri de server)**: SCA ajunge la 4.1% din original (se micsoreaza de 24.2 ori).
- **Pagini web (HTML, CSS, JS)**: SCA ajunge la 21.0% din original (se micsoreaza de 4.8 ori).
- **Cod sursă**: SCA ajunge la 19.8% din original (se micsoreaza de 5.1 ori).
- **Baze de date (SQLite)**: SCA ajunge la 20.3% din original (se micsoreaza de 4.9 ori).
- **Imagini necomprimate (BMP)**: SCA ajunge la 7.2% din original (se micsoreaza de 13.9 ori).
- **Sunet necomprimat (WAV)**: SCA ajunge la 80.0% din original (se micsoreaza de 1.2 ori).
- **Programe (executabile)**: SCA ajunge la 16.9% din original (se micsoreaza de 5.9 ori).
- **Deja comprimate (JPEG, MP4, ZIP, DOCX)**: Stocare (referinta) ajunge la 100.1% din original (practic nu se mai poate micsora).

Animatiile din tab-ul „Algoritmi” („▶ Vezi cum lucrează”) au cate un exemplu de 40 de octeti din fiecare tip, iar sectiunea „Pentru ce fișiere” arata aceste masuratori.
