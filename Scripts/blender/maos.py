"""Manopla da tempestade (mão direita) e anel de sangue (mão esquerda) do Mago, moldados sobre a mão do herói.

    blender -b --factory-startup -P Scripts/blender/maos.py -- [foto <pasta>]

As ideias, as posições e os ossos são os de fontes/monsters/build_magic.py. Embaixo das placas entra uma luva de couro que cobre a pele inteira;
cada falange ganha uma placa em ogiva montada na seguinte, e a ponta do dedo um dedal com garra."""
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from arreios import marcar
from armas import *
from heroi import Glb

G = Glb(f"{FEITO}/personagens/hero.glb")
OSSOS = G.ossos()
DEDOS = ("pinky", "ring", "middle", "index")


def _repouso():
    """Onde fica cada osso, tirado das matrizes de ligação."""
    M = G.ler(G.json["skins"][0]["inverseBindMatrices"]).reshape(-1, 4, 4).astype(float)
    p = -np.einsum("nij,nj->ni", M[:, :3, :3], M[:, 3, :3])
    return {n: V3((q[0], -q[2], q[1])) for n, q in zip(OSSOS, p)}


J = _repouso()


def _arvore(partes):
    V, F = [], []
    for p in partes:
        F += (p["F"] + len(V)).tolist()
        V += p["P"].tolist()
    return BVHTree.FromPolygons([V3(v) for v in V], F)


CORPO = {m["name"]: G.parte(m["name"]) for m in G.json["meshes"] if m["name"].startswith("body__h")}
MAO = CORPO["body__h32"]
PELE = _arvore(CORPO.values())
ROUPA = _arvore([*CORPO.values(), G.parte("shirt__h0"), G.parte("shirt__h4")])


class Mao:
    def __init__(s, lado):
        s.l = lado
        s.h, s.cot = J["hand" + lado], J["lowerarm" + lado]
        s.y = (J["middle_01" + lado] - s.h).normalized()
        k = J["index_01" + lado] - J["pinky_01" + lado]
        s.t = (k - s.y * k.dot(s.y)).normalized()
        s.costas = -s.y.cross(s.t) * (1 if lado == "_l" else -1)
        s.ax = (s.h - s.cot).normalized()
        s.L = (s.h - s.cot).length
        s.u = (s.costas - s.ax * s.costas.dot(s.ax)).normalized()
        s.w = s.ax.cross(s.u)
        s.partes = []

    def osso(s, nome):
        return J[nome + s.l]

    def ponta(s, dedo):
        """O fim do dedo: o ponto da pele mais longe ao longo da última falange."""
        a, b = s.osso(dedo + "_02"), s.osso(dedo + "_03")
        d = (b - a).normalized()
        i = OSSOS.index(f"{dedo}_03{s.l}")
        meus = MAO["P"][(MAO["W"] * (MAO["J"] == i)).sum(1) > .5]
        q = (meus - np.array(b[:])) @ np.array(d[:])
        longe = meus[q > q.max() - .004].mean(0)
        return V3(longe)

    def direcoes(s, n, volta=2 * math.pi, inicio=0.0):
        return [s.u * math.cos(inicio + volta * i / n) + s.w * math.sin(inicio + volta * i / n) for i in range(n)]

    def manga(s, c, dirs, folga=2):
        """Raio de fora da roupa em cada direção: a peça veste por cima da manga."""
        r = []
        for d in dirs:
            q = ROUPA.ray_cast(c + d * .075, -d, .075)
            r.append(.075 - q[3] if q[0] is not None else 0.)
        n = len(r)
        k = max(1, round(n / 32 * folga))
        r = [max(r[(i + j) % n] for j in range(-k, k + 1)) for i in range(n)]
        return np.array([sum(r[(i + j) % n] for j in range(-k, k + 1)) / (2 * k + 1) for i in range(n)])

    def por(s, b, pesos, angulo=32):
        """Fecha a peça e prende nos ossos: um nome, ou uma conta que dá os pesos de cada ponto."""
        o = b.obj(smooth_angle=angulo)
        marcar(o, [{pesos + s.l: 1.} if isinstance(pesos, str) else {k + s.l: v for k, v in pesos(p.co).items() if v > 1e-4} for p in o.data.vertices], {n: i for i, n in enumerate(OSSOS)})
        s.partes.append(o)
        return o

    def do_pulso(s, de=.86, ate=.96, maximo=.6):
        def f(p):
            k = min(max(((p - s.cot).dot(s.ax) / s.L - de) / (ate - de), 0), 1) * maximo
            return {"lowerarm": 1 - k, "hand": k}
        return f


