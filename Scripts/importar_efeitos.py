"""Traz as texturas dos efeitos, gera as malhas deles e monta os materiais.

    Scripts\\mind.ps1 importar -Referencia <pasta ProjetoMind-Migracao>

As receitas são as de godot/scripts/fx/fx.gd e spell_fx.gd, em cm e nos eixos da Unreal.
"""
import math
import os
import random
import sys

import unreal

sys.path.insert(0, os.path.join(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir()), "Scripts"))
from mind_comum import C, EFEITOS, G, PERSONAGENS, PROJETO, TIPOS, atual, aviso, carregar, catalogo, gravar, importar, importar_texturas, ler, linear, marca, textura
from mind_glb import Glb
from mind_grafo import COLECAO, colecao, gravar_instancia
import mind_materiais_efeitos as efeitos

ORIGEM = " ".join(sys.argv[1:])
FX = "res://assets/fx/"

LISO = (1.0, 1.0, 1.0, 1.0)
SOME = {"RampA": LISO, "RampB": (1.0, 1.0, 1.0, 0.5), "RampC": (1.0, 1.0, 1.0, 0.0)}
INTEIRO = {"RampA": LISO, "RampB": LISO, "RampC": LISO}
FOGO = {"RampA": (1.0, 0.604, 0.319, 1.0), "RampB": (1.0, 0.033, 0.004, 1.0), "RampC": (0.319, 0.004, 0.0015, 0.0)}


def receita(mestre, tamanho, vida, abertura, velocidade, gravidade, rajada=1.0, freio=(0.0, 0.0), quique=0.0, fonte=(0.0, 0.0, 0.0, 0.0), giro=0.0, turbulencia=0.0, escala=(1.0, 1.0), curva=(1.0, 0.8, 0.0, 0.6), meio=0.5, **resto):
    """Metros e metros por segundo, como no original. `fonte`: raio de esfera; caixa (W 1); anel de dentro e de fora (W 2); ou casca que suga para o centro (W 3), onde `velocidade` é a aceleração. Sem `tamanho`: é uma malha com volume, que não muda de cor."""
    cm = lambda valores: tuple(v * 100.0 for v in valores)
    return mestre, {
        "Timing": (vida, rajada, giro, turbulencia * 100.0), "Motion": (abertura, velocidade[0] * 100.0, velocidade[1] * 100.0, gravidade * 100.0), "Drag": (*cm(freio), quique), "Source": (*cm(fonte[:3]), fonte[3]),
        "Scales": escala, "Sizes": curva, **({"Size": cm(tamanho), "RampMiddle": meio} if tamanho else {}), **resto}


