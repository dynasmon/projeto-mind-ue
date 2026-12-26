"""Traz as texturas e malhas da praça e monta os materiais.

    Scripts\\mind.ps1 importar -Referencia <pasta ProjetoMind-Migracao>

Só importa o que a praça usa (praca.json) e só refaz o que mudou, no arquivo de origem ou nas opções daqui.
"""
import json
import math
import os
import struct
import sys

import unreal

sys.path.insert(0, os.path.join(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir()), "Scripts"))
from mind_comum import MALHAS, MATERIAIS, PROJETO, TEXTURAS, atual, aviso, carregar, dados, ferramentas, gravar, marca, textura
import mind_materiais

ORIGEM = sys.argv[1]
PRACA = dados("praca.json")["objetos"]
MATERIAIS_JSON = dados("materiais.json")
RESUMOS = dados("malhas.json")

C, G = unreal.TextureCompressionSettings, unreal.TextureGroup
TIPOS = {
    "cor": dict(srgb=True, compression_settings=C.TC_BC7, flip_green_channel=False, lod_group=G.TEXTUREGROUP_WORLD),
    # as normais do original são OpenGL: a Unreal espera o verde para baixo
    "normal": dict(srgb=False, compression_settings=C.TC_NORMALMAP, flip_green_channel=True, lod_group=G.TEXTUREGROUP_WORLD_NORMAL_MAP),
    "mascara": dict(srgb=False, compression_settings=C.TC_MASKS, flip_green_channel=False, lod_group=G.TEXTUREGROUP_WORLD_SPECULAR),
    "dados": dict(srgb=False, compression_settings=C.TC_BC7, flip_green_channel=False, lod_group=G.TEXTUREGROUP_WORLD),
}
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
    shader = "standard" if material["tipo"] == "StandardMaterial3D" else material["shader"].split("/")[-1].removesuffix(".gdshader")
    return "cor" if mind_materiais.SHADERS[shader][chave]["cor"] else "dados"


def importar(arquivos, opcoes=None):
    """Importa uma lista de (arquivo, asset) de uma vez, para o motor trabalhar em paralelo."""
    tarefas = []
    for arquivo, caminho in arquivos:
        pasta, nome = caminho.rsplit("/", 1)
        tarefa = unreal.AssetImportTask()
        for chave, valor in dict(filename=arquivo, destination_path=pasta, destination_name=nome, automated=True, replace_existing=True, replace_existing_settings=True, save=False, options=opcoes).items():
            tarefa.set_editor_property(chave, valor)
        tarefas.append(tarefa)
    if tarefas:
        ferramentas.import_asset_tasks(tarefas)


def ler(arquivo):
    with open(arquivo, "rb") as origem:
        return origem.read()


def texturas(nomes):
    usos = {}
    for nome in nomes:
        for chave, valor in MATERIAIS_JSON[nome]["parametros"].items():
            if isinstance(valor, str) and valor.startswith("res://"):
                usos[valor] = tipo_da_textura(MATERIAIS_JSON[nome], chave)
    pedidos = {}
    for caminho, tipo in sorted(usos.items()):
        arquivo = os.path.join(ORIGEM, "godot", caminho.removeprefix("res://"))
        opcoes = TIPOS[tipo] if not caminho.endswith("ripples.png") else {**TIPOS[tipo], "compression_settings": C.TC_VECTOR_DISPLACEMENTMAP}
        assinatura = marca(ler(arquivo), opcoes)
        if not atual(textura(caminho), assinatura):
            pedidos[textura(caminho)] = (arquivo, opcoes, assinatura)
    importar([(arquivo, asset) for asset, (arquivo, _, _) in pedidos.items()])
    for asset, (_, opcoes, assinatura) in pedidos.items():
        imagem = carregar(asset)
        for chave, valor in opcoes.items():
            imagem.set_editor_property(chave, valor)
        gravar(imagem, assinatura)
    aviso(f"{len(usos)} texturas, {len(pedidos)} importadas")


