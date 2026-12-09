# Graph Report - BitShrink2  (2026-11-21)

## Corpus Check
- 115 files · ~161,860 words
- Verdict: corpus is large enough that graph structure adds value.
- Unclassified: 7 file(s) not represented in the graph (top: .css 3, (none) 1, .toml 1)

## Summary
- 1964 nodes · 5562 edges · 102 communities (73 shown, 29 thin omitted)
- Extraction: 84% EXTRACTED · 16% INFERRED · 0% AMBIGUOUS · INFERRED: 875 edges (avg confidence: 0.87)
- Token cost: 229,182 input · 0 output

## Community Hubs (Navigation)
- i64
- app.py
- Plugin Registry & Transforms
- CompressResult
- registry.py
- Web UI Frontend (app.js)
- engine.py
- LZ77 Optimal Parsing
- bs_quick.c
- Config
- route
- win_mac.c
- Site Deploy Workflow
- native.py
- Arithmetic Coder & BWT
- BitShrink 3: compresie fara pierderi care alege singura metoda
- No-Greedy Rules & Bibliography
- Lab Visualizations (website)
- Demo Datasets
- numpy
- os
- fuzz_core.c
- BitShrink: recapitularea completa a proiectului
- Project Versions & Engine Docs
- RunResult
- desktop.py
- lzw_fp.py
- http.c
- bs_json.c
- File Type Detection
- shutil
- Conception Document
- bs_fs.c
- os
- bj
- test_desktop.py
- integrate.c
- desk.js
- Presets & Default Configs
- Server Dependencies
- win_gtk.c
- bs_buf
- render
- Linux Launcher
- bs_sca_compress
- bs_archive.c
- bs_pack
- bs_advisor.c
- bitshrink_core.c
- bits.js
- porneste_mac.sh
- u32
- static/explain.js
- Interfața web BitShrink (index.html)
- wasm_api.c
- bs_crypto.c
- integrate.py
- thr_tramp
- make_icons.py
- build_app.py
- rcd_bit
- stdlib
- bs_crypto.c
- SCA
- quick
- test_app_c.py
- website/explain.js
- ColorSub
- static/labview.js
- Versiunea curenta BitShrink2/: Streamlit pe plugin-uri
- Găzduire (DEPLOY)
- ShimXHR
- cm_init2
- rce_bit
- embed_static.py
- bitshrink-worker.js
- main.c
- gazduieste_site.py
- analiza_fisiere.py
- folder.js
- build_site.py
- Analiza: tipurile de fisiere comprimate cel mai des

## God Nodes (most connected - your core abstractions)
1. `bj` - 83 edges
2. `route()` - 61 edges
3. `bs_buf` - 56 edges
4. `Config` - 53 edges
5. `Source` - 46 edges
6. `run_job()` - 40 edges
7. `run()` - 37 edges
8. `bs_sca_compress()` - 36 edges
9. `bs_archive_compress()` - 35 edges
10. `bs_analyze()` - 35 edges

## Surprising Connections (you probably didn't know these)
- `Joburi în procese separate, oprite la expirare` --implements--> `JobManager`  [INFERRED]
  docs/DEPLOY.md → bitshrink/service/jobs.py
- `Entitate Rezultat (engine.RunResult)` --references--> `RunResult`  [EXTRACTED]
  docs/CONCEPTIE.md → bitshrink/engine.py
- `Algoritmul cm-mix (context mixing)` --implements--> `ContextMixing`  [INFERRED]
  docs/SCA.md → bitshrink/algorithms/cm_mix.py
- `Algoritmul lz-arith (LZ-aritmetic)` --implements--> `LZArith`  [INFERRED]
  docs/SCA.md → bitshrink/algorithms/lz_arith.py
- `Segment(start, lungime, tip, biti) pentru vizualizare (trace_limit)` --references--> `Segment`  [EXTRACTED]
  CLAUDE.md → bitshrink/registry.py

## Import Cycles
- 2-file cycle: `bitshrink/service/app.py -> bitshrink/service/local.py -> bitshrink/service/app.py`