PARTICULAS = {
    # fx.gd
    "sparks": receita("M_Spark", (0.020, 0.20), 0.42, 48.0, (3.0, 11.0), -14.0, freio=(2.0, 5.0), quique=0.35, escala=(0.5, 1.2), RampA=LISO, RampB=(1.0, 0.604, 0.319, 1.0), RampC=(1.0, 0.073, 0.010, 0.0)),
    "embers": receita("M_Ember", (0.024, 0.024), 1.1, 35.0, (0.4, 1.6), 0.9, rajada=0.55, fonte=(0.55, 0.22, 0.85, 1.0), turbulencia=0.14, **FOGO),
    "straw": receita("M_Straw", (0.010, 0.095), 1.0, 60.0, (1.2, 5.0), -7.5, freio=(0.8, 2.2), quique=0.15, giro=420.0, escala=(0.6, 1.3), curva=(1.0, 1.0, 0.0, 0.8), RampA=LISO, RampB=(0.7, 0.7, 0.7, 1.0), RampC=(0.45, 0.45, 0.45, 1.0)),
    "smoke": receita("M_Smoke", (0.75, 0.75), 0.75, 80.0, (0.4, 1.8), 0.5, freio=(2.0, 3.0), escala=(0.5, 1.1), curva=(0.45, 0.60, 1.5, 0.15), meio=0.15, RampA=(0.264, 0.214, 0.171, 0.0), RampB=(0.214, 0.179, 0.148, 0.34), RampC=(0.133, 0.133, 0.147, 0.0)),
    "drops": receita("M_Drop", (0.013, 0.085), 0.5, 52.0, (1.0, 3.4), -11.0, fonte=(0.08, 0.22, 0.02, 2.0), escala=(0.4, 1.0), RampA=(0.264, 0.393, 0.747, 0.50), RampB=(0.264, 0.393, 0.747, 0.27), RampC=(0.264, 0.393, 0.747, 0.0)),
    # spell_fx.gd
    "mote": receita("M_Ember", (0.045, 0.045), 1.3, 40.0, (0.4, 2.2), 0.8, rajada=0.8, fonte=(0.6, 0.0, 0.0, 0.0), turbulencia=0.12, escala=(0.5, 1.0), RampA=LISO, RampB=LISO, RampC=(1.0, 1.0, 1.0, 0.0)),
    "shade": receita("M_Wisp", (1.1, 1.1), 1.25, 60.0, (0.4, 1.8), 1.3, rajada=0.7, fonte=(0.4, 0.0, 0.0, 0.0), giro=70.0, escala=(0.8, 1.2), curva=(0.6, 1.15, 1.7, 0.5), **SOME, Energy=1.5, Dark=1.0, Soft=0.7),
    "miasma": receita("M_Wisp", (0.85, 0.85), 1.15, 42.0, (0.5, 2.8), 1.1, rajada=0.75, fonte=(0.5, 0.0, 0.0, 0.0), giro=80.0, escala=(0.8, 1.2), curva=(0.55, 1.0, 1.5, 0.5), **SOME, Energy=1.5, Dark=1.0, Soft=0.7),
    "blood": receita("M_Blood", (0.050, 0.12), 0.75, 38.0, (2.2, 7.5), -13.0, fonte=(0.06, 0.0, 0.0, 0.0), escala=(0.5, 1.1), curva=(1.0, 0.9, 0.35, 0.6), **INTEIRO),
    "wake": receita("M_Wisp", (0.42, 0.42), 0.60, 80.0, (0.1, 0.7), 0.7, rajada=0.0, fonte=(0.10, 0.0, 0.0, 0.0), giro=120.0, escala=(0.9, 1.1), curva=(0.75, 0.95, 1.15, 0.5), **SOME, Energy=1.5, Dark=1.0, Soft=0.7),
    "lick": receita("M_Wisp", (0.40, 0.40), 0.42, 50.0, (0.2, 1.1), 1.4, rajada=0.2, fonte=(0.12, 0.0, 0.0, 0.0), giro=160.0, escala=(0.9, 1.1), curva=(0.95, 0.70, 0.45, 0.5), **SOME, Energy=2.6, Dark=0.0, Soft=0.5),
    "flame": receita("M_Wisp", (1.0, 1.0), 0.85, 55.0, (0.6, 2.4), 1.8, rajada=0.85, fonte=(0.35, 0.0, 0.0, 0.0), giro=90.0, escala=(0.8, 1.2), curva=(0.55, 1.0, 1.5, 0.5), **SOME, Energy=2.6, Dark=0.0, Soft=0.5),
    "suck": receita("M_Spark", (0.030, 0.26), 0.85, 0.0, (4.9, 8.4), 0.0, rajada=0.0, fonte=(1.0, 0.0, 0.0, 3.0), escala=(0.6, 1.3), curva=(1.0, 1.0, 1.0, 0.5), meio=0.35, RampA=(1.0, 1.0, 1.0, 0.0), RampB=LISO, RampC=(1.0, 1.0, 1.0, 0.0)),
    "bolt_spark": receita("M_Spark", (0.018, 0.22), 0.38, 110.0, (3.0, 10.0), -9.0, fonte=(0.08, 0.0, 0.0, 0.0), RampA=LISO, RampB=LISO, RampC=(1.0, 1.0, 1.0, 0.0)),
    "petal": receita("M_Petal", (0.085, 0.11), 1.9, 85.0, (1.2, 4.2), -1.6, rajada=0.95, freio=(2.2, 2.2), fonte=(0.5, 0.0, 0.0, 0.0), giro=260.0, turbulencia=0.22, escala=(0.7, 1.1), curva=(1.0, 1.0, 0.0, 0.85), **INTEIRO),
    "feather": receita("M_Chunk", None, 2.4, 90.0, (0.8, 3.0), -1.1, rajada=0.95, freio=(2.0, 2.0), fonte=(0.6, 0.0, 0.0, 0.0), giro=160.0, turbulencia=0.16, curva=(1.0, 1.0, 0.0, 0.88), Rough=0.5),
    "glass": receita("M_Glass", None, 1.2, 75.0, (2.0, 7.0), -9.0, quique=0.25, fonte=(0.35, 0.0, 0.0, 0.0), giro=420.0, escala=(0.6, 1.3), curva=(0.34, 0.24, 0.20, 0.7)),
    "raven": receita("M_Raven", None, 1.15, 60.0, (6.0, 12.0), 2.0, rajada=0.85, fonte=(0.45, 0.0, 0.0, 0.0), escala=(0.6, 1.3), curva=(0.75, 0.64, 0.0, 0.85)),
    "debris": receita("M_Chunk", None, 1.1, 48.0, (2.5, 8.0), -15.0, quique=0.18, fonte=(0.5, 0.0, 0.0, 0.0), giro=500.0, escala=(0.6, 1.2), curva=(1.0, 0.85, 0.0, 0.82), Rough=0.9),
}
QUANTIDADE = {"sparks": 22, "embers": 40, "straw": 18, "smoke": 8, "drops": 20, "mote": 34, "shade": 14, "miasma": 24, "blood": 26, "wake": 26, "lick": 22, "bolt_spark": 22, "petal": 26, "flame": 14, "suck": 46, "rain": 16000, "splash": 4800}
FIGURAS = {"flare": {"Tex": "flare", "Energy": 4.0}, "impact": {"Tex": "impact", "Energy": 3.2}, "ring": {"Tex": "ring", "Energy": 2.2, "Rough": 0.9}, "glow": {"Tex": "glow", "Energy": 2.0}}
# matéria (cor em sRGB, como no original) e jeito: polimento, veios, brilho e altura em metros
CORPOS = {"body_moon": ((0.1, 0.12, 0.16), (0.9, 1.2, 1.0, 1.0)), "body_lance": ((0.06, 0.004, 0.01), (1.0, 1.0, 1.0, 3.0)), "body_spire": ((0.018, 0.018, 0.024), (0.55, 0.55, 0.34, 5.6)),
          "body_thorn": ((0.05, 0.004, 0.008), (0.95, 0.55, 1.0, 2.4)), "body_link": ((0.04, 0.004, 0.008), (0.8, 0.8, 1.0, 1.0))}
