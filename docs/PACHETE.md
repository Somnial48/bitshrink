# Aplicația pentru Windows, macOS și Linux

**Aplicația livrată este scrisă în C** (`native/app/` + `native/lib/`): un singur executabil, fără Python, cu interfața încorporată și o fereastră nativă (Cocoa/WKWebView pe macOS, WebView2 pe Windows, GTK + WebKitGTK pe Linux). Pe macOS are 3,3 MB (binar universal arm64 + x86_64), față de 143 MB cât avea varianta PyInstaller. Versiunea Python (`desktop.py`) rămâne pentru dezvoltare, laboratorul Streamlit și modul „pixeli”.

Aplicația rulează doar pe calculatorul utilizatorului și nu trimite fișiere nicăieri. Se folosește ca 7-Zip:

- **acțiune rapidă**: pornită cu un fișier sau folder (clic dreapta, tragere peste iconiță, dublu-clic pe `.bshk`), arată o fereastră mică de progres, comprimă sau restaurează lângă original și se închide singură. Din meniul de clic dreapta (`--comprima`) nu se măsoară algoritmii: SCA 3 direct (`bs_pack_fast`), deci de 4–7 ori mai rapid, cu aceeași arhivă; cu mai multe elemente selectate iese o singură arhivă `Arhivă.tar.bshk`;
- **fereastra aplicației**: pornită fără nimic, deschide o fereastră nativă (WKWebView pe macOS, WebView2 pe Windows, prin `pywebview`). Primul tab, **Arhivator**, funcționează ca WinRAR / 7-Zip și e gândit pentru oricine:
  - **Comprimă** deschide o fereastră simplă: numele arhivei, *o singură arhivă / câte una pentru fiecare*, comprimare *Rapidă / Normală / Maximă* și parolă opțională;
  - **dublu-clic pe o arhivă o deschide**: vezi fișierele din ea, intri în foldere, dublu-clic pe un fișier îl deschide cu programul lui (dintr-o copie temporară);
  - **Extrage** întreabă unde: *aici, lângă arhivă*, *într-un folder nou „nume”* sau *în alt folder…* (selector de foldere în aplicație); dintr-o arhivă deschisă se poate extrage doar selecția;
  - **meniu de clic dreapta** în listă, adresă de tip „Acasă › Documente › Proiect”, scurtăturile Alt+A / Alt+E și *Ajutor* în 3 pași (afișat singur la prima pornire);
  - arhivele cu parolă cer parola singure, iar fișierele trase peste fereastră deschid fereastra potrivită.

  Partea tehnică (*Bit cu bit*, *Compară*, *Algoritmi*) stă sub butonul **Mai mult**, ca să nu încurce.

Fără `pywebview` (sau cu `--browser`) interfața se deschide în browser, ca înainte. `--consola` păstrează acțiunile rapide în terminal.

Arhivatorul lucrează direct cu fișierele de pe disc prin `/api/local/*`, care există doar în aplicația de calculator: serverul ascultă doar pe `127.0.0.1`, fiecare cerere trebuie să aibă jetonul aleator generat la pornire (pagina îl primește în fragmentul URL) și antetul `Host` local, contra atacurilor de tip *DNS rebinding*.

## bshk: programul mic (doar comprimare și decomprimare)

`python scripts/build_mini.py [--windows]` construiește în `dist/bshk/` un singur executabil, fără fereastră, server sau
interfață: **540 KB** pe macOS (universal, arm64 + x86_64) și **405 KB** pe Windows (`bshk.exe`). Folosește aceeași
bibliotecă, deci arhivele sunt identice cu ale aplicației.

```
bshk c poze/ raport.pdf      comprimă lângă original (SCA 3, fără măsurarea tuturor algoritmilor)
bshk x poze.tar.bshk         dezarhivează lângă arhivă (folderul întreg)
bshk t arhiva.bshk           verifică SHA-256, fără să scrie nimic
bshk l arhiva.bshk           ce conține
bshk -1 | -9                 rapid | cea mai mică arhivă (măsoară toți algoritmii)
bshk c - < date > date.bshk  din stdin în stdout
```

Pe Windows se pot trage fișierele peste `bshk.exe`. Fiindcă nu măsoară toți algoritmii, e mult mai rapid decât aplicația
(un video de 3 MB: 0,3 s față de 5,4 s), cu arhive la fel de mici sau mai mici.

## Integrarea cu sistemul