## Hyperedges (group relationships)
- **Masuri de securitate ale arhivei** — readme_integrity_sha256_tag, readme_hmac_scrypt, readme_hostile_archives, readme_c_decoder_fuzzing [EXTRACTED 1.00]
- **Modelul de entități BitShrink** — docs_conceptie_entitate_utilizator, docs_conceptie_entitate_fisier_intrare, docs_conceptie_entitate_parametri_compresie, docs_conceptie_entitate_arhiva_comprimata, docs_conceptie_entitate_rezultat, docs_conceptie_entitate_algoritm_transformare [EXTRACTED 1.00]
- **BitShrinkLab comparison views** — website_bitshrink_site_podium, website_bitshrink_site_race, website_bitshrink_site_duel, website_bitshrink_site_scatter, website_bitshrink_site_replay, website_bitshrink_site_table [EXTRACTED 1.00]
- **Algoritmi de baza non-greedy (RLE-optim, LZW-FP, LZ77-optim, aritmetic)** — readme_rle_opt, readme_lzw_fp, readme_lz77_opt, readme_arith, claude_rule_no_greedy_no_huffman [EXTRACTED 1.00]
- **Non-greedy, non-Huffman algorithm family** — website_bitshrink_site_algo_arith, website_bitshrink_site_algo_cm_mix, website_bitshrink_site_algo_lz77_opt, website_bitshrink_site_algo_lz_arith, website_bitshrink_site_algo_lzw_fp, website_bitshrink_site_algo_rle_opt, website_bitshrink_site_algo_sca [EXTRACTED 1.00]
- **Pipeline SCA: Statistic, Copiere, Arbitraj, codare aritmetică** — docs_sca_model_statistic_cm, docs_sca_candidati_copiere, docs_sca_arbitraj_drum_minim, docs_sca_puncte_plecare_multiple, docs_sca_codor_aritmetic_binar [EXTRACTED 1.00]
- **SCA: Statistic + Copiere + Arbitraj** — website_index_sca_statistic, website_index_sca_copiere, website_index_sca_arbitraj, website_index_sca_diagram [EXTRACTED 1.00]
- **Măsuri de protecție ale serviciului web** — docs_deploy_izolare_joburi, docs_deploy_identificatori_aleatori_192, docs_deploy_plugin_uri_externe_dezactivate, docs_deploy_fuzzing_asan_ubsan, docs_deploy_variabile_configurare [EXTRACTED 1.00]
- **Teoria parsing-ului optim fara greedy** — recap_sesiune_optimal_parsing_dag, recap_sesiune_flexible_parsing, recap_sesiune_np_complete_grammar, recap_sesiune_arith_ans_vs_huffman, recap_proiect_ferragina_nitto_venturini, recap_proiect_matias_sahinalp [INFERRED 0.85]

## Communities (102 total, 29 thin omitted)

### Community 0 - "i64"
Cohesion: 0.17
Nodes (36): bitlen(), bs_arith_compress(), bs_bwt_forward(), bs_bwt_inverse(), bs_cm_compress(), bs_cm_decompress(), bs_la_compress(), bs_lz77_compress() (+28 more)

### Community 1 - "app.py"
Cohesion: 0.11
Nodes (8): cached_decompress(), chain_widgets(), expand_grid(), family_of(), full_source(), load_demo(), param_widgets(), results_frame()

### Community 2 - "Plugin Registry & Transforms"
Cohesion: 0.06
Nodes (50): BitShrink single-file site (bitshrink-site.html), Aritmetic (adaptive arithmetic coding, order 0/1/2), Context mixing (orders 0-6, words, 2D, matches, logistic mix), LZ77-optim (bit-optimal parsing, min path in DAG), LZ-aritmetic (iterated min-path parsing + arithmetic coding), LZW-FP (flexible parsing, one-phrase lookahead), RLE-optim (min total cost segmentation), SCA (Sandu-Costea-Alex hybrid) (+42 more)

### Community 3 - "CompressResult"
Cohesion: 0.07
Nodes (17): ArithmeticCoder, _ctx_fn(), ContextMixing, LZArith, RLEOptim, Stocare, compress(), Algorithm (+9 more)

