"""Traz as texturas e malhas da praça e monta os materiais.

    Scripts\\mind.ps1 importar -Referencia <pasta ProjetoMind-Migracao>

Só importa o que a praça usa (praca.json) e só refaz o que mudou, no arquivo de origem ou nas opções daqui.
"""
import math
import os
import sys

import unreal

sys.path.insert(0, os.path.join(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir()), "Scripts"))
from mind_comum import C, MALHAS, MATERIAIS, PROJETO, TIPOS, atual, aviso, carregar, dados, gravar, importar, importar_texturas, ler, marca
from mind_glb import Glb
from mind_grafo import SHADERS, colecao, instancia, shader_de
import mind_materiais

ORIGEM = " ".join(sys.argv[1:])  # o editor separa em cada espaço, e o nome da pasta pode ter algum
PRACA = dados("praca.json")["objetos"]
CALCADA_A_MAIS = dados("praca_ajustes.json")["calcada_a_mais"]
MATERIAIS_JSON = dados("materiais.json")
RESUMOS = dados("malhas.json")

# peças finas somem de longe se o Nanite não preservar a área delas
FINAS = {"cables", "fire_escape", "large_iron_gate", "brazier", "street_lamp_01", "industrial_wall_lamp", "walls"}


def materiais_da_praca():
    """Nome curto dos materiais que os objetos usam: `res://materials/st_brick.tres` é a entrada `st_brick`."""
    return sorted({nome.split("/")[-1].removesuffix(".tres") for objeto in PRACA for nome in objeto.get("materiais", []) if nome})


def tipo_da_textura(material, chave):
    if chave in ("normal_tex", "normal_texture"):
        return "normal"
    if chave == "arm_tex":
        return "mascara"
    return "cor" if SHADERS[shader_de(material)][chave]["cor"] else "dados"


def texturas(nomes):
    usos = {}
    for nome in nomes:
        for chave, valor in MATERIAIS_JSON[nome]["parametros"].items():
            if isinstance(valor, str) and valor.startswith("res://"):
                usos[valor] = tipo_da_textura(MATERIAIS_JSON[nome], chave)
    # os três canais das ondas são normais e fase: sem compressão que os misture
    especiais = {"ripples.png": {"compression_settings": C.TC_VECTOR_DISPLACEMENTMAP}}
    importar_texturas(ORIGEM, {caminho: {**TIPOS[tipo], **especiais.get(caminho.split("/")[-1], {})} for caminho, tipo in usos.items()})


def criar_feixe():
    """O tronco de cone dos feixes falsos (0,16 m em cima, 2,3 m embaixo, 3,5 m de altura), que no original é uma malha gerada."""
    topo, base, altura = next(o["cilindro_m"] for o in PRACA if o.get("cilindro_m"))
    lados, inclinacao = 24, (base - topo) / altura
    n = 1.0 / math.sqrt(1.0 + inclinacao * inclinacao)
    posicoes, normais, uvs = [], [], []
    for i in range(lados + 1):
        s, c = math.sin(math.tau * i / lados), math.cos(math.tau * i / lados)
        for raio, y, v in ((topo, altura / 2, 0.0), (base, -altura / 2, 0.5)):  # a Godot usa meia textura no lado do cilindro
            posicoes.append((s * raio, y, c * raio))
            normais.append((s * n, inclinacao * n, c * n))
            uvs.append((i / lados, v))
    arquivo = os.path.join(PROJETO, "Intermediate", "light_cone.glb")
    Glb.malha("light_cone", posicoes, normais, [uvs], [t for a in range(0, lados * 2, 2) for t in ((a, a + 1, a + 2), (a + 2, a + 1, a + 3))]).gravar(arquivo)
    return arquivo