def raio(c, d, longe=.10):
    return PELE.ray_cast(V3(c), V3(d), longe)[3] or .012


def saia(b, G_, m, orla=None, espessura=.0009, centro=None):
    """Chapa com borda virada para dentro: parece ter grossura sem precisar da face de baixo. `orla`: (fileiras, material) na borda da frente."""
    G_ = np.asarray(G_, float)
    L, C = G_.shape[:2]
    # normais da chapa, para dobrar a borda
    n = np.cross(np.gradient(G_, axis=0), np.gradient(G_, axis=1))
    n /= np.linalg.norm(n, axis=2, keepdims=True) + 1e-12
    if centro is not None and ((G_ - np.asarray(centro)) * n).sum() < 0:
        n = -n
    E = np.empty((L + 2, C + 2, 3))
    E[1:-1, 1:-1] = G_
    baixo = G_ - n * espessura
    E[0, 1:-1], E[-1, 1:-1], E[1:-1, 0], E[1:-1, -1] = baixo[0], baixo[-1], baixo[:, 0], baixo[:, -1]
    E[0, 0], E[0, -1], E[-1, 0], E[-1, -1] = baixo[0, 0], baixo[0, -1], baixo[-1, 0], baixo[-1, -1]
    k, ouro = orla or (0, m)
    b.grade(E, P[m], mats=[[P[ouro if i >= L + 1 - k else m]] * (C + 1) for i in range(L + 1)])


def luva_de_couro(s, folga=.0011):
    """A pele da mão e do pulso, um milímetro para fora, em couro: a placa nunca mostra pele por baixo."""
    p, n = {k: [] for k in ("P", "N", "UV", "J", "W", "F")}, 0
    for parte in CORPO.values():
        for k in p:
            p[k].append(parte[k] + (n if k == "F" else 0))
        n += len(parte["P"])
    p = {k: np.concatenate(v) for k, v in p.items()}
    q = p["P"] - np.array(s.cot[:])
    t = q @ np.array(s.ax[:]) / s.L
    lado = (t > .84) & (np.linalg.norm(q - np.array(s.h[:]) + np.array(s.cot[:]), axis=1) < .26)
    F = p["F"][lado[p["F"]].all(1)]
    usados = np.unique(F)
    novo = np.full(len(p["P"]), -1)
    novo[usados] = np.arange(len(usados))
    # um ponto por posição, para a normal não abrir nas emendas do mapa
    chave = np.unique(np.round(p["P"][usados] * 1e5).astype(np.int64), axis=0, return_inverse=True)[1].ravel()
    N = np.zeros((chave.max() + 1, 3))
    np.add.at(N, chave, p["N"][usados])
    N = N[chave]
    N /= np.linalg.norm(N, axis=1, keepdims=True) + 1e-12
    V = p["P"][usados] + N * folga
    F = novo[F]
    a3 = np.linalg.norm(np.cross(V[F[:, 1]] - V[F[:, 0]], V[F[:, 2]] - V[F[:, 0]]), axis=1).sum()
    q = p["UV"][usados]
    d1, d2 = q[F[:, 1]] - q[F[:, 0]], q[F[:, 2]] - q[F[:, 0]]
    escala = math.sqrt(a3 / np.abs(d1[:, 0] * d2[:, 1] - d1[:, 1] * d2[:, 0]).sum())
    me = bpy.data.meshes.new("couro")
    me.from_pydata(V.tolist(), [], F.tolist())
    me.materials.append(P["leather"])
    me.uv_layers.new(name="UVMap").data.foreach_set("uv", (q[F.ravel()] * escala).astype(np.float32).ravel())
    me.polygons.foreach_set("use_smooth", np.ones(len(F), bool))
    me.normals_split_custom_set_from_vertices(N.tolist())
    o = bpy.data.objects.new("couro", me)
    bpy.context.scene.collection.objects.link(o)
    marcar(o, [{OSSOS[j]: 0. for j in js} | {OSSOS[j]: float(w) for j, w in zip(js, ws) if w > 0} for js, ws in zip(p["J"][usados], p["W"][usados])], {n: i for i, n in enumerate(OSSOS)})
    s.partes.append(o)


