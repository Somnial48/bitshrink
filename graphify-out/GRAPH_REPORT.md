# Graph Report - BitShrink2  (2026-11-22)

## Corpus Check
- 120 files · ~169,512 words
- Verdict: corpus is large enough that graph structure adds value.
- Unclassified: 7 file(s) not represented in the graph (top: .css 3, (none) 1, .toml 1)

## Summary
- 2047 nodes · 5863 edges · 115 communities (84 shown, 31 thin omitted)
- Extraction: 84% EXTRACTED · 16% INFERRED · 0% AMBIGUOUS · INFERRED: 926 edges (avg confidence: 0.86)
- Token cost: 229,182 input · 0 output

## Community Hubs (Navigation)
- i64
- app.py
- BitShrink presentation site (index.html)
- CompressResult
- registry.py
- Web UI Frontend (app.js)
- engine.py
- LZ77 Optimal Parsing
- pack_impl
- test_core.py
- route
- win_mac.c
- Site Deploy Workflow
- native.py
- JobManager
- BitShrink 3: compresie fara pierderi care alege singura metoda
- No-Greedy Rules & Bibliography
- service/app.py
- Demo Datasets
- numpy
- os
- fuzz_core.c
- BitShrink: recapitularea completa a proiectului
- Project Versions & Engine Docs
- Param
- desktop.py
- Bibliografie de baza
- http.c
- bs_json.c
- Source
- integrate.py
- shutil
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
- RunResult
- bs_advisor.c
- bitshrink_core.c
- bits.js
- porneste_mac.sh
- u32
- static/explain.js
- bs_sca_decompress
- wasm_api.c
- bs_crypto.c
- bitshrink/__init__.py
- thr_tramp
- make_icons.py
- build_app.py
- Config
- bs_quick.c
- safe_name
- SCA
- jobs.py
- test_app_c.py
- website/explain.js
- window.BITSHRINK_DATA (measured comparison data)
- static/labview.js
- Versiunea curenta BitShrink2/: Streamlit pe plugin-uri
- JobManager
- ShimXHR
- cm_init2
- BitShrinkLab (labview module)
- predictors.py
- bitshrink-worker.js
- main.c
- gazduieste_site.py
- analiza_fisiere.py
- folder.js
- build_site.py
- stdlib
- media.py
- bwt_mtf.py
- Analiza: tipurile de fisiere comprimate cel mai des
- requirements-server.txt (dependente serviciu)
- site script IIFE (binds data.js to labview)
- bs_lz77_compress
- bitshrink.h
- Proiectul section (team, scope, entities, 12 goals)

## God Nodes (most connected - your core abstractions)
1. `bj` - 86 edges
2. `bs_buf` - 61 edges
3. `Config` - 60 edges
4. `route()` - 60 edges
5. `Source` - 49 edges
6. `run_job()` - 42 edges
7. `run()` - 40 edges
8. `bs_sca_compress()` - 36 edges
9. `bs_archive_compress()` - 36 edges
10. `bs_buf_put()` - 35 edges

## Surprising Connections (you probably didn't know these)
- `Joburi în procese separate, oprite la expirare` --implements--> `JobManager`  [INFERRED]
  docs/DEPLOY.md → bitshrink/service/jobs.py
- `Algoritmul cm-mix (context mixing)` --implements--> `ContextMixing`  [INFERRED]
  docs/SCA.md → bitshrink/algorithms/cm_mix.py
- `Parametrii SCA: mod, mem_bits, stride, effort, passes` --conceptually_related_to--> `Param`  [INFERRED]
  docs/SCA.md → bitshrink/registry.py
- `Algoritmul lz-arith (LZ-aritmetic)` --implements--> `LZArith`  [INFERRED]
  docs/SCA.md → bitshrink/algorithms/lz_arith.py
- `Algoritmul SCA (Sandu-Costea-Alex)` --implements--> `SCA`  [INFERRED]
  docs/SCA.md → bitshrink/algorithms/sca.py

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

## Communities (115 total, 31 thin omitted)

### Community 0 - "i64"
Cohesion: 0.15
Nodes (27): ar_ctx(), ar_tab(), br_get(), bs_abi(), bs_arith_decompress(), bs_bwt_forward(), bs_bwt_inverse(), bs_lz77_decompress() (+19 more)

