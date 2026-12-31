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


# a paleta das malhas de Scripts/blender/ferraria.py, na ordem dos números gravados no segundo UV
PALETA = ("steel", "edge", "dark", "gold", "leather", "gem", "runes", "wood", "ivory", "chrome", "black", "rope", "cloth", "straw", "iron", "red")


def paleta(material, **trocas):
    """As duas listas da paleta com algumas entradas trocadas: cor em sRGB e [metal, aspereza, força do relevo, brilho]."""
    antes = ler("materiais.json")[material]["parametros"]
    cores, superficies = list(antes["pal_color"]), list(antes["pal_mr"])
    for nome, (tinta, superficie) in trocas.items():
        cores[PALETA.index(nome)], superficies[PALETA.index(nome)] = cor(*tinta), list(superficie)
    return {"pal_color": cores, "pal_mr": superficies}


def monstro(especie):
    raiz = f"res://assets/acervo/monsters/{especie}"
    return {"parametros": {f"{mapa}_tex": f"{raiz}_{mapa}.png" for mapa in ("albedo", "normal", "orm")}}


# metal e couro do original eram quase pretos: sem a textura nova não havia o que mostrar. runes é o pelo, chrome os dentes e straw o pano preto
MONSTROS = {
    "mon_orc": monstro("orc"),
    "mon_goblin": monstro("goblin"),
    "mon_eye": {"parametros": {"tex": "res://assets/acervo/monsters/olho.png"}},
    "mon_gear": {"parametros": {"sem": ["normal_tex", "orm_tex"], **paleta(
        "mon_gear",
        steel=((0.42, 0.42, 0.44), (1.0, 0.38, 1.6, 0.0)), edge=((0.72, 0.72, 0.74), (1.0, 0.24, 1.2, 0.0)), dark=((0.17, 0.165, 0.175), (1.0, 0.46, 1.1, 0.0)),
        gold=((0.50, 0.35, 0.15), (1.0, 0.36, 1.6, 0.0)), leather=((0.22, 0.140, 0.090), (0.0, 0.60, 0.9, 0.0)), runes=((0.27, 0.205, 0.150), (0.0, 0.82, 1.2, 0.0)),
        wood=((0.30, 0.200, 0.130), (0.0, 0.70, 1.2, 0.0)), ivory=((0.66, 0.58, 0.43), (0.0, 0.46, 1.0, 0.0)), chrome=((0.72, 0.64, 0.46), (0.0, 0.36, 0.8, 0.0)),
        black=((0.075, 0.065, 0.065), (0.0, 0.62, 1.2, 0.0)), rope=((0.42, 0.330, 0.220), (0.0, 0.88, 1.6, 0.0)), cloth=((0.29, 0.250, 0.205), (0.0, 0.90, 0.8, 0.0)),
        straw=((0.105, 0.095, 0.100), (0.0, 0.88, 0.8, 0.0)), iron=((0.25, 0.225, 0.215), (1.0, 0.56, 1.3, 0.0)), red=((0.34, 0.042, 0.045), (0.0, 0.84, 0.8, 0.0)))}},
    # o arco do portão usa a mesma conta, com a pedra dos remates da catedral
    "portal_stone": {"parametros": {"normal_tex": "res://assets/acervo/env/rock_01_nor.jpg", "orm_tex": "res://assets/acervo/env/rock_01_arm.jpg"}},
}


# o herói: mesmos nomes, mapas novos. A roupa toda divide um mapa só
HEROI = {nome: {"parametros": {f"{mapa}_tex": f"res://assets/acervo/hero/{nome}_{mapa}.png" for mapa in mapas}}
         for nome, mapas in {"skin": ("albedo", "normal", "orm"), "casual": ("albedo", "normal", "orm"), "boots": ("albedo", "normal", "orm"), "hair_long": ("albedo", "normal")}.items()} | {"eye": {"parametros": {"albedo_texture": "res://assets/acervo/hero/eye_albedo.png"}}}
# sob a lua o rosto ficava do mesmo branco da camisa
HEROI["skin"]["parametros"]["tint"] = cor(0.86, 0.78, 0.74)

# as armas dele, forjadas de novo: a superfície vem do acabamento comum e as cores são as mesmas, com o ouro e o aço um pouco mais polidos
ARMAS = {"weapon": {"parametros": {"sem": ["detail_normal", "detail_orm"], **paleta(
    "weapon",
    steel=((0.60, 0.61, 0.65), (1.0, 0.25, 0.70, 0.0)), edge=((0.84, 0.85, 0.88), (1.0, 0.15, 0.30, 0.0)), dark=((0.265, 0.268, 0.300), (1.0, 0.33, 0.45, 0.0)),
    gold=((0.66, 0.46, 0.20), (1.0, 0.27, 0.60, 0.0)), leather=((0.125, 0.072, 0.054), (0.0, 0.56, 1.0, 0.0)), runes=((0.05, 0.012, 0.016), (1.0, 0.34, 0.0, 1.0)),
    wood=((0.19, 0.088, 0.042), (0.0, 0.42, 0.9, 0.0)), ivory=((0.74, 0.68, 0.56), (0.0, 0.36, 0.7, 0.0)), chrome=((0.80, 0.81, 0.83), (1.0, 0.11, 0.25, 0.0)),
    black=((0.055, 0.055, 0.064), (1.0, 0.30, 0.45, 0.0)), red=((0.35, 0.03, 0.04), (0.0, 0.55, 0.8, 0.0)))}}}