# --- manopla ------------------------------------------------------------------------------------------------------------------------------
def falange(s, dedo, q):
    """Placa em ogiva sobre a falange, com quilha no meio e a borda de ouro montada na placa seguinte."""
    b = Alta(f"{dedo}{q}")
    A = s.osso(f"{dedo}_0{q}")
    E = s.osso(f"{dedo}_0{q + 1}") if q < 3 else s.ponta(dedo)
    bk = s.costas if dedo != "thumb" else (s.costas * .75 + s.t * .65).normalized()
    ax = (E - A).normalized()
    L = (E - A).length
    u = (bk - ax * bk.dot(ax)).normalized()
    w = ax.cross(u)
    fora = lambda c, d: min(raio(c, d), .0155 if q < 3 else .0230)
    if q < 3:
        abre, C = math.radians(118), 13
        g = np.linspace(-1, 1, C)
        t0, t1 = (.24, .97) if q == 1 else (.10, .97)
        ogiva = .30 * (1 - np.abs(g)) ** 1.25
        linhas = []
        for f, o in ((0, .0018), (.12, .0026), (.42, .0032), (.74, .0033), (.86, .0032), (.885, .0044), (1.0, .0046)):
            linha = []
            for x, og in zip(g, ogiva):
                ang = x * abre
                t = t0 - .10 * (1 - abs(x)) + f * (t1 + og * .55 - t0 + .10 * (1 - abs(x))) - .16 * abs(x) ** 2 * f
                c = A + ax * L * t
                d = u * math.cos(ang) + w * math.sin(ang)
                linha.append((c + d * (fora(A + ax * L * min(max(t, .05), .95), d) + o + .0024 * math.exp(-(ang / .30) ** 2) + .0008 * math.exp(-((abs(ang) - 1.05) / .16) ** 2)))[:])
            linhas.append(linha)
        saia(b, linhas, "dark", (2, "gold"), centro=(A + ax * L * .5)[:])
        c = A + ax * L * .46
        r = fora(c, u) + .0050
        b.horn([c - ax * L * .30 + u * (r - .0014), c + u * (r + .0040), c + ax * L * .34 + u * (r - .0006)], .0034, .0008, P["steel"], n=5, k=4, smooth=False)
    else:
        # dedal com garra: começa em volta do dedo e fecha numa lâmina curva
        n = 14
        ang = np.arange(n) * 2 * math.pi / n
        cam = bezier([(A + ax * L * .20)[:], (E - ax * .004)[:], (E + ax * .016 + u * .0025)[:], (E + ax * .032 - u * .0010)[:], (E + ax * .046 - u * .0140)[:]], np.linspace(0, 1, 13))
        linhas, mats = [], []
        for i, p in enumerate(cam):
            f = i / 12
            c = V3(p)
            junto = V3((A + ax * min(max((c - A).dot(ax), L * .1), L * .92))[:])
            k = float(suave(np.float64(f), .30, .52))
            fino = .0088 * (1 - f) ** .85 * 1.18 + .0002
            linha = []
            for a in ang:
                d = u * math.cos(a) + w * math.sin(a)
                r = (1 - k) * (fora(junto, d) + .0026) + k * fino * (1.12 if abs(math.cos(a)) > .9 else .86)
                if (c - A).dot(ax) < L * .99:  # o dedo cabe dentro
                    r = max(r, *(fora(c, u * math.cos(a + e) + w * math.sin(a + e)) + .0030 for e in (-.2, 0, .2)))
                r += .0018 * math.exp(-(math.remainder(a, 2 * math.pi) / .35) ** 2) * (1 - f)
                linha.append((c + d * r)[:])
            linhas.append(linha)
        base = [[(V3(x) + (V3(x) - V3(cam[0])).normalized() * o + ax * dz)[:] for x in linhas[0]] for o, dz in ((-.0012, -.0004), (.0012, -.0004), (.0016, .0016), (.0004, .0026))]
        b.grade(np.array(base + linhas[1:]), P["steel"], True, mats=[[P["gold"]] * n] * 3 + [[P["steel"]] * n] * 12)
    s.por(b, f"{dedo}_0{q}", 34)