### Community 1 - "app.py"
Cohesion: 0.09
Nodes (11): cached_decompress(), chain_widgets(), expand_grid(), family_of(), full_source(), load_demo(), param_widgets(), results_frame() (+3 more)

### Community 2 - "BitShrink presentation site (index.html)"
Cohesion: 0.18
Nodes (6): BitShrink presentation site (index.html), Fara greedy, fara Huffman section, Compara algoritmii section (lab-out), Hero: algorithm race on server log, Instalare section (right-click, double-click, drag; Windows/macOS/Linux), Problem / What BitShrink does / Limits band

### Community 3 - "CompressResult"
Cohesion: 0.08
Nodes (13): ContextMixing, LZArith, RLEOptim, Stocare, Algorithm, _check_unique(), CompressResult, register_algorithm() (+5 more)

### Community 4 - "registry.py"
Cohesion: 0.08
Nodes (12): discover(), register_transform(), Transform, transforms_for(), DeltaOcteti, _size(), TarSplit, VideoDelta (+4 more)

### Community 5 - "Web UI Frontend (app.js)"
Cohesion: 0.11
Nodes (8): _dist_cost(), _len_cost(), LZ77Optimal, _match_len(), LZWFlexible, BitReader, BitWriter, gamma_len()

### Community 6 - "engine.py"
Cohesion: 0.16
Nodes (12): _apply_chain(), _check_tag(), compact_header(), default_configs(), header_defaults(), _kdf(), preset_chains(), read_header() (+4 more)

### Community 7 - "LZ77 Optimal Parsing"
Cohesion: 0.20
Nodes (10): Concepția sistemului BitShrink, Cazuri de utilizare, Cerințe nefuncționale N1-N5, Fluxul de date nivelul 0, Fluxul de date nivelul 1 (detectare→transformări→codare→împachetare→decodare→verificare), Corespondența cu obiectivele 1-12 din propunere, Problema: fișiere mari depășesc stocarea și limitele de e-mail, Registrul de algoritmi (+2 more)

### Community 8 - "pack_impl"
Cohesion: 0.25
Nodes (17): app_quick_one(), bs_basename(), bs_isdir(), bs_hex(), abs_path(), bs_handle(), bs_human_size(), bs_is_archive() (+9 more)

### Community 9 - "test_core.py"
Cohesion: 0.11
Nodes (23): ArchiveError, decompress(), _decompress(), run(), _validate_header(), _worker(), forge(), test_actiuni_rapide_fisier_si_folder() (+15 more)

### Community 10 - "route"
Cohesion: 0.09
Nodes (43): abs_ok(), api_dropped_add(), api_handle(), api_internal_get(), api_quick_failed(), api_quick_run(), api_quick_set(), api_quick_start() (+35 more)

### Community 11 - "win_mac.c"
Cohesion: 0.06
Nodes (45): concurrency, cancel-in-progress, group, name, url, jobs, publica, name (+37 more)

### Community 12 - "Site Deploy Workflow"
Cohesion: 0.11
Nodes (24): analyze(), byte_candidates(), choose(), _chunks(), _crop(), _have(), _measure(), pixel_candidates() (+16 more)

### Community 13 - "native.py"
Cohesion: 0.20
Nodes (16): _buf(), bwt_forward(), bwt_inverse(), _candidates(), compress(), decompress(), _fail(), has() (+8 more)

### Community 14 - "JobManager"
Cohesion: 0.08
Nodes (28): api(), cards, doneJobs, el(), FileCard, folderCard(), refreshBundle(), restore() (+20 more)

### Community 15 - "BitShrink 3: compresie fara pierderi care alege singura metoda"
Cohesion: 0.13
Nodes (20): cm-mix (context mixing, flux neschimbat use_rep=0), SCA (Sandu-Costea-Alex), algoritmul echipei, Arhitectura (desktop/main/app, native, bitshrink/, plugins, website, docs), Folosire ca arhivator (clic dreapta, dublu-clic .bshk, nume (2)), Rezultate benchmark (scripts/benchmark.py, Apple Silicon), BitShrink 3: compresie fara pierderi care alege singura metoda, Decodoare C verificate, fuzzing ASan/UBSan (native/fuzz_core.c), cm-mix: context mixing ordine 0-6, amestec logistic (+12 more)