| Sistem | Ce se adaugă | Cum |
| --- | --- | --- |
| Windows | „Comprimă cu BitShrink” la clic dreapta pe fișiere și foldere, „Dezarhivează cu BitShrink” pe arhivele `.bshk` (și când `.bshk` are alt program implicit); dublu-clic pe `.bshk` dezarhivează; **Trimite către → „BitShrink (o singură arhivă)”** pentru mai multe fișiere într-o singură arhivă | butonul din aplicație sau `BitShrink.exe --integreaza` (scrie doar în `HKEY_CURRENT_USER`) |
| Linux | `.bshk` asociat cu BitShrink, intrare în „Deschide cu”, două scripturi („Comprimă…”, „Dezarhivează…”) în meniul *Scripts* din Files/Nemo | butonul din aplicație sau `./BitShrink --integreaza` (scrie în `~/.local/share`) |
| macOS | două **Quick Actions** în Finder (clic dreapta → Quick Actions): „Comprimă cu BitShrink” pe orice fișier sau folder (cu mai multe selectate: o singură arhivă `Arhivă.tar.bshk`, ca .zip), „Dezarhivează cu BitShrink” doar pe `.bshk`; în plus, tragere peste iconiță și „Open With” | butonul din Arhivator („Adaugă la clic dreapta”) sau `BitShrink.app/Contents/MacOS/BitShrink --integreaza` (scrie două fluxuri Automator în `~/Library/Services`) |

`--dezintegreaza` scoate tot. Dacă mutați aplicația în alt folder, rulați din nou integrarea. Pe Windows 11 intrarea apare sub „Show more options”.

Stadiul verificării: acțiunile rapide și integrarea pe Linux sunt testate; înregistrarea în Windows și primirea fișierelor în `BitShrink.app` sunt scrise după documentația sistemelor, dar trebuie încercate pe un PC Windows, respectiv pe pachetul macOS construit.

## Ce se livrează

| Sistem | Fișier | Cum se instalează |
| --- | --- | --- |
| macOS | `BitShrink-<versiune>-macos-universal.dmg` | deschideți imaginea și trageți BitShrink în Applications |
| Windows | `BitShrink-<versiune>-Setup-windows-x64.exe` | instalator (Inno Setup pe Windows, NSIS de pe macOS/Linux), doar pentru utilizatorul curent (fără administrator); bifa implicită adaugă „Comprimă cu BitShrink” la clic dreapta, iar dezinstalarea (Setări → Aplicații) o scoate. Cere Windows 10/11 x64, cu WebView2, care vine preinstalat |
| Linux | `bitshrink-<versiune>-1.x86_64.rpm` | `sudo dnf install ./bitshrink-….rpm` (Fedora, openSUSE); cere GTK 3 și WebKitGTK |
| Android | `BitShrink-<versiune>-android.apk` | se instalează direct (din fișiere locale permise); Android 8 sau mai nou |

| Pachet | Mărime |
| --- | ---: |
| `.dmg` macOS (universal, ARM + Intel) | 2,2 MB (înainte 9,7 MB) |
| `BitShrink.exe` | 0,9 MB (înainte 2,3 MB) |
| Instalator Windows | 1,9 MB (înainte 3,4 MB) |
| `.apk` Android | 1,2 MB |

Fără Huffman/Deflate nici în pachete: imaginea `.dmg` este `UDRO` (doar citire, **necomprimată**), instalatorul are `Compression=none`, arhivele portabile sunt `zip -0`, iar APK-ul are toate intrările stocate. Mărimile mici vin din alegeri care respectă regula:
- **Interfața din aplicație** e comprimată cu **algoritmul proiectului** (LZ-aritmetic, parsare prin drum minim, codare aritmetică): 739 KB → 127 KB. Aplicația o decomprimă la pornire în ~6 ms și verifică SHA-256 (`scripts/embed_static.py`, `bs_assets_init`).
- **Iconițele macOS** de 128 px și mai mari sunt **JPEG 2000 fără pierderi** (codor aritmetic MQ, nu Huffman; pixel cu pixel identice): 1,68 MB → 177 KB.
- **Fundalul ferestrei `.dmg`** e un TIFF cu paletă, codat **PackBits (RLE) cu segmentare optimă** prin programare dinamică, ca `rle-opt` (nu greedy): 3,07 MB → 32 KB.
- **Binarele** sunt construite fără simbolurile de depanare și fără codul nefolosit (`strip`, `-dead_strip` / `--gc-sections`).
- Iconițele Windows (`.ico`) rămân PNG cu `compress_level=0`.

## Android (`.apk`)