def criar_feixe():
    """O tronco de cone dos feixes falsos (0,16 m em cima, 2,3 m embaixo, 3,5 m de altura), que no original é uma malha gerada."""
    topo, base, altura = next(o["cilindro_m"] for o in PRACA if o.get("cilindro_m"))
    lados, inclinacao = 24, (base - topo) / altura
    vertices = b""
    for i in range(lados + 1):
        s, c = math.sin(math.tau * i / lados), math.cos(math.tau * i / lados)
        n = 1.0 / math.sqrt(1.0 + inclinacao * inclinacao)
        for raio, y, v in ((topo, altura / 2, 0.0), (base, -altura / 2, 0.5)):  # a Godot usa meia textura no lado do cilindro
            vertices += struct.pack("<8f", s * raio, y, c * raio, s * n, inclinacao * n, c * n, i / lados, v)
    indices = b"".join(struct.pack("<6H", a, a + 1, a + 2, a + 2, a + 1, a + 3) for a in range(0, lados * 2, 2))
    vista = lambda inicio, n, tipo, alvo: {"buffer": 0, "byteOffset": inicio, "byteLength": n, "target": alvo, **({"byteStride": 32} if tipo else {})}
    gltf = {
        "asset": {"version": "2.0"}, "scene": 0, "scenes": [{"nodes": [0]}], "nodes": [{"mesh": 0, "name": "light_cone"}], "materials": [{"name": "light_cone"}],
        "meshes": [{"name": "light_cone", "primitives": [{"attributes": {"POSITION": 0, "NORMAL": 1, "TEXCOORD_0": 2}, "indices": 3, "material": 0}]}],
        "accessors": [
            {"bufferView": 0, "componentType": 5126, "count": lados * 2 + 2, "type": "VEC3", "min": [-base, -altura / 2, -base], "max": [base, altura / 2, base]},
            {"bufferView": 0, "byteOffset": 12, "componentType": 5126, "count": lados * 2 + 2, "type": "VEC3"},
            {"bufferView": 0, "byteOffset": 24, "componentType": 5126, "count": lados * 2 + 2, "type": "VEC2"},
            {"bufferView": 1, "componentType": 5123, "count": lados * 6, "type": "SCALAR"}],
        "bufferViews": [vista(0, len(vertices), True, 34962), vista(len(vertices), len(indices), False, 34963)],
        "buffers": [{"byteLength": len(vertices) + len(indices)}]}
    texto = json.dumps(gltf).encode()
    texto += b" " * (-len(texto) % 4)
    binario = vertices + indices + b"\0" * (-len(vertices + indices) % 4)
    arquivo = os.path.join(PROJETO, "Intermediate", "light_cone.glb")
    with open(arquivo, "wb") as destino:
        destino.write(struct.pack("<4sII", b"glTF", 2, 28 + len(texto) + len(binario)) + struct.pack("<I4s", len(texto), b"JSON") + texto + struct.pack("<I4s", len(binario), b"BIN\0") + binario)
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
        arquivo = os.path.join(ORIGEM, "malhas_praca", f"{nome}.glb")
        assinatura = marca(ler(arquivo), certos, nome in FINAS, 1)
        if not atual(f"{MALHAS}/SM_{nome}", assinatura):
            pedidos[nome] = (arquivo, dict(zip(RESUMOS[nome]["materiais"], certos)), assinatura)
    feixe = criar_feixe()
    assinatura = marca(ler(feixe), 1)
    if not atual(f"{MALHAS}/SM_light_cone", assinatura):
        pedidos["light_cone"] = (feixe, {"light_cone": "light_cone"}, assinatura)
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
    aviso(f"{len(pedidas) + 1} malhas, {len(pedidos)} importadas")


usados = materiais_da_praca()
texturas(usados)
mind_materiais.colecao()
refeitos = sum(criar().construir() for criar in [*mind_materiais.MESTRES.values(), mind_materiais.liso, mind_materiais.recorte, mind_materiais.rosacea])
instancias = sum(mind_materiais.instancia(nome, MATERIAIS_JSON[nome]) for nome in usados)
instancias += mind_materiais.instancia("sky", {"tipo": "ShaderMaterial", "shader": "res://shaders/sky.gdshader", "parametros": {}})
aviso(f"{len(usados) + 1} materiais, {refeitos} mestres e {instancias} instâncias refeitos")
malhas()