### Community 16 - "No-Greedy Rules & Bibliography"
Cohesion: 0.20
Nodes (23): countUp(), duel(), draw(), el(), podium(), race(), draw(), frame() (+15 more)

### Community 17 - "service/app.py"
Cohesion: 0.08
Nodes (12): stale(), bundle(), catalog(), client_ip(), CompressRequest, delete_upload(), guard(), health() (+4 more)

### Community 18 - "Demo Datasets"
Cohesion: 0.14
Nodes (18): load_for(), load_source(), detect_kind(), Proxy HTTPS + BITSHRINK_TRUST_PROXY, Serviciul web pe server propriu (main.py serve), _chain(), cmd_analyze(), cmd_compare() (+10 more)

### Community 19 - "numpy"
Cohesion: 0.12
Nodes (14): _image_source(), _pan_source(), _photo_image(), _project_text(), _screen_image(), _sensor_csv(), _server_log(), _video_source() (+6 more)

### Community 20 - "os"
Cohesion: 0.12
Nodes (17): load_uploaded(), folder_files_total(), _folder_tar(), free_path(), handle(), is_archive(), _keep_original_size(), keep_size_candidates() (+9 more)

### Community 21 - "fuzz_core.c"
Cohesion: 0.32
Nodes (4): Fuzzing decodoare C cu ASan/UBSan (native/fuzz_core.c), Testarea SCA (test_core.py, fuzz_core.c), gen(), rnd()

### Community 22 - "BitShrink: recapitularea completa a proiectului"
Cohesion: 0.16
Nodes (16): docs/CONCEPTIE.md (obiectivele 1-3), Calendar orientativ (etapele 1-5), docs/CONCEPTIE.md: concepție, entitati, diagrame, Idei de dezvoltare: LZ77+aritmetic, PPM/context mixing, LZ78-FP, Re-Pair, Continut diagrame: actori, cazuri de utilizare, DFD 0/1, entitati, Scop: compresie/decompresie fara pierderi pentru text, imagine, video, Obiectivele 1-12 din propunere si starea lor, Pachete Windows/macOS/Linux prin GitHub Actions la tag v* (+8 more)

### Community 23 - "Project Versions & Engine Docs"
Cohesion: 0.14
Nodes (15): advisor.py + detect.py: recomandarea masurata, BitShrink - context pentru Claude Code, scripts/build_native.py (obligatoriu dupa schimbari in native/), scripts/build_site.py: regenereaza website/data.js, desktop.py: actiune rapida cu argumente, fereastra fara, engine.py: Config, run, compare, compress, decompress, integrate.py: clic dreapta + asocierea .bshk in profilul utilizatorului, lab.py + /api/lab + labview.js: tab-ul Compara (+7 more)

### Community 24 - "Param"
Cohesion: 0.17
Nodes (4): Param, ColorSub, DeltaStride, VideoMC

### Community 25 - "desktop.py"
Cohesion: 0.12
Nodes (15): _free_port(), _log(), _mac_open_files(), application_openFiles_(), _notify(), quick(), quick_gui(), on_loaded() (+7 more)

### Community 26 - "Bibliografie de baza"
Cohesion: 0.12
Nodes (14): lzw-fp: LZW cu flexible parsing, Bibliografie de baza, Burrows & Wheeler: block-sorting lossless compression (1994), Duda: Asymmetric numeral systems (arXiv:1311.2540), Ferragina, Nitto, Venturini: On the bit-complexity of Lempel-Ziv compression (2013), LZ77-optim: drum minim in DAG cu costuri exacte in biti, LZW-FP: flexible parsing, Matias & Sahinalp: optimality of parsing in dynamic dictionary compression (1999) (+6 more)

### Community 27 - "http.c"
Cohesion: 0.11
Nodes (15): conn_thread(), hdr_val(), http_multipart(), http_part_get(), http_part_str(), http_query(), http_start(), http_urldecode() (+7 more)

### Community 28 - "bs_json.c"
Cohesion: 0.26
Nodes (16): open_files(), bj_dump(), bj_free(), bj_parse(), bj_sn(), bs_buf_printf(), bs_buf_putc(), dump_str() (+8 more)

### Community 29 - "Source"
Cohesion: 0.13
Nodes (16): decisions(), load_demo(), compress(), entropy0(), IncompleteSource, Source, run_lab(), test_arhive_in_ambele_sensuri() (+8 more)

