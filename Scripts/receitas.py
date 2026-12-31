"""Escreve em Dados/arte o que a arte definitiva troca nos dados do original: materiais, malhas (medidas nos arquivos gerados) e peças a mais.

    python -I -X utf8 Scripts/receitas.py

Os leitores (Scripts/mind_comum.py e Core/MindJson) somam Dados/arte/<nome> a Dados/<nome>: o jogo e os testes veem um dado só."""
import json
import math
import os

RAIZ = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "Dados")
FEITO = os.environ.get("MIND_ACERVO", "C:/Dev/Acervo") + "/feito"


def ler(nome):
    with open(os.path.join(RAIZ, nome), encoding="utf-8") as arquivo:
        return json.load(arquivo)


def gravar(nome, valor):
    os.makedirs(os.path.join(RAIZ, "arte"), exist_ok=True)
    with open(os.path.join(RAIZ, "arte", nome), "w", encoding="utf-8", newline="\n") as arquivo:
        json.dump(valor, arquivo, ensure_ascii=False, indent=1)
        arquivo.write("\n")


def cor(r, g, b, a=1.0):
    q = [min(255, int(c * 255 + 0.5)) for c in (r, g, b, a)]
    return {"r": r, "g": g, "b": b, "a": a, "hex": "".join(f"{c:02x}" for c in q)}


def pedra(textura, pasta="env", **parametros):
    """As três imagens de uma textura do acervo. A UV das peças novas já vem em ladrilhos: a escala no material é 1."""
    raiz = f"res://assets/acervo/{pasta}/{textura}"
    return {"parametros": {"albedo_tex": f"{raiz}_diff.jpg", "normal_tex": f"{raiz}_nor.jpg", "arm_tex": f"{raiz}_arm.jpg", "uv_scale": [1.0, 1.0], **parametros}}


def nova(base, receita):
    """Material que o original não tem: parte de outro."""
    entrada = json.loads(json.dumps(ler("materiais.json")[base]))
    entrada["parametros"].update(receita["parametros"])
    return entrada


MATERIAIS = {
    # catedral
    "cath_wall": pedra("medieval_blocks_03", tint=cor(0.74, 0.75, 0.82), desaturate=0.55, normal_strength=1.0, edge_wear=0.25, grime=0.75),
    "cath_trim": pedra("rock_01", tint=cor(0.86, 0.86, 0.92), desaturate=0.72, normal_strength=1.0, edge_wear=0.50, grime=0.6),
    "cath_base": nova("cath_wall", pedra("stone_brick_wall_001", tint=cor(0.86, 0.86, 0.90), desaturate=0.72, normal_strength=1.0, edge_wear=0.35, grime=0.55)),
    "cath_statue": nova("pp_gothic_statue", {"parametros": {"tint": cor(1.0, 1.0, 1.06), "desaturate": 0.75, "grime": 0.5}}),
    # rua
    "st_slab": nova("st_granite", pedra("rock_01", tint=cor(0.72, 0.72, 0.78), desaturate=0.65, normal_strength=1.2, grime=0.1, edge_wear=0.25)),
    # prédios
    "bld_brick": nova("cath_wall", pedra("castle_brick_07", tint=cor(0.62, 0.58, 0.60), desaturate=0.45, normal_strength=1.1, edge_wear=0.3, grime=0.75)),
    "bld_brick_fine": nova("cath_wall", pedra("church_bricks_03", tint=cor(0.52, 0.49, 0.52), desaturate=0.55, normal_strength=1.1, edge_wear=0.3, grime=0.75)),
    "bld_plaster": nova("cath_wall", pedra("plastered_wall_04", tint=cor(0.50, 0.47, 0.50), desaturate=0.3, normal_strength=1.0, edge_wear=0.3, grime=0.9)),
    "bld_stone": nova("cath_wall", pedra("large_sandstone_blocks", tint=cor(0.88, 0.86, 0.90), desaturate=0.55, normal_strength=1.0, edge_wear=0.35, grime=0.6)),
    "cath_roof": pedra("roof_slates_03", tint=cor(0.52, 0.56, 0.64), desaturate=0.4, normal_strength=1.0, edge_wear=0.2),
}