def modelos():
    """Triângulos e medidas dos personagens refeitos, lidos dos próprios arquivos."""
    pasta, saida = f"{FEITO}/personagens", {}
    for nome in sorted(os.listdir(pasta)):
        if not nome.endswith(".glb"):
            continue
        with open(f"{pasta}/{nome}", "rb") as arquivo:
            arquivo.seek(12)
            glb = json.loads(arquivo.read(int.from_bytes(arquivo.read(8)[:4], "little")))
        partes = {}
        for no in glb["nodes"]:
            if "mesh" in no:
                pedacos = glb["meshes"][no["mesh"]]["primitives"]
                cantos = [glb["accessors"][p["attributes"]["POSITION"]] for p in pedacos]
                partes[no["name"]] = {"triangulos": sum(glb["accessors"][p["indices"]]["count"] // 3 for p in pedacos), "materiais": [glb["materials"][p["material"]]["name"] for p in pedacos],
                                      "min_m": [min(c["min"][i] for c in cantos) for i in range(3)], "max_m": [max(c["max"][i] for c in cantos) for i in range(3)]}
        saida[nome[:-4]] = {"partes": partes}
    return saida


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


# a luz final: quanto cada tipo de luz ganha de força e de alcance sobre o original. Só as que não fazem sombra crescem muito no alcance: elas quase não custam
LUZES = {
    "Foco": (2.6, 14.0 / 9.5),
    "Halo": (2.4, 12.0 / 11.0),
    "LuzBeco": (3.5, 9.0 / 6.5),
    "LuzChama": (2.0, 14.0 / 11.0),
}

# e o tratamento da imagem: sombras puxadas para o azul, luzes para o âmbar, bordas um pouco mais escuras
IMAGEM = {
    "imagem_final": {"vignette_intensity": 0.40},
    "cores_finais": {"color_gain_shadows": [0.94, 0.99, 1.07, 1.0], "color_gain_highlights": [1.05, 1.01, 0.94, 1.0], "color_contrast_midtones": [1.05, 1.05, 1.05, 1.0]},
}


def luzes():
    acesas = {}
    for objeto in ler("praca.json")["objetos"]:
        forca, alcance = LUZES.get(objeto["nome"].split("/")[-1], (None, None))
        if forca:
            luz = objeto["luz"]
            if luz["cor"]["g"] < 0.4 and "Lampiao" in objeto["nome"]:
                forca *= 0.6  # o lampião vermelho enche os olhos com menos
            acesas[objeto["nome"]] = {"luz": {"energia": round(luz["energia"] * forca, 3), "alcance_m": round(luz["alcance_m"] * alcance, 3)}}
        if objeto["nome"].endswith("/Foco"):
            # o foco ficava dentro do telhado da lanterna, que só deixava passar uma roda pequena de luz: vai para baixo dela, do lado da praça
            x, y, z = objeto["godot"]["pos"]
            y, z = y - 0.73, z + (0.30 if z < 0 else -0.30)
            acesas[objeto["nome"]] |= {"godot": {"pos": [x, y, z]}, "unreal": {"pos_cm": [round(v * 100, 4) for v in (x, z, y)]}}
    return acesas


# adereços que o jogo mexe (World/MindProps): os leves saem do lugar, os que barram o caminho só balançam
LEVES = ("trashbag", "cardboard_box_01", "old_tyre")
PESADOS = ("wooden_crate_01", "wooden_crate_02", "barrel_01", "wine_barrel_01", "metal_trash_can")


def reacoes():
    """A marca de cada adereço. Caixote fora das caixas de colisão das pilhas é leve: o original deixa o herói passar por dentro dele."""
    objetos = ler("praca.json")["objetos"]
    pilhas = [o for o in objetos if o["nome"].startswith("Colisao/Caixote")]

    def barra(objeto):
        for pilha in pilhas:
            x, z = (objeto["godot"]["pos"][i] - pilha["godot"]["pos"][i] for i in (0, 2))
            giro = 2 * math.atan2(pilha["godot"]["quat_xyzw"][1], pilha["godot"]["quat_xyzw"][3])
            largura, _, fundo = pilha["colisao"]["tamanho_m"]
            if abs(x * math.cos(giro) - z * math.sin(giro)) < largura / 2 and abs(x * math.sin(giro) + z * math.cos(giro)) < fundo / 2:
                return True
        return False
    marcas = {}
    for objeto in objetos:
        malha = objeto.get("malha")
        if objeto["nome"].startswith("Aderecos/") and malha in LEVES + PESADOS:
            leve = malha in LEVES or malha.startswith("wooden_crate") and not barra(objeto)
            marcas[objeto["nome"]] = {"grupos": ["solto" if leve else "balanca"]}
    return marcas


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
    refeitos = modelos()
    gravar("materiais.json", MATERIAIS | aderecos() | MONSTROS | HEROI | ARMAS)
    gravar("personagens.json", refeitos)
    gravar("malhas.json", medidas)
    objetos = pracas(medidas) | luzes()
    for nome, marca in reacoes().items():
        objetos[nome] = objetos.get(nome, {}) | marca
    gravar("praca.json", {"objetos": objetos})
    gravar("iluminacao.json", IMAGEM)
    # camada 2: recebe os focos da fachada e não faz sombra da lua
    gravar("praca_extra.json", {nome: {"layers": 2.0} for nome, dado in PECAS.items() if dado["malha"] in medidas})
    print("materiais", len(MATERIAIS), "malhas", len(medidas), "peças a mais", len(PECAS), "personagens", {nome: sum(p["triangulos"] for p in m["partes"].values()) for nome, m in refeitos.items()})