### Community 4 - "registry.py"
Cohesion: 0.05
Nodes (23): preset_chains(), _check_unique(), discover(), register_transform(), Transform, transforms_for(), DeltaStride, PredMED (+15 more)

### Community 5 - "Web UI Frontend (app.js)"
Cohesion: 0.11
Nodes (8): _dist_cost(), _len_cost(), LZ77Optimal, _match_len(), LZWFlexible, BitReader, BitWriter, gamma_len()

### Community 6 - "engine.py"
Cohesion: 0.05
Nodes (38): build(), decisions(), load_demo(), _apply_chain(), _check_tag(), compress(), _decompress(), default_configs() (+30 more)

### Community 7 - "LZ77 Optimal Parsing"
Cohesion: 0.12
Nodes (18): Formatul arhivei .bshk v3, Concepția sistemului BitShrink, Cazuri de utilizare, Cerințe nefuncționale N1-N5, Diagrama de clase a entităților (Mermaid), Entitate Algoritm / Transformare, Entitate Arhivă comprimată (.bshk v3), Entitate Fișier de intrare (engine.Source) (+10 more)

### Community 8 - "bs_quick.c"
Cohesion: 0.21
Nodes (16): collect(), is_folder_tar(), mkdirs(), needs_pax(), num_field(), octal(), pax_parse(), pax_record() (+8 more)

### Community 9 - "Config"
Cohesion: 0.08
Nodes (36): ArchiveError, compare(), Config, decompress(), run(), resolve_params(), main(), forge() (+28 more)

### Community 10 - "route"
Cohesion: 0.10
Nodes (40): abs_ok(), api_dropped_add(), api_handle(), api_internal_get(), api_quick_set(), api_quick_start(), api_shutdown(), app_asset() (+32 more)

### Community 11 - "win_mac.c"
Cohesion: 0.06
Nodes (45): concurrency, cancel-in-progress, group, name, url, jobs, publica, name (+37 more)

### Community 12 - "Site Deploy Workflow"
Cohesion: 0.11
Nodes (24): analyze(), byte_candidates(), choose(), _chunks(), _crop(), _have(), _measure(), pixel_candidates() (+16 more)

### Community 13 - "native.py"
Cohesion: 0.14
Nodes (16): available(), _buf(), bwt_forward(), bwt_inverse(), _candidates(), decompress(), _fail(), has() (+8 more)

### Community 14 - "Arithmetic Coder & BWT"
Cohesion: 0.22
Nodes (14): api(), cards, doneJobs, el(), FileCard, folderCard(), refreshBundle(), restore() (+6 more)

### Community 15 - "BitShrink 3: compresie fara pierderi care alege singura metoda"
Cohesion: 0.12
Nodes (18): cm-mix (context mixing, flux neschimbat use_rep=0), SCA (Sandu-Costea-Alex), algoritmul echipei, Arhitectura (desktop/main/app, native, bitshrink/, plugins, website, docs), Folosire ca arhivator (clic dreapta, dublu-clic .bshk, nume (2)), Rezultate benchmark (scripts/benchmark.py, Apple Silicon), BitShrink 3: compresie fara pierderi care alege singura metoda, Decodoare C verificate, fuzzing ASan/UBSan (native/fuzz_core.c), cm-mix: context mixing ordine 0-6, amestec logistic (+10 more)

### Community 16 - "No-Greedy Rules & Bibliography"
Cohesion: 0.20
Nodes (23): countUp(), duel(), draw(), el(), podium(), race(), draw(), frame() (+15 more)

### Community 17 - "Lab Visualizations (website)"
Cohesion: 0.08
Nodes (12): stale(), bundle(), catalog(), client_ip(), CompressRequest, delete_upload(), guard(), health() (+4 more)

### Community 18 - "Demo Datasets"
Cohesion: 0.16
Nodes (16): load_for(), load_source(), Proxy HTTPS + BITSHRINK_TRUST_PROXY, Serviciul web pe server propriu (main.py serve), _chain(), cmd_analyze(), cmd_compare(), cmd_compress() (+8 more)

### Community 19 - "numpy"
Cohesion: 0.12
Nodes (13): source_preview(), _image_source(), _pan_source(), _photo_image(), _screen_image(), _sensor_csv(), _server_log(), _video_source() (+5 more)

