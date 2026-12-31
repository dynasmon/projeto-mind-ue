"""Armas do herói em alta: as três espadas, as pistolas gêmeas, a cápsula e o cajado do eclipse.

    blender -b --factory-startup -P Scripts/blender/armas.py -- armas|cajado [foto <pasta>]

Os nomes, as medidas, o ponto da pega, as runas e as gemas são os de fontes/kit/build_weapons.py e fontes/monsters/build_magic.py: os golpes,
os rastros e a mão do herói contam com eles. O que muda é a forja: fio com chanfro, face cavada, canal das runas com friso, chifres com anéis,
gemas lapidadas em garras, couro enrolado com fio de ouro e, nas pistolas, cortes de verdade no ferrolho."""
import json
import os
import struct
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from ferraria import *

NOVA = f"{FEITO}/personagens"
ORIGINAIS = f"{FONTES}/godot/assets/weapons"
RUNAS = 16  # a imagem das runas é 16 vezes mais comprida do que alta
# aqui o aço é polido: quase sem marca de martelo
MOSSA.update(steel=.00012, edge=0, dark=.00035, gold=.0001, leather=.0004, gem=0, runes=0, wood=.0003, ivory=0, chrome=0, black=0, rope=.0002, iron=.0004, red=.00008)
FEITAS = {}


def arma(f):
    FEITAS[f.__name__] = f
    return f


# --- usinagem: blocos cortados uns pelos outros, com as quinas chanfradas ----------------------------------------------------------------
def _objeto(bm, nome, m):
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    me = bpy.data.meshes.new(nome)
    bm.to_mesh(me)
    bm.free()
    me.materials.append(P[m])
    o = bpy.data.objects.new(nome, me)
    bpy.context.scene.collection.objects.link(o)
    return o


def recorte(contorno, a, b, m, eixo="y"):
    """Chapa: um contorno no plano dos outros dois eixos, de `a` até `b` no eixo dado."""
    i = "xyz".index(eixo)
    por = lambda p, q: [*p[:i], q, *p[i:]]
    bm = bmesh.new()
    V = [[bm.verts.new(por(list(p), q)) for p in contorno] for q in (a, b)]
    bm.faces.new(V[0][::-1])
    bm.faces.new(V[1])
    n = len(contorno)
    for k in range(n):
        bm.faces.new((V[0][k], V[0][(k + 1) % n], V[1][(k + 1) % n], V[1][k]))
    return _objeto(bm, "recorte", m)


def bloco(c, d, m, giro=None):
    bm = bmesh.new()
    bmesh.ops.create_cube(bm, size=1, matrix=TR(c) @ (giro or Matrix()) @ Matrix.Diagonal((*d, 1)))
    return _objeto(bm, "bloco", m)


def pino(p, q, r, m, n=20, r1=None):
    p, q = V3(p), V3(q)
    d = q - p
    bm = bmesh.new()
    bmesh.ops.create_cone(bm, cap_ends=True, segments=n, radius1=r, radius2=r if r1 is None else r1, depth=d.length, matrix=TR((p + q) / 2) @ d.to_track_quat("Z", "Y").to_matrix().to_4x4())
    return _objeto(bm, "pino", m)


def _conta(a, b, qual):
    m = a.modifiers.new("c", "BOOLEAN")
    m.operation, m.solver, m.object, m.material_mode = qual, "EXACT", b, "TRANSFER"
    aplicar(a)
    bpy.data.objects.remove(b)
    return a


def tirar(a, *bs):
    for b in bs:
        _conta(a, b, "DIFFERENCE")
    return a


def unir(a, *bs):
    for b in bs:
        _conta(a, b, "UNION")
    return a


def usinar(o, chanfro=.0007, voltas=1, angulo=28, M=None):
    """Quinas chanfradas, normais pesadas pela área e UV em metros pela face mais virada para cada eixo."""
    if M:
        o.data.transform(M)
    bm = bmesh.new()
    bm.from_mesh(o.data)
    bmesh.ops.dissolve_limit(bm, angle_limit=math.radians(1), verts=bm.verts, edges=bm.edges, delimit={"MATERIAL"})
    bmesh.ops.remove_doubles(bm, verts=bm.verts, dist=1e-5)
    bm.to_mesh(o.data)
    bm.free()
    if chanfro:
        m = o.modifiers.new("b", "BEVEL")
        m.width, m.segments, m.limit_method, m.angle_limit, m.use_clamp_overlap, m.miter_outer = chanfro, voltas, "ANGLE", math.radians(angulo), True, "MITER_ARC"
    m = o.modifiers.new("t", "TRIANGULATE")
    m.min_vertices = 5
    aplicar(o)
    _normais(o, 40)
    me = o.data
    uv = me.uv_layers.get("UVMap") or me.uv_layers.new(name="UVMap")
    n = np.abs(vetor(me.polygons, "normal", 3)).argmax(1)
    total = vetor(me.polygons, "loop_total", 1, np.int32)
    q = vetor(me.vertices, "co", 3)[vetor(me.loops, "vertex_index", 1, np.int32)]
    e = np.repeat(n, total)
    uv.data.foreach_set("uv", np.stack([np.where(e == 0, q[:, 1], q[:, 0]), np.where(e == 2, q[:, 1], q[:, 2])], 1).astype(np.float32).ravel())
    return o


def _normais(o, angulo):
    for p in o.data.polygons:
        p.use_smooth = True
    o.data.set_sharp_from_angle(angle=math.radians(angulo))
    m = o.modifiers.new("wn", "WEIGHTED_NORMAL")
    m.keep_sharp, m.weight = True, 60
    aplicar(o)


# --- lâminas ----------------------------------------------------------------------------------------------------------------------------
def pontos_de(*trechos):
    """Alturas das seções: (de, até, quantas)."""
    return np.concatenate([np.linspace(a, b, n, endpoint=False) for a, b, n in trechos] + [[trechos[-1][1]]])


def mordidas(rg, z0, z1, n, fundo, largo):
    """Dentes que os golpes abriram no fio: altura, fundura e largura."""
    return [(rg.uniform(z0, z1), fundo * (.25 + .75 * rg.random() ** 2), rg.uniform(*largo)) for _ in range(n)]


def morder(Z, dentes):
    q = np.zeros(len(Z))
    for z, f, l in dentes:
        q = np.maximum(q, f * np.clip(1 - np.where(Z < z, (z - Z) / (.35 * l), (Z - z) / (.65 * l)), 0, 1))
    return q


def alturas(zs, *dentes):
    q = sorted([*zs, *(z + d * l for lista in dentes for z, _, l in lista for d in (-.35, 0, .65))])
    fica = [q[0]]
    for z in q[1:]:
        if z - fica[-1] > .0012:
            fica.append(z)
    fica[-1] = q[-1]
    return np.array(fica)


def tabela(*pares):
    x, y = zip(*pares)
    return lambda z: np.interp(z, x, y)