### Community 30 - "integrate.py"
Cohesion: 0.13
Nodes (22): command(), install(), _linux_install(), _linux_paths(), _linux_uninstall(), _quoted(), _try(), uninstall() (+14 more)

### Community 31 - "shutil"
Cohesion: 0.16
Nodes (14): build_native(), build_windows(), main(), run(), sources(), build(), lib_name(), main() (+6 more)

### Community 32 - "bs_fs.c"
Cohesion: 0.15
Nodes (19): save_download(), bs_abspath(), bs_exists(), bs_filesize(), bs_fopen(), bs_free_path(), bs_listdir(), bs_mkdir() (+11 more)

### Community 33 - "os"
Cohesion: 0.14
Nodes (14): _abs(), dropped(), DropRequest, guard(), _hidden(), info(), listing(), PathRequest (+6 more)

### Community 34 - "bj"
Cohesion: 0.13
Nodes (48): archive_info(), catalog(), list_cb(), run_quick(), app_lab(), b64(), curve(), h0() (+40 more)

### Community 35 - "test_desktop.py"
Cohesion: 0.09
Nodes (16): app(), c(), desktop(), test_local_comprima_testeaza_restaureaza(), wait(), bshk(), run(), test_comenzi_gresite() (+8 more)

### Community 36 - "integrate.c"
Cohesion: 0.24
Nodes (19): action_script(), app_integrate(), app_shell_menu_supported(), data_dir(), del_tree(), mkpath(), put(), refresh_services() (+11 more)

### Community 37 - "desk.js"
Cohesion: 0.29
Nodes (16): act(), activate(), animate(), draw(), dropped(), icon(), local(), open() (+8 more)

### Community 38 - "Presets & Default Configs"
Cohesion: 0.20
Nodes (11): Stack: Python, NumPy, Pillow, OpenCV, Streamlit, Plotly, pandas, pytest, app.py: interfata Streamlit cu 5 tab-uri, fastapi>=0.110, numpy>=1.24, pandas>=2.0, Pillow>=9.0, plotly>=5.20, python-multipart>=0.0.9 (+3 more)

### Community 39 - "Server Dependencies"
Cohesion: 0.22
Nodes (3): BodyLimit, counted(), _TooLarge

### Community 40 - "win_gtk.c"
Cohesion: 0.10
Nodes (8): close_now(), decide_destination(), decide_policy(), download_finished(), download_started(), on_drag(), win_run(), bs_path_join()

### Community 41 - "bs_buf"
Cohesion: 0.19
Nodes (41): bs_buf, a_compress(), color_run(), f_bwt(), f_color(), f_delta(), f_dstride(), f_mc() (+33 more)

### Community 43 - "render"
Cohesion: 0.35
Nodes (12): el(), render(), bitBefore(), drawCanvas(), go(), onKey(), paintCell(), pause() (+4 more)

### Community 46 - "bs_sca_compress"
Cohesion: 0.14
Nodes (23): SCA: algoritmul echipei (Sandu-Costea-Alex), Formatul jetoanelor SCA, Mod maxim (modelul învață din toți octeții), Mod rapid (sare peste octeții copiați), bs_sca_compress(), lcp(), sca2_consume(), sca_clampf() (+15 more)

### Community 47 - "bs_archive.c"
Cohesion: 0.11
Nodes (50): cmp_items(), bs_config, bs_run_result, bs_zip, be32(), bmp_write(), bs_archive_compress(), bs_archive_decompress() (+42 more)

### Community 48 - "RunResult"
Cohesion: 0.13
Nodes (10): compare(), pareto_front(), RunResult, Formatul arhivei .bshk v3, Diagrama de clase a entităților (Mermaid), Entitate Arhivă comprimată (.bshk v3), Entitate Fișier de intrare (engine.Source), Entitate Parametri de compresie (engine.Config, registry.Param) (+2 more)

### Community 49 - "bs_advisor.c"
Cohesion: 0.21
Nodes (17): bs_choose(), bs_inspect_bytes(), bs_objective_ok(), cmp_rows(), entropy(), est_of(), ext_of(), key_of() (+9 more)

