"""SCA (Sandu-Costea-Alex): Statistic + Copiere + Arbitraj.

Algoritmul propriu al proiectului. Doua moduri de a coda aceiasi octeti
concureaza la fiecare pozitie:

  S  predictia statistica: un model de context mixing da pentru fiecare octet
     costul exact -log2(p);
  C  copierea dintr-un loc anterior: un jeton (lungime, distanta) sau repetarea
     ultimei distante;
  A  arbitrajul: costurile de la S devin ponderile muchiilor "literal" intr-un
     graf aciclic, copierile de la C sunt muchii lungi, iar arhiva este DRUMUL
     MINIM prin graf, recalculat cu preturile jetoanelor actualizate.

Jetoanele si octetii trec prin acelasi codor aritmetic binar: nu exista coduri
cu numar intreg de biti (deci niciun Huffman) si nicio alegere de tip "cea mai
lunga potrivire". In modul "maxim" modelul invata din toti octetii, asa ca
ponderile literalilor sunt exacte; in modul "rapid" modelul sare peste octetii
copiati, iar decodarea e mai rapida pe date repetitive.

Versiunea 2 (implicita): model statistic nou, mai rapid si putin mai bun, blocuri
incompresibile stocate direct, segmente de 4 MiB comprimate si decomprimate in paralel
(rezultat identic indiferent de numarul de fire). Vezi docs/SCA.md. Arhivele versiunii 1
(fara parametrul "versiune" in antet) se citesc in continuare.
"""
from .. import native
from ..registry import Algorithm, CompressResult, Param, register_algorithm

MODES = ["maxim", "rapid"]
VERSIONS = [1, 2, 3, 4]

if native.has("sca"):
    @register_algorithm
    class SCA(Algorithm):
        key = "sca"
        name = "SCA"
        family = "Hibrid"
        description = ("Sandu-Costea-Alex: predictie statistica si copieri, arbitrate prin drum minim cu costuri "
                       "exacte in biti; totul codat aritmetic.")
        why_not_greedy = ("Nicio potrivire nu e luata pentru ca e cea mai lunga. Fiecare octet are costul lui sub "
                          "modelul statistic, fiecare copiere are pretul jetonului, iar drumul de cost minim pe tot "
                          "blocul decide. Nu exista coduri Huffman: fiecare bit costa -log2(p).")
        params = {
            "mod": Param("maxim", "Mod", "maxim: modelul invata si din copieri (ponderi exacte). "
                         "rapid: sare peste copieri (decodare mai rapida).", choices=MODES),
            "mem_bits": Param(22, "Memorie (biti)", "Intrari per tabel al modelului = 2^mem_bits.", min=16, max=26, step=1),
            "stride": Param(0, "Distanta 2D", "Latimea randului (imagini, tabele binare); 0 = date liniare.",
                            min=0, max=1 << 24, step=1),
            "effort": Param(64, "Efort de cautare", "Candidati de copiere verificati pe pozitie.", min=1, max=4096, step=1),
            "passes": Param(3, "Treceri", "De cate ori se recalculeaza drumul minim cu preturi noi.", min=1, max=8, step=1),
            "versiune": Param(3 if native.has("sca2") else 1, "Versiune",
                              "4: plus o retea neuronala mica (experimental, mai lent); 3: plus coloane de tabel si perechi "
                              "de cuvinte; 2: model paralel; 1: fluxul initial.",
                              choices=VERSIONS),
        }
        legacy_params = {"versiune": 1}                 # arhivele scrise inainte de SCA 2

        def max_decoded(self, comp_len, params):
            return (comp_len + 8) * 500000 + 1024

        def tuned_for(self, chain_keys, meta):
            shape = meta.get("shape") if meta else None
            return {"stride": int(shape[-1])} if shape and "video-mc" not in chain_keys else {}

        @staticmethod
        def _fn(params):
            if params["versiune"] >= 2:                 # 2 si 3: acelasi nucleu, modelul 3 are si coloane si cuvinte
                if not native.has("sca2"):
                    raise ValueError("SCA 2 lipseste din nucleul C: rulati scripts/build_native.py")
                return "sca2"
            return "sca"

        def compress(self, data, params, trace_limit=0):
            args = (params["mem_bits"], params["stride"], self._mode(params), params["effort"], params["passes"])
            fn = self._fn(params)
            out, s, segs = native.compress(fn, data, args, trace_limit, 4 if fn == "sca2" else 3)
            stats = {"octeti_prezisi": s[0], "copieri": s[1], "repetari_distanta": s[2]}
            if fn == "sca2":
                stats["octeti_stocati"] = s[3]
            return CompressResult(out, stats, segs)

        def decompress(self, comp, out_len, params):
            return native.decompress(self._fn(params), comp, out_len,
                                     (params["mem_bits"], params["stride"], self._mode(params)))

        @staticmethod
        def _mode(params):
            """Modul (0 maxim, 1 rapid); la SCA 3 versiunea merge in bitii 4..7, ca in bs_sca2_compress."""
            v = params.get("versiune", 1)
            return MODES.index(params["mod"]) | ({3: 0x30, 4: 0x40}.get(v, 0))