def folha(b, zs, W, H, canal, chanfro, dentes, cego, cava=.12, runa=None):
    """Lâmina de dois gumes: fio, chanfro polido, face cavada, friso e o canal das runas, que acaba em ogiva.

    `canal`: onde começa e acaba, meia largura e quanto da grossura ele tira. `cego`: até onde o aço não tem fio."""
    z0, z1, largo, fundo = canal
    ponta = largo * 2.6 * np.array([0, .11, .28, .5, .75, 1])
    Z = alturas([*zs, *(z0 + ponta), *(z1 - ponta)], *dentes)
    w, t = W(Z), H(Z)
    u = np.clip(np.minimum(Z - z0, z1 - Z) / (largo * 2.6), 0, 1)
    c = np.maximum(largo * np.sqrt(1 - (1 - u) ** 2), .0001)
    f = t * fundo * suave(u, 0, .35)
    k = 1 - suave(Z, cego[0], cego[1])
    a = np.minimum(1, np.maximum(w * chanfro - c, .0005) / .014)
    P_ = P["runes"], P["dark"], P["steel"], P["edge"]
    meias = {}
    for face in (1, -1):
        for sg, d in ((1, dentes[0]), (-1, dentes[1])):
            e = w - morder(Z, d)
            o = np.minimum(w * chanfro, e - .0004 * a)
            fio = np.minimum(.0021, w * .11)
            cols = [(e, 0 * t + 1e-9), (e - fio * (1 - k), t * (.20 * (1 - k) + .70 * k)), (o + .0002, t * .93), (o - .0016 * a, t), ((o + c) / 2 + .002 * a, t * (1 - cava * a)), (c + .0056 * a, t * .985), (c + .0042 * a, t + .0006 * a), (c + .0030 * a, t + .0006 * a), (c + .0012 * a, t - f * .72), (c, t - f)]
            G = np.stack([np.stack([sg * x, face * y, Z], 1) for x, y in cols], 1)
            linhas = [[P_[3], P_[3], P_[2], P_[2], P_[2], P_[2], P_[2], P_[1 if u[i] + u[i + 1] > 0 else 2], P_[1 if u[i] + u[i + 1] > 0 else 2]] for i in range(len(Z) - 1)]
            meias[face, sg] = b.grade(G, P_[2], mats=linhas, avesso=face * sg < 0)
        # o fundo do canal, com a imagem das runas cortada e não espremida nas pontas
        L = runa or RUNAS * largo * 2
        G = np.stack([np.stack([sg * c, face * (t - f), Z], 1) for sg in (1, -1)], 1)
        uv = np.stack([np.stack([Z / L * face, .5 - sg * .5 * c / largo], 1) for sg in (1, -1)], 1)
        b.grade(G, P_[0], uv=uv, avesso=face < 0, mats=[[P_[0] if u[i] + u[i + 1] > 0 else P_[2]] for i in range(len(Z) - 1)])
    return Z


def ogiva(b, z0, L, largo, H, m="dark", aro="gold", sobra=.0016):
    """Chapa em arco gótico que veste a raiz da lâmina, com aro e um trifólio em relevo."""
    t = np.linspace(0, 1, 9)
    a = largo * np.sqrt(np.clip(1 - t ** 1.9, 0, 1))
    z = z0 + L * t
    for face in (1, -1):
        y = H(z) + sobra
        G = np.stack([np.stack([a * x, face * (y + .0010 * (1 - x * x)), z], 1) for x in np.linspace(-1, 1, 7)], 1)
        b.grade(G, P[m], avesso=face > 0)
        volta = [(-a[i], face * (y[i] - .0002), z[i]) for i in range(9)] + [(a[i], face * (y[i] - .0002), z[i]) for i in range(7, -1, -1)]
        b.wire(volta, .0014, P[aro], n=6)
        c = z0 + L * .40
        r = largo * .24
        for k in range(3):
            q = math.pi / 2 + k * 2 * math.pi / 3
            b.wire([(math.cos(q) * r + math.cos(x) * r * .82, face * (H(c) + sobra + .0011), c + math.sin(q) * r + math.sin(x) * r * .82) for x in np.arange(10) * math.pi / 5], .0008, P[aro], n=4, closed=True)


# --- guardas, cabos e gemas ---------------------------------------------------------------------------------------------------------------
def moldura(b, hx, hy, perfil, m, e=5, n=32, M=None, tampa=(False, False)):
    """Moldura em volta de um bloco de cantos redondos. `perfil`: quanto passa do bloco e em que altura."""
    q = np.arange(n) * 2 * math.pi / n + math.pi / n
    c, s = np.cos(q), np.sin(q)
    c, s = np.sign(c) * np.abs(c) ** (2 / e), np.sign(s) * np.abs(s) ** (2 / e)
    G = [np.stack([c * (hx + o), s * (hy + o), c * 0 + z], 1) for o, z in perfil]
    G = ([G[0] * (1e-4, 1e-4, 1)] if tampa[0] else []) + G + ([G[-1] * (1e-4, 1e-4, 1)] if tampa[1] else [])
    b.grade(np.array(G), P[m], True, M)


def anel(b, z, r, m="gold", h=.006, achata=1.0, n=28, alto=.0026):
    """Virola de dois cordões com um sulco no meio."""
    perfil = ((-.0006, -h), (alto * .8, -h * .92), (alto, -h * .55), (alto * .35, -h * .22), (alto * .35, h * .22), (alto, h * .55), (alto * .8, h * .92), (-.0006, h))
    b.lathe([(r + o, z + dz) for o, dz in perfil], P[m], n=n, M=Matrix.Diagonal((1, achata, 1, 1)), caps=(False, False))


def cabo(b, z0, z1, r0, r1, passo, m="leather", fio="gold", n=16, achata=.82, eixo=lambda z: (0 * z, 0 * z)):
    """Tira de couro em espiral, cada volta montada na de baixo, com um fio torcido correndo na emenda.

    As fileiras da malha seguem a própria espiral: a emenda é uma quina limpa e não uma escada."""
    fases, relevo = (0, .06, .35, .75, .985), (0, .0017, .0021, .0013, .0002)
    k, voltas = len(fases), int(math.ceil(abs(z1 - z0) / passo)) + 1
    s = -1 if z1 < z0 else 1
    ang = np.arange(n) * 2 * math.pi / n
    volta = (np.arange(voltas)[:, None] + np.array(fases)[None]).ravel()[:, None] + ang[None] / (2 * math.pi) - 1  # em voltas, desde z0
    z = np.clip(z0 + s * passo * volta, min(z0, z1), max(z0, z1))
    R = r0 + (r1 - r0) * (z - z0) / (z1 - z0) + np.tile(relevo, voltas)[:, None]
    ex, ey = eixo(z)
    V = np.stack([ex + np.cos(ang) * R, ey + np.sin(ang) * R * achata, z], 2).reshape(-1, 3)
    uv = np.stack([volta * passo, ang[None] * r0 + volta * 0], 2).reshape(-1, 2)
    F = [(i, i + 1, i + n + 1, i + n) for r in range(len(volta) - 1) for i in range(r * n, r * n + n - 1)] + [(r * n + n - 1, (r + k) * n, (r + k + 1) * n, (r + 1) * n + n - 1) for r in range(len(volta) - k - 1)]
    vivos = [f for f in F if np.ptp(V[list(f), 2]) > 1e-6]
    b.malha(V, vivos, P[m], uv=uv)
    if fio:
        a = np.linspace(0, abs(z1 - z0) / passo, int(abs(z1 - z0) / passo * 12))
        zf = z0 + s * passo * a
        rr = r0 + (r1 - r0) * a * passo / abs(z1 - z0) + .0011
        ex, ey = eixo(zf)
        b.wire(np.stack([ex + np.cos(a * 2 * math.pi) * rr, ey + np.sin(a * 2 * math.pi) * rr * achata, zf], 1), .0009, P[fio], n=4)


def gema(b, M, r, alto, n=8, m="gem"):
    """Pedra lapidada: cinta, coroa em triângulos e mesa."""
    q = np.arange(2 * n) * math.pi / n
    A = lambda raio, z, passo, fase: [(math.cos(x + fase) * raio, math.sin(x + fase) * raio, z) for x in q[::passo]]
    V = A(r, 0, 1, 0) + A(r, alto * .30, 1, 0) + A(r * .74, alto * .74, 2, math.pi / n / 2) + A(r * .44, alto, 2, math.pi / n * 1.5)
    N, F = 2 * n, []
    for i in range(N):
        k = (i + 1) % N
        F += [(i, k, N + k, N + i)]
    for i in range(n):
        a, c, d = N + 2 * i, N + 2 * i + 1, N + (2 * i + 2) % N
        e, g = 2 * N + i, 2 * N + (i + 1) % n
        F += [(a, c, e), (c, d, g), (c, g, e), (e, g, 2 * N + n + i), (g, 2 * N + n + (i + 1) % n, 2 * N + n + i)]
    F.append([2 * N + n + i for i in range(n)])
    b.malha(V, F, P[m], M=M, smooth=False)


