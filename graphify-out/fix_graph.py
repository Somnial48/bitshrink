"""Corecteaza cache-ul semantic graphify: scoate muchiile gresite sau fara capat si adauga
legaturile documentatie -> cod. Se ruleaza din radacina proiectului:
    $(cat graphify-out/.graphify_python) graphify-out/fix_graph.py
Dupa rulare, graful trebuie reconstruit (vezi RECAP_SESIUNE.md)."""
import glob
import json
from pathlib import Path

graph = json.loads(Path("graphify-out/graph.json").read_text())
ids = {n["id"] for n in graph["nodes"]}

# nod din documentatie -> (noduri din cod, relatie, incredere, scor)
I, E = ("INFERRED", 0.95), ("EXTRACTED", 1.0)
LINKS = [
    # docs/SCA.md: fiecare pas SCA -> functiile C care il implementeaza
    ("docs_sca_model_statistic_cm", ["native_bitshrink_core_cm_predict", "native_bitshrink_core_cm_update"], "implements", I),
    ("docs_sca_model_statistic_cm", ["bitshrink_algorithms_cm_mix"], "references", E),
    ("docs_sca_contexte_aliniere", ["native_bitshrink_core_cm_init2"], "implements", ("INFERRED", 0.85)),
    ("docs_sca_candidati_copiere", ["native_bitshrink_core_bs_sca_compress", "native_bitshrink_core_lcp"], "implements", I),
    ("docs_sca_arbitraj_drum_minim", ["native_bitshrink_core_sca_relax", "native_bitshrink_core_sca_prices_from",
                                     "native_bitshrink_core_sca_len_price", "native_bitshrink_core_sca_dist_price"], "implements", I),
    ("docs_sca_puncte_plecare_multiple", ["native_bitshrink_core_sca_sim", "native_bitshrink_core_sca_default_prices",
                                         "native_bitshrink_core_sca_copy_prices"], "implements", I),
    ("docs_sca_codor_aritmetic_binar", ["native_bitshrink_core_sca_ebit", "native_bitshrink_core_sca_etree",
                                       "native_bitshrink_core_sca_put", "native_bitshrink_core_sca_dbit",
                                       "native_bitshrink_core_sca_dtree", "native_bitshrink_core_sca_get"], "implements", I),
    ("docs_sca_format_jetoane", ["native_bitshrink_core_sca_len_sym", "native_bitshrink_core_sca_dist_sym",
                                "native_bitshrink_core_sca_tok_init"], "implements", I),
    ("docs_sca_mod_maxim", ["native_bitshrink_core_bs_sca_compress"], "implements", I),
    ("docs_sca_mod_rapid", ["native_bitshrink_core_bs_sca_compress"], "implements", I),
    ("docs_sca_parametri", ["bitshrink_algorithms_sca_sca"], "references", I),
    ("docs_sca_algoritm_sca", ["bitshrink_algorithms_sca_sca", "native_bitshrink_core_bs_sca_compress",
                              "native_bitshrink_core_bs_sca_decompress"], "implements", I),
    ("docs_sca_testare", ["tests_test_core", "native_fuzz_core"], "references", E),
    ("cm_mix_algorithm", ["bitshrink_algorithms_cm_mix_contextmixing", "native_bitshrink_core_bs_cm_compress"], "implements", I),
    ("lz_arith_algorithm", ["bitshrink_algorithms_lz_arith_lzarith", "native_bitshrink_core_bs_la_compress"], "implements", I),
    # interfata web: selectorul de obiectiv este advisor.OBJECTIVES, nu modul SCA
    ("bitshrink_service_static_index_objective_select", ["bitshrink_advisor_choose", "bitshrink_advisor_analyze"], "references", I),
    ("bitshrink_service_static_index_v_lab", ["bitshrink_service_app_lab_compare"], "references", I),
    # CLAUDE.md (numeste fisierele explicit)
    ("claude_registry", ["bitshrink_registry"], "references", E),
    ("claude_engine", ["bitshrink_engine"], "references", E),
    ("claude_native_core", ["native_bitshrink_core", "bitshrink_native"], "references", E),
    ("claude_advisor_detect", ["bitshrink_advisor", "bitshrink_detect"], "references", E),
    ("claude_service", ["bitshrink_service_app", "bitshrink_service_jobs"], "references", E),
    ("claude_lab", ["bitshrink_lab", "bitshrink_service_static_labview"], "references", E),
    ("claude_build_site", ["scripts_build_site"], "references", E),
    ("claude_build_native", ["scripts_build_native"], "references", E),
    ("claude_quick_pack", ["bitshrink_quick"], "references", E),
    ("claude_integrate", ["bitshrink_integrate"], "references", E),
    ("claude_desktop_py", ["desktop"], "references", E),
    ("claude_sca", ["bitshrink_algorithms_sca", "native_bitshrink_core_bs_sca_compress"], "references", E),
    ("claude_cm_mix", ["bitshrink_algorithms_cm_mix"], "references", I),
    ("claude_segments_trace", ["bitshrink_registry_segment"], "references", E),
    ("claude_rule_no_partial_archive", ["bitshrink_engine_source_partial", "bitshrink_engine_incompletesource"], "references", E),
    ("claude_rule_lossless_sha256", ["bitshrink_engine_run"], "references", E),
    ("claude_bshk_format_v3", ["bitshrink_engine_read_header"], "references", I),
    ("claude_plugin_architecture", ["bitshrink_registry_register_algorithm", "bitshrink_registry_register_transform",
                                    "plugins_template_algoritm"], "references", E),
    ("claude_pytest_all_plugins", ["tests_test_plugins"], "references", I),
    # README.md
    ("readme_sca", ["bitshrink_algorithms_sca"], "references", I),
    ("readme_cm_mix", ["bitshrink_algorithms_cm_mix"], "references", I),
    ("readme_lz_arith", ["bitshrink_algorithms_lz_arith"], "references", I),
    ("readme_lz77_opt", ["bitshrink_algorithms_lz77_opt"], "references", I),
    ("readme_lzw_fp", ["bitshrink_algorithms_lzw_fp"], "references", I),
    ("readme_rle_opt", ["bitshrink_algorithms_rle_opt"], "references", I),
    ("readme_arith", ["bitshrink_algorithms_arith"], "references", I),
    ("readme_store", ["bitshrink_algorithms_store"], "references", I),
    ("readme_c_decoder_fuzzing", ["native_fuzz_core"], "references", E),
    ("readme_benchmark_results", ["scripts_benchmark"], "references", E),
    ("readme_one_file_algorithm", ["plugins_template_algoritm"], "references", E),
    ("readme_compare_tab", ["bitshrink_lab"], "references", I),
    ("readme_integrity_sha256_tag", ["bitshrink_engine_tag", "bitshrink_engine_check_tag"], "implements", I),
    ("readme_hmac_scrypt", ["bitshrink_engine_kdf"], "implements", I),
    ("readme_hostile_archives", ["bitshrink_engine_validate_header", "bitshrink_engine_safe_name"], "implements", I),
    ("readme_algorithm_selection", ["bitshrink_advisor", "bitshrink_detect"], "references", I),
    ("readme_objectives_maxim_echilibrat_rapid", ["bitshrink_advisor_choose"], "references", I),
    ("readme_native_core", ["native_bitshrink_core"], "references", I),
    ("readme_transforms", ["bitshrink_transforms_bwt_mtf", "bitshrink_transforms_predictors",
                           "bitshrink_transforms_video_delta", "bitshrink_transforms_delta_byte",
                           "bitshrink_transforms_advanced"], "references", I),
    # RECAP_*.md
    ("recap_sesiune_engine", ["bitshrink_engine"], "references", E),
    ("recap_sesiune_registry", ["bitshrink_registry"], "references", E),
    ("recap_sesiune_main_cli", ["main"], "references", E),
    ("recap_sesiune_app_streamlit", ["app"], "references", E),
    ("recap_sesiune_test_plugins", ["tests_test_plugins"], "references", E),
    ("recap_sesiune_media_demo", ["bitshrink_media", "bitshrink_demo"], "references", E),
    ("recap_proiect_compare_tab", ["bitshrink_lab", "bitshrink_service_static_labview"], "references", E),
    ("recap_proiect_sca", ["bitshrink_algorithms_sca"], "references", I),
    ("recap_proiect_lz77_opt", ["bitshrink_algorithms_lz77_opt"], "references", I),
    ("recap_proiect_lzw_fp", ["bitshrink_algorithms_lzw_fp"], "references", I),
    ("recap_proiect_rle_opt", ["bitshrink_algorithms_rle_opt"], "references", I),
    ("recap_proiect_arith", ["bitshrink_algorithms_arith"], "references", I),
    # docs/CONCEPTIE.md, DEPLOY.md, PACHETE.md
    ("docs_conceptie_registrul_algoritmi", ["bitshrink_registry_discover"], "references", I),
    ("docs_conceptie_entitate_algoritm_transformare", ["bitshrink_registry_algorithm", "bitshrink_registry_transform"], "references", I),
    ("docs_conceptie_entitate_arhiva_comprimata", ["bitshrink_engine_read_header"], "references", I),
    ("docs_conceptie_verificare_sha256", ["bitshrink_engine_run"], "references", I),
    ("docs_conceptie_secventa_comprimare", ["bitshrink_advisor_choose", "bitshrink_engine_compress"], "references", I),
    ("docs_deploy_izolare_joburi", ["bitshrink_service_jobs_jobmanager"], "implements", I),
    ("docs_deploy_serviciu_web_server_propriu", ["main_cmd_serve"], "references", E),
    ("docs_deploy_site_un_singur_fisier", ["scripts_build_site"], "references", E),
    ("docs_pachete_integrare_sistem", ["bitshrink_integrate"], "references", I),
    ("docs_pachete_integreaza_dezintegreaza", ["bitshrink_integrate_install", "bitshrink_integrate_uninstall"], "references", I),
    ("docs_pachete_pyinstaller_manual", ["scripts_package"], "references", E),
    ("docs_pachete_mod_arhivator", ["bitshrink_quick"], "references", I),
    # website/index.html: aceleasi concepte SCA ca in docs/SCA.md
    ("website_index_sca_statistic", ["docs_sca_model_statistic_cm"], "semantically_similar_to", I),
    ("website_index_sca_copiere", ["docs_sca_candidati_copiere"], "semantically_similar_to", I),
    ("website_index_sca_arbitraj", ["docs_sca_arbitraj_drum_minim"], "semantically_similar_to", I),
    ("website_index_sha256_tag", ["bitshrink_engine_tag"], "implements", I),
]
# Muchii de scos: (sursa, tinta)
REMOVE = {("bitshrink_service_static_index_objective_select", "docs_sca_mod_maxim"),
          ("docs_sca_mod_maxim", "bitshrink_service_static_index_objective_select")}

