"""O que os scripts de importação e montagem dividem. Rodam dentro do editor: ver a ação `importar` de mind.ps1."""
import hashlib
import json
import math
import os

import unreal

PROJETO = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir())
PASTA = "/Game/Mind/Environment"
MALHAS, TEXTURAS, MATERIAIS = f"{PASTA}/Meshes", f"{PASTA}/Textures", f"{PASTA}/Materials"
PERSONAGENS, EFEITOS = "/Game/Mind/Characters", "/Game/Mind/Fx"
MARCA = "MindFonte"
FEITO = os.environ.get("MIND_ACERVO", "C:/Dev/Acervo") + "/feito"  # o que Scripts/blender gera: fica fora do repositório

editor = unreal.EditorAssetLibrary
ferramentas = unreal.AssetToolsHelpers.get_asset_tools()


def arte(nome):
    """O que a arte definitiva troca em Dados/<nome>: ver Scripts/receitas.py."""
    caminho = os.path.join(PROJETO, "Dados", "arte", nome)
    if not os.path.exists(caminho):
        return {}
    with open(caminho, encoding="utf-8") as arquivo:
        return json.load(arquivo)


def somar(base, novo):
    """Objeto com objeto, chave a chave, e `sem` diz as que saem; uma lista de peças recebe um objeto por nome; o resto é trocado. A mesma conta de FMindJson::Load."""
    if isinstance(base, dict) and isinstance(novo, dict):
        fica = {chave: valor for chave, valor in base.items() if chave not in novo.get("sem", ())}
        return {**fica, **{chave: somar(base.get(chave), valor) for chave, valor in novo.items() if chave != "sem"}}
    if isinstance(base, list) and isinstance(novo, dict):
        nomes = {peca["nome"] for peca in base}
        return [somar(peca, novo.get(peca["nome"], {})) for peca in base] + [{"nome": nome, **peca} for nome, peca in novo.items() if nome not in nomes]
    return novo


def dados(nome):
    with open(os.path.join(PROJETO, "Dados", nome), encoding="utf-8") as arquivo:
        return somar(json.load(arquivo), arte(nome))


def pascal(chave):
    """normal_strength vira NormalStrength, o mesmo nome nos materiais e nos testes."""
    return "".join(parte[:1].upper() + parte[1:] for parte in chave.split("_"))


def linear(cor):
    """Cor da Godot, em sRGB, para a cor linear dos materiais e luzes. Aceita {r,g,b,a} ou lista."""
    canais = [cor[c] for c in "rgba"] if isinstance(cor, dict) else (list(cor) + [1.0])[:4]
    return unreal.LinearColor(*[c / 12.92 if c <= 0.04045 else ((c + 0.055) / 1.055) ** 2.4 for c in canais[:3]], canais[3])


def cor_de_luz(cor):
    """As luzes guardam a cor em sRGB de 8 bits, a mesma conta que a Godot faz."""
    canais = [cor[c] for c in "rgb"] if isinstance(cor, dict) else cor[:3]
    r, g, b = (math.floor(c * 255 + 0.5) for c in canais)
    return unreal.Color(b=b, g=g, r=r, a=255)


def cor_de_8_bits(canais):
    """Cor linear para os campos que a Unreal guarda em sRGB de 8 bits."""
    return cor_de_luz([c * 12.92 if c <= 0.0031308 else 1.055 * c ** (1 / 2.4) - 0.055 for c in canais])


def marca(*partes):
    """Impressão digital de tudo o que define um asset. Se não mudou, o asset não é refeito nem regravado."""
    conta = hashlib.sha1()
    for parte in partes:
        conta.update(parte if isinstance(parte, bytes) else json.dumps(parte, sort_keys=True, default=str).encode())
    return conta.hexdigest()


def atual(caminho, valor):
    asset = editor.load_asset(caminho) if editor.does_asset_exist(caminho) else None
    return asset is not None and editor.get_metadata_tag(asset, MARCA) == valor


def gravar(asset, valor):
    editor.set_metadata_tag(asset, MARCA, valor)
    if not editor.save_loaded_asset(asset, only_if_is_dirty=False):
        raise RuntimeError(f"não gravou {asset.get_path_name()}")