def engaste(b, M, r, alto, garras=6, m="gold"):
    """A gema no aro, com contas e garras que dobram sobre ela."""
    b.lathe([(r * 1.34, -.004), (r * 1.38, .0004), (r * 1.30, .0024), (r * 1.18, .0014), (r * 1.10, .0034), (r * 1.01, .0032), (r * .97, .0006)], P[m], n=28, M=M, caps=(False, False))
    gema(b, M @ TR((0, 0, .0008)), r, alto)
    for k in range(garras):
        a = 2 * math.pi * (k + .5) / garras
        d = V3((math.cos(a), math.sin(a), 0))
        b.horn([M @ (d * r * 1.24 + V3((0, 0, .001))), M @ (d * r * 1.22 + V3((0, 0, alto * .7))), M @ (d * r * .78 + V3((0, 0, alto * .98)))], r * .125, r * .03, P[m], n=5, k=4)


def torcido(b, pts, r, m, gomos=4, voltas=1.0, n=16, k=26, achata=1.0, ponta=.55, sulco=.13):
    """Braço forjado com gomos que giram em volta dele."""
    t = np.linspace(0, 1, k)
    ang = np.arange(n) * 2 * math.pi / n
    raio = r * (1 - (1 - ponta) * t)[:, None] * (1 + sulco * (np.abs(np.cos(ang[None] * gomos / 2 + t[:, None] * voltas * math.pi * gomos / 2)) - .6))
    b.grade(tubo_de(bezier(pts, t), raio, n, 0, achata), P[m], True)


VIRADO = lambda s: Matrix.Rotation(math.radians(-90 * s), 4, "X")  # +Z passa a olhar para +Y (s=1) ou -Y


# --- espadas -------------------------------------------------------------------------------------------------------------------------------
@arma
def sword_2m():
    """A principal: guarda de chifres, gema no centro e runas quase até a ponta."""
    b, rg = Alta("sword_2m"), random.Random(1)
    W = tabela((.085, .036), (.155, .036), (.172, .040), (.188, .056), (.200, .062), (.215, .0600), (.26, .054), (1.22, .049), (1.32, .0435), (1.40, .035), (1.47, .014), (1.50, .0004))
    H = tabela((0, .0165), (.2, .0155), (1.2, .0095), (1.45, .006), (1.50, .0006))
    dentes = mordidas(rg, .30, 1.34, 9, .0042, (.010, .026)), mordidas(rg, .30, 1.34, 8, .0036, (.010, .022))
    folha(b, pontos_de((.070, .150, 3), (.150, .215, 7), (.215, .30, 3), (.30, 1.22, 22), (1.22, 1.44, 9), (1.44, 1.50, 5)), W, H, (.165, 1.16, .0083, .55), .70, dentes, (.18, .235))
    ogiva(b, .088, .074, .0265, H)
    for s in (1, -1):
        chifre(b, [(.022 * s, 0, .062), (.10 * s, 0, .038), (.178 * s, 0, .082), (.166 * s, 0, .186)], .0190, "dark", n=14, k=30, flat=.66, aneis=1.1, semente=s)
        b.horn([(.030 * s, 0, .075), (.085 * s, 0, .085), (.105 * s, 0, .13), (.082 * s, 0, .20)], .0105, .0006, P["steel"], n=8, k=9, flat=.60)
        chifre(b, [(.020 * s, 0, .050), (.07 * s, 0, .030), (.096 * s, 0, -.013)], .0125, "dark", n=10, k=14, flat=.64, aneis=.9, semente=2 + s)
        b.horn([(.050 * s, 0, .210), (.074 * s, 0, .221), (.089 * s, 0, .263)], .0078, .0005, P["steel"], n=6, k=6, flat=.72, smooth=False)
        # anel de ouro onde cada chifre nasce
        b.wire([(s * (.046 + .0022 * math.cos(q)), .0118 * math.sin(q), .0560 + .0172 * math.cos(q)) for q in np.arange(18) * math.pi / 9], .0018, P["gold"], n=6, closed=True)
    moldura(b, .0340, .0225, ((-.004, .036), (.0010, .038), (.0030, .046), (.0032, .060), (.0014, .078), (-.0055, .0905), (-.0085, .0950)), "dark", tampa=(True, True))
    for z, hx, hy in ((.0435, .0368, .0252), (.0835, .0312, .0202)):
        moldura(b, hx, hy, ((-.003, -.0034), (.0008, -.0030), (.0020, -.0008), (.0006, .0004), (.0016, .0018), (.0006, .0032), (-.003, .0034)), "gold", M=TR((0, 0, z)))
    moldura(b, .0275, .0185, ((-.004, .0935), (.0012, .0945), (.0020, .0985), (.0006, .1015), (.0010, .1050), (-.0040, .1085)), "gold")
    moldura(b, .0195, .0170, ((-.004, .0270), (.0024, .0280), (.0040, .0320), (.0022, .0355), (.0030, .0380)), "gold")
    for s in (1, -1):
        engaste(b, TR((0, .0238 * s, .0635)) @ VIRADO(s), .0140, .0150)
    cabo(b, .0275, -.302, .0158, .0143, .0165)
    for z in (.024, -.135, -.304):
        anel(b, z, .0172 if z > 0 else .0165, achata=.86)
    b.lathe([(.0125, -.306), (.0185, -.312), (.0245, -.3225), (.0272, -.3385), (.0262, -.3440), (.0215, -.3550), (.0135, -.3630), (.0092, -.3730), (.0058, -.3890), (.0006, -.402)][::-1], P["dark"], n=8, smooth=False)
    for k in range(8):  # garras que sobem do pomo
        a = math.pi / 8 + k * math.pi / 4
        d = V3((math.cos(a), math.sin(a), 0))
        b.horn([d * .0132 + V3((0, 0, -.3650)), d * .0262 + V3((0, 0, -.3560)), d * .0292 + V3((0, 0, -.3330)), d * .0212 + V3((0, 0, -.3130))], .0021, .0007, P["gold"], n=5, k=6)
    return [b.obj(smooth_angle=20)]


@arma
def sword_1m():
    """A leve: guarda torcida de pontas viradas e pomo com uma gema de cada lado."""
    b, rg = Alta("sword_1m"), random.Random(4)
    W = tabela((.04, .0385), (.10, .0375), (.80, .029), (.96, .020), (1.02, .0085), (1.04, .0003))
    H = tabela((0, .0110), (.8, .0062), (1.0, .0042), (1.04, .0005))
    dentes = mordidas(rg, .20, .92, 7, .0030, (.008, .020)), mordidas(rg, .20, .92, 6, .0028, (.008, .018))
    folha(b, pontos_de((.0495, .14, 5), (.14, .82, 17), (.82, 1.00, 8), (1.00, 1.04, 5)), W, H, (.082, .70, .0072, .55), .64, dentes, (.066, .10))
    for s in (1, -1):
        torcido(b, [(.016 * s, 0, .040), (.065 * s, 0, .036), (.105 * s, 0, .046), (.118 * s, 0, .088)], .0104, "steel", 4, 1.2, k=30, achata=.82, ponta=.60)
        E = TR((.1182 * s, 0, .0945))
        b.lathe([(.0004, -.0115), (.0052, -.0098), (.0060, -.0078), (.0082, -.0050), (.0092, -.0012), (.0100, 0), (.0092, .0012), (.0080, .0050), (.0050, .0082), (.0030, .0105), (.0004, .0160)], P["gold"], n=16, M=E)
        b.lathe([(.0090, -.0036), (.0118, -.0028), (.0112, 0), (.0118, .0028), (.0090, .0036)], P["gold"], n=26, M=TR((.0400 * s, 0, .0378)) @ RO(90, "Y") @ Matrix.Diagonal((1, .86, 1, 1)), caps=(False, False))
    moldura(b, .0225, .0150, ((-.004, .0265), (.0012, .0280), (.0028, .0330), (.0030, .0440), (.0010, .0540), (-.0040, .0580)), "steel", tampa=(True, True))
    moldura(b, .0198, .0112, ((-.004, .0555), (.0018, .0565), (.0026, .0600), (.0008, .0625), (.0014, .0655), (-.0050, .0680)), "gold")
    for s in (1, -1):  # cruz de ouro no escudo
        for d in ((.0165, .0016, .0032), (.0034, .0016, .0185)):
            b.box((0, .0186 * s, .0400), d, P["gold"], .3)
        gema(b, TR((0, .0190 * s, .0400)) @ VIRADO(s), .0030, .0022, 6)
    cabo(b, .0255, -.0865, .0133, .0119, .0118)
    for z in (.0245, -.088):
        anel(b, z, .0136, h=.0042, achata=.86, alto=.0022)
    b.lathe([(.0004, -.1405), (.0075, -.1398), (.0135, -.1360), (.0205, -.1265), (.0232, -.1160), (.0236, -.1120), (.0222, -.1055), (.0165, -.0975), (.0110, -.0920), (.0004, -.0905)], P["steel"], n=12, smooth=False)
    b.lathe([(.0225, -.1172), (.0246, -.1160), (.0250, -.1140), (.0246, -.1120), (.0225, -.1108)], P["gold"], n=36, caps=(False, False))
    for s in (1, -1):
        engaste(b, TR((0, .0196 * s, -.1140)) @ VIRADO(s), .0078, .0062, 4)
    return [b.obj(smooth_angle=20)]


