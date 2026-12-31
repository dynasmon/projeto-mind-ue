"""Peças de equipamento em alta: crânio, madeira bruta, lâminas, placas batidas, pano com dobras e pelo.

Usa o construtor de malhas do original (fontes/kit/meshkit.py), com mais segmentos, quinas chanfradas e superfície batida.
As posições de cada peça no corpo continuam nas receitas de fontes/monsters/classes.py, lidas dali."""
import os
import random
import sys
import time
import types

sys.dont_write_bytecode = True  # a pasta de referência é só de leitura
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import bmesh
import openvdb
from mathutils import Matrix, Quaternion, Vector

from corpo import *

V3, TR = Vector, Matrix.Translation
RO = lambda graus, eixo: Matrix.Rotation(math.radians(graus), 4, eixo)
PALETA = ["steel", "edge", "dark", "gold", "leather", "gem", "runes", "wood", "ivory", "chrome", "black", "rope", "cloth", "straw", "iron", "red"]
# três lugares da paleta que nenhum inimigo usava ganham outro ofício
PELO, DENTE, TRAPO = "runes", "chrome", "straw"
MOSSA = {"steel": .0008, "edge": .0002, "dark": .0014, "gold": .0006, "leather": .0018, "runes": .0010, "wood": .0008, "ivory": .0009, "chrome": .0004, "black": .0010, "rope": .0008, "cloth": .0022, "straw": .0022, "iron": .0017, "red": .0022}


def _referencia():
    """Os módulos do original, com o que eles esperavam achar na máquina onde nasceram."""
    limpar()
    m = types.ModuleType("mlib")
    m.__dict__.update(bpy=bpy, bmesh=bmesh, math=math, np=np, time=time, sys=sys, os=os, Vector=Vector, Matrix=Matrix, Quaternion=Quaternion, BVHTree=BVHTree, ss=suave, bump=monte, log=log)
    sys.modules["mlib"] = m
    sys.path += [f"{FONTES}/fontes/kit", f"{FONTES}/fontes/monsters"]
    import classes
    import gear
    import meshkit
    return meshkit, gear, classes


mk, gear, classes = _referencia()
P = gear.P


# --- curvas --------------------------------------------------------------------------------------------------------------------
def dobrar(S, eixo, fechado):
    """Põe um ponto no meio de cada par, na curva que passa por todos."""
    S = np.moveaxis(np.asarray(S, float), eixo, 0)
    if fechado:
        meio = (9 * (S + np.roll(S, -1, 0)) - np.roll(S, 1, 0) - np.roll(S, -2, 0)) / 16
        T = np.stack([S, meio], 1).reshape(-1, *S.shape[1:])
    else:
        E = np.concatenate([2 * S[:1] - S[1:2], S, 2 * S[-1:] - S[-2:-1]])
        meio = (9 * (E[1:-2] + E[2:-1]) - E[:-3] - E[3:]) / 16
        T = np.empty((len(S) * 2 - 1, *S.shape[1:]))
        T[::2], T[1::2] = S, meio
    return np.moveaxis(T, 0, eixo)