# mestre usado como está, e o nome dele no catálogo
SOZINHOS = {"blade_trail": "M_BladeTrail", "crescent": "M_Crescent", "ghost": "M_Ghost", "shock": "M_Shock", "mark": "M_Mark", "rain": "M_Rain", "splash": "M_Splash", "beam": "M_Beam", "bolt": "M_Bolt",
            "tail": "M_Tail", "pillar": "M_Pillar", "orb": "M_Orb", "skull": "M_Skull", "haunt": "M_Haunt", "sigil": "M_Sigil", "vortex": "M_Vortex", "abyss": "M_Abyss", "sun": "M_Sun", "screen": "M_Screen", "rosace": "M_Rosace", "gate_ui": "M_GateUi", "arcade": "M_Arcade", "backdrop": "M_Backdrop"}


def quadrados(quantos):
    """Quadrados soltos, um por partícula. O primeiro UV é o canto; o segundo, o número dela e o total."""
    posicoes, normais, cantos, numeros, triangulos = [], [], [], [], []
    for i in range(quantos):
        for x, y in ((0, 0), (1, 0), (0, 1), (1, 1)):
            posicoes.append(((x - 0.5) * 0.1 + (i % 64) * 0.2, (y - 0.5) * 0.1 + (i // 64) * 0.2, 0.0))
            normais.append((0.0, 0.0, 1.0))
            cantos.append((float(x), 1.0 - y))
            numeros.append((float(i), float(quantos)))
        triangulos += [(4 * i, 4 * i + 1, 4 * i + 2), (4 * i + 2, 4 * i + 1, 4 * i + 3)]
    return posicoes, normais, [cantos, numeros], triangulos


def crescente():
    """Arco de raio 1 deitado, aberto para -Z: a borda de fora é inteira e a de dentro engrossa no meio."""
    partes, meio = 40, math.radians(82.0)
    posicoes, uvs = [], []
    for i in range(partes + 1):
        u = i / partes
        angulo = -meio + 2.0 * meio * u
        for j in range(2):
            raio = 1.0 if j == 0 else 0.80 + (0.52 - 0.80) * math.sin(u * math.pi)
            posicoes.append((math.sin(angulo) * raio, 0.0, -math.cos(angulo) * raio))
            uvs.append((u, float(j)))
    return posicoes, [(0.0, 1.0, 0.0)] * len(posicoes), [uvs], [t for a in range(0, partes * 2, 2) for t in ((a, a + 1, a + 2), (a + 2, a + 1, a + 3))]


def muitas(copias):
    """Partículas com volume, todas em volta da origem: o segundo UV traz o número de cada uma e o total."""
    posicoes, normais, numeros, triangulos = [], [], [], []
    for i, (vertices, lados, faces) in enumerate(copias):
        triangulos += [tuple(v + len(posicoes) for v in face) for face in faces]
        posicoes += vertices
        normais += lados
        numeros += [(float(i), float(len(copias)))] * len(vertices)
    return posicoes, normais, [[(0.0, 0.0)] * len(posicoes), numeros], triangulos


def esfera(voltas, aneis, raio=1.0):
    """Posições, normais, UVs e triângulos de uma esfera, em metros."""
    pontos, uvs = [], []
    for j in range(aneis + 1):
        for i in range(voltas + 1):
            alto, lado = math.pi * j / aneis, math.tau * i / voltas
            pontos.append((math.sin(alto) * math.sin(lado), math.cos(alto), math.sin(alto) * math.cos(lado)))
            uvs.append((i / voltas, j / aneis))
    faces = [f for j in range(aneis) for i in range(voltas) for a in (j * (voltas + 1) + i,) for f in ((a, a + voltas + 1, a + 1), (a + 1, a + voltas + 1, a + voltas + 2))]
    return [tuple(c * raio for c in p) for p in pontos], pontos, uvs, faces


def pedra(sorte):
    """Lasca de calçamento: esfera grosseira aparada por planos sorteados (_stone de spell_fx.gd)."""
    pontos, normais, _, faces = esfera(9, 5)
    planos = []
    for _ in range(10):
        n = [sorte.gauss(0.0, 1.0) for _ in range(3)]
        tamanho = math.sqrt(sum(c * c for c in n))
        planos.append(([c / tamanho for c in n], sorte.uniform(0.42, 0.78)))
    aparados = []
    for ponto in pontos:
        for n, distancia in planos:
            sobra = max(0.0, sum(a * b for a, b in zip(n, ponto)) - distancia)
            ponto = tuple(p - c * sobra for p, c in zip(ponto, n))
        aparados.append(tuple(p * f * 0.075 for p, f in zip(ponto, (1.15, 0.72, 0.9))))
    return aparados, normais, faces


def forma(nome):
    """Uma peça de shapes.glb, centrada na origem."""
    glb = Glb(os.path.join(ORIGEM, "godot", "assets", "magic", "shapes.glb"))
    malha = glb.json["meshes"][next(no["mesh"] for no in glb.json["nodes"] if no.get("name") == nome)]["primitives"][0]
    posicoes, normais, indices = glb.ler(malha["attributes"]["POSITION"]), glb.ler(malha["attributes"]["NORMAL"]), [i for i, in glb.ler(malha["indices"])]
    meio = [(min(p[c] for p in posicoes) + max(p[c] for p in posicoes)) / 2 for c in range(3)]
    return [tuple(p[c] - meio[c] for c in range(3)) for p in posicoes], normais, [tuple(indices[i:i + 3]) for i in range(0, len(indices), 3)]


def tira(partes):
    """Fita reta: o primeiro UV atravessa e o segundo corre por ela. O material leva cada ponto ao lugar."""
    posicoes, uvs = [], []
    for i in range(partes + 1):
        for lado in (0.0, 1.0):
            posicoes.append(((lado - 0.5) * 0.02, i / partes * 0.1, 0.0))
            uvs.append((lado, i / partes))
    return posicoes, [(0.0, 0.0, 1.0)] * len(posicoes), [uvs], [f for a in range(0, partes * 2, 2) for f in ((a, a + 1, a + 2), (a + 2, a + 1, a + 3))]


def tubo(voltas):
    """Cilindro aberto de raio e altura 1, em pé no chão. UV: volta e altura, com 0 no alto."""
    posicoes, normais, uvs = [], [], []
    for i in range(voltas + 1):
        x, z = math.sin(math.tau * i / voltas), math.cos(math.tau * i / voltas)
        for alto in (0.0, 1.0):
            posicoes.append((x, alto, z))
            normais.append((x, 0.0, z))
            uvs.append((i / voltas, 1.0 - alto))
    return posicoes, normais, [uvs], [f for a in range(0, voltas * 2, 2) for f in ((a, a + 2, a + 1), (a + 1, a + 2, a + 3))]


def vao(meio=1.55, reta=2.25, olho=(0.0, 1.95), aneis=7):
    """O vão do portão (_make_void de portal.gd). UV: posição em metros; no segundo, de 0 no aro a 1 no meio.
    No original faltava o triângulo de baixo, entre os pés do arco: aqui o contorno fecha rente ao chão, sem o brilho do aro."""
    raio = meio * 1.45
    centro = raio - meio
    volta = math.acos(centro / raio)
    aro = [(-meio, reta * i / 5) for i in range(6)] + [(centro - raio * math.cos(volta * i / 10), reta + raio * math.sin(volta * i / 10)) for i in range(1, 11)]
    aro += [(-x, y) for x, y in reversed(aro[:-1])]
    aro = [(x, y, 0.0) for x, y in aro] + [(meio * (1 - i / 5), 0.0, 1 - abs(1 - i / 5)) for i in range(1, 10)]
    pontos = [(x + (olho[0] - x) * j / aneis, y + (olho[1] - y) * j / aneis) for j in range(aneis + 1) for x, y, _ in aro]
    n = len(aro)
    faces = [f for j in range(aneis) for i in range(n) for a, b in ((j * n + i, j * n + (i + 1) % n),) for f in ((a, b, a + n), (a + n, b, b + n))]
    return [(x, y, 0.0) for x, y in pontos], [(0.0, 0.0, 1.0)] * len(pontos), [pontos, [(borda + (1 - borda) * j / aneis, 0.0) for j in range(aneis + 1) for _, _, borda in aro]], faces


def com_volume():
    sorte, bola = random.Random(11), esfera(28, 14)
    return {"stones": (muitas([pedra(sorte) for _ in range(16)]), 900.0), "feathers": (muitas([forma("pena")] * 14), 700.0), "shards": (muitas([forma("caco_b")] * 20), 1000.0),
            "ravens": (muitas([forma("corvo")] * 12), 1600.0), "ball": ((bola[0], bola[1], [bola[2]], bola[3]), 20.0)}


# nome: (geometria, folga em cm em volta da malha, porque é o material que leva cada vértice ao lugar)
MALHAS = {"quad": (quadrados(1), 700.0), "line": (quadrados(1), 3400.0), "strip": (tira(40), 1700.0), "tube": (tubo(28), 60.0), "void": (vao(), 5.0), "crescent": (crescente(), 30.0), **com_volume(),
          **{f"quads_{n}": (quadrados(n), 700.0) for n in sorted(set(QUANTIDADE.values()))}}
# partículas com volume: receita e malha
VOLUMES = {"debris": "stones", "feather": "feathers", "glass": "shards", "raven": "ravens"}
# peças de shapes.glb, trazidas por importar_personagens.py, e a mão do abismo
PECAS = {"skull": "caveira", "moon": "lua", "lance": "lanca", "spire": "pinaculo", "thorn_a": "espinho_a", "thorn_b": "espinho_b", "thorn_c": "espinho_c", "link": "elo"}


def opcoes_de_malha():
    p = unreal.InterchangeGenericAssetsPipeline()
    p.material_pipeline.set_editor_property("import_materials", False)
    p.material_pipeline.texture_pipeline.set_editor_property("import_textures", False)
    p.common_meshes_properties.set_editor_property("recompute_normals", False)
    # o número da partícula passa de 2048, o limite de um UV comum
    p.common_meshes_properties.set_editor_property("use_full_precision_u_vs", True)
    p.mesh_pipeline.set_editor_property("collision", False)
    p.mesh_pipeline.set_editor_property("build_nanite", False)
    p.mesh_pipeline.set_editor_property("generate_lightmap_u_vs", False)
    pilha = unreal.InterchangePipelineStackOverride()
    pilha.add_pipeline(p)
    return pilha


def malhas(pedidas):
    """Gera e importa as malhas que ainda não estão em dia."""
    novas, pasta = {}, os.path.join(PROJETO, "Intermediate", "Efeitos")
    os.makedirs(pasta, exist_ok=True)
    for nome, (geometria, folga) in pedidas.items():
        arquivo = os.path.join(pasta, f"SM_{nome}.glb")
        Glb.malha(f"SM_{nome}", *geometria).gravar(arquivo)
        assinatura = marca(ler(arquivo), folga, 1)
        if not atual(f"{EFEITOS}/Meshes/SM_{nome}", assinatura):
            novas[nome] = (arquivo, folga, assinatura)
    importar([(arquivo, f"{EFEITOS}/Meshes/") for arquivo, _, _ in novas.values()], opcoes_de_malha())
    for nome, (_, folga, assinatura) in novas.items():
        malha = carregar(f"{EFEITOS}/Meshes/SM_{nome}")
        for lado in ("positive_bounds_extension", "negative_bounds_extension"):
            malha.set_editor_property(lado, unreal.Vector(folga, folga, folga))
        gravar(malha, assinatura)
    return len(novas)


if __name__ == "__main__":
    dados = {**TIPOS["dados"], "lod_group": G.TEXTUREGROUP_EFFECTS}
    importar_texturas(ORIGEM, {**{f"{FX}{nome}.png": dados for nome in ("flare", "impact", "ring", "glow", "slash", "raindrop")}, f"{FX}smoke.png": {**TIPOS["cor"], "lod_group": G.TEXTUREGROUP_EFFECTS}})
    colecao()
    refeitos = sum(criar().construir() for criar in efeitos.MESTRES)
    instancias = {**PARTICULAS, **{nome: ("M_Body", {"Matter": linear(list(cor)).to_tuple(), "Look": jeito}) for nome, (cor, jeito) in CORPOS.items()}, **{nome: ("M_Sprite", {**valores, "Tex": textura(f"fx/{valores['Tex']}.png")}) for nome, valores in FIGURAS.items()}}
    novas = sum(gravar_instancia(f"{efeitos.PASTA}/MI_{nome}", f"{efeitos.PASTA}/{mestre}", valores) for nome, (mestre, valores) in instancias.items())
    aviso(f"efeitos: {refeitos} mestres, {novas} instâncias e {malhas(MALHAS)} malhas refeitos")
    catalogo("Fx", {**{nome: f"{efeitos.PASTA}/MI_{nome}" for nome in instancias}, **{nome: f"{efeitos.PASTA}/{mestre}" for nome, mestre in SOZINHOS.items()},
                    **{f"mesh_{nome}": f"{EFEITOS}/Meshes/SM_{nome}" for nome in MALHAS}, **{f"mesh_{nome}": f"{EFEITOS}/Meshes/SM_quads_{n}" for nome, n in QUANTIDADE.items()},
                    **{f"mesh_{nome}": f"{EFEITOS}/Meshes/SM_{malha}" for nome, malha in VOLUMES.items()}, **{f"mesh_{nome}": f"{PERSONAGENS}/Shapes/SM_{peca}" for nome, peca in PECAS.items()}, "mesh_hand": f"{PERSONAGENS}/Hand/Meshes/SK_mao",
                    "world": COLECAO})
