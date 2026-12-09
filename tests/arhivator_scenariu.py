"""Scenariul „ca in WinRAR / 7-Zip” al Arhivatorului, acelasi pentru serverul C (native/app/api.c) si cel Python
(bitshrink/service/local.py): arhiva cu nume ales, continutul ei, extragere selectiva, in alt folder, intr-un
folder nou, arhive cu parola. post(url, json) -> raspuns; wait(job_id) -> jobul terminat."""
import os


def scenariu(post, wait, tmp):
    proj = tmp / "Proiect"
    (proj / "Poze" / "Vara").mkdir(parents=True)
    doc = tmp / "doc.txt"
    doc.write_bytes(b"raport anual, fara greedy si fara Huffman\n" * 400)
    jurnal = b"ziua 1: plaja\n" * 300
    (proj / "Poze" / "Vara" / "jurnal.md").write_bytes(jurnal)
    (proj / "Poze" / "poza.bin").write_bytes(os.urandom(5000))
    (proj / "note.md").write_bytes(b"# note\n" * 50)

    def run(body):
        r = post("/api/local/run", body)
        assert r.status_code == 200, r.text
        j = wait(r.json()["job_id"])
        assert j["status"] == "done" and j["result"]["failed"] == 0, j
        return j["result"]["items"]

    # 1. „Comprima”: doua elemente intr-o singura arhiva, cu numele ales
    out = run({"action": "pack_one", "paths": [str(doc), str(proj)], "objective": "rapid", "name": "Totul"})[0]["out"]
    assert os.path.basename(out) == "Totul.bshk"
    # 2. „Vezi continutul”: lista din arhiva, cu folderele
    ct = post("/api/local/contents", {"path": out})
    assert ct.status_code == 200, ct.text
    ct = ct.json()
    paths = {e["path"]: e for e in ct["entries"]}
    assert ct["kind"] == "folder" and "doc.txt" in paths and "Proiect/Poze/Vara/jurnal.md" in paths
    assert paths["Proiect/Poze"]["dir"] and paths["doc.txt"]["size"] == doc.stat().st_size
    # 3. „Extrage” doar folderul Vara, din folderul curent Proiect/Poze, in alt folder
    dest = tmp / "Destinatie"
    dest.mkdir()
    run({"action": "unpack", "paths": [out], "dest": str(dest), "entries": ["Proiect/Poze/Vara"], "strip": "Proiect/Poze"})
    assert (dest / "Vara" / "jurnal.md").read_bytes() == jurnal and not (dest / "Proiect").exists()
    # 4. „Extrage in «Totul»”: un folder nou, cu toata arhiva
    run({"action": "unpack", "paths": [out], "dest": str(dest), "subfolder": True})
    assert (dest / "Totul" / "doc.txt").read_bytes() == doc.read_bytes()
    assert (dest / "Totul" / "Proiect" / "Poze" / "Vara" / "jurnal.md").read_bytes() == jurnal
    run({"action": "unpack", "paths": [out], "dest": str(dest), "subfolder": True})          # nimic nu se suprascrie
    assert (dest / "Totul (2)" / "doc.txt").exists()
    # 5. un singur fisier, cu nume ales; arhiva cu parola
    one = run({"action": "pack", "paths": [str(doc)], "name": "raport-final.bshk", "password": "parolă ăș"})[0]["out"]
    assert os.path.basename(one) == "raport-final.bshk"
    bad = post("/api/local/contents", {"path": one})
    assert bad.status_code == 400 and "parol" in bad.text.lower()
    ok = post("/api/local/contents", {"path": one, "password": "parolă ăș"}).json()
    assert ok["kind"] == "file" and ok["entries"][0]["path"] == "doc.txt" and ok["protected"]
    run({"action": "unpack", "paths": [one], "dest": str(dest), "subfolder": True, "password": "parolă ăș"})
    assert (dest / "raport-final" / "doc.txt").read_bytes() == doc.read_bytes()
    # 6. cereri gresite
    assert post("/api/local/run", {"action": "unpack", "paths": [out], "dest": str(tmp / "nu-exista")}).status_code == 400
    assert post("/api/local/contents", {"path": str(doc)}).status_code == 400