class Alta(mk.MB):
    """O mesmo construtor, com voltas mais redondas e caixas chanfradas."""

    def loft(s, secs, m, close=True, caps=(True, True), smooth=False, uscale=1., vscale=1., M=None, bevel=0., mats=None, uvf=None, dobra=True):
        if smooth and close and not mats and dobra and len(secs[0]) < 26:
            secs = [[V3(p) for p in r] for r in dobrar([[p[:] for p in q] for q in secs], 1, True)]
        return super().loft(secs, m, close, caps, smooth, uscale, vscale, M, bevel, mats, uvf)

    def horn(s, P_, r0, r1, m, n=8, k=8, flat=1., M=None, smooth=True, roll=0., uvs=1., prof=None):
        return super().horn(P_, r0, r1, m, n if smooth else n + 2, max(3, round(k * 1.6)), flat, M, smooth, roll, uvs, prof)

    def wire(s, pts, r, m, n=8, closed=False, M=None, uvs=1.):
        pts = np.array([V3(p)[:] for p in pts])
        if 2 < len(pts) < 40:
            pts = dobrar(pts, 0, closed)
        T = np.roll(pts, -1, 0) - np.roll(pts, 1, 0)
        if not closed:
            T[0], T[-1] = pts[1] - pts[0], pts[-1] - pts[-2]
        secs, antes = [], None
        for p, d in zip(pts, T):
            d = V3(d).normalized()
            a = d.cross(V3((0, 0, 1))) if antes is None else antes - d * antes.dot(d)
            a = (d.orthogonal() if a.length < 1e-4 else a).normalized()
            antes, b_ = a, d.cross(a)
            secs.append([V3(p) + (a * math.cos(2 * math.pi * q / n) + b_ * math.sin(2 * math.pi * q / n)) * r for q in range(n)])
        if closed:
            secs.append(secs[0])
        return s.loft(secs, m, caps=(not closed, not closed), smooth=True, M=M, uscale=uvs, vscale=uvs, dobra=False)

    def box(s, c, d, m, bevel=.5, M=None, taper=(1, 1), uvs=1.):
        """Caixa com as doze quinas chanfradas."""
        h = np.array(d, float) / 2
        q = min(d) * .16
        M = M or Matrix()
        V, sinais = {}, [(x, y, z) for x in (-1, 1) for y in (-1, 1) for z in (-1, 1)]
        for g in sinais:
            for a in range(3):
                p = h - q
                p[a] = h[a]
                p = p * g
                t = (p[2] / h[2] + 1) / 2
                p[0] *= 1 + (taper[0] - 1) * t
                p[1] *= 1 + (taper[1] - 1) * t
                V[g, a] = p + np.array(c, float)
        B = {k: s.bm.verts.new(M @ V3(v)) for k, v in V.items()}

        def face(ks):
            p = np.array([V[k] for k in ks])
            n = np.cross(p[1] - p[0], p[2] - p[0])
            if n @ (p.mean(0) - np.array(c, float)) < 0:
                ks, p = ks[::-1], p[::-1]
            e = [i for i in range(3) if i != int(np.argmax(np.abs(n)))]
            s.face([B[k] for k in ks], m, [(t[e[0]] * uvs, t[e[1]] * uvs) for t in p], True)
        for a in range(3):
            o = [i for i in range(3) if i != a]
            for g in (-1, 1):
                k = [0, 0, 0]
                k[a] = g
                volta = []
                for u, v in ((-1, -1), (1, -1), (1, 1), (-1, 1)):
                    k[o[0]], k[o[1]] = u, v
                    volta.append((tuple(k), a))
                face(volta)
            for u in (-1, 1):
                for v in (-1, 1):
                    k = [0, 0, 0]
                    k[o[0]], k[o[1]] = u, v
                    k1, k2 = list(k), list(k)
                    k1[a], k2[a] = -1, 1
                    face([(tuple(k1), o[0]), (tuple(k2), o[0]), (tuple(k2), o[1]), (tuple(k1), o[1])])
        for g in sinais:
            face([(g, 0), (g, 1), (g, 2)])

    def malha(s, pontos, faces, m, uv=None, M=None, smooth=True, por_face=None):
        """Uma malha pronta. `m` é o material, ou uma lista com o de cada face em `por_face`."""
        M = M or Matrix()
        B = [s.bm.verts.new(M @ V3(p)) for p in pontos]
        for i, f in enumerate(faces):
            s.face([B[v] for v in f], m if por_face is None else m[por_face[i]], [tuple(uv[v]) for v in f] if uv is not None else [(pontos[v][0] + pontos[v][1], pontos[v][2]) for v in f], smooth)
        return B

    def grade(s, G, m, fechado=False, M=None, uv=None, avesso=False, smooth=True, mats=None):
        """Grade de pontos (linhas, colunas, 3) com UV em metros."""
        G = np.asarray(G, float)
        L, C = G.shape[:2]
        if uv is None:
            du = np.linalg.norm(np.diff(G, axis=1), axis=2).mean(0)
            dv = np.linalg.norm(np.diff(G, axis=0), axis=2).mean(1)
            uv = np.stack(np.meshgrid(np.concatenate([[0], np.cumsum(du)]), np.concatenate([[0], np.cumsum(dv)])), 2)
        M = M or Matrix()
        B = [[s.bm.verts.new(M @ V3(p)) for p in r] for r in G]
        for i in range(L - 1):
            for j in range(C if fechado else C - 1):
                k = (j + 1) % C
                fim = uv[i, 0, 0] + (uv[i, -1, 0] - uv[i, 0, 0]) * C / (C - 1) if k == 0 else None
                q = [(i, j), (i, k), (i + 1, k), (i + 1, j)]
                t = [(fim if fim is not None and c == 0 else uv[r, c, 0], uv[r, c, 1]) for r, c in q]
                if avesso:
                    q, t = q[::-1], t[::-1]
                s.face([B[r][c] for r, c in q], mats[i][j] if mats else m, t, smooth)
        return B

    def costura(s, A, B, m):
        """Fecha a borda entre duas grades abertas do mesmo tamanho."""
        L, C = len(A), len(A[0])
        volta = [(0, j) for j in range(C)] + [(i, C - 1) for i in range(1, L)] + [(L - 1, j) for j in range(C - 2, -1, -1)] + [(i, 0) for i in range(L - 2, 0, -1)]
        for (i, j), (k, l) in zip(volta, volta[1:] + volta[:1]):
            s.face([A[i][j], B[i][j], B[k][l], A[k][l]], m, [(0, 0), (.01, 0), (.01, .01), (0, .01)], True)


def para_fora(o):
    """Vira os pedaços que olham para dentro: ao orientar as faces o Blender erra nos abertos, e o jogo só desenha o lado da frente."""
    bm, vistas, viradas = bmesh.new(), set(), []
    bm.from_mesh(o.data)
    for primeira in bm.faces:
        if primeira.index in vistas:
            continue
        vistas.add(primeira.index)
        pilha, ilha = [primeira], []
        while pilha:
            f = pilha.pop()
            ilha.append(f)
            for vizinha in (g for e in f.edges for g in e.link_faces if g.index not in vistas):
                vistas.add(vizinha.index)
                pilha.append(vizinha)
        area = np.array([f.calc_area() for f in ilha])
        centro = np.array([f.calc_center_median()[:] for f in ilha])
        centro -= (centro * area[:, None]).sum(0) / max(area.sum(), 1e-12)
        fora = ((centro * np.array([f.normal[:] for f in ilha])).sum(1) * area).sum()
        aberta = any(e.is_boundary for f in ilha for e in f.edges)
        if fora < (-.05 * (np.linalg.norm(centro, axis=1) * area).sum() if aberta else 0):
            viradas += ilha
    if viradas:
        bmesh.ops.reverse_faces(bm, faces=viradas)
        bm.to_mesh(o.data)
        o.data.update()
    bm.free()


def _bater(o, angulo=35):
    """Antes das normais: a superfície ganha as mossas do martelo, do uso ou da fibra."""
    para_fora(o)
    me = o.data
    for p in me.polygons:
        p.use_smooth = True
    n = len(me.vertices)
    if n and me.materials:
        fino = np.array([MOSSA.get(m.name.split(".")[0][2:], 0) for m in me.materials])
        F = vetor(me.polygons, "material_index", 1, np.int32)
        total = vetor(me.polygons, "loop_total", 1, np.int32)
        v = vetor(me.loops, "vertex_index", 1, np.int32)
        a = np.zeros(n)
        a[v] = np.repeat(fino[F], total)
        co, no = vetor(me.vertices, "co", 3).astype(np.float64), vetor(me.vertices, "normal", 3)
        d = perlin(co, 22, 5) * .75 + perlin(co, 55, 6) * .4
        me.vertices.foreach_set("co", (co + no * (a * d)[:, None]).astype(np.float32).ravel())
        me.update()
    me.set_sharp_from_angle(angle=math.radians(angulo))
    m = o.modifiers.new("wn", "WEIGHTED_NORMAL")
    m.keep_sharp, m.weight = True, 60
    aplicar(o)


