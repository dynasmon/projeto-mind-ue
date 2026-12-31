"""Prepara em ACERVO/feito/texturas as imagens que o jogo usa: as do acervo livre, no tamanho que cada peça pede.

    blender -b --factory-startup -P Scripts/blender/texturas.py [-- parte do nome]"""
import os
import shutil
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from oficina import *

# textura do acervo → (pasta, lado). Pedras que se repetem a cada 2 ou 3 m dão mais de 700 pontos por metro em 2K.
PEDRAS = {
    "medieval_blocks_03": ("env", 2048), "stone_brick_wall_001": ("env", 2048), "rock_01": ("env", 2048), "roof_slates_03": ("env", 2048),
    "castle_brick_07": ("env", 2048), "church_bricks_03": ("env", 2048), "plastered_wall_04": ("env", 2048), "large_sandstone_blocks": ("env", 2048),
}
# as do conjunto de janelas e portas, com o nome que o jogo já usava
JANELAS = {"fac_objects": "objects", "fac_trim_01": "trim_01", "fac_trim_02": "trim_02"}
filtro = (sys.argv[sys.argv.index("--") + 1:] or [""])[0] if "--" in sys.argv else ""


def reduzir(origem, destino, lado, cor):
    im = bpy.data.images.load(origem)
    if im.size[0] <= lado and origem.endswith(".jpg"):
        shutil.copyfile(origem, destino)
    else:
        # a média é feita sobre os valores guardados: a perda de brilho nas bordas é invisível nestas pedras
        p = imagem(origem, lado)
        n = bpy.data.images.new("saida", p.shape[1], p.shape[0], alpha=False)
        n.colorspace_settings.name = "Non-Color"
        q = np.ones((p.shape[0], p.shape[1], 4), np.float32)
        q[..., :3] = p[..., :3] if p.shape[2] >= 3 else p[..., :1]
        n.pixels.foreach_set(q.ravel())
        n.filepath_raw, n.file_format = destino, "JPEG"
        n.save(quality=95)
        bpy.data.images.remove(n)
    bpy.data.images.remove(im)


def origem_de(nome, mapa):
    if nome in JANELAS:
        kit = "modular_urban_apartments_facade"
        return f"{LIVRE}/modelos/{kit}/textures/{kit}_{JANELAS[nome]}_{'nor_gl' if mapa == 'nor' else mapa}_4k.jpg"
    return next(f"{LIVRE}/texturas/{nome}/{nome}_{mapa}.{e}" for e in ("jpg", "png") if os.path.exists(f"{LIVRE}/texturas/{nome}/{nome}_{mapa}.{e}"))


for nome, (pasta, lado) in {**PEDRAS, **dict.fromkeys(JANELAS, ("env", 2048))}.items():
    if filtro not in nome:
        continue
    os.makedirs(f"{FEITO}/texturas/{pasta}", exist_ok=True)
    for mapa in ("diff", "nor", "arm"):
        destino, origem = f"{FEITO}/texturas/{pasta}/{nome}_{mapa}.jpg", origem_de(nome, mapa)
        if not os.path.exists(destino) or os.path.getmtime(destino) < os.path.getmtime(origem):
            reduzir(origem, destino, lado, mapa == "diff")
            log(nome, mapa, lado)