### Community 50 - "bitshrink_core.c"
Cohesion: 0.14
Nodes (31): bs_ncpu(), bs_ncpu_safe(), c2_bucket(), c2_byte(), c2_clamp(), c2_ctx(), c2_free(), c2_init() (+23 more)

### Community 51 - "bits.js"
Cohesion: 0.70
Nodes (4): fromLocal(), openTab(), run(), show()

### Community 58 - "u32"
Cohesion: 0.20
Nodes (18): bs_arith_compress(), bs_la_compress(), la_bit(), la_dir(), la_dist(), la_dist_price(), la_emit(), la_len() (+10 more)

### Community 59 - "static/explain.js"
Cohesion: 0.14
Nodes (28): arcs(), backward(), bars(), build(), byteTree(), decisionTree(), el(), fromInput() (+20 more)

### Community 60 - "bs_sca_decompress"
Cohesion: 0.27
Nodes (15): bs_la_decompress(), bs_sca_decompress(), lad_len(), lad_tree(), rcd_bit(), rcd_byte(), rcd_direct(), rcd_init() (+7 more)

### Community 61 - "wasm_api.c"
Cohesion: 0.22
Nodes (7): api_init(), bsw_init(), bsw_res_body(), bsw_res_ctype(), bsw_res_disposition(), bsw_res_len(), bs_random()

### Community 62 - "bs_crypto.c"
Cohesion: 0.07
Nodes (26): fit(), h_addref(), h_qi(), h_release(), on_controller(), on_env(), on_message(), U() (+18 more)

### Community 63 - "bitshrink/__init__.py"
Cohesion: 0.13
Nodes (9): ArithmeticCoder, _ctx_fn(), build(), trace(), arith: codare aritmetica adaptiva ordin 0/1/2, Aritmetic: fara parsing, -log2 p biti, Witten, Neal, Cleary: Arithmetic coding for data compression (1987), test_urma_e_identica_cu_algoritmul_arith() (+1 more)

### Community 66 - "make_icons.py"
Cohesion: 0.24
Nodes (8): build(), dmg_background(), draw(), _font(), _icns(), _ico(), only_stored_blocks(), _png()

### Community 67 - "build_app.py"
Cohesion: 0.21
Nodes (13): build_linux(), build_mac(), build_windows(), flags(), main(), run(), sources(), version() (+5 more)

### Community 68 - "Config"
Cohesion: 0.19
Nodes (17): Config, set_threads(), resolve_params(), _csv(), _mixt(), _src(), test_arhivele_sca1_vechi_se_citesc(), test_arhivele_sca2_se_citesc_si_dupa_sca3() (+9 more)

### Community 69 - "bs_quick.c"
Cohesion: 0.22
Nodes (16): bs_folder_files_total(), collect(), is_folder_tar(), mkdirs(), needs_pax(), num_field(), octal(), pax_parse() (+8 more)

### Community 70 - "safe_name"
Cohesion: 0.25
Nodes (13): safe_name(), demo_names(), bit_trace(), _capacity(), _check_choice(), _check_password(), compress_upload(), create_upload() (+5 more)

### Community 72 - "jobs.py"
Cohesion: 0.11
Nodes (8): _local(), _progress(), _write_result(), cli(), test_foldere_in_ambele_sensuri(), test_recomandarea_estimeaza_la_fel(), test_urma_bit_cu_bit_identica(), _tree()

### Community 73 - "test_app_c.py"
Cohesion: 0.14
Nodes (10): _folder_tar_bytes(), test_arhivatorul_local(), test_bit_cu_bit_si_laboratorul(), test_consola(), test_incarca_analizeaza_comprima_descarca(), test_integrare_meniu_clic_dreapta(), test_restaureaza_arhiva_python(), test_tar_split_python_si_c() (+2 more)

### Community 74 - "website/explain.js"
Cohesion: 0.14
Nodes (28): arcs(), backward(), bars(), build(), byteTree(), decisionTree(), el(), fromInput() (+20 more)

### Community 75 - "window.BITSHRINK_DATA (measured comparison data)"
Cohesion: 0.19
Nodes (12): Aritmetic (adaptive arithmetic coding, order 0/1/2), Context mixing (orders 0-6, words, 2D, matches, logistic mix), LZ77-optim (bit-optimal parsing, min path in DAG), LZ-aritmetic (iterated min-path parsing + arithmetic coding), LZW-FP (flexible parsing, one-phrase lookahead), RLE-optim (min total cost segmentation), SCA (Sandu-Costea-Alex hybrid), Stocare (reference baseline) (+4 more)