mk.shade, mk.apply = _bater, aplicar
gear.MB = classes.MB = Alta


# --- volumes: formas somadas e tiradas umas das outras -----------------------------------------------------------------------------
def elipse(Q, c, r):
    k = np.sqrt((((Q - np.array(c, np.float32)) / np.array(r, np.float32)) ** 2).sum(-1))
    return (k - 1) * min(r)


def capsula(Q, a, b, ra, rb=None):
    a, b = np.array(a, np.float32), np.array(b, np.float32)
    d = b - a
    t = np.clip(((Q - a) @ d) / max(float(d @ d), 1e-9), 0, 1)
    return np.linalg.norm(Q - a - t[..., None] * d, axis=-1) - (ra + ((rb if rb is not None else ra) - ra) * t)


def soma(a, b, k):
    h = np.clip(.5 + .5 * (b - a) / k, 0, 1)
    return b + (a - b) * h - k * h * (1 - h)


def tira(a, b, k):
    return -soma(-a, b, k)


def casco(campo, origem, passo, triangulos_=None, alisa=2):
    """A casca de um volume, em triângulos ou quadrados, reduzida ao número pedido."""
    g = openvdb.FloatGrid()
    g.copyFromArray(campo.astype(np.float32))
    pontos, quads = g.convertToQuads(isovalue=0.0)
    pontos = pontos * passo + np.array(origem)
    me = bpy.data.meshes.new("casco")
    me.from_pydata(pontos.tolist(), [], quads[:, ::-1].tolist())
    me.update()
    o = bpy.data.objects.new("casco", me)
    bpy.context.scene.collection.objects.link(o)
    if alisa:
        m = o.modifiers.new("s", "SMOOTH")
        m.factor, m.iterations = .5, alisa
    if triangulos_:
        m = o.modifiers.new("d", "DECIMATE")
        m.ratio, m.use_collapse_triangulate = min(1, triangulos_ / (len(quads) * 2)), True
    aplicar(o)
    bm = bmesh.new()
    bm.from_mesh(o.data)
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    P_, F = np.array([v.co[:] for v in bm.verts]), [[v.index for v in f.verts] for f in bm.faces]
    bm.free()
    bpy.data.objects.remove(o)
    return P_, F


_CRANIO = {}


def cranio_molde(mandibula, leve=False):
    """Crânio de frente para -Y, com a altura e a largura do que o jogo já usava."""
    if (mandibula, leve) in _CRANIO:
        return _CRANIO[mandibula, leve]
    passo = .0013
    eixos = [np.arange(-.004, .090, passo), np.arange(-.125, .108, passo), np.arange(-.150, .104, passo)]
    Q = np.stack(np.meshgrid(*eixos, indexing="ij"), -1).astype(np.float32)  # metade: a outra é o espelho
    x = Q[..., 0]
    E = lambda c, r: elipse(Q, c, r)
    C = lambda a, b, ra, rb=None: capsula(Q, a, b, ra, rb)
    # caixa: testa baixa, têmporas fundas e nuca comprida
    d = soma(E((0, .018, .028), (.071, .083, .064)), E((0, -.030, .020), (.058, .052, .054)), .020)
    d = soma(d, E((0, .062, .004), (.050, .040, .040)), .020)
    # face: arcada, maçãs, queixo de cima
    d = soma(d, C((.010, -.079, .020), (.050, -.062, .024), .0105, .0085), .010)
    d = soma(d, E((0, -.058, -.030), (.030, .034, .034)), .016)
    d = soma(d, E((0, -.066, -.058), (.031, .024, .018)), .012)
    d = soma(d, C((.030, -.066, -.030), (.058, -.044, -.026), .0110, .0085), .010)
    d = soma(d, C((.058, -.044, -.026), (.069, .004, -.020), .0062, .0058), .006)
    d = soma(d, C((.052, -.056, .018), (.057, -.047, -.024), .0068, .0068), .006)
    d = soma(d, C((0, -.082, .012), (0, -.086, -.012), .0085, .0062), .006)
    # órbitas, nariz, têmporas e o vão atrás das maçãs
    d = tira(d, E((.030, -.080, -.004), (.0195, .034, .0170)), .0050)
    d = tira(d, E((.027, -.052, -.004), (.0130, .030, .0120)), .0040)
    d = tira(d, E((.0062, -.092, -.034), (.0072, .026, .0150)), .0034)
    d = tira(d, E((.0100, -.092, -.043), (.0060, .024, .0065)), .0030)
    d = tira(d, E((.080, -.022, .004), (.0215, .034, .030)), .012)
    d = tira(d, E((.050, -.016, -.034), (.0110, .024, .018)), .006)
    d = tira(d, E((.026, -.094, -.050), (.0085, .012, .010)), .008)
    # raízes dos dentes marcadas na gengiva
    for i in range(6):
        a = .10 + i * .225
        d = soma(d, C((math.sin(a) * .0325, -.052 - math.cos(a) * .0355, -.058), (math.sin(a) * .0320, -.052 - math.cos(a) * .0350, -.074), .0040, .0046), .0030)
    d = tira(d, E((0, -.020, -.092), (.026, .046, .026)), .008)
    # dentes de cima: os caninos passam dos outros
    for i in range(6):
        a = .10 + i * .225
        cano = i == 2
        p = np.array([math.sin(a) * .0320, -.052 - math.cos(a) * .0355, -.076])
        d = np.minimum(d, C(p + (0, .002, .006), p + (0, .001, -.0185 if cano else -.0095), .0040 if cano else .0041, .0014 if cano else .0031))
    # rachaduras e pancadas
    trinca = np.stack([x * 1.0, Q[..., 1], Q[..., 2]], -1).reshape(-1, 3)
    risco = np.maximum(cristas(trinca, 24, 3), 0).reshape(x.shape)
    d = d + np.where(risco > .93, (risco - .93) * .045, 0) * (Q[..., 2] > .02)
    d = d + (perlin(trinca, 45, 8) * .0011).reshape(x.shape)
    if mandibula:
        # queixo com vãos entre os dentes, ramo que sobe até a articulação; a boca fica entreaberta
        Q = Q - np.array([0, 0, .009], np.float32)
        q = C((0, -.084, -.121), (.030, -.066, -.117), .0120, .0100)
        q = soma(q, C((.030, -.066, -.117), (.054, -.012, -.102), .0110, .0100), .006)
        q = soma(q, C((.054, -.012, -.102), (.0600, .006, -.044), .0125, .0075), .010)
        q = soma(q, E((0, -.092, -.127), (.018, .010, .012)), .008)
        for i in range(6):
            a = .09 + i * .22
            cano = i == 2
            p = np.array([math.sin(a) * .0310, -.050 - math.cos(a) * .0345, -.107])
            q = np.minimum(q, C(p + (0, 0, -.006), p + (0, -.001, .0150 if cano else .0085), .0040, .0013 if cano else .0029))
        q = q + (perlin(trinca, 45, 9) * .0010).reshape(x.shape)
        d = np.minimum(d, q)
    # as duas metades num campo só
    cheio = np.concatenate([d[:3:-1], d[3:]], 0)
    # a primeira coluna usada fica em x = 3*passo - .004 = 0
    P_, F = casco(np.clip(cheio, -.01, .01), (-(d.shape[0] - 4) * passo, eixos[1][0], eixos[2][0]), passo, (1500 if leve else 2500) if mandibula else (1200 if leve else 2000))
    dentes = (P_[:, 2] < -.0765) & (P_[:, 2] > -.102) & (P_[:, 1] < -.045)
    _CRANIO[mandibula, leve] = P_, F, [1 if dentes[f].all() else 0 for f in F]
    log("crânio", "com" if mandibula else "sem", "mandíbula:", len(F), "triângulos")
    return _CRANIO[mandibula, leve]