def criar_chao():
    """Um metro quadrado de chão, já em quadrados pequenos: é o Nanite que levanta o relevo das pedras, e ele só divide malhas dele."""
    n = 24
    posicoes = [(x / n - 0.5, 0.0, z / n - 0.5) for z in range(n + 1) for x in range(n + 1)]
    arquivo = os.path.join(PROJETO, "Intermediate", "ground_plane.glb")
    cantos = [z * (n + 1) + x for z in range(n) for x in range(n)]
    Glb.malha("ground_plane", posicoes, [(0.0, 1.0, 0.0)] * len(posicoes), [[(x + 0.5, z + 0.5) for x, _, z in posicoes]],
              [t for a in cantos for t in ((a, a + n + 1, a + 1), (a + 1, a + n + 1, a + n + 2))]).gravar(arquivo)
    return arquivo


def criar_calcada():
    """A calçada que falta no original, com a pedra na mesma escala e no mesmo prumo da outra: lá a textura cobre 2 m e o canto dela cai em z = -2."""
    posicoes, triangulos = [], []
    for x0, z0, x1, z1 in CALCADA_A_MAIS["retangulos_m"].values():
        colunas, linhas = (max(1, round((b - a) / 0.5)) for a, b in ((x0, x1), (z0, z1)))
        inicio = len(posicoes)
        posicoes += [(x0 + (x1 - x0) * c / colunas, CALCADA_A_MAIS["altura_m"], z0 + (z1 - z0) * l / linhas) for l in range(linhas + 1) for c in range(colunas + 1)]
        n = colunas + 1
        triangulos += [t for l in range(linhas) for c in range(colunas) for a in [inicio + l * n + c] for t in ((a, a + n, a + 1), (a + 1, a + n, a + n + 1))]
    arquivo = os.path.join(PROJETO, "Intermediate", "sidewalk_more.glb")
    Glb.malha("sidewalk_more", posicoes, [(0.0, 1.0, 0.0)] * len(posicoes), [[(x * 0.5, z * 0.5 + 1.0) for x, _, z in posicoes]], triangulos, (0.0, 1.0, 0.0, 1.0)).gravar(arquivo)
    return arquivo


def muros():
    """Nos muros dos becos e dos cantos, as duas faces de tijolo saíram do modelo olhando para fora: vistos da praça, eles sumiam e aparecia o
    vazio. Vira a face de dentro, que é a que tem outra igual 36 cm atrás dela."""
    glb = Glb(os.path.join(ORIGEM, "malhas_praca", "walls.glb"))
    parte = next(p for m in glb.json["meshes"] for p in m["primitives"] if glb.json["materials"][p["material"]]["name"] == "st_brick")
    onde = parte["attributes"]
    pontos, normais, tangentes = (glb.ler(onde[nome]) for nome in ("POSITION", "NORMAL", "TANGENT"))

    def plano(i):
        eixo = max(range(3), key=lambda e: abs(normais[i][e]))
        return eixo, round(normais[i][eixo]), round(pontos[i][eixo] * round(normais[i][eixo]), 2)

    planos = [plano(i) for i in range(len(pontos))]
    virar = {(eixo, lado, longe) for eixo, lado, longe in planos if eixo != 1 and (eixo, lado, round(longe + 0.36, 2)) in planos}
    if len(virar) != 7:
        raise RuntimeError(f"muros: esperava 7 faces para virar, achei {sorted(virar)}")
    onde["NORMAL"] = glb.novo([tuple(-c for c in n) if p in virar else n for n, p in zip(normais, planos)], "VEC3")
    onde["TANGENT"] = glb.novo([(*t[:3], -t[3]) if p in virar else t for t, p in zip(tangentes, planos)], "VEC4")
    indices = [i for i, in glb.ler(parte["indices"])]
    triangulos = [indices[i:i + 3] for i in range(0, len(indices), 3)]
    parte["indices"] = glb.novo([(i,) for t in triangulos for i in (t[::-1] if planos[t[0]] in virar else t)], "SCALAR", 5125)
    arquivo = os.path.join(PROJETO, "Intermediate", "walls.glb")
    glb.gravar(arquivo)
    return arquivo