### Community 20 - "os"
Cohesion: 0.09
Nodes (23): load_uploaded(), restored_bytes(), detect_kind(), image_bytes(), load_image(), NotRepresentable, video_file(), _folder_tar() (+15 more)

### Community 21 - "fuzz_core.c"
Cohesion: 0.32
Nodes (4): Fuzzing decodoare C cu ASan/UBSan (native/fuzz_core.c), Testarea SCA (test_core.py, fuzz_core.c), gen(), rnd()

### Community 22 - "BitShrink: recapitularea completa a proiectului"
Cohesion: 0.08
Nodes (31): docs/CONCEPTIE.md (obiectivele 1-3), Tab-ul Compara: cursa, duel, Pareto, redarea deciziilor, CSV, Bibliografie de baza, Burrows & Wheeler: block-sorting lossless compression (1994), Calendar orientativ (etapele 1-5), Tab-ul Compara (lab.py, /api/lab, labview.js), docs/CONCEPTIE.md: concepție, entitati, diagrame, Idei de dezvoltare: LZ77+aritmetic, PPM/context mixing, LZ78-FP, Re-Pair (+23 more)

### Community 23 - "Project Versions & Engine Docs"
Cohesion: 0.13
Nodes (13): BitShrink - context pentru Claude Code, scripts/build_native.py (obligatoriu dupa schimbari in native/), scripts/build_site.py: regenereaza website/data.js, desktop.py: actiune rapida cu argumente, fereastra fara, integrate.py: clic dreapta + asocierea .bshk in profilul utilizatorului, lab.py + /api/lab + labview.js: tab-ul Compara, Nucleu C native/bitshrink_core.c (bitshrink/native.py), python3 -m pytest tests testeaza toate plugin-urile (+5 more)

### Community 25 - "desktop.py"
Cohesion: 0.12
Nodes (14): _free_port(), _log(), _mac_open_files(), application_openFiles_(), main(), quick_gui(), on_loaded(), push() (+6 more)

### Community 26 - "lzw_fp.py"
Cohesion: 0.47
Nodes (3): lzw-fp: LZW cu flexible parsing, LZW-FP: flexible parsing, Matias & Sahinalp: optimality of parsing in dynamic dictionary compression (1999)

### Community 27 - "http.c"
Cohesion: 0.14
Nodes (12): conn_thread(), hdr_val(), http_multipart(), http_part_get(), http_part_str(), http_query(), http_urldecode(), memmem_() (+4 more)

### Community 28 - "bs_json.c"
Cohesion: 0.20
Nodes (23): b64(), bsw_request(), open_files(), bs_inspect_file(), bs_config_label(), put_val(), bs_read_at(), bj_dump() (+15 more)

### Community 29 - "File Type Detection"
Cohesion: 0.14
Nodes (3): lifespan(), JobManager, Settings

### Community 30 - "shutil"
Cohesion: 0.19
Nodes (11): _project_text(), build(), lib_name(), main(), dmg(), inno(), main(), rpm() (+3 more)

### Community 31 - "Conception Document"
Cohesion: 0.36
Nodes (10): _capacity(), _check_choice(), _check_password(), compress_upload(), create_upload(), decompress_upload(), lab_compare(), reanalyze() (+2 more)

### Community 32 - "bs_fs.c"
Cohesion: 0.17
Nodes (15): bs_abspath(), bs_exists(), bs_filesize(), bs_fopen(), bs_listdir(), bs_mkdir(), bs_read_file(), bs_remove() (+7 more)

### Community 33 - "os"
Cohesion: 0.13
Nodes (14): _abs(), dropped(), DropRequest, guard(), _hidden(), info(), listing(), PathRequest (+6 more)

### Community 34 - "bj"
Cohesion: 0.16
Nodes (44): archive_info(), catalog(), list_cb(), run_quick(), app_lab(), curve(), rnd_(), row_for() (+36 more)