@arma
def sword_heavy():
    """A pesada: laje de aço com um gume só, dorso grosso entalhado, runas largas e corrente no pomo."""
    b, rg = Alta("sword_heavy"), random.Random(5)
    Wp = tabela((.07, .100), (.10, .100), (.135, .112), (.16, .126), (1.76, .120), (1.84, .104), (1.92, .078), (2.04, .012), (2.07, -.052))
    Wn = tabela((.07, .092), (.14, .092), (.18, .112), (1.80, .112), (2.0, .100), (2.07, .058))
    T = tabela((.07, .030), (1.6, .025), (1.95, .014), (2.07, .0016))
    fio, dorso = mordidas(rg, .24, 1.90, 13, .0125, (.018, .050)), mordidas(rg, .30, 1.75, 6, .0090, (.016, .034))
    z0, z1 = .175, 1.70
    Z = alturas([*pontos_de((.070, .175, 6), (.175, .26, 5), (.26, 1.62, 26), (1.62, 1.80, 9), (1.80, 2.07, 14))], fio, dorso)
    w, v, t = Wp(Z), Wn(Z), T(Z)
    u = np.clip(np.minimum(Z - z0, z1 - Z) / .085, 0, 1)
    meio, largo = -v + (w + v) * .415, (w + v) * .150 * np.sqrt(1 - (1 - u) ** 2)
    largo = np.maximum(largo, .0002)
    f = t * .34 * suave(u, 0, .3)
    e, k = w - morder(Z, fio), -v + morder(Z, dorso)
    cego = 1 - suave(Z, .15, .185)
    ha = suave(u, 0, .22)  # o friso só existe onde há canal
    X = lambda q: -v + (w + v) * q
    for face in (1, -1):
        frente = [(e, 0 * t + 1e-9, "edge"), (e - .0034 * (1 - cego), t * (.17 * (1 - cego) + .7 * cego), "edge"), (X(.860), t * .60, "edge"), (X(.745), t * .97, "steel"), (X(.728), t, "steel"), ((X(.728) + meio + largo) / 2, t * .955, "steel"),
                  (meio + largo + .0125, t * .99, "steel"), (meio + largo + .0100, t + .0011 * ha, "steel"), (meio + largo + .0070, t + .0011 * ha, "canal"), (meio + largo + .0018, t - f * .8, "canal"), (meio + largo, t - f, None)]
        tras = [(meio - largo, t - f, "canal"), (meio - largo - .0018, t - f * .8, "canal"), (meio - largo - .0070, t + .0011 * ha, "steel"), (meio - largo - .0100, t + .0011 * ha, "steel"), (meio - largo - .0125, t * .99, "steel"),
                ((X(.110) + meio - largo) / 2, t * .965, "steel"), (X(.110), t, "steel"), (X(.098), t * .99, "dark"), (X(.088), t * .84, "dark"), (X(.070), t * .84, "dark"), (X(.060), t * .99, "steel"), (X(.022), t * .97, "dark"), (k, t * .62, "dark"), (k, 0 * t - 1e-9, None)]
        for cols in (frente, tras):
            x = np.stack([c[0] for c in cols], 1)
            # perto da ponta não cabe tudo: ninguém passa do fio nem do dorso
            x = np.clip(x, np.stack([k] * len(cols), 1) + (1e-5 if cols is frente else 0), np.stack([e] * len(cols), 1))
            G = np.stack([x, np.stack([face * c[1] for c in cols], 1), np.repeat(Z[:, None], len(cols), 1)], 2)
            b.grade(G, P["steel"], mats=[[P[c[2] if c[2] != "canal" else "dark" if u[i] + u[i + 1] > 0 else "steel"] for c in cols[:-1]] for i in range(len(Z) - 1)], avesso=face < 0)
        G = np.stack([np.stack([meio + sg * largo, face * (t - f), Z], 1) for sg in (1, -1)], 1)
        cheio = (w + v) * .150
        uv = np.stack([np.stack([Z / 1.10 * face, .5 - sg * .5 * largo / cheio], 1) for sg in (1, -1)], 1)
        b.grade(G, P["runes"], uv=uv, avesso=face < 0, mats=[[P["runes"] if u[i] + u[i + 1] > 0 else P["steel"]] for i in range(len(Z) - 1)])
        for i in range(7):  # cravos ao longo do dorso
            z = .27 + i * .215
            c = float(-Wn(z) + (Wp(z) + Wn(z)) * .041)
            b.lathe([(.0072, -.003), (.0070, .0012), (.0046, .0036), (1e-4, .0044)], P["steel"], n=10, M=TR((c, face * (T(z) * .98), z)) @ VIRADO(face))
    # guarda: viga forjada, mais alta no meio e nas pontas
    x = np.linspace(-1, 1, 25)
    q = np.arange(24) * 2 * math.pi / 24 + math.pi / 24
    c, s_ = np.sign(np.cos(q)) * np.abs(np.cos(q)) ** .42, np.sign(np.sin(q)) * np.abs(np.sin(q)) ** .42
    alto = .0265 + .0050 * np.exp(-(x / .20) ** 2) + .0045 * suave(np.abs(x), .72, .95) - .006 * suave(np.abs(x), .96, 1.0)
    fundo = .0350 + .0055 * np.exp(-(x / .20) ** 2) + .0030 * suave(np.abs(x), .72, .95) - .006 * suave(np.abs(x), .96, 1.0)
    G = np.stack([np.repeat(x[:, None] * .150, 24, 1), s_ * fundo[:, None], .060 + c * alto[:, None]], 2)
    b.grade(np.concatenate([G[:1] * (1, 0, 0) + (0, 0, .060), G, G[-1:] * (1, 0, 0) + (0, 0, .060)]), P["dark"], True)
    for px in (-.120, -.034, .034, .120):  # cintas
        i = float(np.interp(px / .150, x, alto)), float(np.interp(px / .150, x, fundo))
        faixa = [np.stack([c * 0 + px + dx, s_ * (i[1] + o), .060 + c * (i[0] + o)], 1) for dx, o in ((-.0066, -.002), (-.0062, .0016), (-.0030, .0026), (0, .0012), (.0030, .0026), (.0062, .0016), (.0066, -.002))]
        b.grade(np.array(faixa), P["steel"], True)
    moldura(b, .108, .0285, ((.004, .0840), (.0085, .0870), (.0090, .0930), (.0050, .0975), (.0058, .1020), (-.0040, .1060)), "steel", e=6, tampa=(False, True))
    moldura(b, .0360, .0265, ((-.006, .0060), (.0020, .0085), (.0055, .0150), (.0040, .0230), (.0065, .0330)), "steel", tampa=(True, False))
    for s in (1, -1):
        chifre(b, [(.132 * s, 0, .060), (.185 * s, 0, .056), (.217 * s, 0, .085), (.223 * s, 0, .152)], .0255, "dark", n=14, k=26, flat=.92, aneis=1.1, semente=s)
        for px in (.060, .092):
            for y in (1, -1):
                b.lathe([(.0098, -.004), (.0092, .0030), (.0060, .0058), (1e-4, .0068)], P["gold"], n=6, smooth=False, M=TR((px * s, y * .0362, .060)) @ VIRADO(y))
        engaste(b, TR((0, .0395 * s, .060)) @ VIRADO(s), .0205, .0180, 8)
    cabo(b, .0120, -.412, .0196, .0181, .0205, fio="steel")
    for z in (.0090, -.200, -.414):
        anel(b, z, .0208, "steel", h=.0085, achata=.88, alto=.0036)
    b.lathe([(.0006, -.4965), (.0110, -.4900), (.0170, -.4820), (.0300, -.4680), (.0352, -.4600), (.0374, -.4480), (.0352, -.4380), (.0300, -.4270), (.0190, -.4180), (.0150, -.4150)], P["dark"], n=8, smooth=False)
    b.lathe([(.0350, -.4530), (.0392, -.4512), (.0400, -.4475), (.0390, -.4440), (.0350, -.4425)], P["steel"], n=8, smooth=False, caps=(False, False))
    for i in range(5):  # corrente
        c_, ax = V3((0, 0, -.492 - .030 * i)), (1, 0) if i % 2 else (0, 1)
        a = np.arange(16) * math.pi / 8
        oval = np.stack([np.cos(a) * .0098, np.sin(a) * .0130 + np.sign(np.sin(a)) * np.minimum(np.abs(np.sin(a)) * 3, 1) * .0082], 1)
        b.wire([(c_.x + p * ax[0], c_.y + p * ax[1], c_.z + r) for p, r in oval], .0036, P["steel"], n=8, closed=True)
    return [b.obj(smooth_angle=22)]


