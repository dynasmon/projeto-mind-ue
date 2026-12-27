"""Traz as texturas dos efeitos, gera as malhas deles e monta os materiais.

    Scripts\\mind.ps1 importar -Referencia <pasta ProjetoMind-Migracao>

As receitas são as de godot/scripts/fx/fx.gd e spell_fx.gd, em cm e nos eixos da Unreal.
"""
import math
import os
import sys

import unreal

sys.path.insert(0, os.path.join(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir()), "Scripts"))
from mind_comum import C, EFEITOS, G, PROJETO, TIPOS, atual, aviso, carregar, catalogo, gravar, importar, importar_texturas, ler, marca, textura
from mind_glb import Glb
from mind_grafo import COLECAO, colecao, gravar_instancia
import mind_materiais_efeitos as efeitos

ORIGEM = " ".join(sys.argv[1:])
FX = "res://assets/fx/"

LISO = (1.0, 1.0, 1.0, 1.0)
FOGO = {"RampA": (1.0, 0.604, 0.319, 1.0), "RampB": (1.0, 0.033, 0.004, 1.0), "RampC": (0.319, 0.004, 0.0015, 0.0)}


def receita(mestre, tamanho, vida, abertura, velocidade, gravidade, rajada=1.0, freio=(0.0, 0.0), quique=0.0, fonte=(0.0, 0.0, 0.0, 0.0), giro=0.0, turbulencia=0.0, escala=(1.0, 1.0), curva=(1.0, 0.8, 0.0, 0.6), meio=0.5, **resto):
    """Metros e metros por segundo, como no original. `fonte`: raio de esfera; caixa (W 1); ou anel de dentro e de fora (W 2)."""
    cm = lambda valores: tuple(v * 100.0 for v in valores)
    return mestre, {
        "Timing": (vida, rajada, giro, turbulencia * 100.0), "Motion": (abertura, velocidade[0] * 100.0, velocidade[1] * 100.0, gravidade * 100.0), "Drag": (*cm(freio), quique), "Source": (*cm(fonte[:3]), fonte[3]),
        "Size": cm(tamanho), "Scales": escala, "Sizes": curva, "RampMiddle": meio, **resto}


