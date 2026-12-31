"""Fotografa peças prontas dentro do Blender, com as texturas do acervo, para conferir antes de importar.

    blender -b --factory-startup -P Scripts/blender/ver.py -- saida.jpg largura altura "x,y,z>x,y,z:campo" nome[@x,y,z[@giro]] ..."""
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from oficina import *

a = sys.argv[sys.argv.index("--") + 1:]
saida, L, A, vista, nomes = a[0], int(a[1]), int(a[2]), a[3], a[4:]
limpar()
with open(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "Dados", "arte", "materiais.json"), encoding="utf-8") as f:
    FICHAS = json.load(f)


def achar(caminho):
    nome = caminho.split("/")[-1]
    for raiz, _, arqs in os.walk(f"{FEITO}/texturas"):
        if nome in arqs:
            return f"{raiz}/{nome}"


def vestir(m):
    ficha_ = FICHAS.get(m.name.split(".")[0], {}).get("parametros", {})
    n = m.node_tree.nodes
    n.clear()
    liga = m.node_tree.links.new
    s, p = n.new("ShaderNodeOutputMaterial"), n.new("ShaderNodeBsdfPrincipled")
    liga(p.outputs[0], s.inputs[0])
    cor = n.new("ShaderNodeVertexColor")
    cor.layer_name = "Color"
    sep = n.new("ShaderNodeSeparateColor")
    liga(cor.outputs[0], sep.inputs[0])

    def tex(chave, dado):
        c = achar(ficha_.get(chave, "")) if ficha_.get(chave) else None
        if not c:
            return None
        t = n.new("ShaderNodeTexImage")
        t.image = bpy.data.images.load(c, check_existing=True)
        t.image.colorspace_settings.name = "Non-Color" if dado else "sRGB"
        return t
    d, nor, arm = tex("albedo_tex", False), tex("normal_tex", True), tex("arm_tex", True)
    base = n.new("ShaderNodeMix")
    base.data_type, base.blend_type = "RGBA", "MULTIPLY"
    base.inputs["Factor"].default_value = 1.0
    if d:
        liga(d.outputs[0], base.inputs[6])
    else:
        base.inputs[6].default_value = (0.35, 0.35, 0.36, 1)
    ao = n.new("ShaderNodeMapRange")
    ao.inputs[3].default_value = 0.15
    liga(sep.outputs[1], ao.inputs[0])
    liga(ao.outputs[0], base.inputs[7])
    liga(base.outputs[2], p.inputs["Base Color"])
    p.inputs["Roughness"].default_value = 0.8
    if nor:
        nm = n.new("ShaderNodeNormalMap")
        liga(nor.outputs[0], nm.inputs[1])
        liga(nm.outputs[0], p.inputs["Normal"])
    if arm:
        q = n.new("ShaderNodeSeparateColor")
        liga(arm.outputs[0], q.inputs[0])
        liga(q.outputs[1], p.inputs["Roughness"])
    if "vidro" in m.name or "rose" in m.name or "lancet" in m.name:
        p.inputs["Emission Color"].default_value = (0.9, 0.35, 0.15, 1)
        p.inputs["Emission Strength"].default_value = 1.2


for item in nomes:
    partes = item.split("@")
    antes = set(bpy.data.objects)
    bpy.ops.import_scene.gltf(filepath=f"{FEITO}/malhas/{partes[0]}.glb")
    for o in set(bpy.data.objects) - antes:
        if len(partes) > 1:
            o.location = [float(x) for x in partes[1].split(",")]
        if len(partes) > 2:
            o.rotation_mode = "XYZ"
            o.rotation_euler = (0, 0, math.radians(float(partes[2])))
for m in bpy.data.materials:
    m.use_nodes = True
    vestir(m)
sc = cycles(40)
sc.cycles.use_denoising = True
sc.cycles.denoiser = "OPTIX"
sc.world.use_nodes = True
fundo = sc.world.node_tree.nodes["Background"]
fundo.inputs[0].default_value, fundo.inputs[1].default_value = (0.42, 0.50, 0.66, 1), 0.55
luz = bpy.data.lights.new("sol", "SUN")
luz.energy, luz.angle = 3.4, 0.02
o = bpy.data.objects.new("sol", luz)
o.rotation_euler = (math.radians(52), 0, math.radians(-42))
sc.collection.objects.link(o)
de, resto = vista.split(">")
para, campo = resto.split(":")
de, para = Vector([float(x) for x in de.split(",")]), Vector([float(x) for x in para.split(",")])
cam = bpy.data.cameras.new("c")
cam.angle, cam.clip_end = math.radians(float(campo)), 500
c = bpy.data.objects.new("c", cam)
c.location = de
c.rotation_euler = (para - de).to_track_quat("-Z", "Y").to_euler()
sc.collection.objects.link(c)
sc.camera = c
sc.render.resolution_x, sc.render.resolution_y = L, A
sc.view_settings.view_transform = "AgX"
sc.render.image_settings.file_format = "JPEG"
sc.render.filepath = saida
bpy.ops.render.render(write_still=True)
log("foto", saida)