def imagens(material, textura, pasta="env"):
    """Só as imagens: tinta, escala e o resto continuam os do original."""
    return {material: {"parametros": {f"{chave}_tex": f"res://assets/acervo/{pasta}/{textura}_{mapa}.jpg" for chave, mapa in (("albedo", "diff"), ("normal", "nor"), ("arm", "arm"))}}}


def aderecos():
    """Os materiais dos adereços continuam como eram, com as imagens do acervo em 2K no lugar das de 1K."""
    pasta = f"{FEITO}/texturas/props"
    trocas = imagens("fac_objects", "fac_objects") | imagens("fac_trim1", "fac_trim_01") | imagens("fac_trim2", "fac_trim_02")
    for nome in sorted({arquivo.rsplit("_", 1)[0] for arquivo in os.listdir(pasta)}):
        trocas |= imagens(nome, nome, "props")
    for nome in ("pp_wooden_crate_01", "pp_wooden_crate_02"):  # a tinta vermelha da caixa somava com a luz do braseiro
        trocas[nome]["parametros"] |= {"tint": cor(0.80, 0.76, 0.72), "desaturate": 0.45}
    return trocas


def peca(malha, x, y, z, giro=0.0, escala=1.0):
    """Uma peça a mais na praça, em metros e nos eixos da Godot (y para cima), escrita como praca.json escreve."""
    meio = math.radians(giro) / 2
    return {"tipo": "MeshInstance3D", "malha": malha,
            "godot": {"pos": [x, y, z], "quat_xyzw": [0.0, math.sin(meio), 0.0, math.cos(meio)], "escala": [escala] * 3},
            "unreal": {"pos_cm": [round(v * 100, 4) for v in (x, z, y)], "quat_xyzw": [0.0, 0.0, -math.sin(meio), math.cos(meio)], "escala": [escala] * 3}}


# a torre é uma peça só, usada dos dois lados; as rainhas ficam nos nichos que a empena do portal não esconde
PECAS = {
    "Cenario/TorreOeste": peca("cathedral_tower", -11.0, 0.0, -24.0),
    "Cenario/TorreLeste": peca("cathedral_tower", 11.0, 0.0, -24.0),
    **{f"Cenario/Rainha{n + 1}": peca("statue_niche", -6.5 + i, 10.29, -23.88, (7, -11, 4, -6, 12, -3, 9, -8)[n], 0.70) for n, i in enumerate((0, 1, 2, 3, 10, 11, 12, 13))},
}


def pracas(medidas):
    """As peças a mais, e os materiais de cada objeto cuja malha foi refeita."""
    trocas = {}
    for objeto in ler("praca.json")["objetos"]:
        if objeto.get("malha") in medidas:
            trocas[objeto["nome"]] = {}
    trocas |= {nome: dict(dado) for nome, dado in PECAS.items() if dado["malha"] in medidas}
    malha_de = {objeto["nome"]: objeto.get("malha") for objeto in ler("praca.json")["objetos"]} | {nome: dado["malha"] for nome, dado in PECAS.items()}
    for nome, troca in trocas.items():
        troca["materiais"] = [f"res://materials/{m}.tres" for m in medidas[malha_de[nome]]["materiais"]]
    return trocas


def fichas():
    pasta = f"{FEITO}/fichas"
    return {nome[:-5]: json.load(open(f"{pasta}/{nome}", encoding="utf-8")) for nome in sorted(os.listdir(pasta))} if os.path.isdir(pasta) else {}


if __name__ == "__main__":
    if not os.path.isdir(FEITO):
        raise SystemExit(f"o acervo não está em {FEITO}: rode antes os scripts de Scripts/blender")
    medidas = fichas()
    gravar("materiais.json", MATERIAIS | aderecos())
    gravar("malhas.json", medidas)
    gravar("praca.json", {"objetos": pracas(medidas)})
    # camada 2: recebe os focos da fachada e não faz sombra da lua
    gravar("praca_extra.json", {nome: {"layers": 2.0} for nome, dado in PECAS.items() if dado["malha"] in medidas})
    print("materiais", len(MATERIAIS), "malhas", len(medidas), "peças a mais", len(PECAS))