### Community 76 - "static/labview.js"
Cohesion: 0.20
Nodes (23): countUp(), duel(), draw(), el(), podium(), race(), draw(), frame() (+15 more)

### Community 77 - "Versiunea curenta BitShrink2/: Streamlit pe plugin-uri"
Cohesion: 0.17
Nodes (15): .bshk format v3 (antet JSON + eticheta; citeste v2), Arhiva .bshk v2: antet JSON cu algoritm, parametri, lant, SHA-256, Algoritmi: rle-opt, lzw-fp, lz77-opt, arith (range coder LZMA), store, Versiunea curenta BitShrink2/: Streamlit pe plugin-uri, Prima versiune BitShrink/ (invechita, meniu consola), engine.py: Config, run, compare, pareto_front, preset_chains, .bshk v2, limita 2 GiB, Limite: Python pur lent, JPEG/MP4 mai mari, .vscode blocat, main.py: CLI list/compare/compress/decompress (+7 more)

### Community 78 - "JobManager"
Cohesion: 0.14
Nodes (3): lifespan(), JobManager, Settings

### Community 80 - "ShimXHR"
Cohesion: 0.32
Nodes (3): call(), headerOf(), ShimXHR

### Community 81 - "cm_init2"
Cohesion: 0.19
Nodes (16): Algoritmul cm-mix (context mixing), Rezultate măsurate SCA vs cm-mix vs lz-arith, Algoritmul lz-arith (LZ-aritmetic), bs_cm_compress(), bs_cm_decompress(), c2_tables(), cm_advance(), cm_free() (+8 more)

### Community 82 - "BitShrinkLab (labview module)"
Cohesion: 0.42
Nodes (14): BitShrinkLab (labview module), countUp(), duel(), el(), fam(), podium(), race(), render() (+6 more)

### Community 83 - "predictors.py"
Cohesion: 0.21
Nodes (5): _arr(), PredGrad, _Predictor, PredSub, PredUp

### Community 85 - "main.c"
Cohesion: 0.13
Nodes (12): app_exe_path(), app_reveal(), main(), make_token(), notify(), open_browser(), quick_console(), run_detached() (+4 more)

### Community 86 - "gazduieste_site.py"
Cohesion: 0.17
Nodes (9): build(), Handler, lan_ip(), main(), make_zip(), publish_cmd(), run(), serve() (+1 more)

### Community 87 - "analiza_fisiere.py"
Cohesion: 0.13
Nodes (16): source_from_bytes(), fit(), g_bmp(), g_code(), g_csv(), g_exe(), g_json(), g_log() (+8 more)

### Community 88 - "folder.js"
Cohesion: 0.40
Nodes (8): collect(), entry(), fromDrop(), header(), octal(), paxBlock(), paxRecord(), tar()

### Community 89 - "build_site.py"
Cohesion: 0.21
Nodes (8): archive_name(), _read(), test_analiza_tipurilor_generata(), test_explain_incarcat_peste_tot(), test_explain_respecta_csp(), test_fara_texte_despre_greedy_in_interfata(), test_fiecare_algoritm_are_animatie(), test_foldere_in_pagina()

### Community 90 - "stdlib"
Cohesion: 0.24
Nodes (9): app_demo_load(), gauss(), rnd(), rnd01(), screen(), sensor_csv(), server_log(), ui_text() (+1 more)

### Community 91 - "media.py"
Cohesion: 0.20
Nodes (5): restored_bytes(), image_bytes(), load_image(), NotRepresentable, video_file()

### Community 95 - "bwt_mtf.py"
Cohesion: 0.20
Nodes (6): available(), BWT, bwt_block(), MTF, suffix_array(), test_bwt_c_egal_python()

### Community 99 - "requirements-server.txt (dependente serviciu)"
Cohesion: 0.22
Nodes (9): bitshrink/service: API + interfata web, joburi in procese separate, opencv-python>=4.5 (video, modul pixeli), fastapi>=0.110, numpy>=1.24, opencv-python-headless>=4.5, Pillow>=9.0, python-multipart>=0.0.9, requirements-server.txt (dependente serviciu) (+1 more)