def dorso(s):
    """Placa do dorso: nervuras que saem da gema para cada dedo, borda recortada nos nós e cravos com espinho."""
    b = Alta("dorso")
    nos = [s.osso(f"{g}_01") for g in DEDOS]
    R, C = 13, 31
    linhas = []
    toca = lambda p: PELE.ray_cast(p + s.costas * .05, -s.costas, .1)[0]
    for i in range(R):
        f = i / (R - 1)
        linha = []
        for j in range(C):
            x = -.10 + 1.20 * j / (C - 1)
            v = x * 3
            a = min(max(int(math.floor(v)), 0), 2)
            e = nos[a].lerp(nos[a + 1], v - a)
            perto = abs(v - round(v)) if -.2 < v < 3.2 else .5
            fim = e - s.y * (.0010 + .0095 * min(perto * 2, 1) ** 1.6)
            p = (s.h + s.t * ((x - .5) * .054) - s.y * .006).lerp(fim, f)
            q = toca(p) or p + s.costas * .010
            borda = max(abs(x - .5) * 2 - .92, 0) / .28
            alto = .0046 + .0036 * math.sin(math.pi * min(max(x, 0), 1)) + .0028 * math.exp(-((v - min(max(round(v), 0), 3)) / .17) ** 2) * float(suave(np.float64(f), .10, .45)) - .0040 * borda
            linha.append((q + s.costas * (alto + (.0009 if i >= R - 2 else 0)))[:])
        linhas.append(linha)
    # alisa: os raios pegam cada veia da mão, a placa não
    q = np.array(linhas)
    for _ in range(4):
        q[1:-1, 1:-1] = (q[1:-1, 1:-1] * 2 + q[:-2, 1:-1] + q[2:, 1:-1] + q[1:-1, :-2] + q[1:-1, 2:]) / 6
    q[-2] = q[-1] * .16 + q[-3] * .84 + np.array((s.costas * .0010)[:])
    saia(b, q, "dark", (1, "gold"), .0016, centro=((s.h + s.osso("middle_01")) / 2 - s.costas * .03)[:])
    for k in range(4):  # filetes de ouro no alto de cada nervura
        x = (k / 3 + .10) / 1.20 * (C - 1)
        j = int(x)
        linha = q[3:13, j] * (1 - x + j) + q[3:13, min(j + 1, C - 1)] * (x - j)
        b.wire(linha + np.array((s.costas * .0004)[:]), .0011, P["gold"], n=5)
    for g in DEDOS:
        e = s.osso(f"{g}_01")
        p = e + s.costas * (raio(e, s.costas) + .0055)
        M = TR(p) @ s.costas.to_track_quat("Z", "Y").to_matrix().to_4x4()
        b.lathe([(.0106, -.0050), (.0112, -.0016), (.0104, .0004)], P["gold"], n=22, M=M, caps=(False, False))
        b.lathe([(.0100, -.0010), (.0094, .0030), (.0060, .0076), (.0030, .0092)], P["steel"], n=8, smooth=False, M=M)
        b.horn([p + s.costas * .0070, p + s.costas * .0140 + s.y * .0035, p + s.costas * .0205 + s.y * .0140], .0044, .0003, P["steel"], n=6, k=5, smooth=False)
    c = (s.h + s.osso("middle_01")) / 2
    c = c + s.costas * (raio(c, s.costas) + .0085)
    M = TR(c) @ s.costas.to_track_quat("Z", "Y").to_matrix().to_4x4()
    b.lathe([(.0260, -.0060), (.0262, -.0010), (.0236, .0014), (.0222, .0004)], P["dark"], n=30, M=M, caps=(False, False))
    engaste(b, M @ TR((0, 0, .0006)), .0162, .0118, 6)
    s.por(b, "hand", 30)