# --- pistolas gêmeas: ferrolho longo com compensador -----------------------------------------------------------------------------------------
def pistola(nome, corpo, ferrolho, talas, detalhe):
    S, b = [], Alta(nome)
    perfil = [(-.0135, .046), (.0135, .046), (.0135, .0700), (.0118, .0752), (.0072, .0785), (-.0072, .0785), (-.0118, .0752), (-.0135, .0700)]
    f = recorte([(y, z) for y, z in perfil], -.052, .1975, ferrolho, "x")
    inclina = RO(-14, "Y")
    cortes = [bloco((-.0455 + .0066 * i, .0140 * s, .0612), (.0031, .0026, .0240), "dark", inclina) for i in range(6) for s in (1, -1)]
    cortes += [bloco((.1620 + .0066 * i, .0140 * s, .0612), (.0031, .0026, .0240), "dark", inclina) for i in range(4) for s in (1, -1)]
    cortes += [bloco((.072, -.0105, .0735), (.052, .0150, .0150), "dark")]  # janela de ejeção
    ogivas = [(-.0125, -.0045), (.0060, -.0045), (.0105, -.0030), (.0140, 0), (.0105, .0030), (.0060, .0045), (-.0125, .0045)]
    for x in (.1120, .1390):  # janelas em ogiva, por onde o cano aparece
        cortes.append(recorte([(x + p, .0635 + q) for p, q in ogivas], -.02, .02, "dark"))
    cortes += [bloco((.055, 0, .0790), (.150, .0050, .0014), "dark")]  # friso de cima
    cortes += [bloco((.072, .0142 * s, .0492), (.250, .0014, .0016), "dark") for s in (1, -1)]
    S.append(usinar(tirar(f, *cortes), .00055))
    S.append(usinar(pino((.030, 0, .0655), (.2300, 0, .0655), .0066, "chrome" if ferrolho == "black" else "steel", 20), 0))  # cano
    # compensador
    c = tirar(bloco((.2190, 0, .0590), (.0430, .0308, .0385), detalhe), pino((.18, 0, .0655), (.26, 0, .0655), .0078, "dark", 20), *[bloco((.2095 + .0125 * i, .0150 * s, .0655), (.0058, .0120, .0170), "dark") for i in range(2) for s in (1, -1)],
              *[bloco((.2095 + .0125 * i, 0, .0800), (.0058, .0150, .0130), "dark") for i in range(2)], *[bloco((.219, .0160 * s, .0445), (.060, .0022, .0020), "dark") for s in (1, -1)])
    S.append(usinar(c, .0011))
    S.append(usinar(tirar(pino((.2340, 0, .0655), (.2430, 0, .0655), .0098, "steel", 24), pino((.22, 0, .0655), (.26, 0, .0655), .0056, "dark", 20)), .0008))
    # armação: trilhos, guarda-pó, rabo de castor
    a = unir(bloco((.0660, 0, .0375), (.2280, .0250, .0172), corpo), bloco((.1400, 0, .0262), (.0800, .0215, .0110), corpo),
             recorte([(-.046, .0300), (-.046, .0470), (-.060, .0478), (-.0730, .0446), (-.0716, .0412), (-.060, .0390), (-.0530, .0330)], -.0112, .0112, corpo))
    a = tirar(a, *[bloco((.1150 + .0130 * i, 0, .0205), (.0062, .0300, .0050), "dark") for i in range(5)], *[bloco((.140, .0112 * s, .0268), (.090, .0022, .0028), "dark") for s in (1, -1)])
    S.append(usinar(a, .0009))
    # punho inclinado: corpo, talas quadriculadas, medalhão
    GM = TR((-.0235, 0, .032)) @ RO(14, "Y")
    q = np.arange(28) * 2 * math.pi / 28
    c_, s_ = np.sign(np.cos(q)) * np.abs(np.cos(q)) ** .62, np.sign(np.sin(q)) * np.abs(np.sin(q)) ** .62
    ondas = lambda z: .0011 * np.maximum(np.cos(z * 2 * math.pi / .0215), -.3) * (z > -.100)  # dedos na frente do punho
    zz = np.linspace(-.1225, .004, 27)
    hx, hy, dx = np.interp(zz, (-.1225, -.116, -.070, -.030, .004), (.0256, .0262, .0245, .0225, .0250)), np.interp(zz, (-.1225, -.116, -.070, .004), (.0126, .0132, .0130, .0122)), np.interp(zz, (-.116, -.070, -.030, .002), (0, .0015, .0010, 0))
    G = np.stack([c_ * (hx + 0)[:, None] + dx[:, None] + np.where(c_ > .75, ondas(zz)[:, None], 0), s_ * hy[:, None], np.repeat(zz[:, None], 28, 1)], 2)
    b.grade(np.concatenate([G[:1] * (0, 0, 1), G, G[-1:] * (0, 0, 1)]), P[corpo], True, GM)
    tala = [(-.0165, -.1080), (.0175, -.1080), (.0190, -.0850), (.0180, -.0620), (.0150, -.0400), (.0145, -.0220), (.0155, -.0060), (-.0150, -.0060), (-.0172, -.0110), (-.0155, -.0300), (-.0172, -.0550), (-.0182, -.0800)]
    for s in (1, -1):
        t = recorte(tala, .0110 * s, .0166 * s, talas)
        xadrez = []
        for i in range(-2, 8):  # sulcos cruzados
            for g in (38, -38):
                xadrez.append(bloco((0, .0170 * s, -.1130 + .0145 * i), (.090, .0018, .0012), "dark", RO(g, "Y")))
        S.append(usinar(tirar(t, *xadrez), .0006, 1, M=GM))
        E = GM @ TR((0, .0162 * s, -.0520)) @ VIRADO(s)
        b.lathe([(.0088, -.002), (.0092, .0010), (.0084, .0020), (.0070, .0016), (.0066, .0008), (1e-4, .0008)], P[detalhe], n=26, M=E)
        for d in ((.0024, .0100, .0016), (.0076, .0024, .0016)):  # cruz do medalhão
            b.box((0, 0 if d[0] < .005 else .0014, .0012), d, P[detalhe], .3, M=E)
        for z in (-.0130, -.1000):
            S.append(usinar(tirar(pino((0, .0150 * s, z), (0, .0180 * s, z), .0030, "steel", 14), bloco((0, .0185 * s, z), (.0070, .0016, .0009), "dark", RO(30 + z * 900, "Y"))), .0003, 1, M=GM))
    S.append(usinar(bloco((-.0535, 0, -.0862), (.0570, .0300, .0078), detalhe), .0016))
    # guarda-mato
    P_ = np.array([(.002, .0310), (.0060, .0130), (.0130, .0010), (.0240, -.0050), (.0400, -.0062), (.0520, -.0020), (.0585, .0080), (.0605, .0200), (.0620, .0310)])
    P_ = dobrar(P_, 0, False)
    T = np.gradient(P_, axis=0)
    N = np.stack([-T[:, 1], T[:, 0]], 1) / np.linalg.norm(T, axis=1, keepdims=True)
    S.append(usinar(recorte([*(P_ + N * .0018).tolist(), *(P_ - N * .0018).tolist()[::-1]], -.0058, .0058, corpo), .0008))
    # gatilho vazado e cão de argola
    S.append(usinar(tirar(recorte([(.0225, .032), (.0245, .020), (.0270, .010), (.0320, .0025), (.0350, .0015), (.0340, .0060), (.0318, .0120), (.0312, .0200), (.0330, .032)], -.0032, .0032, detalhe), bloco((.0290, 0, .0170), (.0030, .02, .0090), "dark")), .0006))
    co = [(-.0480, .0440), (-.0560, .0440), (-.0600, .0540), (-.0655, .0640), (-.0700, .0730), (-.0690, .0768), (-.0640, .0776), (-.0590, .0740), (-.0550, .0660), (-.0480, .0600)]
    S.append(usinar(tirar(recorte(co, -.0040, .0040, detalhe), pino((-.0612, -.02, .0668), (-.0612, .02, .0668), .0030, "dark", 14)), .0007))
    # miras, travas e pinos
    S.append(usinar(tirar(recorte([(-.0465, .0775), (-.0335, .0775), (-.0335, .0850), (-.0400, .0850), (-.0465, .0800)], -.0095, .0095, "dark"), bloco((-.04, 0, .0850), (.03, .0036, .0048), "dark")), .0005))
    for s in (1, -1):
        b.lathe([(.0013, 0), (.0013, .0005), (1e-4, .0006)], P["ivory"], n=8, M=TR((-.0465, .0055 * s, .0825)) @ RO(-90, "Y"))
    S.append(usinar(recorte([(.1830, .0775), (.1960, .0775), (.1945, .0850), (.1905, .0850)], -.0021, .0021, "dark"), .0004))
    S.append(usinar(pino((.0060, -.0146, .0385), (.0060, .0146, .0385), .0044, detalhe, 16), .0005))
    S.append(usinar(recorte([(-.0350, .0375), (-.0330, .0430), (-.0100, .0425), (-.0090, .0385), (-.0240, .0365)], .0122, .0158, "dark"), .0006))
    S.append(usinar(recorte([(.0110, .0385), (.0130, .0432), (.0470, .0428), (.0480, .0392), (.0300, .0375)], .0122, .0152, "dark"), .0006))
    b.lathe([(.0036, 0), (.0036, .0022), (.0026, .0030), (1e-4, .0030)], P["dark"], n=16, M=TR((.0010, .0118, .0215)) @ VIRADO(1))
    return [b.obj(smooth_angle=35), *S]