def caveira(b, M, s=1., m="ivory", horns=0., jaw=True, dark="black", res=.30):
    P_, F, qual = cranio_molde(jaw, res < .3)
    MM = M @ Matrix.Scale(s, 4)
    b.malha(P_, F, [P[m], P[DENTE if m == "ivory" else m]], M=MM, por_face=qual, uv=np.stack([P_[:, 0] * 1.4 + P_[:, 1] * .3, P_[:, 2] * 1.4], 1) * s)
    if horns:
        for sg in (1, -1):
            chifre(b, [(sg * .052, .004, .050), (sg * (.115 + .05 * horns), .02, .09 + .02 * horns), (sg * (.14 + .10 * horns), -.01, .20 * horns + .06), (sg * (.08 + .10 * horns), -.08, .30 * horns + .05)], .022, "black", M=MM, flat=.85)


def bezier(pts, t):
    Q = [np.outer(np.ones_like(t), p) for p in np.asarray(pts, float)]
    while len(Q) > 1:
        Q = [a + (b - a) * t[:, None] for a, b in zip(Q, Q[1:])]
    return Q[0]


def tubo_de(pts, raio, n, torce=0.0, achata=1.0):
    """Seções em volta de um caminho (k,3); raio (k,) ou (k,n)."""
    pts = np.asarray(pts, float)
    T = np.gradient(pts, axis=0)
    T /= np.linalg.norm(T, axis=1, keepdims=True) + 1e-12
    a = np.cross(T[0], (0, 1, 0) if abs(T[0][1]) < .9 else (1, 0, 0))
    a /= np.linalg.norm(a)
    ang = np.arange(n) * 2 * math.pi / n
    raio = np.asarray(raio, float)
    R = np.broadcast_to(raio.reshape(len(pts), -1) if raio.ndim else raio, (len(pts), n))
    S = np.empty((len(pts), n, 3))
    for i, (p, d) in enumerate(zip(pts, T)):
        a = a - d * (a @ d)
        a /= np.linalg.norm(a) + 1e-12
        c = np.cross(d, a)
        w = ang + torce * i / max(len(pts) - 1, 1)
        S[i] = p + (np.cos(w)[:, None] * a + np.sin(w)[:, None] * c * achata) * R[i][:, None]
    return S


def chifre(b, pts, r, m="black", M=None, n=14, k=30, flat=1., aneis=1.0, semente=0):
    """Chifre com anéis de crescimento, mais fundos perto da raiz, e a ponta lisa."""
    t = np.linspace(0, 1, k) ** .92
    L = np.linalg.norm(np.diff(bezier(pts, np.linspace(0, 1, 40)), axis=0), axis=1).sum()
    anel = np.abs(np.sin(t * L / (r * .55) * math.pi * .5 + semente)) ** .6
    ang = np.arange(n) * 2 * math.pi / n
    raio = (r * (1 - t) ** .78 + .0012)[:, None] * (1 - (.12 * aneis * (1 - t) * (1 - anel))[:, None]) * (1 + .05 * np.cos(ang * 3 + t[:, None] * 5))
    b.grade(np.concatenate([tubo_de(bezier(pts, t), raio, n, 1.2, flat), np.repeat(np.asarray(pts[-1], float)[None, None], n, 1)]), P[m], True, M)