def punho(s):
    """Três lamas caneladas que abrem para o cotovelo, com ameias góticas, filete de ouro, cravos e espinhos."""
    b = Alta("punho")
    n = 64
    th = np.arange(n) * 2 * math.pi / n
    dirs = s.direcoes(n)
    D = np.array([d[:] for d in dirs])
    eixo = np.array(s.ax[:])
    ameia = np.abs(np.sin(th * 4)) ** .72
    canela = np.abs(np.cos(th * 8)) ** 2.5
    for k, (t0, t1, off) in enumerate(((1.105, .82, .0030), (.89, .59, .0052), (.65, .355, .0082))):
        dentro = np.array([min(raio(s.cot + s.ax * s.L * t0, d, .15), .06) for d in dirs])
        fila = []
        for i, (f, o, sobe, m) in enumerate(((0, -.0020, 0, "dark"), (0, off * .55, 0, "dark"), (.05, off, 0, "dark"), (.10, off + .0006, .02, "dark"), (.13, off - .0002, .03, "dark"), (.17, off + .0008, .05, "dark"), (.45, off + .0026, .25, "dark"), (.78, off + .0060, .70, "dark"),
                              (.915, off + .0076, .93, "dark"), (.93, off + .0068, .95, "dark"), (.955, off + .0092, 1, "gold"), (.985, off + .0100, 1, "gold"), (1.0, off + .0088, 1, "gold"), (.99, off + .0062, 1, "dark"), (.70, off + .0020, .6, "dark"), (.45, off - .0006, .25, None))):
            t = t0 + (t1 - t0) * f
            c = s.cot + s.ax * s.L * t
            R = dentro if k == 0 and i == 0 else np.minimum(s.manga(c, dirs), .041)  # a base do polegar não cabe no punho
            R = R + o + .0013 * canela * sobe * (m == "dark")
            fila.append((np.array(c[:]) + D * R[:, None] - eixo * (.0150 * ameia * sobe)[:, None], m))
        b.grade(np.array([p for p, _ in fila]), P["dark"], True, mats=[[P[m or "dark"]] * n for _, m in fila[:-1]])
        for q in range(8 if k else 0):  # cravos entre as ameias
            x = math.pi / 4 * q
            c = s.cot + s.ax * s.L * (t0 + (t1 - t0) * .30)
            d = s.u * math.cos(x) + s.w * math.sin(x)
            r = float(s.manga(c, dirs)[(q * 8) % n])
            b.lathe([(.0050, -.003), (.0050, .0008), (.0034, .0030), (1e-4, .0038)], P["gold"], n=10, smooth=False, M=TR(c + d * (r + off + .0012)) @ d.to_track_quat("Z", "Y").to_matrix().to_4x4())
    for i in range(5):  # espinhos
        x = (i - 2) * .55
        c = s.cot + s.ax * s.L * .405
        d = s.u * math.cos(x) + s.w * math.sin(x)
        p = c + d * (float(s.manga(c, dirs)[round(x / (2 * math.pi) * n) % n]) + .0118)
        L = .047 if i == 2 else .034
        b.lathe([(.0098, -.0040), (.0104, .0006), (.0084, .0026)], P["gold"], n=16, M=TR(p) @ d.to_track_quat("Z", "Y").to_matrix().to_4x4(), caps=(False, False))
        b.horn([p, p + d * .017 - s.ax * .008, p + d * .032 - s.ax * L], .0080, .0004, P["steel"], n=6, k=7, smooth=False)
    s.por(b, s.do_pulso(), 26)


