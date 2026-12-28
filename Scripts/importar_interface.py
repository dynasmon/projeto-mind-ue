"""Traz as letras, as peças de ferro, os ícones e a imagem de carregamento da interface. As telas do original são da Fase 7.

    Scripts\\mind.ps1 importar -Referencia <pasta ProjetoMind-Migracao>
"""
import os
import sys

import unreal

sys.path.insert(0, os.path.join(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir()), "Scripts"))
from mind_comum import C, G, PROJETO, atual, aviso, carregar, catalogo, gravar, importar, ler, marca
from mind_fontes import fixar

ORIGEM = " ".join(sys.argv[1:])
PASTA = "/Game/Mind/UI"
# o motor lê os .ttf direto da pasta; importar como asset exige a janela do editor. As licenças OFL estão em Dados/licencas
# e, das duas que têm eixo de peso, os pesos que a interface usa: o motor só mostraria o padrão
LETRAS = {"NewRocker": (), "Grenze": (500, 700), "GrenzeGotisch": (500, 650, 850), "UnifrakturCook": ()}
PECAS = {**{nome: f"gothic/{nome}.png" for nome in ("arch", "bar", "card", "crest", "dagger", "gem_off", "gem_on", "key", "medal", "panel", "plaque", "rule", "slot")},
         **{nome: f"weapons/{nome}.png" for nome in ("sword_1m", "sword_2m", "sword_heavy", "pistols")},
         **{nome: f"weapons/{arquivo}.png" for nome, arquivo in {"staff": "cajado", "ring": "anel", "glove": "luva"}.items()}}
# feitas por nós: a foto da praça nova, tirada com um ensaio, e os ícones do original, que são .svg, desenhados em 128 pixels
NOSSAS = {"plaza": "carregamento.jpg", **{f"icon_{nome}": f"icones/{nome}.png" for nome in ("s1", "s2", "s3", "sq", "dash", "requiem", "eclipse", "classe_guerreiro", "classe_mago", *(f"{foco}{i}" for foco in "mbt" for i in range(1, 5)))}}


def principal():
    itens, novos = {}, {}
    destino = os.path.join(PROJETO, "Content", "Mind", "UI", "Fonts")
    os.makedirs(destino, exist_ok=True)
    for letra, pesos in LETRAS.items():
        dados = ler(os.path.join(ORIGEM, "godot", "assets", "fonts", f"{letra}.ttf"))
        for nome, conteudo in {f"{letra}-{peso}": fixar(dados, peso) for peso in pesos}.items() if pesos else ((letra, dados),):
            with open(os.path.join(destino, f"{nome}.ttf"), "wb") as arquivo:
                arquivo.write(conteudo)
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
