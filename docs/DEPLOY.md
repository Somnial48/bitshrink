# Găzduire

BitShrink este în primul rând o aplicație de calculator: se instalează și rulează local, fără server și fără containere (vezi [PACHETE.md](PACHETE.md)). Pe internet se găzduiește doar site-ul de prezentare.

## Site-ul (prezentare + aplicația în browser)

Site-ul nu are nevoie de server: comprimarea rulează în browserul vizitatorului (WebAssembly), deci merge pe orice găzduire gratuită de fișiere statice. O singură comandă pregătește tot:

```
python3 scripts/gazduieste_site.py
```

Rezultatul este folderul `site-gata/` (~1,3 MB) și `site-gata.zip` (ZIP fără comprimare). În folder sunt deja antetele de securitate (CSP strict) pentru fiecare găzduire: `_headers` (Netlify, Cloudflare Pages), `vercel.json`, `.htaccess` (Apache/cPanel) și `.nojekyll` (GitHub Pages). Nu trebuie configurat nimic.

Variantele, de la cea mai simplă:

| Varianta | Ce faceți | Cont | Durată |
| --- | --- | --- | --- |
| **Netlify Drop** | Deschideți https://app.netlify.com/drop și trageți folderul `site-gata/` în pagină. | gratuit (e-mail) | 1 minut |
| **Din linia de comandă** | `python3 scripts/gazduieste_site.py --publica netlify` (sau `cloudflare`, `vercel`, `surge`); cere Node.js, iar prima dată vă autentificați în browser. | gratuit | 2 minute |
| **Cloudflare Pages** | *Workers & Pages → Create → Pages → Upload assets* și urcați `site-gata.zip`. | gratuit | 2 minute |
| **GitHub Pages** | Urcați proiectul într-un depozit, *Settings → Pages → Source: GitHub Actions*; fluxul **Publica site-ul** construiește și publică singur la fiecare modificare. Adresa: `https://<utilizator>.github.io/<depozit>/`. | GitHub | 5 minute |
| **Găzduire cu cPanel / server propriu** | Urcați conținutul lui `site-gata/` (cu `.htaccess`) în `public_html/`. Pentru nginx: `types { application/wasm wasm; }` și aceleași antete. | — | — |
| **Prezentare, fără internet** | `python3 scripts/gazduieste_site.py --retea` afișează o adresă `http://192.168.…:8080/`, pe care colegii o deschid de pe telefon sau laptop, în aceeași rețea Wi-Fi. | — | imediat |

Pentru o probă locală: `--serveste` (doar pe acest calculator). Cu `--rapid` nu se refac măsurătorile. Site-ul funcționează și într-un subfolder (de exemplu pe GitHub Pages), iar aplicația din browser nu folosește funcții care cer HTTPS, deci merge și pe adresa din rețeaua locală.

Completați `website/config.js` cu adresa depozitului și a paginii de pachete; legăturile goale nu apar în pagină. Unde se poate urca un singur fișier: `python3 scripts/build_site.py --single` produce `website/bitshrink-site.html` (doar prezentarea, fără aplicația din browser).

## Serviciul web pe un server propriu (opțional)

Aceeași interfață poate rula și pe un server cu Python 3.10+, pentru o demonstrație în rețea:

```
python3 -m pip install -r requirements-server.txt
python3 scripts/build_native.py
python3 main.py serve --host 0.0.0.0 --port 8000
```

Pentru acces din internet puneți în față un proxy HTTPS obișnuit (nginx, Caddy sau cel al furnizorului) și setați `BITSHRINK_TRUST_PROXY=1`. Context mixing și SCA folosesc până la ~200 MB de memorie pe job.

## Configurare

| Variabilă | Implicit | Rol |
| --- | --- | --- |
| `BITSHRINK_MAX_UPLOAD` | 512 MiB | mărimea maximă a unui fișier |
| `BITSHRINK_MAX_OUTPUT` | 2 GiB | mărimea maximă restaurată |
| `BITSHRINK_MAX_DISK` | 20 GiB | spațiu total folosit de serviciu |
| `BITSHRINK_WORKERS` | nr. nuclee − 1 | joburi simultane |
| `BITSHRINK_MAX_QUEUE` | 64 | joburi în așteptare |
| `BITSHRINK_JOB_TIMEOUT` | 900 s | durata maximă a unui job |
| `BITSHRINK_TTL` | 300 s (5 minute) | după cât se șterg fișierele încărcate și rezultatele |
| `BITSHRINK_MEMORY_LIMIT` | 0 (fără) | limită de memorie per job (Linux) |
| `BITSHRINK_TOKEN` | gol | cheie API obligatorie, dacă e setată |
| `BITSHRINK_RATE_POST` | 60 | cereri POST pe minut, per client |
| `BITSHRINK_TRUST_PROXY` | 0 | citește IP-ul din `X-Forwarded-For` (doar în spatele unui proxy propriu) |

## Ce protejează serviciul

- Fiecare job rulează într-un proces separat, oprit forțat la expirarea timpului. Rulați serviciul cu un utilizator fără privilegii.
- Fișierele sunt accesibile numai prin identificatori aleatori de 192 de biți și se șterg automat.
- Sunt limitate mărimea corpului cererii (și fără `Content-Length`), numărul de cereri, coada, discul; plugin-urile externe sunt dezactivate.
- Decodoarele C sunt testate prin fuzzing cu AddressSanitizer și UBSan: `native/fuzz_core.c`.

## Înainte de un serviciu public

Serviciul nu are conturi de utilizator: limitele sunt per IP. Pentru acces deschis mai sunt necesare, în funcție de context, o politică de confidențialitate (GDPR: fișierele trec prin server), termeni de utilizare și o procedură pentru conținut abuziv. Identificatorii din linkuri sunt secreți: cine are linkul poate descărca rezultatul până la expirare.

## Aplicația în browser (WebAssembly)

`python scripts/build_web.py` (cere emscripten) compilează aceeași bibliotecă C și același API ca aplicația de calculator în `website/aplicatie/` (~0,6 MB, din care modulul `.wasm` ~380 KB). Pagina are interfața aplicației; cererile ei sunt servite de un Web Worker din tab, deci comprimarea, restaurarea, animația „Bit cu bit” și comparația rulează local, fără server și fără ca fișierul să plece de pe calculator. Fluxul **Publica site-ul** o construiește automat; pagina de prezentare o leagă din meniu („Încearcă în browser”).