def luva():
    s = Mao("_r")
    luva_de_couro(s)
    for g in (*DEDOS, "thumb"):
        for q in (1, 2, 3):
            falange(s, g, q)
    dorso(s)
    punho(s)
    return s.partes


# --- anel ---------------------------------------------------------------------------------------------------------------------------------
def petala(b, M, a, r0, r1, larga, sobe, enrola, m):
    """Pétala de ferro batido: concha que se abre, com a beirada enrolada para fora e a ponta em bico."""
    d, e = np.array((math.cos(a), math.sin(a), 0)), np.array((-math.sin(a), math.cos(a), 0))
    F = []
    for f in np.linspace(0, 1, 6):
        q = np.linspace(-1, 1, 5)
        meia = larga * (.45 + .95 * f - .75 * f * f) * (1 - .55 * max(f - .8, 0) / .2)
        rr = r0 + (r1 - r0) * f + enrola * max(f - .55, 0) ** 2 * 3
        zz = sobe * (1.55 * f - .85 * f * f) - .0016 * np.abs(q) ** 2 * f
        F.append(d * (rr + .0012 * (np.abs(q) < .1))[:, None] - d * (.0014 * np.abs(q) ** 2 * (1 - f))[:, None] + e * (q * meia)[:, None] + np.stack([q * 0, q * 0, zz], 1))
    F = np.array(F)
    n = np.cross(np.gradient(F, axis=0), np.gradient(F, axis=1))
    n /= np.linalg.norm(n, axis=2, keepdims=True) + 1e-12
    A = b.grade(F + n * .0003, P[m], M=M)
    B = b.grade(F - n * .0003, P[m], M=M, avesso=True)
    b.costura(A, B, P[m])


def aro(s, dedo, grande):
    b = Alta("anel_" + dedo)
    A, E = s.osso(dedo + "_01"), s.osso(dedo + "_02")
    ax = (E - A).normalized()
    c = A + ax * (E - A).length * .58
    u = (s.costas - ax * s.costas.dot(ax)).normalized()
    w = ax.cross(u)
    dirs = [u * math.cos(x) + w * math.sin(x) for x in np.arange(32) * math.pi / 16]
    R = np.array([min(raio(c, d), .013) for d in dirs])
    R = (np.roll(R, 1) + R * 2 + np.roll(R, -1)) / 4
    D = np.array([d[:] for d in dirs])
    volta = lambda dz, o: np.array(c[:]) + np.array(ax[:]) * dz + D * (R + o)[:, None]
    meia = .0052 if grande else .0017
    b.grade(np.array([volta(-meia, -.0004), volta(-meia, .0016), volta(-meia * .72, .0026), volta(-meia * .45, .0014), volta(meia * .45, .0014), volta(meia * .72, .0026), volta(meia, .0016), volta(meia, -.0004)]), P["gold"], True)
    if grande:
        # sarça de ferro correndo no sulco
        i = np.arange(64)
        g = i * 2 * math.pi / 64
        Rf = np.interp(g, np.arange(33) * math.pi / 16, np.append(R, R[0]))
        d = np.cos(g)[:, None] * np.array(u[:]) + np.sin(g)[:, None] * np.array(w[:])
        for fase in (0, math.pi):
            b.wire(np.array(c[:]) + np.array(ax[:]) * (.0021 * np.sin(g * 9 + fase))[:, None] + d * (Rf + .0026 + .0006 * np.cos(g * 9 + fase))[:, None], .0008, P["dark"], n=4, closed=True)
        topo = c + u * (float(R[0]) + .0042)
        M = TR(topo) @ u.to_track_quat("Z", "Y").to_matrix().to_4x4()
        b.lathe([(.0050, -.0045), (.0070, -.0030), (.0092, -.0004), (.0088, .0014)], P["gold"], n=24, M=M, caps=(False, False))
        for i in range(7):
            petala(b, M, 2 * math.pi * i / 7, .0070, .0172, .0062, .0030, .0040, "dark")
        for i in range(6):
            petala(b, M, 2 * math.pi * (i + .5) / 6, .0062, .0136, .0058, .0066, .0030, "red")
        for i in range(5):
            petala(b, M, 2 * math.pi * (i + .2) / 5, .0052, .0092, .0046, .0092, .0016, "red")
        gema(b, M @ TR((0, 0, .0044)), .0058, .0086, 7)
        for i in range(6):
            x = 2 * math.pi * (i + .25) / 6
            d = V3((math.cos(x), math.sin(x), .12))
            b.horn([M @ (d * .0120), M @ (d * .0185), M @ (d * .0250 + V3((0, 0, -.0016)))], .0016, .0002, P["steel"], n=5, k=4, smooth=False)
    s.por(b, dedo + "_01", 36)