@arma
def pistol_black():
    return pistola("pistol_black", "black", "black", "wood", "gold")


@arma
def pistol_chrome():
    return pistola("pistol_chrome", "chrome", "chrome", "ivory", "black")


@arma
def casing():
    b = Alta("casing")
    b.lathe([(1e-4, .0004), (.0016, .0004), (.0018, 0), (.0043, 0), (.0046, .0006), (.0046, .0012), (.0039, .0017), (.0039, .0024), (.0045, .0032), (.0044, .0190), (.0037, .0190), (.0036, .0060), (1e-4, .0060)], P["gold"], n=14)
    return [b.obj()]


# --- cajado do eclipse -----------------------------------------------------------------------------------------------------------------------
def lua(b, c, R, grosso, abre, largo, m="steel", n=48):
    """Crescente forjado: fio nas duas bordas, face cavada e uma nervura no meio."""
    t = np.linspace(0, 1, n + 1)
    a = -math.pi * abre - math.pi / 2 + 2 * math.pi * abre * t
    k = np.sin(math.pi * t) ** .75
    d = np.stack([np.cos(a), np.sin(a)], 1)
    fora, dentro = np.full(n + 1, R), R - largo * k * 1.9
    cols = [(0, 0), (.10, .52), (.17, .60), (.34, .46), (.46, .78), (.54, .78), (.68, .46), (.83, .60), (.90, .52), (1, 0)]
    for face in (1, -1):
        G = np.stack([np.stack([d[:, 0] * (fora + (dentro - fora) * f), face * (grosso * k * y * .60 + 1e-9), d[:, 1] * (fora + (dentro - fora) * f)], 1) for f, y in cols], 1) + np.array(c[:])
        b.grade(G, P[m], mats=[[P["edge"], P[m], P[m], P[m], P["gold"], P[m], P[m], P[m], P["edge"]]] * n, avesso=face < 0)