### Community 35 - "test_desktop.py"
Cohesion: 0.10
Nodes (12): trace(), c(), desktop(), test_local_comprima_testeaza_restaureaza(), test_urma_e_identica_cu_algoritmul_arith(), test_urma_respecta_limita_si_ordinul(), wait(), c() (+4 more)

### Community 36 - "integrate.c"
Cohesion: 0.26
Nodes (18): action_script(), app_integrate(), app_shell_menu_supported(), data_dir(), del_tree(), mkpath(), put(), refresh_services() (+10 more)

### Community 37 - "desk.js"
Cohesion: 0.29
Nodes (16): act(), activate(), animate(), draw(), dropped(), icon(), local(), open() (+8 more)

### Community 38 - "Presets & Default Configs"
Cohesion: 0.11
Nodes (20): bitshrink/service: API + interfata web, joburi in procese separate, Stack: Python, NumPy, Pillow, OpenCV, Streamlit, Plotly, pandas, pytest, app.py: interfata Streamlit cu 5 tab-uri, fastapi>=0.110, numpy>=1.24, opencv-python>=4.5 (video, modul pixeli), pandas>=2.0, Pillow>=9.0 (+12 more)

### Community 39 - "Server Dependencies"
Cohesion: 0.22
Nodes (3): BodyLimit, counted(), _TooLarge

### Community 40 - "win_gtk.c"
Cohesion: 0.10
Nodes (10): close_now(), decide_destination(), decide_policy(), download_finished(), download_started(), on_drag(), win_run(), save_download() (+2 more)

### Community 41 - "bs_buf"
Cohesion: 0.20
Nodes (37): bs_buf, a_compress(), color_run(), f_bwt(), f_color(), f_delta(), f_dstride(), f_mc() (+29 more)

### Community 43 - "render"
Cohesion: 0.35
Nodes (12): el(), render(), bitBefore(), drawCanvas(), go(), onKey(), paintCell(), pause() (+4 more)

### Community 46 - "bs_sca_compress"
Cohesion: 0.13
Nodes (26): SCA: algoritmul echipei (Sandu-Costea-Alex), Formatul jetoanelor SCA, Mod maxim (modelul învață din toți octeții), Mod rapid (sare peste octeții copiați), Parametrii SCA: mod, mem_bits, stride, effort, passes, bs_sca_compress(), lcp(), sca2_consume() (+18 more)

### Community 47 - "bs_archive.c"
Cohesion: 0.12
Nodes (36): api_quick_failed(), cmp_items(), bs_restored, bs_run_result, bs_zip, be32(), bmp_write(), bs_archive_compress() (+28 more)

### Community 48 - "bs_pack"
Cohesion: 0.26
Nodes (16): app_quick_one(), app_reveal(), bs_basename(), bs_dirname(), bs_free_path(), bs_isdir(), abs_path(), bs_handle() (+8 more)

### Community 49 - "bs_advisor.c"
Cohesion: 0.17
Nodes (20): bs_config, bs_byte_candidates(), bs_choose(), bs_inspect_bytes(), cfg_add(), cmp_rows(), entropy(), est_of() (+12 more)

### Community 50 - "bitshrink_core.c"
Cohesion: 0.11
Nodes (36): bs_abi(), bs_ncpu(), bs_ncpu_safe(), bs_set_threads(), c2_bucket(), c2_byte(), c2_clamp(), c2_ctx() (+28 more)

### Community 51 - "bits.js"
Cohesion: 0.70
Nodes (4): fromLocal(), openTab(), run(), show()

### Community 58 - "u32"
Cohesion: 0.18
Nodes (16): ar_ctx(), br_get(), la_bit(), la_dir(), la_dist(), la_dist_price(), la_emit(), la_len() (+8 more)

### Community 59 - "static/explain.js"
Cohesion: 0.14
Nodes (28): arcs(), backward(), bars(), build(), byteTree(), decisionTree(), el(), fromInput() (+20 more)

### Community 60 - "Interfața web BitShrink (index.html)"
Cohesion: 0.14
Nodes (12): Interfața web BitShrink (index.html), Legătura Despre proiect (/despre/), Câmp parolă opțională, Nota integrare clic dreapta (shell-on/shell-off), Tab Algoritmi (catalog), Tab Fișiere (comprimare/restaurare prin drag&drop), Tab Compară (cursă, duel, decizii pe eșantion), Găzduire pe GitHub Pages (flux Publica site-ul) (+4 more)