def abrir_ou_criar(caminho, classe, fabrica):
    if editor.does_asset_exist(caminho):
        return editor.load_asset(caminho)
    pasta, nome = caminho.rsplit("/", 1)
    asset = ferramentas.create_asset(nome, pasta, classe, fabrica)
    if not asset:
        raise RuntimeError(f"não criou {caminho}")
    return asset


def carregar(caminho):
    asset = editor.load_asset(caminho)
    if not asset:
        raise RuntimeError(f"não existe: {caminho}")
    return asset


def textura(arquivo):
    """Caminho do asset de um arquivo de imagem: env/tex/brick_diff.jpg vira T_brick_diff, na pasta de quem a usa."""
    partes, nome = arquivo.split("/"), os.path.splitext(os.path.basename(arquivo))[0]
    pasta = TEXTURAS
    if nome not in ("noise", "ripples"):  # as duas da pasta fx que a praça também usa
        pasta = next((destino for origem, destino in {"hero": PERSONAGENS, "monsters": PERSONAGENS, "weapons": PERSONAGENS, "fx": EFEITOS}.items() if origem in partes), PASTA) + "/Textures"
    return f"{pasta}/T_{nome}"


C, G = unreal.TextureCompressionSettings, unreal.TextureGroup
TIPOS = {
    "cor": dict(srgb=True, compression_settings=C.TC_BC7, flip_green_channel=False, lod_group=G.TEXTUREGROUP_WORLD),
    # as normais do original são OpenGL: a Unreal espera o verde para baixo
    "normal": dict(srgb=False, compression_settings=C.TC_NORMALMAP, flip_green_channel=True, lod_group=G.TEXTUREGROUP_WORLD_NORMAL_MAP),
    "mascara": dict(srgb=False, compression_settings=C.TC_MASKS, flip_green_channel=False, lod_group=G.TEXTUREGROUP_WORLD_SPECULAR),
    "dados": dict(srgb=False, compression_settings=C.TC_BC7, flip_green_channel=False, lod_group=G.TEXTUREGROUP_WORLD),
}


def ler(arquivo):
    with open(arquivo, "rb") as origem:
        return origem.read()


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
    return tarefas


def importar_texturas(origem, pedidos):
    """`pedidos`: caminho `res://` de cada imagem e as opções dela."""
    novas = {}
    for caminho, opcoes in sorted(pedidos.items()):
        nossa = caminho.startswith("res://assets/acervo/")
        arquivo = os.path.join(FEITO, "texturas", caminho.removeprefix("res://assets/acervo/")) if nossa else os.path.join(origem, "godot", caminho.removeprefix("res://"))
        if nossa and not os.path.exists(arquivo) and editor.does_asset_exist(textura(caminho)):
            continue  # o acervo não está neste computador: fica a que já foi importada
        assinatura = marca(ler(arquivo), opcoes)
        if not atual(textura(caminho), assinatura):
            novas[textura(caminho)] = (arquivo, opcoes, assinatura)
    importar([(arquivo, asset) for asset, (arquivo, _, _) in novas.items()])
    for asset, (_, opcoes, assinatura) in novas.items():
        imagem = carregar(asset)
        for chave, valor in opcoes.items():
            imagem.set_editor_property(chave, unreal.Vector4(*valor) if isinstance(valor, tuple) else valor)
        gravar(imagem, assinatura)
    aviso(f"{len(pedidos)} texturas, {len(novas)} importadas")


def catalogo(nome, itens):
    """Índice por onde o jogo acha estes assets, pelo nome do original. É também o que os leva para o jogo empacotado."""
    fabrica = unreal.DataAssetFactory()
    fabrica.set_editor_property("data_asset_class", unreal.MindCatalog)
    caminho = f"/Game/Mind/Data/Catalogs/DA_{nome}"
    assinatura = marca(itens)
    if not atual(caminho, assinatura):
        asset = abrir_ou_criar(caminho, unreal.MindCatalog, fabrica)
        asset.set_editor_property("items", {chave: carregar(valor) for chave, valor in itens.items()})
        gravar(asset, assinatura)
        aviso(f"catálogo {nome}: {len(itens)} assets")


def aviso(texto):
    unreal.log(f"[Mind] {texto}")
