"""Os adereços da praça, dos originais do acervo: a malha inteira, no lugar do original reduzido, e as texturas em 2K, no lugar de 1K.

    blender -b --factory-startup -P Scripts/blender/aderecos.py -- barrel_01 fire_hydrant ...

Mesma origem e mesma escolha de partes do original (fontes/kit/prep_props.py), para nada mudar de lugar."""
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from oficina import *

# peça → modelo do acervo (se o nome muda), quais partes ficam
MODELOS = {"barrel_01": "Barrel_01"}
FILTROS = {"fire_hydrant": lambda k: "aged" not in k, "metal_trash_can": lambda k: "rust" in k, "exterior_aircon_unit": lambda k: "rusted" in k}
# grades finas e vidro ficam com as imagens do original: são máscaras de recorte e cores lisas
SEM_TEXTURA = ("glass", "bulb", "exterior_aircon_unit_rusted_02")
LADO = 2048


def nome_final(m):
    return "pp_" + m.split(".")[0].lower()


def texturas(modelo_, materiais):
    pasta = f"{LIVRE}/modelos/{modelo_}"
    with open(f"{pasta}/{modelo_}.gltf", encoding="utf-8") as f:
        g = json.load(f)
    imagem_de = lambda t: g["images"][g["textures"][t["index"]]["source"]]["uri"] if t else None
    os.makedirs(f"{FEITO}/texturas/props", exist_ok=True)
    for m in g["materials"]:
        nome = nome_final(m["name"])
        if nome not in materiais or any(nome.endswith(s) for s in SEM_TEXTURA):
            continue
        p = m.get("pbrMetallicRoughness", {})
        for mapa, origem in (("diff", imagem_de(p.get("baseColorTexture"))), ("nor", imagem_de(m.get("normalTexture"))), ("arm", imagem_de(p.get("metallicRoughnessTexture")))):
            destino = f"{FEITO}/texturas/props/{nome}_{mapa}.jpg"
            if not origem or (os.path.exists(destino) and os.path.getmtime(destino) >= os.path.getmtime(f"{pasta}/{origem}")):
                continue
            q = imagem(f"{pasta}/{origem}", LADO)
            n = bpy.data.images.new("saida", q.shape[1], q.shape[0], alpha=False)
            n.colorspace_settings.name = "Non-Color"
            c = np.ones((q.shape[0], q.shape[1], 4), np.float32)
            c[..., :3] = q[..., :3]
            n.pixels.foreach_set(c.ravel())
            n.filepath_raw, n.file_format = destino, "JPEG"
            n.save(quality=95)
            bpy.data.images.remove(n)


def juntar_materiais(o):
    """Partes com o mesmo material viram uma só."""
    nomes = [nome_final(m.name) for m in o.data.materials]
    finais = list(dict.fromkeys(nomes))
    troca = np.array([finais.index(n) for n in nomes], np.int32)
    indice = vetor(o.data.polygons, "material_index", 1, np.int32)
    o.data.materials.clear()
    for n in finais:
        o.data.materials.append(material(n))
    o.data.polygons.foreach_set("material_index", troca[indice])
    return finais


def pronto(o, nome, modelo_):
    for i in list(bpy.data.images):  # as do modelo em 4K só ocupariam a memória
        bpy.data.images.remove(i)
    materiais = juntar_materiais(o)
    texturas(modelo_, materiais)
    ao = oclusao(o, 0.35, 40)
    # as imagens já trazem a sombra dos cantos: aqui fica só a das partes grandes
    pintar(o, desgaste(o, 0.8), ao ** 0.6)
    exportar(o, nome)
    bpy.data.objects.remove(o)


def adereco(nome):
    modelo_ = MODELOS.get(nome, nome)
    filtro = FILTROS.get(nome)
    o = modelo(modelo_, (lambda x: filtro(x.name)) if filtro else None)
    if filtro:
        x = vetor(o.data.vertices, "co", 3)[:, 0]
        o.data.transform(T((-(x.max() + x.min()) / 2, 0, 0)))
    pronto(o, nome, modelo_)


def escada():
    """A escada de incêndio: quatro patamares, um a cada 3 m, como fontes/kit/build_street.py a monta."""
    antes = set(bpy.data.objects)
    bpy.ops.import_scene.gltf(filepath=f"{LIVRE}/modelos/modular_fire_escape/modular_fire_escape.gltf")
    novos = [x for x in bpy.data.objects if x not in antes]
    K = {}
    for x in [x for x in novos if x.type == "MESH"]:
        me = x.data.copy()
        me.transform(x.matrix_world)
        K[x.name.replace("modular_fire_escape_", "").split(".")[0]] = me
    for x in novos:
        bpy.data.objects.remove(x)
    partes, dy = [], -0.88

    def por(k, dx, y, dz, sz=1.0, z0=0.0):
        me = K[k].copy()
        me.transform(T((dx, y, dz)) @ T((0, 0, z0)) @ Matrix.Diagonal((1, 1, sz, 1)) @ T((0, 0, -z0)))
        x = bpy.data.objects.new(k, me)
        bpy.context.scene.collection.objects.link(x)
        partes.append(x)
        return x
    for f in range(1, 5):
        z, baixo = f * 3.0 - 0.02, f == 1
        por("platform_bottom" if baixo else "platform_middle", 0, dy, z + 2.88 if baixo else z - 4.12)
        por("railing_bottom" if baixo else "railing_middle", 0, dy, z + 1.88 if baixo else z - 5.12)
        if not baixo:
            por("platform_railing", 0, dy, z - 5.0)
        if f < 4:
            por("stairs", 0, dy, z + 0.90, 0.752, -0.90)
    import bmesh
    x = por("ladder_bottom", -5.30, dy, 0.0)
    bm = bmesh.new()
    bm.from_mesh(x.data)
    bmesh.ops.translate(bm, verts=bm.verts, vec=(0, 0, -0.35))
    bmesh.ops.bisect_plane(bm, geom=bm.verts[:] + bm.edges[:] + bm.faces[:], plane_co=(0, 0, 0.85), plane_no=(0, 0, -1), clear_outer=True)
    bm.to_mesh(x.data)
    bm.free()
    pronto(juntar(partes, "fire_escape"), "fire_escape", "modular_fire_escape")


limpar()
for q in sys.argv[sys.argv.index("--") + 1:]:
    escada() if q == "fire_escape" else adereco(q)