def correntes(s):
    """Bracelete com espinhos, medalhão nas costas da mão e as correntes finas entre eles."""
    b = Alta("correntes")
    c0 = s.cot + s.ax * s.L * .985
    dirs = s.direcoes(48)
    D = np.array([d[:] for d in dirs])
    R = np.max([s.manga(c0 + s.ax * d, dirs) for d in (-.017, 0, .012)], axis=0)
    volta = lambda dz, o: np.array(c0[:]) + np.array(s.ax[:]) * dz + D * (R + o)[:, None]
    P_ = [(-.0180, -.001, "gold"), (-.0180, .0036, "gold"), (-.0160, .0056, "gold"), (-.0136, .0050, "dark"), (-.0125, .0036, "dark"), (-.0060, .0044, "dark"), (0, .0050, "dark"), (.0060, .0044, "dark"), (.0125, .0036, "gold"), (.0136, .0050, "gold"), (.0160, .0056, "gold"), (.0180, .0036, "gold"), (.0180, -.001, None)]
    b.grade(np.array([volta(z, o) for z, o, _ in P_]), P["dark"], True, mats=[[P[m]] * 48 for *_, m in P_[:-1]])
    for i, d in enumerate(dirs):
        if i % 6 == 0:
            p = V3(volta(0, .0044)[i])
            b.lathe([(.0046, -.001), (.0046, .0010), (.0032, .0020)], P["gold"], n=8, smooth=False, M=TR(p) @ d.to_track_quat("Z", "Y").to_matrix().to_4x4(), caps=(False, False))
            b.horn([p, p + d * .0070, p + d * .0140 - s.ax * .0045], .0032, .0003, P["steel"], n=5, k=4, smooth=False)
        elif i % 6 == 3:
            gema(b, TR(V3(volta(0, .0046)[i])) @ d.to_track_quat("Z", "Y").to_matrix().to_4x4(), .0026, .0022, 5)

    def pele(p, o):
        q = PELE.ray_cast(p + s.costas * .05, -s.costas, .1)[0]
        return (q or p + s.costas * .012) + s.costas * o
    m = pele((s.h + s.osso("middle_01")) / 2, .0052)
    M = TR(m) @ s.costas.to_track_quat("Z", "Y").to_matrix().to_4x4()
    b.lathe([(.0125, -.0022), (.0130, .0002), (.0118, .0014), (.0106, .0006)], P["dark"], n=26, M=M, caps=(False, False))
    for i in range(8):  # medalhão em rosácea
        x = i * math.pi / 4
        b.lathe([(.0026, -.001), (.0024, .0012), (1e-4, .0022)], P["gold"], n=8, smooth=False, M=M @ TR((math.cos(x) * .0114, math.sin(x) * .0114, .0008)))
    engaste(b, M @ TR((0, 0, .0006)), .0066, .0058, 4)
    for g in ("index", "middle", "pinky"):
        e = pele(s.osso(g + "_01"), .0042)
        corrente(b, [m, pele(m.lerp(e, .25), .0040), pele(m.lerp(e, .5), .0038), pele(m.lerp(e, .75), .0038), e], .0030, .00085, "steel")
    for d in (-1, 0, 1):
        x = d * .7
        i = round(x / (2 * math.pi) * 48) % 48
        e = V3(volta(.0150, .0040)[i])
        corrente(b, [m, pele(m.lerp(e, .3), .0042), pele(m.lerp(e, .6), .0044), e], .0030, .00085, "steel")
    s.por(b, lambda p: (lambda k: {"lowerarm": 1 - k, "hand": k})(min(max(((p - s.cot).dot(s.ax) / s.L - .96) / .14, 0), 1)), 30)
    # do nó do dedo até a rosa
    b = Alta("elo")
    A, E = s.osso("middle_01"), s.osso("middle_02")
    corrente(b, [A + s.costas * (raio(A, s.costas) + .0045), A.lerp(E, .3) + s.costas * .0150, A.lerp(E, .5) + s.costas * .0145], .0030, .00085, "steel")
    s.por(b, "middle_01", 30)


