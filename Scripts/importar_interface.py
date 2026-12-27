"""Traz as letras, as peças de metal e a imagem de carregamento da interface. Por enquanto só o que a Fase 3 mostra; as telas são da Fase 7.

    Scripts\\mind.ps1 importar -Referencia <pasta ProjetoMind-Migracao>
"""
import os
import shutil
import sys

import unreal

sys.path.insert(0, os.path.join(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir()), "Scripts"))
from mind_comum import C, G, PROJETO, atual, aviso, carregar, catalogo, gravar, importar, ler, marca

ORIGEM = " ".join(sys.argv[1:])
PASTA = "/Game/Mind/UI"
# o motor lê os .ttf direto da pasta; importar como asset exige a janela do editor. As licenças OFL estão em Dados/licencas
LETRAS = ("NewRocker", "Grenze", "GrenzeGotisch", "UnifrakturCook")
PECAS = {"bar": "gothic/bar.png", "rule": "gothic/rule.png"}
# feitas por nós: a foto da praça nova, tirada com um ensaio
NOSSAS = {"plaza": "carregamento.jpg"}


def principal():
    itens, novos = {}, {}
    destino = os.path.join(PROJETO, "Content", "Mind", "UI", "Fonts")
    os.makedirs(destino, exist_ok=True)
    for letra in LETRAS:
        shutil.copyfile(os.path.join(ORIGEM, "godot", "assets", "fonts", f"{letra}.ttf"), os.path.join(destino, f"{letra}.ttf"))
    arquivos = {chave: os.path.join(ORIGEM, "godot", "assets", "ui", arquivo) for chave, arquivo in PECAS.items()}
    arquivos |= {chave: os.path.join(PROJETO, "Dados", "arte", arquivo) for chave, arquivo in NOSSAS.items()}
    for chave, arquivo in arquivos.items():
        itens[chave] = f"{PASTA}/Textures/T_ui_{chave}"
        novos[itens[chave]] = (arquivo, dict(srgb=True, compression_settings=C.TC_BC7, lod_group=G.TEXTUREGROUP_UI, mip_gen_settings=unreal.TextureMipGenSettings.TMGS_NO_MIPMAPS, never_stream=True))
    assinaturas = {asset: marca(ler(arquivo), sorted(str(o) for o in opcoes.items())) for asset, (arquivo, opcoes) in novos.items()}
    novos = {asset: dados for asset, dados in novos.items() if not atual(asset, assinaturas[asset])}
    importar([(arquivo, asset) for asset, (arquivo, _) in novos.items()])
    for asset, (_, opcoes) in novos.items():
        for chave, valor in opcoes.items():
            carregar(asset).set_editor_property(chave, valor)
        gravar(carregar(asset), assinaturas[asset])
    aviso(f"interface: {len(novos)} de {len(itens)} peças importadas")
    catalogo("Ui", itens)


principal()