### Community 61 - "wasm_api.c"
Cohesion: 0.20
Nodes (8): api_init(), bsw_init(), bsw_res_body(), bsw_res_ctype(), bsw_res_disposition(), bsw_res_len(), bs_random(), bs_hex()

### Community 62 - "bs_crypto.c"
Cohesion: 0.09
Nodes (11): fit(), h_addref(), h_qi(), h_release(), on_controller(), on_env(), on_message(), U() (+3 more)

### Community 63 - "integrate.py"
Cohesion: 0.19
Nodes (16): command(), install(), _linux_install(), _linux_paths(), _linux_uninstall(), _quoted(), _try(), uninstall() (+8 more)

### Community 66 - "make_icons.py"
Cohesion: 0.24
Nodes (8): build(), dmg_background(), draw(), _font(), _icns(), _ico(), only_stored_blocks(), _png()

### Community 67 - "build_app.py"
Cohesion: 0.29
Nodes (10): build_linux(), build_mac(), build_windows(), flags(), main(), run(), sources(), version() (+2 more)

### Community 68 - "rcd_bit"
Cohesion: 0.44
Nodes (9): ar_tab(), bs_arith_decompress(), bs_la_decompress(), lad_len(), lad_tree(), rcd_bit(), rcd_byte(), rcd_direct() (+1 more)

### Community 69 - "stdlib"
Cohesion: 0.10
Nodes (16): app_demo_load(), gauss(), rnd(), rnd01(), screen(), sensor_csv(), server_log(), ui_text() (+8 more)

### Community 70 - "bs_crypto.c"
Cohesion: 0.30
Nodes (15): bs_hmac, bs_sha256, blockmix(), bs_hmac_buf(), bs_hmac_final(), bs_hmac_init(), bs_hmac_update(), bs_scrypt() (+7 more)

### Community 72 - "quick"
Cohesion: 0.29
Nodes (3): _size(), _notify(), quick()

### Community 73 - "test_app_c.py"
Cohesion: 0.22
Nodes (7): test_arhivatorul_local(), test_bit_cu_bit_si_laboratorul(), test_consola(), test_incarca_analizeaza_comprima_descarca(), test_integrare_meniu_clic_dreapta(), test_restaureaza_arhiva_python(), wait()

### Community 74 - "website/explain.js"
Cohesion: 0.14
Nodes (28): arcs(), backward(), bars(), build(), byteTree(), decisionTree(), el(), fromInput() (+20 more)

### Community 76 - "static/labview.js"
Cohesion: 0.20
Nodes (23): countUp(), duel(), draw(), el(), podium(), race(), draw(), frame() (+15 more)

### Community 77 - "Versiunea curenta BitShrink2/: Streamlit pe plugin-uri"
Cohesion: 0.14
Nodes (17): .bshk format v3 (antet JSON + eticheta; citeste v2), engine.py: Config, run, compare, compress, decompress, registry.py: Algorithm, Transform, Param, Segment, CompressResult, discover(), Segment(start, lungime, tip, biti) pentru vizualizare (trace_limit), Arhiva .bshk v2: antet JSON cu algoritm, parametri, lant, SHA-256, Algoritmi: rle-opt, lzw-fp, lz77-opt, arith (range coder LZMA), store, Versiunea curenta BitShrink2/: Streamlit pe plugin-uri, Prima versiune BitShrink/ (invechita, meniu consola) (+9 more)

### Community 78 - "Găzduire (DEPLOY)"
Cohesion: 0.17
Nodes (7): Găzduire (DEPLOY), Variabile de mediu BITSHRINK_* (limite upload/disc/workers/timeout/TTL/token/rate), Aplicația pentru Windows, macOS și Linux (PACHETE), Flux GitHub Actions Construieste aplicatia (3 sisteme), Folosire ca arhivator (fișier/folder → rezultat lângă original), Construire manuală cu scripts/package.py (PyInstaller), Semnare: Developer ID + notarizare, certificat Windows