PARTICULAS = {
    # fx.gd
    "sparks": receita("M_Spark", (0.020, 0.20), 0.42, 48.0, (3.0, 11.0), -14.0, freio=(2.0, 5.0), quique=0.35, escala=(0.5, 1.2), RampA=LISO, RampB=(1.0, 0.604, 0.319, 1.0), RampC=(1.0, 0.073, 0.010, 0.0)),
    "embers": receita("M_Ember", (0.024, 0.024), 1.1, 35.0, (0.4, 1.6), 0.9, rajada=0.55, fonte=(0.55, 0.22, 0.85, 1.0), turbulencia=0.14, **FOGO),
    "straw": receita("M_Straw", (0.010, 0.095), 1.0, 60.0, (1.2, 5.0), -7.5, freio=(0.8, 2.2), quique=0.15, giro=420.0, escala=(0.6, 1.3), curva=(1.0, 1.0, 0.0, 0.8), RampA=LISO, RampB=(0.7, 0.7, 0.7, 1.0), RampC=(0.45, 0.45, 0.45, 1.0)),
    "smoke": receita("M_Smoke", (0.75, 0.75), 0.75, 80.0, (0.4, 1.8), 0.5, freio=(2.0, 3.0), escala=(0.5, 1.1), curva=(0.45, 0.60, 1.5, 0.15), meio=0.15, RampA=(0.264, 0.214, 0.171, 0.0), RampB=(0.214, 0.179, 0.148, 0.34), RampC=(0.133, 0.133, 0.147, 0.0)),
    "drops": receita("M_Drop", (0.013, 0.085), 0.5, 52.0, (1.0, 3.4), -11.0, fonte=(0.08, 0.22, 0.02, 2.0), escala=(0.4, 1.0), RampA=(0.264, 0.393, 0.747, 0.50), RampB=(0.264, 0.393, 0.747, 0.27), RampC=(0.264, 0.393, 0.747, 0.0)),
    # spell_fx.gd
    "mote": receita("M_Ember", (0.045, 0.045), 1.3, 40.0, (0.4, 2.2), 0.8, rajada=0.8, fonte=(0.6, 0.0, 0.0, 0.0), turbulencia=0.12, escala=(0.5, 1.0), RampA=LISO, RampB=LISO, RampC=(1.0, 1.0, 1.0, 0.0)),
    "shade": receita("M_Wisp", (1.1, 1.1), 1.25, 60.0, (0.4, 1.8), 1.3, rajada=0.7, fonte=(0.4, 0.0, 0.0, 0.0), giro=70.0, escala=(0.8, 1.2), curva=(0.6, 1.15, 1.7, 0.5), RampA=LISO, RampB=(1.0, 1.0, 1.0, 0.5), RampC=(1.0, 1.0, 1.0, 0.0), Energy=1.5, Dark=1.0, Soft=0.7),
    "miasma": receita("M_Wisp", (0.85, 0.85), 1.15, 42.0, (0.5, 2.8), 1.1, rajada=0.75, fonte=(0.5, 0.0, 0.0, 0.0), giro=80.0, escala=(0.8, 1.2), curva=(0.55, 1.0, 1.5, 0.5), RampA=LISO, RampB=(1.0, 1.0, 1.0, 0.5), RampC=(1.0, 1.0, 1.0, 0.0), Energy=1.5, Dark=1.0, Soft=0.7),
    "blood": receita("M_Blood", (0.050, 0.12), 0.75, 38.0, (2.2, 7.5), -13.0, fonte=(0.06, 0.0, 0.0, 0.0), escala=(0.5, 1.1), curva=(1.0, 0.9, 0.35, 0.6), RampA=LISO, RampB=LISO, RampC=LISO),
}
QUANTIDADE = {"sparks": 22, "embers": 40, "straw": 18, "smoke": 8, "drops": 20, "mote": 34, "shade": 14, "miasma": 24, "blood": 26, "rain": 16000, "splash": 4800}
FIGURAS = {"flare": {"Tex": "flare", "Energy": 4.0}, "impact": {"Tex": "impact", "Energy": 3.2}, "ring": {"Tex": "ring", "Energy": 2.2, "Rough": 0.9}, "glow": {"Tex": "glow", "Energy": 2.0}}
# mestre usado como está, e o nome dele no catálogo
SOZINHOS = {"blade_trail": "M_BladeTrail", "crescent": "M_Crescent", "ghost": "M_Ghost", "shock": "M_Shock", "mark": "M_Mark", "rain": "M_Rain", "splash": "M_Splash"}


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


# nome: (geometria, folga em cm em volta da malha, porque é o material que leva cada vértice ao lugar)
MALHAS = {"quad": (quadrados(1), 700.0), **{f"quads_{n}": (quadrados(n), 700.0) for n in sorted(set(QUANTIDADE.values()))}, "crescent": (crescente(), 30.0)}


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
    instancias = {**{nome: (mestre, valores) for nome, (mestre, valores) in PARTICULAS.items()}, **{nome: ("M_Sprite", {**valores, "Tex": textura(f"fx/{valores['Tex']}.png")}) for nome, valores in FIGURAS.items()}}
    novas = sum(gravar_instancia(f"{efeitos.PASTA}/MI_{nome}", f"{efeitos.PASTA}/{mestre}", valores) for nome, (mestre, valores) in instancias.items())
    aviso(f"efeitos: {refeitos} mestres, {novas} instâncias e {malhas(MALHAS)} malhas refeitos")
    catalogo("Fx", {**{nome: f"{efeitos.PASTA}/MI_{nome}" for nome in instancias}, **{nome: f"{efeitos.PASTA}/{mestre}" for nome, mestre in SOZINHOS.items()},
                    **{f"mesh_{nome}": f"{EFEITOS}/Meshes/SM_{nome}" for nome in MALHAS}, **{f"mesh_{nome}": f"{EFEITOS}/Meshes/SM_quads_{n}" for nome, n in QUANTIDADE.items()}, "world": COLECAO})