# --- pano, tiras e correntes ----------------------------------------------------------------------------------------------------------
def pano(b, rows, m, th=.006):
    """Pano ou couro solto: dobras que se abrem para baixo e barra desfiada."""
    S = np.array([[V3(p)[:] for p in r] for r in rows])
    couro = m.name.split(".")[0] == "w_leather"
    area = np.linalg.norm(np.cross(np.diff(S, axis=1)[:-1], np.diff(S, axis=0)[:, :-1]), axis=2).sum()
    passo = max(.017, math.sqrt(area / (190 + 700 * min(area, 1))))
    for eixo in (0, 1):
        while np.linalg.norm(np.diff(S, axis=eixo), axis=2).mean() > passo * 1.35:
            S = dobrar(S, eixo, False)
    L, C = S.shape[:2]
    v = np.linspace(0, 1, L)[:, None]
    dv = np.gradient(S, axis=0)
    N = np.cross(np.gradient(S, axis=1), dv)
    N /= np.linalg.norm(N, axis=2, keepdims=True) + 1e-9
    larg = np.linalg.norm(S[:, -1] - S[:, 0], axis=1).mean()
    q = S.reshape(-1, 3)
    dobra = (perlin(q * np.array([1, 1, .22]), 30, 41) * .7 + perlin(q * np.array([1, 1, .35]), 75, 42) * .4).reshape(L, C)
    S = S + N * (dobra * (.0035 if couro else .0085) * min(1, larg / .10) * (.15 + .85 * v))[..., None]
    fio = perlin(np.stack([q[:, 0] + q[:, 1], q[:, 2] * 0 + 1, q[:, 2] * 0], 1), 110, 43).reshape(L, C)
    d = dv / (np.linalg.norm(dv, axis=2, keepdims=True) + 1e-9)
    S = S + d * (np.where(v > .93, 1.0, 0) * fio * (.004 if couro else .014) * min(1, larg / .08))[..., None]
    grosso = th * (1 - .5 * v ** 3)[..., None]
    A = b.grade(S, m)
    B = b.grade(S + N * grosso, m, avesso=True)
    b.costura(A, B, m)


def corrente(b, pts, r=.016, w=.0045, m="iron", drop=0.):
    """Elos de volta redonda, um deitado e outro em pé."""
    pts = np.array([V3(p)[:] for p in pts])
    L = np.concatenate([[0], np.cumsum(np.linalg.norm(np.diff(pts, axis=0), axis=1))])
    n = max(1, int(L[-1] / (r * 1.62)))
    a = np.arange(10) * 2 * math.pi / 10
    oval = np.stack([np.cos(a) * r * .55 + np.sign(np.cos(a)) * np.minimum(np.abs(np.cos(a)) * 3, 1) * r * .62, np.sin(a) * r * .66], 1)
    for k in range(n):
        q = (k + .5) / n * L[-1]
        c = V3([np.interp(q, L, pts[:, e]) for e in range(3)])
        i = min(int(np.searchsorted(L, q)), len(pts) - 1)
        d = V3(pts[i] - pts[i - 1]).normalized()
        c.z -= drop * math.sin(math.pi * q / L[-1])
        u = d.orthogonal().normalized()
        u = u if k % 2 else d.cross(u)
        elo = np.array([(c + d * x + u * y)[:] for x, y in oval])
        S = np.concatenate([tubo_de(np.concatenate([elo[-1:], elo, elo[:1]]), w, 4)[1:-1]])
        b.grade(np.concatenate([S, S[:1]]), P[m], True)


def prego(b, p, d, L, r=.0075, m="iron", bend=0.):
    """Prego forjado: haste quadrada torta e cabeça batida em quatro facetas."""
    d = V3(d).normalized()
    u = d.orthogonal().normalized()
    q = V3(p)
    t = np.linspace(0, 1, 5)
    cam = np.array([(q + d * (-.015 + (L + .015) * x) + u * bend * L * x ** 1.6)[:] for x in t])
    b.grade(np.concatenate([tubo_de(cam, r * 1.15 * (1 - t) ** .7 + .0005, 4, .5), np.repeat(cam[-1:][None], 4, 1)]), P[m], True, smooth=False)
    b.lathe([(r * 1.8, -.003), (r * 2.15, .003), (r * .9, .0085)], P[m], n=5, M=TR(q) @ d.to_track_quat("Z", "Y").to_matrix().to_4x4(), smooth=False)


# --- armas: o eixo Z sobe da empunhadura, com a mão na origem -----------------------------------------------------------------------------
def madeira(b, eixo, z0, z1, raio, m="wood", n=26, passo=.013, semente=0, bruta=1.0, tampa=True, M=None):
    """Tronco ou cabo entalhado: veios fundos ao comprido, nós e lascas."""
    Z = np.linspace(z0, z1, max(4, int((z1 - z0) / passo)))
    ang = np.arange(n) * 2 * math.pi / n
    A, ZZ = np.meshgrid(ang, Z)
    R = np.array([[raio(z, a) for a in ang] for z in Z])
    q = np.stack([np.cos(A) * R, np.sin(A) * R, ZZ], 2).reshape(-1, 3) + semente * .37
    veio = np.maximum(cristas(q * np.array([1, 1, .12]), 30, semente + 1), 0).reshape(R.shape)
    fenda = np.maximum(cristas(q * np.array([1, 1, .10]), 11, semente + 2), 0).reshape(R.shape)
    lasca = np.maximum(perlin(q * np.array([1, 1, .5]), 16, semente + 3), 0).reshape(R.shape)
    R = R * (1 - bruta * (.10 * veio ** 3 + .20 * np.where(fenda > .80, (fenda - .80) * 4, 0) + .10 * np.where(lasca > .38, (lasca - .38) * 2.5, 0)))
    c = np.array([eixo(z)[:] for z in Z])
    G = np.stack([c[:, None, 0] + np.cos(A) * R, c[:, None, 1] + np.sin(A) * R, np.repeat(c[:, 2:3], n, 1)], 2)
    if tampa:
        for r, dz in ((.86, .35), (.55, .55), (.0, .60)):
            G = np.concatenate([G, (c[-1] + (G[len(Z) - 1] - c[-1]) * r + np.array([0, 0, dz * R[-1].mean() * .35]))[None]])
        G = np.concatenate([c[:1][None].repeat(n, 1) - np.array([0, 0, R[0].mean() * .2]), G])
    b.grade(G, P[m], True, M)


