"""O que os scripts de importação e montagem dividem. Rodam dentro do editor: ver a ação `importar` de mind.ps1."""
import hashlib
import json
import math
import os

import unreal

PROJETO = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir())
PASTA = "/Game/Mind/Environment"
MALHAS, TEXTURAS, MATERIAIS = f"{PASTA}/Meshes", f"{PASTA}/Textures", f"{PASTA}/Materials"
MARCA = "MindFonte"

editor = unreal.EditorAssetLibrary
ferramentas = unreal.AssetToolsHelpers.get_asset_tools()


def dados(nome):
    with open(os.path.join(PROJETO, "Dados", nome), encoding="utf-8") as arquivo:
        return json.load(arquivo)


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
    """Caminho do asset de um arquivo de imagem: env/tex/brick_diff.jpg vira T_brick_diff."""
    return f"{TEXTURAS}/T_{os.path.splitext(os.path.basename(arquivo))[0]}"


def aviso(texto):
    unreal.log(f"[Mind] {texto}")