### Community 80 - "ShimXHR"
Cohesion: 0.32
Nodes (3): call(), headerOf(), ShimXHR

### Community 81 - "cm_init2"
Cohesion: 0.17
Nodes (18): Algoritmul cm-mix (context mixing), Rezultate măsurate SCA vs cm-mix vs lz-arith, Algoritmul lz-arith (LZ-aritmetic), bs_sca_decompress(), cm_advance(), cm_apm(), cm_free(), cm_init2() (+10 more)

### Community 82 - "rce_bit"
Cohesion: 0.70
Nodes (4): rce_bit(), rce_direct(), rce_flush(), rce_shift()

### Community 85 - "main.c"
Cohesion: 0.12
Nodes (15): api_quick_run(), accept_thread(), http_start(), app_exe_path(), main(), make_token(), notify(), open_browser() (+7 more)

### Community 86 - "gazduieste_site.py"
Cohesion: 0.24
Nodes (6): build(), Handler, main(), make_zip(), run(), serve()

### Community 87 - "analiza_fisiere.py"
Cohesion: 0.14
Nodes (14): fit(), g_bmp(), g_code(), g_csv(), g_exe(), g_json(), g_log(), g_sqlite() (+6 more)

### Community 88 - "folder.js"
Cohesion: 0.40
Nodes (8): collect(), entry(), fromDrop(), header(), octal(), paxBlock(), paxRecord(), tar()

### Community 89 - "build_site.py"
Cohesion: 0.22
Nodes (8): archive_name(), _read(), test_analiza_tipurilor_generata(), test_explain_incarcat_peste_tot(), test_explain_respecta_csp(), test_fara_texte_despre_greedy_in_interfata(), test_fiecare_algoritm_are_animatie(), test_foldere_in_pagina()

## Ambiguous Edges - Review These
- `Arhiva nu se face dintr-un esantion (Source.partial)` → `Arhive ostile: antet validat strict, nume curatate, dimensiuni limitate`  [AMBIGUOUS]
  README.md · relation: conceptually_related_to

## Knowledge Gaps
- **68 isolated node(s):** `b`, `cap`, `i`, `isint`, `items` (+63 more)
  These have ≤1 connection - possible missing edges or undocumented components. (Counts symbols only; 454 node(s) total have ≤1 connection when file, concept and rationale nodes are included.)
- **29 thin communities (<3 nodes) omitted from report** — run `graphify query` to explore isolated nodes.

## Suggested Questions
_Questions this graph is uniquely positioned to answer:_

- **Why does `BitShrink presentation site (index.html)` connect `Plugin Registry & Transforms` to `No-Greedy Rules & Bibliography`, `engine.py`?**
  _High betweenness centrality (0.036) - this node is a cross-community bridge._
- **Are the 47 inferred relationships involving `route()` (e.g. with `app_demo_count()` and `app_demo_load()`) actually correct?**
  _`route()` has 47 INFERRED edges - model-reasoned connections that need verification._
- **What connects `b`, `cap`, `i` to the rest of the system?**
  _68 weakly-connected nodes found - possible documentation gaps or missing edges._
- **Should `app.py` be split into smaller, more focused modules?**
  _Cohesion score 0.11067193675889328 - nodes in this community are weakly interconnected._
- **Why does `Nucleu C native/bitshrink_core.c (bitshrink/native.py)` connect `Project Versions & Engine Docs` to `bitshrink_core.c`, `native.py`, `BitShrink 3: compresie fara pierderi care alege singura metoda`?**
  _High betweenness centrality (0.035) - this node is a cross-community bridge._
- **Are the 3 inferred relationships involving `Config` (e.g. with `family_of()` and `_have()`) actually correct?**
  _`Config` has 3 INFERRED edges - model-reasoned connections that need verification._

### Low-confidence Hints
_AMBIGUOUS edges — the extractor was unsure. Verify before acting on these._

- **What is the exact relationship between `Arhiva nu se face dintr-un esantion (Source.partial)` and `Arhive ostile: antet validat strict, nume curatate, dimensiuni limitate`?**
  _Edge tagged AMBIGUOUS (relation: conceptually_related_to) - confidence is low._