def opcoes_de_malha():
    p = unreal.InterchangeGenericAssetsPipeline()
    p.material_pipeline.set_editor_property("import_materials", False)
    p.material_pipeline.texture_pipeline.set_editor_property("import_textures", False)
    p.common_meshes_properties.set_editor_property("recompute_normals", False)
    p.common_meshes_properties.set_editor_property("recompute_tangents", False)
    p.common_meshes_properties.set_editor_property("vertex_color_import_option", unreal.InterchangeVertexColorImportOption.IVCIO_REPLACE)
    p.mesh_pipeline.set_editor_property("collision", False)
    p.mesh_pipeline.set_editor_property("build_nanite", True)
    p.mesh_pipeline.set_editor_property("generate_lightmap_u_vs", False)
    pilha = unreal.InterchangePipelineStackOverride()
    pilha.add_pipeline(p)
    return pilha


def malhas():
    # cada GLB traz os materiais na ordem das partes; praca.json diz, na mesma ordem, os nomes certos
    pedidas = {}
    for objeto in PRACA:
        nome = objeto.get("malha")
        if nome in RESUMOS:
            certos = [m.split("/")[-1].removesuffix(".tres") for m in objeto["materiais"]]
            if pedidas.setdefault(nome, certos) != certos:
                raise RuntimeError(f"{nome}: objetos com materiais diferentes para a mesma malha")
    pedidos = {}
    for nome, certos in sorted(pedidas.items()):
        arquivo = muros() if nome == "walls" else os.path.join(ORIGEM, "malhas_praca", f"{nome}.glb")
        assinatura = marca(ler(arquivo), certos, nome in FINAS, 1)
        if not atual(f"{MALHAS}/SM_{nome}", assinatura):
            pedidos[nome] = (arquivo, dict(zip(RESUMOS[nome]["materiais"], certos)), assinatura)
    feitas = (("light_cone", criar_feixe(), "light_cone"), ("ground_plane", criar_chao(), "ground"), ("sidewalk_more", criar_calcada(), "st_granite"))
    for nome, arquivo, material in feitas:
        assinatura = marca(ler(arquivo), 1)
        if not atual(f"{MALHAS}/SM_{nome}", assinatura):
            pedidos[nome] = (arquivo, {nome: material}, assinatura)
    importar([(arquivo, f"{MALHAS}/SM_{nome}") for nome, (arquivo, _, _) in pedidos.items()], opcoes_de_malha())

    for nome, (_, materiais, assinatura) in pedidos.items():
        malha = carregar(f"{MALHAS}/SM_{nome}")
        for indice, parte in enumerate(malha.get_editor_property("static_materials")):
            malha.set_material(indice, carregar(f"{MATERIAIS}/MI_{materiais[str(parte.get_editor_property('material_slot_name'))]}"))
        nanite = malha.get_editor_property("nanite_settings")
        nanite.enabled = nome != "light_cone"
        if nome in FINAS:
            nanite.shape_preservation = unreal.NaniteShapePreservation.PRESERVE_AREA
        malha.set_editor_property("nanite_settings", nanite)
        gravar(malha, assinatura)
    aviso(f"{len(pedidas) + len(feitas)} malhas, {len(pedidos)} importadas")


usados = materiais_da_praca()
texturas(usados)
colecao()
refeitos = sum(criar().construir() for criar in [*mind_materiais.MESTRES.values(), mind_materiais.liso, mind_materiais.recorte, mind_materiais.rosacea])
instancias = sum(instancia(nome, MATERIAIS_JSON[nome], mind_materiais.mestre_de(MATERIAIS_JSON[nome])) for nome in usados)
instancias += instancia("sky", {"tipo": "ShaderMaterial", "shader": "res://shaders/sky.gdshader", "parametros": {}}, "M_Sky")
aviso(f"{len(usados) + 1} materiais, {refeitos} mestres e {instancias} instâncias refeitos")
malhas()
