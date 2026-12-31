"""Os olhos do herói em alta: uma malha só por olho, a córnea saltada com a íris vista através dela.

    blender -b --factory-startup -P Scripts/blender/olhos.py

No original a córnea era uma casca transparente em volta do globo. Aqui a casca é o próprio olho: cada ponto dela mostra o que a luz, dobrada pela
córnea, encontraria no globo de dentro. Fica opaco, com um brilho só, e a íris continua no fundo."""
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from mathutils import Vector as V3
from mathutils.bvhtree import BVHTree

from heroi import ORIGINAL, PECAS, Glb
from mapas import gravar_imagem, ler_imagem
from oficina import *
from ruido import *

ANTES = f"{os.environ['MIND_REFERENCIA']}/godot/assets/hero/tex"
# no mapa: o meio de cada olho e o raio da íris; o recorte da córnea fica no canto
OLHOS, RAIO, CORNEA = ((723 / 1024, 304 / 1024), (300 / 1024, 719 / 1024)), 117 / 1024, (957 / 1024, 956 / 1024)


def olhos():
    g = Glb(ORIGINAL)
    p, ossos = g.parte("eyes"), g.ossos()
    P, N, UV, F = p["P"], p["N"], p["UV"], p["F"]
    casca = (np.linalg.norm(UV - np.array(CORNEA), axis=1) < 70 / 1024)[F].all(1)
    dentro = BVHTree.FromPolygons(P.tolist(), F[~casca].tolist())
    D = F[~casca]
    # só a frente da casca aparece entre as pálpebras
    C = F[casca]
    C = C[P[C][:, :, 1].mean(1) < -.1405]
    v = np.unique(C)
    novo = np.full(len(P), -1)
    novo[v] = np.arange(len(v))
    C, Q, M = novo[C], P[v].copy(), N[v].copy()
    # uma divisão a mais: o brilho corre liso pela córnea
    me = bpy.data.meshes.new("olhos")
    me.from_pydata(Q.tolist(), [], C.tolist())
    o = bpy.data.objects.new("olhos", me)
    bpy.context.scene.collection.objects.link(o)
    bpy.context.view_layer.objects.active = o
    o.select_set(True)
    bpy.ops.object.mode_set(mode="EDIT")
    bpy.ops.mesh.select_all(action="SELECT")
    bpy.ops.mesh.remove_doubles(threshold=1e-5)
    bpy.ops.mesh.tris_convert_to_quads(face_threshold=3.14, shape_threshold=3.14)
    bpy.ops.object.mode_set(mode="OBJECT")
    s = o.modifiers.new("dividir", "SUBSURF")
    s.levels = 1
    aplicar(o)
    t = o.modifiers.new("triangulos", "TRIANGULATE")
    aplicar(o)
    Q, M = vetor(o.data.vertices, "co", 3).astype(float), vetor(o.data.vertices, "normal", 3).astype(float)
    M *= np.sign((M * np.array([0, -1, 0])).sum(1).mean())
    C = vetor(o.data.polygons, "vertices", 3, np.int32)
    if (np.cross(Q[C[:, 1]] - Q[C[:, 0]], Q[C[:, 2]] - Q[C[:, 0]]) * M[C[:, 0]]).sum(1).mean() < 0:
        C = C[:, ::-1]
    # de frente, a luz entra pela córnea, dobra e chega à íris
    U, erro = np.zeros((len(Q), 2)), []
    for i, (q, n) in enumerate(zip(Q, M)):
        c = -n[1]
        dentro_ = V3(np.array([0, 1, 0]) / 1.336 + n * (c / 1.336 - math.sqrt(1 - (1 - c * c) / 1.336 ** 2)))
        toca, _, f, _ = dentro.ray_cast(V3(q) + dentro_ * 1e-5, dentro_)
        if toca is None or toca[1] > -.120:
            toca, _, f, d = dentro.find_nearest(V3(q))
            erro.append(d)
        a, b, c = P[D[f]]
        v0, v1, v2 = b - a, c - a, np.array(toca) - a
        d00, d01, d11, d20, d21 = v0 @ v0, v0 @ v1, v1 @ v1, v2 @ v0, v2 @ v1
        z = d00 * d11 - d01 * d01
        s_, r_ = (d11 * d20 - d01 * d21) / z, (d00 * d21 - d01 * d20) / z
        U[i] = UV[D[f][0]] * (1 - s_ - r_) + UV[D[f][1]] * s_ + UV[D[f][2]] * r_
    # as pálpebras e os cílios fazem sombra no olho: mais em cima
    q = g.parte("body__h0")
    alto = [f for f in q["F"].tolist() if q["P"][f, 2].mean() > 1.69 and q["P"][f, 1].mean() < -.05]
    rosto = BVHTree.FromPolygons(q["P"].tolist(), alto)
    raios = np.random.default_rng(3).normal(size=(160, 3))
    raios /= np.linalg.norm(raios, axis=1, keepdims=True)
    luz = np.zeros(len(Q))
    for i, (a, n) in enumerate(zip(Q, M)):
        soma = total = 0
        for d in raios:
            c = d @ n
            if c > .05:
                total += c
                soma += c * (rosto.ray_cast(V3(a + n * 4e-4), V3(d), .05)[0] is None)
        luz[i] = soma / total
    lado = np.where(Q[:, 0] > 0, 1, 0)
    meio = np.array(OLHOS)[lado]
    # qual dos dois círculos do mapa é o de cada lado
    if np.linalg.norm(U - meio, axis=1).mean() > np.linalg.norm(U - np.array(OLHOS)[1 - lado], axis=1).mean():
        meio = np.array(OLHOS)[1 - lado]
    log("olhos", len(C), "triângulos; sem encontro", len(erro), "luz de", luz.min().round(2), "a", luz.max().round(2), "íris em", (np.linalg.norm(U - meio, axis=1) < RAIO).sum(), "pontos")
    W = np.zeros((len(Q), len(ossos)))
    W[:, ossos.index("head")] = 1
    os.makedirs(PECAS, exist_ok=True)
    cor = np.stack([np.clip(.10 + .95 * luz, 0, 1)] * 3, 1)
    np.savez(f"{PECAS}/eyes.npz", P=Q, N=M, UV=U, C=cor, W=W, F=C, ossos=ossos)