### Community 105 - "site script IIFE (binds data.js to labview)"
Cohesion: 0.28
Nodes (9): BitShrink single-file site (bitshrink-site.html), best() smallest non-reference row, window.BITSHRINK_SITE (app/repo/releases links), Lab CSS generated from service/static/style.css, Measured results: SCA best on 5 of 6 sets (e.g. access.log 4.53% vs cm-mix 5.04%), ~100% on random data, SCA comparison table + win/loss notes, show() set tab renderer, site script IIFE (binds data.js to labview) (+1 more)

### Community 106 - "bs_lz77_compress"
Cohesion: 0.25
Nodes (14): bitlen(), bs_lz77_compress(), bs_lzw_compress(), bs_rle_compress(), bw_flush(), bw_gamma(), bw_put(), lz_dist_cost() (+6 more)

### Community 109 - "bitshrink.h"
Cohesion: 0.16
Nodes (7): bj_type, bs_restored, bs_seg_pub, bits, kind, length, start

### Community 114 - "Proiectul section (team, scope, entities, 12 goals)"
Cohesion: 0.22
Nodes (9): 12 proposal goals list, Data flow diagram (detect, transform, encode, pack, decode, verify SHA-256), HMAC-SHA-256 with scrypt-derived key (password), Strict header validation + fuzzing of C decoders, Proiectul section (team, scope, entities, 12 goals), Securitate band: integrity, authenticity, hostile archives, SHA-256 tag over header and data, System entities: Utilizator, Fisier de intrare, Parametri, Arhiva .bshk, Rezultatul comparatiei (+1 more)

## Ambiguous Edges - Review These
- `Arhiva nu se face dintr-un esantion (Source.partial)` → `Arhive ostile: antet validat strict, nume curatate, dimensiuni limitate`  [AMBIGUOUS]
  README.md · relation: conceptually_related_to

## Knowledge Gaps
- **68 isolated node(s):** `bits`, `kind`, `length`, `start`, `b` (+63 more)
  These have ≤1 connection - possible missing edges or undocumented components. (Counts symbols only; 475 node(s) total have ≤1 connection when file, concept and rationale nodes are included.)
- **31 thin communities (<3 nodes) omitted from report** — run `graphify query` to explore isolated nodes.

## Suggested Questions
_Questions this graph is uniquely positioned to answer:_

- **Why does `BitShrink presentation site (index.html)` connect `BitShrink presentation site (index.html)` to `site script IIFE (binds data.js to labview)`, `window.BITSHRINK_DATA (measured comparison data)`, `No-Greedy Rules & Bibliography`, `Proiectul section (team, scope, entities, 12 goals)`, `shutil`?**
  _High betweenness centrality (0.036) - this node is a cross-community bridge._
- **Are the 2 inferred relationships involving `Config` (e.g. with `family_of()` and `test_recomandarea_e_realizabila()`) actually correct?**
  _`Config` has 2 INFERRED edges - model-reasoned connections that need verification._
- **What connects `bits`, `kind`, `length` to the rest of the system?**
  _68 weakly-connected nodes found - possible documentation gaps or missing edges._
- **Should `app.py` be split into smaller, more focused modules?**
  _Cohesion score 0.08994708994708994 - nodes in this community are weakly interconnected._
- **Why does `BitShrink: recapitularea completa a proiectului` connect `BitShrink: recapitularea completa a proiectului` to `Presets & Default Configs`, `Versiunea curenta BitShrink2/: Streamlit pe plugin-uri`, `BitShrink 3: compresie fara pierderi care alege singura metoda`, `numpy`, `Project Versions & Engine Docs`, `Bibliografie de baza`, `bitshrink/__init__.py`?**
  _High betweenness centrality (0.035) - this node is a cross-community bridge._
- **Are the 46 inferred relationships involving `route()` (e.g. with `app_demo_count()` and `app_demo_load()`) actually correct?**
  _`route()` has 46 INFERRED edges - model-reasoned connections that need verification._

### Low-confidence Hints
_AMBIGUOUS edges — the extractor was unsure. Verify before acting on these._

- **What is the exact relationship between `Arhiva nu se face dintr-un esantion (Source.partial)` and `Arhive ostile: antet validat strict, nume curatate, dimensiuni limitate`?**
  _Edge tagged AMBIGUOUS (relation: conceptually_related_to) - confidence is low._