"""Junta as peças novas do herói (cabelo.py, pele.py, roupas.py) no arquivo dele: mesmo esqueleto, mesmas partes e mesmos nomes, só a malha muda.

    blender -b --factory-startup -P Scripts/blender/heroi.py

Uma peça nova é um .npz em <acervo>/feito/personagens/heroi com P, N, UV (de cima para baixo, como no glTF), F, W (pesos por osso), ossos e, se houver, C (cor)."""
import glob
import json
import os
import struct
import sys

import numpy as np

ACERVO = os.environ.get("MIND_ACERVO", "C:/Dev/Acervo")
FEITO = f"{ACERVO}/feito"
PECAS = f"{FEITO}/personagens/heroi"
ORIGINAL = f"{os.environ['MIND_REFERENCIA']}/godot/assets/hero/hero.glb"
TIPOS = {5126: np.float32, 5125: np.uint32, 5123: np.uint16, 5121: np.uint8}
LARGURAS = {"SCALAR": 1, "VEC2": 2, "VEC3": 3, "VEC4": 4, "MAT4": 16}


class Glb:
    def __init__(s, arquivo):
        with open(arquivo, "rb") as f:
            d = f.read()
        n = struct.unpack_from("<I", d, 12)[0]
        s.json, s.bin = json.loads(d[20:20 + n]), d[20 + n + 8:]

    def ler(s, i):
        a = s.json["accessors"][i]
        v = s.json["bufferViews"][a["bufferView"]]
        t, k = TIPOS[a["componentType"]], LARGURAS[a["type"]]
        return np.frombuffer(s.bin, t, a["count"] * k, v.get("byteOffset", 0) + a.get("byteOffset", 0)).reshape(-1, k)

    def ossos(s):
        return [s.json["nodes"][i]["name"] for i in s.json["skins"][0]["joints"]]

    def parte(s, nome, qual=0):
        """Uma parte do arquivo nos eixos do Blender: P, N, UV, J, W, F."""
        m = next(m for m in s.json["meshes"] if m["name"].split(".")[0] == nome)["primitives"][qual]
        a = {k: s.ler(v) for k, v in m["attributes"].items()}
        z = lambda v: (v[:, [0, 2, 1]] * np.array([1, -1, 1])).astype(float)
        return {"P": z(a["POSITION"]), "N": z(a["NORMAL"]), "UV": a["TEXCOORD_0"].astype(float), "J": a["JOINTS_0"].astype(int), "W": a["WEIGHTS_0"].astype(float), "F": s.ler(m["indices"]).reshape(-1, 3).astype(int)}


def pesos_do_jogo(W, ossos, lista):
    """Os quatro ossos mais fortes de cada ponto, na ordem do esqueleto do jogo."""
    para = np.array([lista.index(o) if o in lista else -1 for o in ossos])
    W = np.where(para >= 0, W, 0)
    i = np.argsort(-W, axis=1)[:, :4]
    w = np.take_along_axis(W, i, 1)
    w /= np.maximum(w.sum(1, keepdims=True), 1e-9)
    j = np.where(w > 0, para[i], 0)
    return j.astype(np.uint8), w.astype(np.float32)


def montar(destino=f"{FEITO}/personagens/hero.glb"):
    g = Glb(ORIGINAL)
    j, lista = g.json, g.ossos()
    novas = {os.path.basename(f)[:-4]: np.load(f, allow_pickle=True) for f in glob.glob(f"{PECAS}/*.npz")}
    dados, vistas, acessos = bytearray(), [], []

    def por(v, tipo, alvo=None, **mais):
        while len(dados) % 4:
            dados.append(0)
        v = np.ascontiguousarray(v)
        vistas.append({"buffer": 0, "byteOffset": len(dados), "byteLength": v.nbytes} | ({"target": alvo} if alvo else {}))
        acessos.append({"bufferView": len(vistas) - 1, "componentType": {"f": 5126, "H": 5123, "B": 5121, "I": 5125, "L": 5125}[v.dtype.char], "count": len(v), "type": tipo} | mais)
        dados.extend(v.tobytes())
        return len(acessos) - 1

    j["skins"][0]["inverseBindMatrices"] = por(g.ler(j["skins"][0]["inverseBindMatrices"]), "MAT4")
    y = lambda v: (np.asarray(v, float)[:, [0, 2, 1]] * np.array([1, 1, -1])).astype(np.float32)
    conta = {}
    for m in j["meshes"]:
        nome = m["name"].split(".")[0]
        p = novas.pop(nome, None)
        if p is None:
            for q in m["primitives"]:
                for k, i in list(q["attributes"].items()):
                    a = j["accessors"][i]
                    q["attributes"][k] = por(g.ler(i), a["type"], 34962, **{c: a[c] for c in ("min", "max", "normalized") if c in a})
                q["indices"] = por(g.ler(q["indices"]), "SCALAR", 34963)
            continue
        q = m["primitives"][0]
        pos, n = y(p["P"]), y(p["N"])
        n /= np.maximum(np.linalg.norm(n, axis=1, keepdims=True), 1e-9)
        ji, w = pesos_do_jogo(p["W"], [str(o) for o in p["ossos"]], lista)
        q["attributes"] = {"POSITION": por(pos, "VEC3", 34962, min=pos.min(0).tolist(), max=pos.max(0).tolist()), "NORMAL": por(n, "VEC3", 34962), "TEXCOORD_0": por(p["UV"].astype(np.float32), "VEC2", 34962),
                           "JOINTS_0": por(ji, "VEC4", 34962), "WEIGHTS_0": por(w, "VEC4", 34962)}
        if "C" in p.files:
            c = np.ones((len(pos), 4))
            c[:, :p["C"].shape[1]] = p["C"]
            q["attributes"]["COLOR_0"] = por(np.round(np.clip(c, 0, 1) * 65535).astype(np.uint16), "VEC4", 34962, normalized=True)
        q["indices"] = por(p["F"].reshape(-1, 1).astype(np.uint32), "SCALAR", 34963)
        m["primitives"] = [q]
        conta[nome] = len(p["F"])
    if novas:
        raise RuntimeError(f"peças que o herói não tem: {sorted(novas)}")
    j["accessors"], j["bufferViews"] = acessos, vistas
    while len(dados) % 4:
        dados.append(0)
    j["buffers"] = [{"byteLength": len(dados)}]
    j["asset"]["generator"] = "Projeto Mind: Scripts/blender/heroi.py"
    t = json.dumps(j, separators=(",", ":")).encode()
    t += b" " * (-len(t) % 4)
    with open(destino, "wb") as f:
        f.write(struct.pack("<III", 0x46546C67, 2, 12 + 8 + len(t) + 8 + len(dados)) + struct.pack("<II", len(t), 0x4E4F534A) + t + struct.pack("<II", len(dados), 0x004E4942) + dados)
    print(">> herói", conta, f"{len(dados) / 1e6:.1f} MB")


if __name__ == "__main__":
    montar()