def pintar():
    """A íris com o anel escuro, a pupila aberta da noite, o branco menos branco e os vasos."""
    im = ler_imagem(f"{ANTES}/eye_albedo.png")
    a = im[..., :3].copy()
    h, l = a.shape[:2]
    y, x = np.mgrid[:h, :l]
    u, v = (x + .5) / l, (y + .5) / h
    for cx, cy in OLHOS:
        r = np.hypot(u - cx, v - cy) / RAIO
        g = np.arctan2(v - cy, u - cx)
        P_ = np.stack([np.cos(g) * 9, np.sin(g) * 9, r * .8], -1).reshape(-1, 3)
        fio = perlin(P_ * 2.2, 1, 3).reshape(h, l)
        perto = r < 2.4
        iris = np.clip((1.02 - r) / .05, 0, 1)
        claro = 1 - .75 * suave(r, .72, 1.02) - .30 * suave(-r, -.52, -.30) + .30 * fio * suave(r, .30, .5)
        # o verde original, mais frio e mais fundo
        cinza = a @ np.array([.30, .59, .11])
        cor = (a * .62 + cinza[..., None] * .38) * np.array([.70, .84, .90]) * np.clip(claro, .05, 1.5)[..., None]
        pupila = np.clip((.40 - r) / .04, 0, 1)[..., None]
        cor = cor * (1 - pupila) + pupila * .004
        branco = a * np.array([.80, .77, .78]) * (1 - .45 * suave(r, 1.5, 2.5) - .30 * monte(r - 1.02, .10))[..., None]
        a = np.where(perto[..., None], branco * (1 - iris[..., None]) + cor * iris[..., None], a)
    fora = np.hypot(u - CORNEA[0], v - CORNEA[1]) < 72 / 1024
    a[fora] = a[~fora].mean(0)
    os.makedirs(f"{FEITO}/texturas/hero", exist_ok=True)
    gravar_imagem(np.clip(a, 0, 1), f"{FEITO}/texturas/hero/eye_albedo.png")
    log("mapa dos olhos")


if __name__ == "__main__":
    limpar()
    olhos()
    pintar()