def empunhadura(b, eixo, z0, z1, raio, voltas, m="leather", y=1.0):
    """Tira de couro enrolada em espiral, com a ponta amarrada."""
    k = voltas * 8
    t = np.linspace(0, 1, k)
    n = 12
    ang = np.arange(n) * 2 * math.pi / n
    R = np.array([[raio(z0 + (z1 - z0) * u, a) for a in ang] for u in t])
    fase = (t[:, None] * voltas + ang[None] / (2 * math.pi)) % 1
    R = R + .0022 + .0034 * np.minimum(1, 5 * np.minimum(fase, 1 - fase)) ** .6
    c = np.array([eixo(z0 + (z1 - z0) * u)[:] for u in t])
    G = np.stack([c[:, None, 0] + np.cos(ang) * R, c[:, None, 1] + np.sin(ang) * R * y, np.repeat(c[:, 2:3], n, 1)], 2)
    b.grade(G, P[m], True)
    for z in (z0, z1):
        b.wire([V3(eixo(z)) + V3((math.cos(a) * (raio(z, a) + .004), math.sin(a) * (raio(z, a) + .004) * y, 0)) for a in np.arange(12) * math.pi / 6], .0034, P["rope"], n=5, closed=True)


def clava(b, L=1.30, r0=.030, r1=.105, nails=34, seed=3, bands=2, chain_=False, sk=False):
    """Tronco bruto com cintas de ferro, pregos forjados e, na do chefe, corrente e crânio."""
    rg = random.Random(seed)
    ph = [rg.uniform(0, 6.28) for _ in range(6)]
    nos = [(rg.uniform(.40, L * .9), rg.uniform(0, 6.28)) for _ in range(6)]
    ax = lambda z: V3((.018 * math.sin(z * 3.1 + ph[3]), .014 * math.sin(z * 2.3 + ph[4]), z))
    S = lambda x, a, c: float(suave(np.float64(x), a, c))

    def rad(z, a):
        r = r0 * (1 + .25 * (1 - S(z, -.27, -.22))) + (r1 - r0) * S(z, .20, L * .70) * (1 - .30 * S(z, L * .88, L))
        r *= 1 + .06 * math.sin(3 * a + ph[0] + z * 2) + .045 * math.sin(5 * a + ph[1] - z * 5)
        return r + sum(.30 * r * math.exp(-((z - kz) / .045) ** 2 - (math.remainder(a - ka, 6.2832) / .45) ** 2) * (1 - .8 * math.exp(-((z - kz) / .016) ** 2 - (math.remainder(a - ka, 6.2832) / .17) ** 2)) for kz, ka in nos if z > .35)
    madeira(b, ax, -.30, L, rad, n=24, passo=.025, semente=seed)
    empunhadura(b, ax, -.21, .16, rad, 9)
    cintas = [L * (.60 + .27 * k) for k in range(bands)]
    for z in cintas:
        n = 26
        ang = np.arange(n) * 2 * math.pi / n
        anel = lambda dz, o: [(ax(z + dz) + V3((math.cos(a), math.sin(a), 0)) * (rad(z + dz, a) * .985 + o))[:] for a in ang]
        b.grade([anel(-.036, -.004), anel(-.035, .010), anel(-.024, .0125), anel(-.020, .0092), anel(.020, .0092), anel(.024, .0125), anel(.035, .010), anel(.036, -.004)], P["iron"], True)
        for i in range(7):
            a = 2 * math.pi * i / 7 + .2
            d = V3((math.cos(a), math.sin(a), 0))
            b.lathe([(.013, 0), (.0110, .006), (.002, .0105)], P["steel"], n=4, M=TR(ax(z) + d * (rad(z, a) * .985 + .008)) @ d.to_track_quat("Z", "Y").to_matrix().to_4x4())
    for i in range(nails):
        t = (i + .5) / nails
        z, a = L * (.47 + .50 * t), i * 2.39996 + rg.uniform(-.3, .3)
        if any(abs(z - c) < .045 for c in cintas):
            z += .075 * (1 if i % 2 else -1)
        z = min(z, L * .985)
        d = V3((math.cos(a), math.sin(a), 0))
        prego(b, ax(z) + d * rad(z, a) * .97, V3((d.x, d.y, rg.uniform(-.10, .35))), rg.uniform(.070, .125) * (r1 / .105), .0084 * (r1 / .105) ** .6, "steel" if i % 4 == 0 else "iron", rg.uniform(-.35, .35))
    for i in range(3):
        a = 2.1 * i + .4
        prego(b, ax(L) + V3((math.cos(a) * .03, math.sin(a) * .03, -.004)), (math.cos(a) * .35, math.sin(a) * .35, 1), .12 * (r1 / .105), .0095, "iron")
    if chain_:
        corrente(b, [ax(z) + V3((math.cos(z * 17), math.sin(z * 17), 0)) * (rad(z, z * 17) + .017) for z in [L * (.42 + .52 * i / 90) for i in range(91)]], .025 * (r1 / .12), .0070, "steel")
    if sk:
        caveira(b, TR(ax(L * .46) + V3((0, -r1 * .80, 0))) @ RO(-14, "X"), 1.05)