```bash
python scripts/build_apk.py            # cere Android Studio (SDK) și un JDK 17
```

APK-ul are aceeași interfață și același nucleu ca site-ul: libbitshrink compilată în WebAssembly, cu toate fișierele incluse în APK. Paginile se servesc dintr-o adresă `https` interceptată, iar aplicația **nu are permisiunea de internet**: fișierele nu pleacă de pe telefon. Se construiește fără Gradle, direct cu `aapt2 --no-compress`, `d8`, `zipalign` și `apksigner` (semnătura v2/v3, fără `META-INF` comprimat). Iconița adaptivă e vectorială (XML), deci fără PNG.

Pe telefon:
- se aleg fișiere din selectorul Android;
- rezultatul se salvează unde alege utilizatorul (dialogul sistemului);
- **„Trimite către BitShrink”** din orice aplicație comprimă sau, la `.bshk`, restaurează;
- folderele nu se pot alege în WebView, deci butonul lor e ascuns.

Verificat pe emulator (Android 16): `raport.md` 41,8 KB → 13,2 KB (SCA, verificat), salvat și restaurat identic pe Mac. Semnarea folosește cheia de depanare Android. Pentru Google Play, setați `BITSHRINK_KEYSTORE`, `BITSHRINK_KEY_ALIAS` și `BITSHRINK_KEY_PASS` pentru o cheie proprie.

## Automat, pentru toate cele trei sisteme

Aplicația C se construiește pe sistemul pentru care e destinată (pe Mac se poate verifica și Windows, cu MinGW). Fără un PC Windows, folosiți GitHub Actions:

1. Urcați proiectul într-un depozit GitHub.
2. Rulați fluxul **Construieste aplicatia** (tab-ul *Actions*) sau creați un tag `v1.0.0`.
   La un tag `v*`, pachetele sunt atașate și la pagina *Releases* (arhive zip fără comprimare), de unde le poate lega site-ul.
3. Descărcați din *Artifacts*: `BitShrink-windows-x64` (cu instalatorul `.exe`), `BitShrink-macos-arm64` (cu `.dmg`), `BitShrink-linux-x64`. Fluxul rulează testele înainte de construire. Pe Windows instalează Inno Setup dacă lipsește.

## Windows, construit de pe Mac (sau Linux)

```bash
brew install mingw-w64 makensis          # Linux: sudo apt install mingw-w64 nsis
python scripts/package.py --windows
```

Rezultatul: `dist/BitShrink/BitShrink.exe` (aplicația portabilă, cu `WebView2Loader.dll` lângă ea) și instalatorul `dist/BitShrink-<versiune>-Setup-windows-x64.exe`, făcut cu NSIS (`packaging/bitshrink.nsi`, `SetCompress off`: fișierele sunt incluse necomprimate). Instalatorul face același lucru ca cel Inno Setup: instalare în `%LOCALAPPDATA%\Programs\BitShrink`, scurtătură în meniul Start, opțional clic dreapta și iconiță pe desktop, intrare în *Setări → Aplicații* pentru dezinstalare.

## Manual, pe sistemul curent

```bash
python -m pip install -r requirements-dev.txt
python scripts/package.py
```

Rezultatul este în `dist/`: pe macOS `BitShrink.app` și `.dmg`; pe Windows folderul `BitShrink` și instalatorul `…-Setup-windows-x64.exe` (necesită [Inno Setup 6](https://jrsoftware.org/isinfo.php)); pe Linux folderul `BitShrink`. `--fara-pachet` sare peste `.dmg` / instalator. Aveți nevoie de un compilator C: Xcode Command Line Tools, `gcc` sau MinGW / Visual Studio.

Pe macOS, `package.py` aranjează fereastra `.dmg` (fundal, poziția iconițelor) prin Finder; la prima rulare macOS poate cere permisiunea ca Terminalul să controleze Finder. Cu `BITSHRINK_DMG_SIMPLU=1` (folosit pe CI) pasul este sărit, iar imaginea rămâne validă, doar fără fundal.

## Semnare

Aplicațiile nesemnate declanșează avertismente la prima pornire. Pe macOS 15 sau mai nou: deschideți o dată aplicația, apoi *Setări sistem → Confidențialitate și securitate → Deschide oricum* (pe macOS 11–14 ajunge clic dreapta → Open). Pe Windows: SmartScreen → „Mai multe informații” → „Rulează oricum”. Pentru distribuție largă: Apple Developer ID cu notarizare, respectiv un certificat de semnare de cod Windows.