def cajado():
    """Haste torcida com raízes de ferro, garras, a lua crescente em volta do sol negro e a rosácea."""
    b = Alta("cajado")
    ax = lambda z: V3((.010 * math.sin(z * 5), .008 * math.cos(z * 4.3), z))
    raio = lambda z, a: (.0165 + .0030 * math.sin((z + 1.02) * 15) * (z < .56) + .0040 * float(suave(np.float64(z), .47, .73))) * (1 + .075 * math.sin(3 * a + z * 9))
    madeira(b, ax, -1.02, .74, raio, n=16, passo=.022, semente=2, bruta=.8, tampa=False)
    for k in (0, 1):
        z = np.linspace(-.80, .63, 90)
        q = z * 13 + k * math.pi
        cam = np.stack([.0215 * np.cos(q) + .010 * np.sin(z * 5), .0215 * np.sin(q) + .008 * np.cos(z * 4.3), z], 1)
        b.grade(tubo_de(cam, (.0044 * np.minimum(1, np.minimum(z + .82, .66 - z) * 14))[:, None] * (1 + .18 * np.cos(np.arange(6) * 2 * math.pi / 6 * 2 + z[:, None] * 60)), 6), P["dark"], True)
        for i in range(8):  # espinhos na raiz de ferro
            j = 6 + i * 11
            p, d = V3(cam[j]), (V3((cam[j][0], cam[j][1], 0)) - V3((ax(cam[j][2]).x, ax(cam[j][2]).y, 0))).normalized()
            b.horn([p, p + d * .008 + V3((0, 0, .004)), p + d * .011 + V3((0, 0, .014))], .0030, .0003, P["dark"], n=5, k=3)
    for z, r in ((-.86, .0225), (-.30, .0218), (.02, .0218), (.34, .0225), (.70, .0262)):
        b.lathe([(r + o, z + dz) for o, dz in ((-.003, -.0190), (.0030, -.0180), (.0044, -.0150), (.0022, -.0115), (.0060, -.0060), (.0080, 0), (.0060, .0060), (.0022, .0115), (.0044, .0150), (.0030, .0180), (-.003, .0190))], P["gold"], n=28, caps=(False, False), M=TR((ax(z).x, ax(z).y, 0)))
        for k in range(10):  # contas
            a = k * math.pi / 5
            p = V3((ax(z).x + math.cos(a) * (r + .0078), ax(z).y + math.sin(a) * (r + .0078), z))
            b.lathe([(1e-4, -.0026), (.0022, -.0012), (.0022, .0012), (1e-4, .0026)], P["gold"], n=6, smooth=False, M=TR(p))
    b.lathe([(.001, -1.17), (.0085, -1.112), (.0165, -1.060), (.0215, -1.038), (.0245, -1.012), (.0238, -.998), (.0200, -.985), (.0205, -.975), (.0175, -.968)], P["steel"], n=8, smooth=False, M=TR((ax(-.98).x, ax(-.98).y, 0)))
    b.lathe([(.0150, -.975), (.0232, -.9735), (.0250, -.9680), (.0222, -.9640), (.0240, -.9590), (.0222, -.9540), (.0150, -.9530)], P["gold"], n=28, caps=(False, False), M=TR((ax(-.965).x, ax(-.965).y, 0)))
    cabo(b, -.285, .008, .0208, .0208, .0185, fio="gold", achata=1.0, eixo=lambda z: (.010 * np.sin(z * 5), .008 * np.cos(z * 4.3)))
    c = V3((0, 0, .985))
    lua(b, c, .185, .030, .70, .046)
    volta = lambda r, n, a0=0: [c + V3((r * math.cos(a0 + 2 * math.pi * i / n), 0, r * math.sin(a0 + 2 * math.pi * i / n))) for i in range(n)]
    # rosácea: aro duplo, oito lóbulos com raios e uma conta em cada encontro
    for r, g in ((.1115, .0036), (.1040, .0030)):
        b.wire(volta(r, 56), g, P["gold"], n=6, closed=True)
    for k in range(8):
        q = k * math.pi / 4
        d = V3((math.cos(q), 0, math.sin(q)))
        e = c + d * .0885
        b.wire([e + V3((.0160 * math.cos(x), 0, .0160 * math.sin(x))) for x in np.arange(12) * math.pi / 6], .0024, P["gold"], n=5, closed=True)
        b.wire([c + d * .048, c + d * .074], .0030, P["gold"], n=6)
        d2 = V3((math.cos(q + math.pi / 8), 0, math.sin(q + math.pi / 8)))
        b.horn([c + d2 * .104, c + d2 * .088, c + d2 * .066], .0032, .0004, P["gold"], n=5, k=4)
        for y in (1, -1):
            b.lathe([(.0052, -.001), (.0046, .0022), (.0020, .0042), (1e-4, .0046)], P["gold"], n=10, M=TR(c + d2 * .1078 + V3((0, .0024 * y, 0))) @ VIRADO(y))
    # sol negro: esfera com três fileiras de runas (a coroa de fogo é efeito do jogo)
    r, n = .046, 32
    ang = np.arange(n + 1) * 2 * math.pi / n
    faixas = [-math.pi / 2, -1.02, -.62, -.24, -.20, .20, .24, .62, 1.02, math.pi / 2]
    runa = {1: (0, 1), 4: (0, 1), 7: (0, 1)}
    for i, (l0, l1) in enumerate(zip(faixas, faixas[1:])):
        sub = np.linspace(l0, l1, 3)
        fundo = r - (.0010 if i in runa else 0)
        G = np.stack([np.stack([np.cos(ang) * math.cos(l) * fundo, np.sin(ang) * math.cos(l) * fundo, np.full(n + 1, math.sin(l) * fundo)], 1) for l in sub]) + np.array(c[:])
        uv = np.stack([np.stack([ang / (2 * math.pi) * (1 if i in runa else 0) + i * .31, np.full(n + 1, (l - l0) / (l1 - l0) * (1 if i in runa else 0))], 1) for l in sub])
        b.grade(G, P["runes" if i in runa else "dark"], uv=uv)
    # garras que seguram o anel da lua
    for sg in (1, -1):
        chifre(b, [(sg * .012, 0, .70), (sg * .10, 0, .73), (sg * .162, 0, .80), (sg * .135, 0, .888)], .0150, "dark", n=12, k=28, aneis=1.1, semente=sg)
        chifre(b, [(0, sg * .012, .70), (0, sg * .055, .74), (0, sg * .076, .82), (0, sg * .044, .904)], .0118, "dark", n=10, k=20, aneis=1.0, semente=3 + sg)
        b.horn([(sg * .060, 0, .7225), (sg * .10, 0, .708), (sg * .152, 0, .688)], .0082, .0006, P["steel"], n=6, k=6, smooth=False)
        b.horn([(sg * .115, 0, .775), (sg * .17, 0, .765), (sg * .216, 0, .792)], .0082, .0006, P["steel"], n=6, k=6, smooth=False)
    for i in range(5):  # coroa de espinhos no alto
        q = math.radians(48 + 21 * i)
        d = V3((math.cos(q), 0, math.sin(q)))
        e = c + d * .1835
        L = .078 if i == 2 else .052
        b.lathe([(.0098, -.003), (.0104, .002), (.0066, .0060), (.0058, .0110), (.0042, L * .55), (.0004, L)], P["gold"], n=6, smooth=False, M=TR(e) @ d.to_track_quat("Z", "Y").to_matrix().to_4x4())
    b.wire([c + V3((math.cos(q), 0, math.sin(q))) * .1870 for q in [math.radians(33 + 114 * i / 30) for i in range(31)]], .0038, P["gold"], n=6)
    for sg in (1, -1):
        p = V3((sg * .175, 0, .905))
        corrente(b, [p, p + V3((sg * .004, 0, -.07)), p + V3((0, 0, -.146))], .0092, .0025, "steel")
        E = TR(p + V3((0, 0, -.168)))
        b.lathe([(.0070, .0110), (.0082, .0135), (.0060, .0165), (.0020, .0215), (.0004, .0225)], P["gold"], n=12, M=E, caps=(False, False))
        gema(b, E @ TR((0, 0, .0125)) @ RO(180, "X") @ Matrix.Diagonal((1, 1, 2.1, 1)), .0086, .0190, 6)
        gema(b, E @ TR((0, 0, .0125)), .0080, .0050, 6)
    return [b.obj(smooth_angle=28)]


# --- acabamento e gravação ---------------------------------------------------------------------------------------------------------------------
def juntar_peca(nome, pecas, alcance):
    """Uma malha só, com desgaste nas quinas, sombra nos vãos e o número do material de cada face."""
    o = juntar(pecas, nome)
    luz = oclusao(o, alcance, 64) ** 1.2
    me = o.data
    me.calc_loop_triangles()
    L = vetor(me.loop_triangles, "loops", 3, np.int32)
    face = vetor(me.loop_triangles, "polygon_index", 1, np.int32)
    ids = np.array([PALETA.index(m.name.split(".")[0][2:]) for m in me.materials])
    id_ = np.repeat(((ids[vetor(me.polygons, "material_index", 1, np.int32)[face]] + .5) / 16)[:, None], 3, 1)
    uv = vetor(me.uv_layers["UVMap"].data, "uv", 2)[L] * np.array([1, -1]) + np.array([0, 1])
    ossos_ = {k: vetor(me.attributes[nome_].data, "color", 4) for k, nome_ in (("J", "juntas"), ("W", "pesos")) if nome_ in me.attributes}
    if ossos_:
        ossos_["J"] = ossos_["J"].round()
    p = cantos(vetor(me.vertices, "co", 3), vetor(me.corner_normals, "vector", 3)[L], uv, id_, vetor(me.loop_triangles, "vertices", 3, np.int32), dict(gasto=desgaste(o, 1.6), luz=luz) | ossos_)
    log(nome, len(p["F"]), "tri", len(p["P"]), "vert", "de", np.round(p["P"].min(0), 3).tolist(), "a", np.round(p["P"].max(0), 3).tolist())
    return o, p


def cantos(P_, N, UV, ID, F, por_vertice):
    """Um vértice para cada combinação de posição, normal, UV e material."""
    v = F.reshape(-1)
    chave = np.concatenate([v[:, None], np.round(N.reshape(-1, 3) * 300), np.round(UV.reshape(-1, 2) * 20000), np.round(ID.reshape(-1, 1) * 64)], 1).astype(np.int64)
    _, quem, volta = np.unique(chave, axis=0, return_index=True, return_inverse=True)
    return dict(P=P_[v[quem]], N=N.reshape(-1, 3)[quem], UV=UV.reshape(-1, 2)[quem], ID=ID.reshape(-1)[quem], F=volta.reshape(-1, 3), **{k: a[v[quem]] for k, a in por_vertice.items()})