def lamina(b, z0, L, largura, grossura, rg, curva_=None, dentes=.0, gume=.70, sangria=.30, n=44, m="iron", M=None, dois=True):
    """Lâmina forjada: sangria no meio, chanfro até o gume e o fio mordido. `largura(t)` é a meia largura."""
    t = np.linspace(0, 1, n)
    w = np.array([largura(x) for x in t])
    desvio = np.array([curva_(x) for x in t]) if curva_ else np.zeros(n)
    ruido = lambda s_: perlin(np.stack([t * 1.0, t * 0 + s_, t * 0], 1), 26, 7)
    mordida = lambda s_: np.maximum(ruido(s_ + rg.random() * 9) - .22, 0) * dentes * np.minimum(1, (1 - t) * 6)
    e = grossura * (1 - t * .55) * np.minimum(1, (1 - t) * 9 + .06)
    wa, wb = np.maximum(w - mordida(3.1), .0004), np.maximum((w if dois else w * .55) - (mordida(7.7) if dois else 0), .0004)
    # de um gume ao outro, pela face de cima e de volta pela de baixo
    cols = [(1, 0, 1), (gume, .74, 1), (gume - .04, .84, 0), (sangria + .05, 1, 0), (sangria - .04, .62, 0), (0, .55, 0)]
    G = []
    for lado, larg in ((1, wa), (-1, wb)):
        q = [np.stack([desvio + lado * larg * f, e * y, z0 + L * t], 1) for f, y, _ in cols]
        G.append(q if lado > 0 else q[::-1][1:])
    cima = np.stack(G[0] + G[1], 1)
    mats = [P["edge"]] + [P[m]] * (cima.shape[1] - 3) + [P["edge" if dois else m]]
    linhas = [mats] * (n - 1)
    b.grade(cima, P[m], M=M, mats=linhas)
    b.grade(cima * np.array([1, -1, 1]), P[m], M=M, avesso=True, mats=linhas)


def adaga(b, L=.36, seed=1):
    rg = random.Random(seed)
    empunhadura(b, lambda z: V3((0, 0, z)), -.070, .052, lambda z, a: .0118, 7)
    b.lathe([(.004, -.104), (.013, -.101), (.0205, -.090), (.0185, -.078), (.0125, -.070)], P["iron"], n=8)
    for sg in (1, -1):
        b.horn([(0, 0, .060), (sg * .030, 0, .058), (sg * .046, 0, .067), (sg * .050, 0, .078)], .0088, .0045, P["iron"], n=6, k=6, flat=1.15)
    b.box((0, 0, .061), (.036, .024, .016), P["iron"], .3)
    lamina(b, .066, L, lambda t: float(np.interp(t, (0, .10, .30, .5, .75, .92, 1), (.017, .0215, .0265, .0225, .0205, .0115, .0004))), .0052, rg, lambda t: .05 * t * t * L, .030)


def lanca(b, L=1.75, seed=2):
    rg = random.Random(seed)
    z0, e = -L * .42, L * .58
    ax = lambda z: V3((.010 * math.sin(z * 4), .008 * math.sin(z * 5.3 + 1), z))
    madeira(b, ax, z0, e, lambda z, a: .0140 * (1 + .06 * math.sin(3 * a + z * 9)), n=12, passo=.030, semente=seed, bruta=.8)
    empunhadura(b, ax, -.10, .08, lambda z, a: .0140, 8)
    for k in range(7):
        b.wire([ax(e - .105 + .013 * k) + V3((math.cos(a), math.sin(a), .1 * a / 6.28)) * .0178 for a in [2 * math.pi * i / 9 for i in range(9)]], .0048, P["rope"], n=5, closed=True)
    b.lathe([(.0170, -.045), (.0190, -.040), (.0175, .02), (.0120, .05)], P["iron"], n=9, M=TR(V3((ax(e).x, ax(e).y, e - .012))))
    M = TR(V3((ax(e).x, ax(e).y, 0)))
    lamina(b, e - .010, .33, lambda t: float(np.interp(t, (0, .06, .16, .28, .55, .85, 1), (.012, .020, .041, .047, .031, .0145, .0004))), .0076, rg, dentes=.045, n=40, M=M)
    for sg in (1, -1):
        b.horn([(ax(e).x + sg * .012, 0, e + .0), (ax(e).x + sg * .055, 0, e + .012), (ax(e).x + sg * .072, 0, e - .052)], .0098, .001, P["iron"], n=6, k=6)
    b.lathe([(.0135, -.07), (.0165, -.055), (.0165, .01), (.0145, .02)], P["iron"], n=8, M=TR(ax(z0) + V3((0, 0, .02))))
    for k in range(5):
        a = rg.uniform(0, 6.28)
        pano(b, [[ax(e - .11) + V3((math.cos(a) * .017 + (i - 1) * .011, math.sin(a) * .017, -.045 * j - .01 * (i % 2) * (j == 3))) for i in range(3)] for j in range(4)], P["red"], .002)
    for sg in (1, -1):
        chifre(b, [ax(e - .10) + V3((sg * .016, 0, 0)), ax(e - .13) + V3((sg * .030, -.012, 0)), ax(e - .19) + V3((sg * .020, -.016, 0))], .0065, DENTE, n=7, k=8, aneis=0)


def machado(b, L=.62, s=1., seed=5, nails=True):
    """Machado barbado: lâmina grossa no olho, chanfro largo e fio mordido."""
    rg = random.Random(seed)
    raio = lambda z, a: float(np.interp(z, (-.17, -.14, 0, .2, .4, L), (.0245, .0250, .0190, .0185, .0205, .0215))) * (1 - .16 * abs(math.sin(a)))
    ax = lambda z: V3((.006 * math.sin(z * 5 + seed), 0, z))
    madeira(b, ax, -.17, L, raio, n=14, passo=.022, semente=seed, bruta=.7)
    empunhadura(b, ax, -.125, .10, raio, 8, y=.9)
    h = L - .065
    b.box((0, 0, h), (.074, .050, .118), P["iron"], .3)
    b.box((.006, 0, h), (.090, .036, .086), P["iron"], .3)
    for z in (-.075, .070):
        b.box((0, 0, h + z), (.056, .054, .016), P["steel"], .3)
    # lâmina: t corre pelo fio, f vai do olho ao fio
    t = np.linspace(0, 1, 40)
    a = -1.05 + 2.15 * t
    morde = np.maximum(perlin(np.stack([t, t * 0 + seed, t * 0], 1), 17, 5) - .20, 0) * .075
    X = .05 + .155 * s * np.cos(a * .72) - .02 * suave(.25 - t, 0, .12) - morde
    Z = h + .165 * s * np.sin(a) - .055 * (1 - t) ** 2
    f = np.array([0, .10, .30, .50, .60, .66, .72, .90, 1.0])
    y = np.array([.0185, .0160, .0110, .0098, .0086, .0098, .0088, .0034, .0004])
    x0, zc = .034, h
    G = np.stack([x0 + (X[:, None] - x0) * f, np.repeat(y[None], 40, 0), zc + (Z[:, None] - zc) * (.36 + .64 * f ** 1.15)], 2)
    G[..., 1] *= 1 - .35 * np.abs(t[:, None] * 2 - 1) ** 3 * f
    mats = [[P["iron"]] * 6 + [P["edge"]] * 2] * 39
    A = b.grade(G, P["iron"], mats=mats, avesso=True)
    B = b.grade(G * np.array([1, -1, 1]), P["iron"], mats=mats)
    b.costura(A, B, P["iron"])
    chifre(b, [(-.028, 0, h), (-.10 * s, 0, h + .012), (-.175 * s, 0, h - .05)], .026, "iron", n=8, k=10, flat=.72, aneis=0)
    if nails:
        for k in range(3):
            for sg in (1, -1):
                prego(b, (.0, sg * .017, h - .12 - .05 * k), (rg.uniform(-.4, .4), sg, .1), .055, .0062)
    for sg in (1, -1):
        b.box((0, sg * .0195, h - .15), (.018, .004, .20), P["iron"], .2)