def anel_de_sangue():
    s = Mao("_l")
    aro(s, "middle", True)
    aro(s, "pinky", False)
    aro(s, "index", False)
    correntes(s)
    return s.partes


def fotografar(o, s, nome, pasta):
    """A peça com a pele e a manga da camisa por baixo."""
    for parte, cor in (("body__h32", (.55, .33, .26)), ("body__h0", (.55, .33, .26)), ("shirt__h0", (.75, .76, .80)), ("shirt__h4", (.75, .76, .80))):
        p = G.parte(parte)
        me = bpy.data.meshes.new(parte)
        me.from_pydata(p["P"].tolist(), [], p["F"].tolist())
        me.polygons.foreach_set("use_smooth", np.ones(len(p["F"]), bool))
        m = material(parte)
        m.node_tree.nodes["Principled BSDF"].inputs["Base Color"].default_value = (*cor, 1)
        me.materials.append(m)
        x = bpy.data.objects.new(parte, me)
        bpy.context.scene.collection.objects.link(x)
    for x in bpy.context.scene.objects:
        x.hide_render = False
    m = s.osso("middle_01")
    for vista, alvo, de, campo in (("costas", s.h.lerp(m, .7), m + s.costas * .52 + s.y * .10 - s.t * .06, 26), ("lado", s.h.lerp(m, .5), m + s.costas * .30 + s.t * .46, 28), ("punho", s.cot.lerp(s.h, .75), s.h + s.costas * .70 - s.t * .22 - s.ax * .20, 28)):
        estudio(alvo, de, campo, f"{pasta}/{nome}_{vista}.jpg", 900, 900)


if __name__ == "__main__":
    a = sys.argv[sys.argv.index("--") + 1:]
    pasta = a[a.index("foto") + 1] if "foto" in a else None
    if pasta:
        tingir()
    limpas = {}
    for nome, f, lado in (("luva", luva, "_r"), ("anel", anel_de_sangue, "_l")):
        if a and a[0] in ("luva", "anel") and a[0] != nome:
            continue
        o, limpas[nome] = juntar_peca(nome, f(), .05)
        if pasta:
            fotografar(o, Mao(lado), nome, pasta)
        for x in list(bpy.data.objects):
            if x.type == "MESH":
                bpy.data.objects.remove(x)
    if len(limpas) == 2:
        regravar("mage_hands", limpas)
    log("fim")