entries = {}
for f in glob.glob("graphify-out/cache/semantic/**/*.json", recursive=True):
    d = json.loads(Path(f).read_text())
    entries[f] = d
owner = {n["id"]: (f, n.get("source_file")) for f, d in entries.items() for n in d["nodes"]}

removed = 0
for f, d in entries.items():
    keep = []
    for e in d["edges"]:
        bad = (e["source"], e["target"]) in REMOVE or e["source"] not in ids or e["target"] not in ids
        if bad:
            removed += 1
            print("  - scot", e["source"], "->", e["target"], e["relation"])
        else:
            keep.append(e)
    d["edges"] = keep

added, missing = 0, []
for src, targets, rel, (conf, score) in LINKS:
    if src not in owner:
        missing.append(src)
        continue
    f, sf = owner[src]
    have = {(e["source"], e["target"], e["relation"]) for e in entries[f]["edges"]}
    for t in targets:
        if t not in ids:
            missing.append(t)
            continue
        if (src, t, rel) in have:
            continue
        entries[f]["edges"].append({"source": src, "target": t, "relation": rel, "confidence": conf,
                                    "confidence_score": score, "source_file": sf, "source_location": None,
                                    "weight": 1.0})
        added += 1

for f, d in entries.items():
    Path(f).write_text(json.dumps(d, ensure_ascii=False))
print(f"scoase {removed} muchii, adaugate {added} legaturi documentatie -> cod")
if missing:
    print("id-uri negasite (sarite):", sorted(set(missing)))