def cajado(b, L=1.45):
    """Raiz torcida que prende a gema entre os galhos, com crânio, correntes e penas."""
    ax = lambda z: V3((.030 * math.sin(z * 4.2 + 1), .022 * math.sin(z * 5.1), z))
    z0, z1 = -.60, -.60 + L
    madeira(b, ax, z0, z1, lambda z, a: .0185 * (1 + .16 * math.sin(3 * a + z * 11) + .12 * math.sin(z * 23)), n=13, passo=.023, semente=4)
    empunhadura(b, ax, -.09, .10, lambda z, a: .0195, 8, "rope")
    e = ax(z1)
    t = np.linspace(0, 1, 18)
    for k in range(3):  # raízes finas que sobem enroladas
        z = z0 + .1 + (L - .16) * t
        b.grade(tubo_de([(ax(q) + V3((math.cos(q * 9 + k * 2.1), math.sin(q * 9 + k * 2.1), 0)) * .0195)[:] for q in z], .0052 * (1 - .4 * t) + .001, 6), P["wood"], True)
    for k in range(5):
        a = k * 1.2566
        d = V3((math.cos(a), math.sin(a), 0))
        cam = bezier([(e - V3((0, 0, .07)) + d * .006)[:], (e + d * .10 + V3((0, 0, .02)))[:], (e + d * .11 + V3((0, 0, .14)))[:], (e + d * .022 + V3((0, 0, .225)))[:]], t)
        nn = 9
        r = (.0145 * (1 - t) ** .6 + .0022)[:, None] * (1 + .16 * np.sin(np.arange(nn) * 2 + t[:, None] * 14))
        b.grade(np.concatenate([tubo_de(cam, r, nn, 2.0), cam[-1:][None].repeat(nn, 1)]), P["wood"], True)
    b.loft([[e + V3((math.cos(a) * r, math.sin(a) * r, z)) for a in [2 * math.pi * i / 6 + q for i in range(6)]] for z, r, q in ((.015, .002, 0), (.050, .030, .15), (.085, .042, .25), (.130, .036, .35), (.200, .002, .45))], P["gem"], smooth=False)
    caveira(b, TR(e + V3((.0, -.045, -.13))) @ RO(-10, "X"), .72)
    for sg in (1, -1):
        corrente(b, [e + V3((sg * .03, 0, -.02)), e + V3((sg * .07, 0, -.16)), e + V3((sg * .065, .01, -.26))], .010, .0030, "iron")
        chifre(b, [e + V3((sg * .065, .01, -.262)), e + V3((sg * .072, .002, -.292)), e + V3((sg * .060, -.004, -.325))], .0085, DENTE, n=7, k=8, aneis=0)
    for k in range(8):
        a = k * .8
        p = e + V3((math.cos(a) * .03, math.sin(a) * .03, -.21))
        pena(b, [p, p + V3((math.cos(a) * .03, math.sin(a) * .03, -.09)), p + V3((math.cos(a) * .035, math.sin(a) * .035, -.20))], .017, "black" if k % 2 else "red")


def pena(b, pts, largura, m="black", M=None):
    """Pena: haste clara e duas barbas inclinadas, com falhas."""
    t = np.linspace(0, 1, 11)
    c = bezier([V3(p)[:] for p in pts], t)
    T = np.gradient(c, axis=0)
    T /= np.linalg.norm(T, axis=1, keepdims=True)
    lado = np.cross(T, (0, 1, 0))
    n = np.linalg.norm(lado, axis=1, keepdims=True)
    lado = np.where(n > .2, lado / np.maximum(n, 1e-6), np.array([[1.0, 0, 0]]))
    cima = np.cross(lado, T)
    w = largura * np.sin(np.clip(t * 1.08 + .10, 0, 1) * math.pi) ** .55 * (1 + .22 * np.sin(t * 40))
    w[-1] = .0004
    G = np.stack([c - lado * w[:, None] - cima * (w * .30)[:, None], c - lado * (w * .5)[:, None] - cima * (w * .06)[:, None], c + cima * .0012, c + lado * (w * .5)[:, None] - cima * (w * .06)[:, None], c + lado * w[:, None] - cima * (w * .30)[:, None]], 1)
    A = b.grade(G, P[m], M=M)
    B = b.grade(G - cima[:, None] * .0016, P[m], M=M, avesso=True)
    b.costura(A, B, P[m])
    b.grade(tubo_de(c + cima * .0014, .0015 * (1 - t) + .0004, 4), P[DENTE], True, M)


for modulo in (gear, classes):
    for nome, minha in dict(cloth=pano, chain=corrente, skull=caveira, nail=prego, club=clava, dagger=adaga, spear=lanca, axe=machado, staff_shaman=cajado).items():
        setattr(modulo, nome, minha)