def regravar(modelo, partes):
    """O GLB original com as malhas trocadas: mesmos nós, nomes, esqueleto e material."""
    with open(f"{ORIGINAIS}/{modelo}.glb", "rb") as f:
        d = f.read()
    n = struct.unpack_from("<I", d, 12)[0]
    j, b = json.loads(d[20:20 + n]), d[20 + n + 8:]
    dados, vistas, acessos = bytearray(), [], []

    def por(v, tipo, alvo=None, **mais):
        while len(dados) % 4:
            dados.append(0)
        v = np.ascontiguousarray(v)
        vistas.append({"buffer": 0, "byteOffset": len(dados), "byteLength": v.nbytes} | ({"target": alvo} if alvo else {}))
        acessos.append({"bufferView": len(vistas) - 1, "componentType": {"f": 5126, "H": 5123, "B": 5121, "I": 5125, "L": 5125}[v.dtype.char], "count": len(v), "type": tipo} | mais)
        dados.extend(v.tobytes())
        return len(acessos) - 1

    for pele in j.get("skins", []):
        a = j["accessors"][pele["inverseBindMatrices"]]
        q = j["bufferViews"][a["bufferView"]]
        pele["inverseBindMatrices"] = por(np.frombuffer(b, np.float32, a["count"] * 16, q.get("byteOffset", 0) + a.get("byteOffset", 0)).reshape(-1, 16), "MAT4")
    y = lambda v: (v[:, [0, 2, 1]] * np.array([1, 1, -1])).astype(np.float32)
    for m in j["meshes"]:
        p = partes.pop(m["name"].split(".")[0])
        pos, nor = y(p["P"]), y(p["N"])
        nor /= np.maximum(np.linalg.norm(nor, axis=1, keepdims=True), 1e-9)
        cor = np.ones((len(pos), 4))
        cor[:, 0], cor[:, 1], cor[:, 2] = p["gasto"], p["luz"], 0
        a = {"POSITION": por(pos, "VEC3", 34962, min=pos.min(0).tolist(), max=pos.max(0).tolist()), "NORMAL": por(nor, "VEC3", 34962), "TEXCOORD_0": por(p["UV"].astype(np.float32), "VEC2", 34962),
             "TEXCOORD_1": por(np.stack([p["ID"], p["ID"] * 0 + .5], 1).astype(np.float32), "VEC2", 34962), "COLOR_0": por(np.round(np.clip(cor, 0, 1) * 65535).astype(np.uint16), "VEC4", 34962, normalized=True)}
        if "J" in p:
            a |= {"JOINTS_0": por(p["J"].astype(np.uint8), "VEC4", 34962), "WEIGHTS_0": por(p["W"].astype(np.float32), "VEC4", 34962)}
        m["primitives"] = [{"attributes": a, "indices": por(p["F"].reshape(-1, 1).astype(np.uint32), "SCALAR", 34963), "material": m["primitives"][0]["material"]}]
    if partes:
        raise RuntimeError(f"peças que o arquivo não tem: {sorted(partes)}")
    j["accessors"], j["bufferViews"] = acessos, vistas
    while len(dados) % 4:
        dados.append(0)
    j["buffers"] = [{"byteLength": len(dados)}]
    j["asset"]["generator"] = "Projeto Mind: Scripts/blender/armas.py"
    t = json.dumps(j, separators=(",", ":")).encode()
    t += b" " * (-len(t) % 4)
    os.makedirs(NOVA, exist_ok=True)
    with open(f"{NOVA}/{modelo}.glb", "wb") as f:
        f.write(struct.pack("<III", 0x46546C67, 2, 12 + 8 + len(t) + 8 + len(dados)) + struct.pack("<II", len(t), 0x4E4F534A) + t + struct.pack("<II", len(dados), 0x004E4942) + dados)
    log(modelo, "gravado,", f"{len(dados) / 1e6:.2f} MB")


def tingir():
    """As cores da paleta das armas e a imagem das runas nos materiais da foto."""
    raiz = os.path.join(os.path.dirname(os.path.abspath(__file__)), "../../Dados")
    p = {}
    for arquivo in ("materiais.json", "arte/materiais.json"):
        if os.path.exists(f"{raiz}/{arquivo}"):
            with open(f"{raiz}/{arquivo}", encoding="utf-8") as f:
                p |= json.load(f).get("weapon", {}).get("parametros", {})
    val = lambda c: (c["r"], c["g"], c["b"]) if isinstance(c, dict) else tuple(c)
    for nome, cor, mr in zip(PALETA, p["pal_color"], p["pal_mr"]):
        nt = P[nome].node_tree
        n = nt.nodes["Principled BSDF"].inputs
        n["Base Color"].default_value = (*[c ** 2.2 for c in val(cor)], 1)
        mr = val(mr) if isinstance(mr, dict) else mr
        n["Metallic"].default_value, n["Roughness"].default_value = mr[0], max(mr[1], .12)
        if nome == "runes":
            t = nt.nodes.new("ShaderNodeTexImage")
            t.image = bpy.data.images.load(f"{ORIGINAIS}/runes.png")
            s = nt.nodes.new("ShaderNodeSeparateColor")
            nt.links.new(t.outputs[0], s.inputs[0])
            nt.links.new(s.outputs[0], n["Emission Strength"])
            n["Emission Color"].default_value = (1, .03, .03, 1)
        if nome == "gem":
            n["Emission Color"].default_value, n["Emission Strength"].default_value = (1, .02, .03, 1), .35


ALCANCE = {"pistol_black": .03, "pistol_chrome": .03, "casing": .01, "cajado": .08}
FOTOS = {
    "sword_2m": [("guarda", (0, 0, .10), (.18, -.95, .22), 28, 1000, 900), ("folha", (0, 0, .80), (.25, -1.1, 1.0), 26, 700, 1000), ("cabo", (0, 0, -.18), (.16, -.75, -.10), 28, 700, 1000)],
    "sword_1m": [("guarda", (0, 0, .02), (.14, -.70, .12), 26, 1000, 900), ("folha", (0, 0, .80), (.2, -.95, .95), 28, 700, 1000)],
    "sword_heavy": [("guarda", (0, 0, .10), (.25, -1.3, .28), 28, 1000, 900), ("folha", (0, 0, 1.55), (.35, -2.0, 1.8), 34, 700, 1000), ("cabo", (0, 0, -.38), (.2, -1.0, -.25), 32, 700, 1000)],
    "pistol_black": [("lado", (.08, 0, 0), (.02, -.55, .12), 34, 1100, 800), ("frente", (.08, 0, .01), (.38, -.40, .16), 34, 1000, 800)],
    "pistol_chrome": [("lado", (.08, 0, 0), (.12, .55, .12), 34, 1100, 800), ("frente", (.08, 0, .01), (.38, .40, .16), 34, 1000, 800)],
    "casing": [], "cajado": [("lua", (0, 0, .96), (.35, -1.45, 1.10), 28, 900, 1000), ("garra", (0, 0, .78), (.30, -.85, .92), 28, 900, 900), ("pega", (0, 0, -.08), (.25, -.9, .02), 28, 600, 1000), ("todo", (0, 0, .04), (.8, -5.6, .5), 26, 420, 1300)]}


def fazer(modelo, partes, foto=None):
    limpas = {}
    if foto:
        tingir()
    for nome, f in partes.items():
        o, limpas[nome] = juntar_peca(nome, f(), ALCANCE.get(nome, .10))
        if foto:
            o.hide_render = False
            for sufixo, alvo, de, campo, L, A in FOTOS[nome]:
                estudio(alvo, de, campo, f"{foto}/{nome}_{sufixo}.jpg", L, A)
        bpy.data.objects.remove(o)
    return limpas


if __name__ == "__main__":
    a = sys.argv[sys.argv.index("--") + 1:]
    pasta = a[a.index("foto") + 1] if "foto" in a else None
    if a[0] == "cajado":
        regravar("mage_staff", fazer("mage_staff", {"cajado": cajado}, pasta))
    elif a[0] == "armas":
        regravar("weapons", fazer("weapons", FEITAS, pasta))
    else:  # só uma, para conferir
        fazer("", {a[0]: FEITAS.get(a[0], cajado)}, pasta)
    log("fim")
