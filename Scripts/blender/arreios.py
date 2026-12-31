"""Os seis inimigos em alta: corpo esculpido, olhos novos, armadura, roupa e armas, sobre o mesmo esqueleto de antes.

    blender -b --factory-startup -P Scripts/blender/arreios.py -- <classe> [foto <pasta>]

Precisa de corpo.py já rodado para a espécie. Grava ACERVO/feito/personagens/<classe>.glb: nós, pele e soquetes do arquivo original,
com a malha trocada. Assim os clipes, as armas, a capa e o boneco de trapos continuam servindo."""
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from ferraria import *

C, NOVA = classes, f"{SAIDA}"
ESCONDE = ("tanga", "cinto", "couraca", "colete", "peitoral", "bracal", "greva", "faixa_", "pano", "elmo", "lenco", "manto", "capa")
TRONCO = ("spine_01", "spine_02", "spine_03", "clavicle_l", "clavicle_r")


class Kit(gear.Kit):
    def __init__(s, tipo, semente=7):
        z = np.load(f"{SAIDA}/{tipo}_corpo.npz")
        s.tipo, s.c = tipo, {k: z[k] for k in z.files}
        s.b = s._malha("corpo", s.c["P"], s.c["F"])
        with bpy.data.libraries.load(f"{FONTES}/fontes/monsters/{tipo}_rig.blend") as (_, para):
            para.objects = ["Rig"]
        s.r = para.objects[0]
        bpy.context.scene.collection.objects.link(s.r)
        s.J = {b.name: V3(b.head_local) for b in s.r.data.bones}
        s.rg, s.parts, s.peles = random.Random(semente), [], {}
        s.T = BVHTree.FromPolygons(s.c["P"].tolist(), s.c["F"].tolist())
        nomes = [str(n) for n in s.c["ossos"]]
        s.W = [{nomes[q]: float(w[q]) for q in np.argsort(-w)[:4] if w[q] > .01} for w in s.c["W"]]
        s.kd = KDTree(len(s.W))
        for i, p in enumerate(s.c["P"]):
            s.kd.insert(p, i)
        s.kd.balance()
        s.lips, s.ears = s.c["lips"] > .3, s.c["ears"] > .3
        s.mapa = Mapa(tipo)

    def _malha(s, nome, P_, F):
        me = bpy.data.meshes.new(nome)
        me.from_pydata(P_.tolist(), [], F.tolist())
        me.update()
        o = bpy.data.objects.new(nome, me)
        bpy.context.scene.collection.objects.link(o)
        return o

    def boca(s, qual, *a, **k):
        """Dentes: os lábios lidos são os da malha de partida, que ainda têm a boca bem separada."""
        antes = s.b, s.lips
        m = s.mapa
        s.b, s.lips = s._malha("labios", m.co, m.quads), m.regioes["lips"] > .3
        qual(s, *a, **k)
        bpy.data.objects.remove(s.b)
        s.b, s.lips = antes

    def band(s, b, c, ax, h, off=.008, th=.010, m="leather", n=28, far=.6, rim=None, wob=0., ref=None, smooth=2, taper=0., reto=False):
        """Cinta em volta do corpo: beiradas arredondadas e, nas largas, um vinco de costura junto delas."""
        c, ax = V3(c), V3(ax).normalized()
        if h > .045 and not s.fino:
            perfil = [(-.5, -.35), (-.5, .55), (-.485, .88), (-.45, 1.), (-.38, 1.), (-.365, .74), (-.345, .74), (-.33, 1.), (-.12, 1.05), (.12, 1.05), (.33, 1.), (.345, .74), (.365, .74), (.38, 1.), (.45, 1.), (.485, .88), (.5, .55), (.5, -.35)]
        else:
            perfil = [(-.5, -.35), (-.5, .55), (-.40, .95), (0, 1.08), (.40, .95), (.5, .55), (.5, -.35)]
        n = max(16, min(48, int(n * 1.3)))
        R, D = [], None
        for t in np.linspace(-.5, .5, 7):
            pts, D = s.ring(c + ax * h * t, ax, n, far, 0, smooth + 1, ref)
            R.append([(p - c - ax * h * t).length for p in pts])
        R = np.array(R)
        firme = np.stack([(R[max(i - 1, 0)] + 2 * R[i] + R[min(i + 1, 6)]) / 4 for i in range(7)])
        firme = np.repeat(np.median(R[:3], 0)[None], 7, 0) if reto else np.maximum(firme * .7 + firme.mean(0) * .3, R - .002)
        D = np.array([d[:] for d in D])
        raio = lambda t: np.array([np.interp(t, np.linspace(-.5, .5, 7), firme[:, i]) for i in range(n)])
        base = lambda t: np.array((c + ax * h * t)[:])
        torto = np.array([s.rg.uniform(-1, 1) for _ in range(n)]) * wob
        torto = (np.roll(torto, 1) + 2 * torto + np.roll(torto, -1)) / 2
        b.grade([base(t) + D * (raio(t) + (off + th * o if o > 0 else th * o) + (torto if o > 0 else 0) + taper * (t + .5))[:, None] for t, o in perfil], P[m], True)
        if rim:
            for t in (-.44, .44):
                b.wire(base(t) + D * (raio(t) + off + th * .9 + taper * (t + .5))[:, None], rim[1], P[rim[0]], n=5, closed=True)
        return lambda t, o=1.: (base(t) + D * (raio(t) + off + th * o)[:, None], D)

    def studs(s, b, pts, D, r=.011, m="steel", step=1, k=0):
        for i, (p, d) in enumerate(zip(pts, D)):
            if i % step == k:
                b.lathe([(r, 0), (r * .86, r * .5), (1e-4, r * .86)], P[m], n=4, M=TR(p) @ d.to_track_quat("Z", "Y").to_matrix().to_4x4())

    fino = False

    def wraps(s, *a, **k):
        s.fino = True
        super().wraps(*a, **k)
        s.fino = False

    def raios(s, Z, T, longe=.5, y=None):
        """Distância do meio do tronco à pele, por altura e ângulo (0 é a frente)."""
        R = np.empty((len(Z), len(T)))
        ys = s.J["spine_02"].y if y is None else y
        for i, z in enumerate(Z):
            for k, t in enumerate(T):
                d = s.T.ray_cast(V3((0, ys, z)), V3((math.sin(t), -math.cos(t), 0)), longe)[3]
                R[i, k] = d if d is not None else longe
        return R, ys


# --- peças redesenhadas ------------------------------------------------------------------------------------------------------------------
def casca(K, nome, baixo, alto, off, th, m, aberta=0.0, laminas=(), degrau=.007, aro=None, lift=None, nt=76, nz=20, rebites=0, liso=2.0, pesos=TRONCO):
    """Peça que veste o tronco: `baixo` e `alto` são as alturas da borda por ângulo; `aberta` deixa a frente sem fechar."""
    T = np.linspace(aberta, 2 * math.pi - aberta, nt, endpoint=aberta > 0)
    Tn = (T + math.pi) % (2 * math.pi) - math.pi
    lo, hi = baixo(Tn), alto(Tn)
    Z = np.arange(lo.min() - .02, hi.max() + .02, .012)
    R, y0 = K.raios(Z, T)
    cheio = np.pad(R, ((6, 6), (0, 0)), "edge")
    voltas = [np.roll(cheio, k, 1) for k in range(-3, 4)] if not aberta else [np.pad(cheio, ((0, 0), (3, 3)), "edge")[:, 3 + k:3 + k + nt] for k in range(-3, 4)]
    g = np.exp(-(np.arange(-3, 4) / liso) ** 2)
    suaves = sum(v * w for v, w in zip(voltas, g)) / g.sum()
    suaves = sum(np.roll(suaves, k, 0) * w for k, w in zip(range(-3, 4), g)) / g.sum()
    suaves = np.maximum(suaves[6:-6], R - .004)
    V = list(np.linspace(0, 1, nz))
    for c in laminas:
        V = [v for v in V if abs(v - c) > .012] + [c - .004, c + .004]
    V = np.array(sorted(V))
    def extra(v):
        antes = 0.0
        for c in sorted(laminas):
            if v < c:
                return degrau * (1 - (v - antes) / (c - antes)) if antes or v >= 0 else 0
            antes = c
        return 0.0
    G = np.empty((len(V), nt, 3))
    for i, v in enumerate(V):
        z = lo + (hi - lo) * v
        r = np.array([np.interp(q, Z, suaves[:, k]) for k, q in enumerate(z)]) + off + extra(v)
        if lift is not None:
            r = r + lift(Tn, z)
        G[i] = np.stack([np.sin(T) * r, y0 - np.cos(T) * r, z], 1)
    fora = np.stack([np.sin(T), -np.cos(T), T * 0], 1)[None]
    bordo = np.minimum(1, np.minimum(V, 1 - V) * 26 + .35)[:, None, None]
    E, I = G + fora * th * bordo, G - fora * .001
    w = lambda p: K.near(p, only=pesos)

    def f(b):
        A, B = b.grade(E, P[m], not aberta, avesso=False), b.grade(I, P[m], not aberta, avesso=True)
        if aberta:
            b.costura(A, B, P[m])
        else:
            for i in (0, -1):
                for k in range(nt):
                    q = (k + 1) % nt
                    b.face([A[i][k], B[i][k], B[i][q], A[i][q]], P[m], [(0, 0), (.01, 0), (.01, .01), (0, .01)], True)
    o = K.add(nome, f, w, smooth=50)
    if aro:
        def orla(b):
            for i in (0, -1):
                b.wire(E[i] + fora[0] * .001, aro[1], P[aro[0]], n=7, closed=not aberta)
            if aberta:
                for k in (0, -1):
                    b.wire(E[:, k], aro[1], P[aro[0]], n=7)
        K.add("orla", orla, w)
    if rebites:
        def pontos(b):
            for i in (1, -2):
                for k in range(0, nt, rebites):
                    b.lathe([(.0085, -.001), (.0074, .004), (.001, .0070)], P[aro[0] if aro else "steel"], n=4, M=TR(V3(E[i][k] + fora[0][k] * .001)) @ V3(fora[0][k]).to_track_quat("Z", "Y").to_matrix().to_4x4())
        K.add("rebites", pontos, w)
    return o


def ombreira(K, s, n=3, size=.20, spikes=4, m="iron", sk=False, rise=.02, aro="steel"):
    """Lâminas batidas que se cobrem, com quilha, friso cavado, borda enrolada e espigões."""
    J, el = np.array(K.J["upperarm" + s][:]), np.array(K.J["lowerarm" + s][:])
    ax = (el - J) / np.linalg.norm(el - J)
    top, fr = np.array([0, 0, 1.0]), np.array([0, 1.0, 0])
    out = ax - top * ax[2]
    out /= np.linalg.norm(out)
    k_ = size / .20
    W = lambda p: (lambda t: {"clavicle" + s: 1 - t, "upperarm" + s: t})(min(max(.25 + float((np.array(p[:]) - J) @ ax) * 2.4, 0), .85))
    u, v = np.linspace(-1, 1, 27), np.array([0, .16, .32, .48, .64, .755, .79, .82, .855, .93, 1.0])
    w = u * 1.72

    def f(b):
        for k in range(n):
            q = J + ax * (.02 + .085 * k * k_) + top * (rise - .006 * k)
            R0 = size * (1 - .10 * k)
            bico = .16 * np.abs(np.cos(w * 1.75)) ** 3 * suave(v, .5, 1)[:, None]
            a = -1.02 + 2.16 * v[:, None] + bico
            r = R0 * (np.cos(a) * .42 + .60) * (1 + .018 * np.cos(w * 3)) + size * .040 * np.exp(-(w / .085) ** 2) * (1 - .5 * v[:, None])
            r = r - .0026 * k_ * ((v > .77) & (v < .84))[:, None]
            # nunca por dentro do braço: a lâmina passa por cima da pele com folga
            base = q + ax * (np.sin(a) * R0 * .52 + .028 * k * k_)[..., None]
            pele = np.array([[K.T.ray_cast(V3(base[i, j]), V3(top * math.cos(w[j]) + fr * math.sin(w[j]) * 1.02), .4)[3] or 0 for j in range(len(w))] for i in range(len(v))])
            for _ in range(3):
                E_ = np.pad(pele, 1, "edge")
                pele = np.maximum(pele, (E_[:-2, 1:-1] + E_[2:, 1:-1] + E_[1:-1, :-2] + E_[1:-1, 2:]) / 4)
            r = np.maximum(r, np.where(pele < size * 1.6, pele + .013 * k_ + .004 * (n - k), 0))
            G = q + ax * (np.sin(a) * R0 * .52 + .028 * k * k_)[..., None] + ((top * np.cos(w)[:, None] + fr * np.sin(w)[:, None] * 1.02)[None] * r[..., None])
            dentro = np.zeros_like(G)
            dentro[:] = (top * np.cos(w)[:, None] + fr * np.sin(w)[:, None])[None]
            lado = s == "_r"
            A, B = b.grade(G, P[m], avesso=lado), b.grade(G - dentro * .010 * k_, P[m], avesso=not lado)
            b.costura(A, B, P[m])
            beira = np.concatenate([G[:, 0], G[-1, 1:-1], G[::-1, -1]])
            b.wire(beira + np.concatenate([dentro[:, 0], dentro[-1, 1:-1], dentro[::-1, -1]]) * .001, .0068 * k_ ** .7, P[aro], n=6)
            for j in (2, 7, 13, 19, 24):
                p, d = G[9][j], V3(dentro[9][j] + out * .3).normalized()
                b.lathe([(.0115 * k_, -.002), (.0105 * k_, .004), (.001, .009)], P[aro], n=4, M=TR(V3(p)) @ d.to_track_quat("Z", "Y").to_matrix().to_4x4())
        for k in range(spikes):
            t = (k / (max(spikes - 1, 1)) - .5) * 1.9
            d0 = top * math.cos(t) + fr * math.sin(t)
            p = J + ax * .03 + top * rise + d0 * size
            d = d0 + out * .35
            d /= np.linalg.norm(d)
            h = size * (.75 if spikes < 5 else .62) * (1.15 - .35 * abs(t))
            b.lathe([(size * .150, -.012), (size * .150, .004), (size * .125, .012), (size * .095, .016)], P[aro], n=5, M=TR(V3(p + d * .004)) @ V3(d).to_track_quat("Z", "Y").to_matrix().to_4x4())
            tt = np.linspace(0, 1, 10)
            cam = bezier([p - d * .02, p + d * h * .5 + out * .01, p + d * h + out * .05], tt)
            nn = 8
            raio = (size * .112 * (1 - tt) ** .85 + .0008)[:, None] * (1 - .13 * (np.arange(nn) % 2))
            b.grade(np.concatenate([tubo_de(cam, raio, nn, .5), cam[-1:][None].repeat(nn, 1)]), P["steel"], True, smooth=False)
        if sk:
            p = J + ax * .10 + top * (size * .62)
            d = V3(top * .55 + out * .85).normalized()
            caveira(b, TR(V3(p) + d * size * .42) @ (d.to_track_quat("-Y", "Z").to_matrix().to_4x4()), size / .20 * 1.05, horns=.6, res=.2)
    K.add("ombreira" + s, f, W, smooth=48)


def colar(K, n=9, drop=.075, off=.012, up=.040, tilt=1.05):
    """Dentes num cordão que assenta na pele: a volta desce no peito e some atrás do pescoço."""
    nk = K.J["neck_01"]
    k_ = 1.0 if K.tipo == "orc" else .62
    T = np.linspace(-1.95, 1.95, 41)
    pts, D = [], []
    for t in T:
        # de fora para dentro, na altura que a volta tem naquele ângulo
        z = nk.z + (.024 - .185 * math.cos(t * .80) ** 2 * (abs(t) < 1.96)) * k_ + up * .3
        q, nrm = K.T.ray_cast(V3((math.sin(t) * .50, nk.y - math.cos(t) * .50, z)), V3((-math.sin(t), math.cos(t), 0)), 1.)[:2]
        if q is None:
            q, nrm = V3((math.sin(t) * .09 * k_, nk.y - math.cos(t) * .09 * k_, z)), V3((math.sin(t), -math.cos(t), 0))
        pts.append((q + nrm * off * .7)[:])
        D.append(nrm[:])
    pts, D = np.array(pts), np.array(D)
    for _ in range(3):
        pts[1:-1] = (pts[:-2] + 2 * pts[1:-1] + pts[2:]) / 4
    wt = lambda p: K.near(p, only=("spine_03", "neck_01", "clavicle_l", "clavicle_r"))
    L = np.concatenate([[0], np.cumsum(np.linalg.norm(np.diff(pts, axis=0), axis=1))])

    def f(b):
        b.grade(tubo_de(pts, .0052 * k_ ** .6, 5, 14.0), P["rope"], True)
        for i in range(n):
            t = i - (n - 1) / 2
            s = L[len(L) // 2] + t * drop * .62
            q, d = V3([np.interp(s, L, pts[:, e]) for e in range(3)]), V3([np.interp(s, L, D[:, e]) for e in range(3)]).normalized()
            l = drop * (.78 - .05 * abs(t)) * (1 if i % 3 else 1.25)
            if i % 2:
                b.lathe([(.0045, -.006), (.0085, -.003), (.0085, .003), (.0045, .006)], P["iron"], n=4, M=TR(q) @ RO(90, "Y"))
            # a ponta pousa na pele, l abaixo do cordão
            h_ = V3((d.x, d.y, 0)).normalized()
            pe, np_ = K.T.ray_cast(q + h_ * .2 - V3((0, 0, l)), -h_, .4)[:2]
            pe = pe + np_ * .010 if pe is not None else q - V3((0, 0, l))
            chifre(b, [q + d * .004, (q + pe) / 2 + d * .018, pe], .0105, DENTE if i % 3 else "ivory", n=7, k=8, aneis=0, semente=i)
    K.add("colar", f, wt)


def tranca(K, n=11, L=.24, mt="black"):
    """Rastafári preso no alto por argola de ferro: cordas torcidas, com contas em algumas."""
    h = K.J["head"]
    t0 = K.hit(V3((0, h.y + .03, h.z + .05)), (0, .35, 1))[0]
    M = TR(t0 - V3((0, 0, .010))) @ RO(-20, "X")

    def f(b):
        b.lathe([(.033, 0), (.0405, .004), (.042, .015), (.042, .024), (.0405, .034), (.033, .038)], P["iron"], n=14, M=M, caps=(False, False))
        a = np.arange(20) * 2 * math.pi / 20
        b.grade([np.stack([np.cos(a) * r * (1 + .05 * np.cos(a * 9)), np.sin(a) * r * (1 + .05 * np.cos(a * 9)), a * 0 + z], 1) for r, z in ((.058, -.022), (.047, -.008), (.036, .004), (.031, .05), (.026, .066), (.012, .074), (.001, .076))], P[mt], True, M)
        tt = np.linspace(0, 1, 20)
        for i in range(n):
            g = 2 * math.pi * i / n
            d = V3((math.cos(g) * .8, .55 + .5 * math.sin(g), 0))
            l = L * K.rg.uniform(.75, 1.15)
            q = t0 + V3((0, .012, .045))
            cam = bezier([q[:], (q + V3((d.x * .05, d.y * .05, .045)))[:], (q + V3((d.x * .10, d.y * .10 + .02, -.02)))[:], (q + V3((d.x * .10, d.y * .11 + .035, -l)))[:]], tt)
            nn = 8
            r = (.0135 * (1 - .5 * tt) * (1 - .8 * suave(tt, .93, 1)))[:, None] * (1 + .17 * np.cos(np.arange(nn) * math.pi * .5 + tt[:, None] * 0)) * (1 + .06 * np.sin(tt * 60 + i))[:, None]
            b.grade(np.concatenate([tubo_de(cam, r, nn, 9.0), cam[-1:][None].repeat(nn, 1)]), P[mt], True)
            if i % 3 == 0:
                k = int(13 + 3 * K.rg.random())
                e = V3(cam[k + 1] - cam[k - 1]).normalized()
                b.lathe([(.0105, -.010), (.0135, -.007), (.0135, .007), (.0105, .010)], P["gold" if i % 2 else DENTE], n=8, M=TR(V3(cam[k])) @ e.to_track_quat("Z", "Y").to_matrix().to_4x4(), caps=(False, False))
    K.add("tranca", f, "head", smooth=60)


def moicano(K, n=96, H=.135, mt="red"):
    """Crista de mechas em três fileiras, mais alta perto da testa."""
    h = K.J["head"]

    def f(b):
        tt = np.linspace(0, 1, 7)
        for i in range(n):
            u = (i + K.rg.uniform(-.4, .4)) / (n - 1)
            a = math.radians(-58 + 150 * min(max(u, 0), 1))
            x = ((i % 3) - 1) * .0085 + K.rg.uniform(-.003, .003)
            p = K.hit(V3((x * .5, h.y + .02, h.z + .07)), V3((x * 4, math.sin(a), math.cos(a))))[0]
            if p is None:
                continue
            d = V3((0, math.sin(a), math.cos(a)))
            l = H * (1 - .35 * abs(u - .42) * 2) * K.rg.uniform(.72, 1.18) * (1 - .25 * abs((i % 3) - 1))
            cam = bezier([(p - d * .008)[:], (p + d * l * .5 + V3((x * .3, .010, 0)))[:], (p + d * l * .92 + V3((x * 2.2 + K.rg.uniform(-.012, .012), .045 + K.rg.uniform(-.01, .015), 0)))[:]], tt)
            r = .0095 * (1 - tt) ** .55 * (.75 + .25 * np.sin(tt * math.pi)) + .0004
            b.grade(np.concatenate([tubo_de(cam, r, 5, K.rg.uniform(-1, 1), .62), cam[-1:][None].repeat(5, 1)]), P[mt], True)
    K.add("moicano", f, "head", smooth=75)


def pelagem(K, nome, onde, n, L, m=PELO, para=(0, 0, -1), w=None, r=.0068):
    """Mechas caídas numa região do corpo: `onde(centro, normal)` escolhe as faces."""
    F = [p for p in K.b.data.polygons if onde(p.center, p.normal)]
    A = np.cumsum([p.area for p in F])

    def f(b):
        tt = np.linspace(0, 1, 4)
        for _ in range(n):
            p = F[int(np.searchsorted(A, K.rg.random() * A[-1]))]
            q = [K.rg.random() for _ in range(3)]
            c = sum((K.b.data.vertices[v].co * x for v, x in zip(p.vertices, q)), V3()) / sum(q)
            N = p.normal
            # vizinhas correm juntas: o rumo muda devagar pelo corpo, e só um pouco de mecha para mecha
            onda = V3([float(perlin(np.array([c[:]]) * 9, 1, 41 + e)[0]) for e in range(3)])
            d = N * .22 + V3(para) * .85 + onda * .75 + V3([K.rg.uniform(-.13, .13) for _ in range(3)])
            d = (d - N * min(0, d.dot(N) - .10)).normalized()
            l = L * K.rg.uniform(.6, 1.35) * (1 + .5 * onda.x)
            cam = bezier([(c - N * .004)[:], (c + N * l * .26 + d * l * .30)[:], (c + N * l * .02 + d * l)[:]], tt)
            raio = r * K.rg.uniform(.7, 1.2) * (1 - tt) ** .6 + .0004
            b.grade(np.concatenate([tubo_de(cam, raio, 3, .4, .6), cam[-1:][None].repeat(3, 1)]), P[m], True)
    K.add(nome, f, w, smooth=80)


def segurar(K, nome, fn, lado="_r", roll=0., sangue=(9, 10)):
    """Arma presa ao soquete: o Z da peça vira o Y do osso. `sangue` é a faixa da altura onde ele aparece."""
    M = K.r.data.bones["weapon" + lado].matrix_local @ Matrix(((1, 0, 0, 0), (0, 0, 1, 0), (0, -1, 0, 0), (0, 0, 0, 1))) @ RO(roll, "Z")
    o = K.add(nome, fn, "weapon" + lado, smooth=38)
    co = vetor(o.data.vertices, "co", 3).astype(np.float64)
    q = suave(co[:, 2], *sangue) * suave(fbm(co, 13, 4) + .35 * perlin(co * np.array([1, 1, .3]), 40, 9), -.02, .34)
    o.data.attributes.new("mancha", "FLOAT", "POINT").data.foreach_set("value", q.astype(np.float32))
    o.data.transform(M)
    return o


# --- as seis classes: as medidas são as de fontes/monsters/classes.py ------------------------------------------------------------------------
def ork_bruto(K):
    J = K.J
    z = J["pelvis"].z + .055
    K.boca(C.mouth, .066, .026, 6)
    C.loin(K, z, .46, m="leather", side=8, col2="cloth")
    C.belt(K, z, .105, s=1.05)
    C.strap(K, (-.30, 0, J["spine_03"].z + .27), (.26, 0, J["spine_01"].z - .02), .062)
    ombreira(K, "_l", 3, .200, 4, rise=-.005)
    C.bracer(K, "_l", .20, .86, bands=3)
    C.bracer(K, "_r", .20, .86, spikes=5, bands=3)
    C.legwraps(K, "cloth")
    colar(K, 9)
    tranca(K, 11, .22)
    C.earrings(K)
    segurar(K, "clava", lambda b: clava(b, 1.18, .029, .098, 40), sangue=(.62, .95))


def ork_berserker(K):
    J = K.J
    z, s3 = J["pelvis"].z + .055, J["spine_03"].z
    K.boca(C.mouth, .056, .022, 6, spread=.46)
    C.loin(K, z, .40, m="red", side=8, col2="leather", rag=.09)
    C.belt(K, z, .075, buckle="disc")
    moicano(K)
    C.earrings(K, .026)
    C.shackle(K, "_l")
    C.shackle(K, "_r", 7)
    C.armwraps(K, "_l", "red", .20, .70, 5)
    C.armwraps(K, "_r", "red", .20, .70, 5)
    C.legwraps(K, "leather", .15, .92, 9)
    pelagem(K, "pelo", lambda c, n: c.z > s3 + .20 and abs(c.x) < .40 and c.y > -.10 and c.z < J["neck_01"].z + .05 and n.z > -.2, 620, .120, PELO, (0, .1, -1), lambda p: K.near(p, only=("spine_03", "clavicle_l", "clavicle_r", "upperarm_l", "upperarm_r", "neck_01")))
    K.add("corrente", lambda b: corrente(b, (lambda q: q + [q[0]])(K.ring(V3((0, J["pelvis"].y, z + .055)), (.10, 0, 1), 40, .6, .020)[0]), .022, .0060, "iron"), "pelvis")
    segurar(K, "machado_r", lambda b: machado(b, .60, 1.05, 5), "_r", sangue=(.36, .62))
    segurar(K, "machado_l", lambda b: machado(b, .56, .95, 9), "_l", 180, sangue=(.34, .60))


def ork_chefe(K):
    J = K.J
    z, s3, topo = J["pelvis"].z + .055, J["spine_03"].z, J["neck_01"].z
    K.boca(C.mouth, .080, .036, 6, gold=True)
    C.loin(K, z, .60, m="red", side=8, col2="iron", rag=.10)
    C.belt(K, z, .13, "leather", s=1.35, rim=("gold", .007))
    lado = lambda t: suave(np.abs(np.sin(t)), .60, .93)
    casca(K, "couraca", lambda t: s3 - .125 - .030 * np.exp(-(t / .22) ** 2), lambda t: s3 + .315 - .050 * np.exp(-(t / .30) ** 2) - .215 * lado(t), .014, .013, "dark", laminas=(.13, .26, .39), aro=("gold", .0078), rebites=5, liso=2.6,
          lift=lambda t, q: .012 * np.exp(-(t / .055) ** 2) * suave(q, s3 - .08, s3 + .05) + .010 * suave(q, s3 + .02, s3 + .10) * np.exp(-((np.abs(t) - .42) / .30) ** 2))
    q = K.hit((0, 0, s3 + .10), (0, -1, 0))[0]
    K.add("emblema", lambda b: caveira(b, TR(q + V3((0, -.066, 0))) @ RO(4, "X"), 1.25, "steel", horns=1.1), "spine_03")
    for s in ("_l", "_r"):
        ombreira(K, s, 3, .255, 5, "dark", sk=True, rise=.035, aro="gold")
        C.bracer(K, s, .12, .92, "dark", 6, 3, .010)
        A, B_ = J["calf" + s], J["foot" + s]
        ax, L = (B_ - A).normalized(), (B_ - A).length

        def greva(b):
            K.band(b, A + ax * L * .52, ax, L * .72, .010, .012, "dark", 26, .3, rim=("gold", .006))
            for t in (.24, .48):
                p = K.hit(A + ax * L * t, (0, -1, 0), .3)[0]
                b.horn([p + V3((0, -.012, 0)), p + V3((0, -.06, .02)), p + V3((0, -.10, .07))], .020, .001, P["steel"], n=6, k=6, smooth=False)
        K.add("greva" + s, greva, "calf" + s)
    coroa(K)
    C.cape(K)
    K.J.update({b.name: V3(b.head_local) for b in K.r.data.bones})
    pelagem(K, "gola", lambda c, n: topo - .12 < c.z < topo + .015 and abs(c.x) < .27 and c.y > -.02 and n.z > .05, 260, .090, PELO, (0, .45, -.6), lambda p: K.near(p, only=("spine_03", "clavicle_l", "clavicle_r")), .0075)
    segurar(K, "clava", lambda b: clava(b, 1.42, .033, .135, 54, 7, 2, True, True), sangue=(.80, 1.15))


def coroa(K):
    """Coroa de ferro com friso de ouro, pontas forjadas, gema encastoada e dois chifres de touro."""
    h = K.J["head"]
    c = V3((0, h.y - .012, h.z + .115))

    def f(b):
        aro = K.band(b, c - V3((0, 0, .008)), (0, .22, 1), .058, .006, .012, "dark", 22, .3, rim=("gold", .005), ref=(0, -1, 0), reto=True)
        # a touca de couro fecha a coroa por cima
        borda, _ = aro(.36, -.2)
        meio = borda.mean(0)
        topo = K.hit(V3(meio) + V3((0, 0, .4)), (0, 0, -1), .5)[0].z + .010 - meio[2]
        touca = []
        for k in np.linspace(0, math.pi / 2, 9)[:-1]:
            p = meio + (borda - meio) * np.array([math.cos(k), math.cos(k), 1.])
            p[:, 2] += topo * math.sin(k) + .0035 * np.cos(np.arange(len(p)) * math.tau / len(p) * 7) * math.sin(2 * k)
            touca.append(p)
        b.grade(np.array(touca + [np.tile(meio + [0, 0, topo], (len(borda), 1))]), P["leather"], True)
        base_, D = aro(.10, 1.02)
        salto = len(base_) // 14
        pts, D = [V3(p) for p in base_[::salto][:14]], [V3(d) for d in D[::salto][:14]]
        n_ = len(pts)
        tt = np.linspace(0, 1, 9)
        for i in range(0, 2 * n_, 2):
            pts_, D_ = pts[i // 2], D[i // 2]
            l = (.105 if i else .165) if i % 4 == 0 else .058
            cam = bezier([(pts_ - V3((0, 0, .020)))[:], (pts_ + D_ * .014 + V3((0, 0, l * .5)))[:], (pts_ + D_ * .006 + V3((0, 0, l)))[:]], tt)
            r = (.0165 if i % 4 == 0 else .0115) * np.array([.95, .80, .78, .92, .95, .78, .52, .26, .03])
            b.grade(np.concatenate([tubo_de(cam, r, 6, .0, .62), cam[-1:][None].repeat(6, 1)]), P["steel"], True, smooth=False)
        for s in (1, -1):
            e = max(pts, key=lambda p: p.x * s) - V3((s * .006, 0, 0))
            b.lathe([(.047, -.012), (.049, .000), (.044, .012), (.036, .018)], P["gold"], n=12, M=TR(e) @ V3((s, .05, .08)).to_track_quat("Z", "Y").to_matrix().to_4x4(), caps=(False, False))
            chifre(b, [e - V3((s * .012, 0, 0)), e + V3((s * .12, .01, .01)), e + V3((s * .20, -.03, .10)), e + V3((s * .16, -.12, .27))], .038, "black", n=16, k=40)
        g = TR(pts[0] + D[0] * .006 - V3((0, 0, .022))) @ RO(90, "X")
        b.lathe([(.0225, -.004), (.0235, .002), (.0200, .007), (.0165, .006)], P["gold"], n=12, M=g, caps=(False, False))
        b.lathe([(.0170, .002), (.0150, .010), (.0085, .0145), (1e-4, .0155)], P["gem"], n=8, smooth=False, M=g)
    K.add("coroa", f, "head", smooth=44)


def goblin_ladino(K):
    J = K.J
    z, s3, nk, h = J["pelvis"].z + .030, J["spine_03"].z, J["neck_01"], J["head"]
    K.boca(C.fangs)
    C.loin(K, z, .24, m="cloth", side=0, flare=.05, rag=.05)
    C.belt(K, z, .045, buckle="disc", rim=None, s=.6)
    C.strap(K, (-.16, 0, s3 + .15), (.13, 0, J["spine_01"].z - .01), .034, ring=False)
    for s in ("_l", "_r"):
        C.armwraps(K, s)
    C.legwraps(K, "cloth", .25, .95, 7)
    C.earrings(K, .015, low=True)
    lado = lambda t: suave(np.abs(np.sin(t)), .55, .92)
    casca(K, "colete", lambda t: J["spine_02"].z - .02 + .012 * np.sin(t * 5), lambda t: nk.z - .052 - .085 * lado(t), .006, .0060, "leather", aberta=.30, nt=60, nz=16, aro=("rope", .0030), liso=1.8)
    K.add("lenco", lambda b: [K.band(b, V3((0, nk.y - .002, nk.z - .012 + .016 * k)), V3((.10 * (-1) ** k, -.35, 1)), .030, .006, .012, "red", 20, .25, wob=.003) for k in range(3)], lambda p: K.near(p, only=("neck_01", "spine_03")))
    K.add("ponta", lambda b: pano(b, [[(.02 + .022 * i + .010 * math.sin(j), nk.y + .075 + .010 * j, nk.z - .02 - .045 * j - .02 * (i % 2) * (j == 5)) for i in range(4)] for j in range(6)], P["red"], .004), "spine_03")
    K.add("faixa", lambda b: K.band(b, V3((0, h.y, h.z + .130)), V3((0, .30, 1)), .030, .003, .006, "leather", 26, .3, ref=(0, -1, 0)), "head")

    def bolsa(b):
        q = K.hit(V3((0, J["pelvis"].y, z)), (1, .25, 0))[0] + V3((.030, 0, -.03))
        a = np.arange(20) * 2 * math.pi / 20
        ruga = lambda r, k: r * (1 + k * np.cos(a * 7))
        b.grade([np.stack([np.cos(a) * ruga(r, k), np.sin(a) * ruga(r, k) * .85, a * 0 + y], 1) for r, y, k in ((.001, -.044, 0), (.020, -.041, 0), (.036, -.026, .01), (.0425, -.004, .02), (.040, .018, .03), (.029, .036, .07), (.0175, .046, .12), (.0215, .058, .14), (.027, .066, .16), (.022, .066, .16))], P["leather"], True, TR(q))
        b.wire([q + V3((math.cos(x) * .0195, math.sin(x) * .0170, .047)) for x in a[::2]], .0026, P["rope"], n=5, closed=True)
    K.add("bolsa", bolsa, "pelvis")
    segurar(K, "adaga_r", lambda b: adaga(b, .34, 1), "_r", sangue=(.16, .34))
    segurar(K, "adaga_l", lambda b: adaga(b, .24, 4), "_l", 180, sangue=(.14, .26))


def goblin_lanceiro(K):
    J = K.J
    z, s3, h, nk = J["pelvis"].z + .030, J["spine_03"].z, J["head"], J["neck_01"]
    K.boca(C.fangs)
    C.loin(K, z, .27, m="leather", side=8, col2="leather", flare=.06, rag=.03)
    C.belt(K, z, .055, buckle="disc", s=.6)
    C.legwraps(K, "leather", .20, .95, 6)
    lado = lambda t: suave(np.abs(np.sin(t)), .55, .92)
    casca(K, "peitoral", lambda t: J["spine_01"].z + .022 - .012 * np.exp(-(t / .25) ** 2), lambda t: nk.z - .055 - .014 * np.exp(-(t / .35) ** 2) - .085 * lado(t), .008, .0085, "iron", laminas=(.16, .32), degrau=.005, aro=("steel", .0042), rebites=6, liso=2.4, lift=lambda t, q: .007 * np.exp(-(t / .07) ** 2))
    for s in ("_l", "_r"):
        C.bracer(K, s, .22, .88, bands=2, off=.004)
        ombreira(K, s, 2, .088, 0, rise=.008)

    def elmo(b):
        c = V3((0, h.y + .004, h.z + .108))
        ax = V3((0, .16, 1)).normalized()
        n = 40
        pts, D = K.ring(c, ax, n, .3, .012, 5, ref=(0, -1, 0))
        m = sum(pts, V3()) / n
        A, O, X = np.array([(p - m)[:] for p in pts]), np.array([d[:] for d in D]), np.array(ax[:])
        gomo = 1 + .022 * np.exp(-(((np.arange(n) % 10) - 0) / .8) ** 2) + .022 * np.exp(-(((np.arange(n) % 10) - 10) / .8) ** 2)
        linhas = [np.array(m[:]) + (A * (math.cos(t) ** .92 + .012)) * gomo[:, None] + X * (.134 * math.sin(t) ** 1.08) for t in np.linspace(0, 1.50, 13)]
        b.grade(linhas + [(np.array(m[:]) + X * .1345)[None].repeat(n, 0)], P["iron"], True)
        b.grade([np.array(m[:]) + A * .93 + X * .002] + [np.array(m[:]) + A + O * o + X * q for o, q in ((-.004, -.004), (.018, -.012), (.032, -.012), (.034, -.008), (.018, -.002), (.004, .010))], P["iron"], True)
        b.wire([V3(np.array(m[:]) + a + o * .0335 - X * .010) for a, o in zip(A, O)], .0042, P["steel"], n=6, closed=True)
        for k in (0, 1):
            arco = [np.array(m[:]) + A[(20 * j + k * 10) % n] * math.cos(t) * 1.045 + X * (.134 * math.sin(t) ** 1.08 + .004) for j, t in [(0, .06 + .18 * q) for q in range(8)] + [(1, 1.5 - .18 * q) for q in range(9)]]
            b.grade(tubo_de(dobrar(arco, 0, False), .0088, 6, 0, .55), P["steel"], True)
        n0 = pts[0] + D[0] * .012
        b.box((0, 0, -.032), (.021, .009, .086), P["steel"], .3, M=TR(n0) @ RO(8, "X"))
        for sg in (1, -1):  # guardas do rosto
            e = np.array(m[:]) + A[(sg * 9) % n] * 1.05
            g = [[e + np.array([sg * (.004 + .010 * v), -.020 + .040 * u - .012 * v, -.004 - .072 * v * (1 - .25 * abs(u * 2 - 1))]) for u in np.linspace(0, 1, 5)] for v in np.linspace(0, 1, 7)]
            Q = b.grade(g, P["iron"], avesso=sg < 0)
            b.costura(Q, b.grade(np.array(g) - np.array([sg * .004, 0, 0]), P["iron"], avesso=sg > 0), P["iron"])
        tip = m + ax * .130
        b.lathe([(.022, -.006), (.020, .004), (.011, .010), (.009, .020)], P["steel"], n=8, M=TR(tip) @ ax.to_track_quat("Z", "Y").to_matrix().to_4x4())
        b.horn([tip, tip + ax * .045, tip + ax * .092], .0105, .001, P["steel"], n=6, k=4, smooth=False)
        for i in range(2, n, 5):
            p, d = pts[i] + D[i] * .010 + ax * .020, D[i]
            b.lathe([(.0066, -.002), (.0060, .002), (1e-4, .005)], P["steel"], n=6, M=TR(p) @ d.to_track_quat("Z", "Y").to_matrix().to_4x4())
    K.add("elmo", elmo, "head", smooth=48)
    segurar(K, "lanca", lambda b: lanca(b, 1.62), "_r", sangue=(.98, 1.20))
    c = K.hit(V3((0, 0, s3 + .06)), (0, 1, 0))[0] + V3((0, .040, 0))

    def escudo(b):
        M = TR(c) @ RO(-90, "X") @ RO(10, "Z")
        borda = .19
        for i in range(6):
            x = -.150 + .060 * i
            y = np.linspace(-1, 1, 15)
            u = np.array([-.0285, -.0262, -.012, .003, .015, .0262, .0285])
            H = np.sqrt(np.maximum((borda - .004) ** 2 - (x + u) ** 2, .0004))
            alto = .0075 + .0016 * perlin(np.stack([(u + x + y[:, None] * 0), y[:, None] * .03 + u * 0, u * 0 + y[:, None] * 0], 2).reshape(-1, 3), 90, i).reshape(15, 7)
            alto[:, [0, -1]] = .001
            G = np.stack([np.repeat((x + u)[None], 15, 0), H * y[:, None], alto + .004 * (1 - ((x + u) / borda) ** 2) - .003 * (i % 2)], 2)
            b.costura(b.grade(G, P["wood"], M=M), b.grade(G * np.array([1, 1, -1]) - np.array([0, 0, .001]), P["wood"], M=M, avesso=True), P["wood"])
        a = np.arange(40) * 2 * math.pi / 40
        b.grade([np.stack([np.cos(a) * r, np.sin(a) * r, a * 0 + q], 1) for r, q in ((.172, .010), (.174, .0145), (.190, .0150), (.198, .010), (.198, -.008), (.190, -.012), (.174, -.011), (.172, -.007))], P["iron"], True, M)
        b.lathe([(.064, .008), (.066, .012), (.058, .0145), (.050, .017), (.046, .030), (.032, .044), (.014, .051), (1e-4, .053)], P["iron"], n=14, M=M)
        b.box((0, 0, -.018), (.022, .30, .012), P["wood"], .2, M=M)
        for i in range(12):
            g = 2 * math.pi * i / 12
            b.lathe([(.0075, 0), (.0070, .003), (.001, .006)], P["steel"], n=6, M=M @ TR(V3((math.cos(g) * .183, math.sin(g) * .183, .0145))))
        for i in range(7):
            g = 2 * math.pi * i / 7
            prego(b, M @ V3((.13 * math.cos(g), .13 * math.sin(g), .010)), M.to_3x3() @ V3((.2 * math.cos(g), .2 * math.sin(g), 1)), .040, .006)
    K.add("escudo", escudo, "spine_03", smooth=38)


def goblin_xama(K):
    J = K.J
    z, s3, h, nk = J["pelvis"].z + .030, J["spine_03"].z, J["head"], J["neck_01"]
    K.boca(C.fangs)
    C.loin(K, z, .36, m=TRAPO, side=8, col2="cloth", flare=.09, rag=.09)
    C.belt(K, z, .040, "rope", buckle="skull", rim=None, s=.62)
    colar(K, 7, drop=.055, off=.008)
    for s in ("_l", "_r"):
        C.armwraps(K, s, "cloth", .1, .9, 6)
    C.legwraps(K, TRAPO, .2, .95, 7)
    top = K.hit(V3((0, h.y + .01, h.z + .08)), (0, -.35, 1))[0]
    K.add("caveira", lambda b: caveira(b, TR(top + V3((0, -.045, .018))) @ RO(-14, "X"), 1.42, "ivory", horns=1.9, jaw=False), "head", smooth=55)

    def penas(b):
        for camada, (n, abre, l0) in enumerate(((13, 1.35, 1.0), (10, 1.15, .72))):
            for k in range(n):
                a = -abre + 2 * abre * k / (n - 1)
                p = top + V3((math.sin(a) * .085, .060 + .012 * camada, -.025 + .02 * camada))
                l = l0 * K.rg.uniform(.85, 1.15)
                pena(b, [p, p + V3((math.sin(a) * .06, .05, .05)) * l, p + V3((math.sin(a) * .17, .10 + .05 * math.cos(a), .10 - .05 * abs(math.sin(a)))) * l], .0165, "red" if (k + camada) % 3 == 0 else "black")
    K.add("penas", penas, "head", smooth=70)
    W = lambda p: K.near(p, only=("spine_02", "spine_03", "clavicle_l", "clavicle_r", "neck_01"))

    def manto(b):
        for ly in range(3):
            for i in range(20):
                a = 2 * math.pi * (i + .5 * ly) / 20
                d = V3((math.sin(a), -math.cos(a), 0))
                if ly and abs(math.sin(a)) < .30 and math.cos(a) > 0:
                    continue
                e = V3((0, nk.y + .01, nk.z - .028 - .055 * ly))
                q = K.hit(e, d, .4)[0]
                q = e + d * (min((q - e).length if q else .1, .150) + .016 + .004 * ly)
                l, tn = .12 + .045 * ly, d.cross(V3((0, 0, 1)))
                if ly == 1 and i % 3 == 0:
                    pena(b, [q, q + d * .02 - V3((0, 0, l * .5)), q + d * .035 - V3((0, 0, l * 1.15))], .019, "black")
                    continue
                pano(b, [[q + tn * (x * .021 * (1 - .35 * t * (k == 3))) + d * (.030 * t) + V3((0, 0, -l * t - (.02 * (x == 0) if k == 3 else 0))) for x in (-1, 0, 1)] for k, t in enumerate((0, .33, .67, 1))], P[(TRAPO, "cloth", TRAPO, "leather")[(i + ly) % 4]], .003)
    K.add("manto", manto, W, smooth=70)
    segurar(K, "cajado", lambda b: cajado(b, 1.42), "_r")


# --- do Blender para o jogo ----------------------------------------------------------------------------------------------------------------
def tingir():
    """As cores da paleta do jogo nos materiais da foto."""
    with open(os.path.join(os.path.dirname(os.path.abspath(__file__)), "../../Dados/materiais.json"), encoding="utf-8") as f:
        p = json.load(f)["mon_gear"]["parametros"]
    arte = os.path.join(os.path.dirname(os.path.abspath(__file__)), "../../Dados/arte/materiais.json")
    if os.path.exists(arte):
        with open(arte, encoding="utf-8") as f:
            p = p | json.load(f).get("mon_gear", {}).get("parametros", {})
    val = lambda c: (c["r"], c["g"], c["b"]) if isinstance(c, dict) else tuple(c)
    for nome, cor, mr in zip(PALETA, p["pal_color"], p["pal_mr"]):
        n = P[nome].node_tree.nodes["Principled BSDF"].inputs
        mr = val(mr) if isinstance(mr, dict) else mr
        n["Base Color"].default_value = (*[c ** 2.2 for c in val(cor)], 1)
        n["Metallic"].default_value, n["Roughness"].default_value = mr[0], mr[1]


def olhos_novos(K, n=22, k=11):
    """Duas esferas com a íris virada para a frente e um pouco para baixo; a imagem cai de frente sobre elas."""
    r = float(K.c["raio"])
    ang, lat = np.arange(n) * 2 * math.pi / n, np.linspace(0, math.pi, k + 1)[1:-1]
    P_ = [(0, -1, 0)] + [(math.sin(a) * math.cos(g), -math.cos(a), math.sin(a) * math.sin(g)) for a in lat for g in ang] + [(0, 1, 0)]
    P_ = np.array(P_)
    F = [(0, 1 + i, 1 + (i + 1) % n) for i in range(n)]
    for j in range(k - 2):
        for i in range(n):
            a, b, c, d = 1 + j * n + i, 1 + j * n + (i + 1) % n, 1 + (j + 1) * n + (i + 1) % n, 1 + (j + 1) * n + i
            F += [(a, d, c), (a, c, b)]
    F += [(len(P_) - 1, 1 + (k - 2) * n + (i + 1) % n, 1 + (k - 2) * n + i) for i in range(n)]
    uv = np.stack([.5 + P_[:, 0] * .5, .5 - P_[:, 2] * .5], 1)
    m = np.array(Matrix.Rotation(math.radians(6), 3, "X"))
    P_ = P_ @ m.T
    saida = [np.concatenate(x) for x in zip(*[(P_ * r + c, P_, uv, np.array(F) + i * len(P_)) for i, c in enumerate(K.c["olhos"])])]
    return dict(P=saida[0], N=saida[1], UV=saida[2], F=saida[3])


def marcar(o, W, nomes):
    """Pesos de até quatro ossos por vértice, em atributos: a junção das peças os preserva."""
    n = len(o.data.vertices)
    j, w = np.zeros((n, 4), np.float32), np.zeros((n, 4), np.float32)
    for i, q in enumerate(W):
        q = sorted(q.items(), key=lambda x: -x[1])[:4]
        t = sum(x for _, x in q)
        for c, (nome, x) in enumerate(q):
            j[i, c], w[i, c] = nomes[nome], x / t
    for nome, v in (("juntas", j), ("pesos", w)):
        o.data.attributes.new(nome, "FLOAT_COLOR", "POINT").data.foreach_set("color", v.ravel())
    if "mancha" not in o.data.attributes:
        o.data.attributes.new("mancha", "FLOAT", "POINT")


def pele_escondida(K):
    """Faces do corpo que ficam atrás de uma peça, com duas fileiras de folga."""
    V, F = [], []
    for o, _, _ in K.parts:
        if o.name.split(".")[0].startswith(ESCONDE):
            q = len(V)
            V += [v.co[:] for v in o.data.vertices]
            F += [[i + q for i in p.vertices] for p in o.data.polygons]
    f = K.c["F"]
    if not F:
        return np.zeros(len(f), bool)
    T = BVHTree.FromPolygons(V, F)
    longe = .045 if K.tipo == "orc" else .030
    ok = np.array([T.ray_cast(V3(p) - V3(n) * .004, V3(n), longe)[0] is not None for p, n in zip(K.c["P"], K.c["N"])])
    some = ok[f].all(1)
    for _ in range(2):
        ruim = np.zeros(len(ok), bool)
        ruim[f[~some].ravel()] = True
        some &= ~ruim[f].any(1)
    return some


def cantos(P_, N, UV, ID, F, *por_vertice):
    """Um vértice para cada combinação de posição, normal e UV. `N`, `UV` e `ID` vêm por canto."""
    v = F.reshape(-1)
    chave = np.concatenate([v[:, None], np.round(N.reshape(-1, 3) * 300), np.round(UV.reshape(-1, 2) * 20000), np.round(ID.reshape(-1, 1) * 64)], 1).astype(np.int64)
    _, quem, volta = np.unique(chave, axis=0, return_index=True, return_inverse=True)
    return dict(P=P_[v[quem]], N=N.reshape(-1, 3)[quem], UV=UV.reshape(-1, 2)[quem], ID=ID.reshape(-1)[quem], F=volta.reshape(-1, 3), **{k: a[v[quem]] for k, a in por_vertice[0].items()})


def gravar(classe, partes):
    """O GLB original com a malha trocada. `partes`: material -> arrays, nos eixos do Blender."""
    j, _ = ler_glb(f"{FONTES}/godot/assets/monsters/{classe}.glb")
    with open(f"{FONTES}/godot/assets/monsters/{classe}.glb", "rb") as f:
        d = f.read()
    b = d[20 + struct.unpack_from("<I", d, 12)[0] + 8:]
    dados, vistas, acessos = bytearray(), [], []

    def por(v, tipo, alvo=None, **mais):
        while len(dados) % 4:
            dados.append(0)
        vistas.append({"buffer": 0, "byteOffset": len(dados), "byteLength": v.nbytes} | ({"target": alvo} if alvo else {}))
        acessos.append({"bufferView": len(vistas) - 1, "componentType": {"f": 5126, "H": 5123, "B": 5121, "I": 5125}[v.dtype.char if v.dtype.char != "L" else "I"], "count": len(v), "type": tipo} | mais)
        dados.extend(v.tobytes())
        return len(acessos) - 1
    a = j["accessors"][j["skins"][0]["inverseBindMatrices"]]
    q = j["bufferViews"][a["bufferView"]]
    j["skins"][0]["inverseBindMatrices"] = por(np.frombuffer(b, np.float32, a["count"] * 16, q.get("byteOffset", 0) + a.get("byteOffset", 0)).reshape(-1, 16), "MAT4")
    nomes = [m["name"] for m in j["materials"]]
    prims = []
    y = lambda v: (v[:, [0, 2, 1]] * np.array([1, 1, -1])).astype(np.float32)
    for mat, p in partes.items():
        pos = y(p["P"])
        n = y(p["N"])
        n /= np.maximum(np.linalg.norm(n, axis=1, keepdims=True), 1e-9)
        cor = np.ones((len(pos), 4))
        cor[:, 0], cor[:, 1], cor[:, 2] = p["gasto"], p["luz"], p["mancha"]
        prims.append({"attributes": {
            "POSITION": por(pos, "VEC3", 34962, min=pos.min(0).tolist(), max=pos.max(0).tolist()), "NORMAL": por(n, "VEC3", 34962), "TEXCOORD_0": por(p["UV"].astype(np.float32), "VEC2", 34962),
            "TEXCOORD_1": por(np.stack([p["ID"], p["ID"] * 0 + .5], 1).astype(np.float32), "VEC2", 34962), "COLOR_0": por(np.round(np.clip(cor, 0, 1) * 65535).astype(np.uint16), "VEC4", 34962, normalized=True),
            "JOINTS_0": por(p["J"].astype(np.uint8), "VEC4", 34962), "WEIGHTS_0": por(p["W"].astype(np.float32), "VEC4", 34962)}, "indices": por(p["F"].reshape(-1, 1).astype(np.uint32), "SCALAR", 34963), "material": nomes.index(mat)})
    j["meshes"][0]["primitives"], j["accessors"], j["bufferViews"] = prims, acessos, vistas
    while len(dados) % 4:
        dados.append(0)
    j["buffers"] = [{"byteLength": len(dados)}]
    j["asset"]["generator"] = "Projeto Mind: Scripts/blender/arreios.py"
    t = json.dumps(j, separators=(",", ":")).encode()
    t += b" " * (-len(t) % 4)
    os.makedirs(NOVA, exist_ok=True)
    with open(f"{NOVA}/{classe}.glb", "wb") as f:
        f.write(struct.pack("<III", 0x46546C67, 2, 12 + 8 + len(t) + 8 + len(dados)) + struct.pack("<II", len(t), 0x4E4F534A) + t + struct.pack("<II", len(dados), 0x004E4942) + dados)
    log(classe, {m: f"{len(p['F'])} tri, {len(p['P'])} vert" for m, p in partes.items()}, "total", sum(len(p["F"]) for p in partes.values()), f"{(len(dados)) / 1e6:.1f} MB")


def montar(classe, foto=None):
    tipo = C.BASE[classe]
    K = Kit(tipo)
    globals()[classe](K)
    log("peças", {o.name: triangulos(o) for o, _, _ in K.parts})
    j, _ = ler_glb(f"{FONTES}/godot/assets/monsters/{classe}.glb")
    nomes = {n: i for i, n in enumerate(ossos(j))}
    some = pele_escondida(K)
    for o, W, _ in K.parts:
        marcar(o, W, nomes)
    g = juntar([o for o, _, _ in K.parts], "equipamento")
    corpo = K._malha("corpo_visto", K.c["P"], K.c["F"][~some])
    corpo.data.materials.append(material("pele_vista"))
    bpy.data.objects.remove(K.b)
    luz_g = oclusao(g, .14, 48, (corpo,)) ** 1.2
    luz_c = oclusao(corpo, .16, 48, (g,)) ** 1.2
    me = g.data
    me.calc_loop_triangles()
    L = vetor(me.loop_triangles, "loops", 3, np.int32)
    face = vetor(me.loop_triangles, "polygon_index", 1, np.int32)
    ids = np.array([PALETA.index(m.name.split(".")[0][2:]) for m in me.materials])
    id_ = (ids[vetor(me.polygons, "material_index", 1, np.int32)[face]] + .5) / 16
    le = lambda nome, l, campo: vetor(me.attributes[nome].data, campo, l)
    equip = cantos(vetor(me.vertices, "co", 3), vetor(me.corner_normals, "vector", 3)[L], vetor(me.uv_layers[0].data, "uv", 2)[L] * np.array([1, 1]), np.repeat(id_[:, None], 3, 1), vetor(me.loop_triangles, "vertices", 3, np.int32),
                   dict(gasto=desgaste(g, 1.5), luz=luz_g, mancha=le("mancha", 1, "value"), J=le("juntas", 4, "color").round(), W=le("pesos", 4, "color")))
    f = K.c["F"][~some]
    usados = np.unique(f)
    indice = np.full(len(K.c["P"]), -1)
    indice[usados] = np.arange(len(usados))
    do_corpo = [nomes.get(str(n), 0) for n in K.c["ossos"]]
    w = K.c["W"][usados]
    ordem = np.argsort(-w, 1)[:, :4]
    pesos = np.take_along_axis(w, ordem, 1)
    pesos /= pesos.sum(1, keepdims=True)
    uv = K.c["UV"][~some].copy()
    uv[..., 1] = 1 - uv[..., 1]
    pele = cantos(K.c["P"][usados], K.c["N"][f], uv, np.zeros(f.shape), indice[f], dict(gasto=np.zeros(len(usados)), luz=luz_c[usados], mancha=np.zeros(len(usados)), J=np.array(do_corpo)[ordem], W=pesos))
    e = olhos_novos(K)
    n = len(e["P"])
    cabeca = np.zeros((n, 4))
    cabeca[:, 0] = nomes["head"]
    olho = dict(P=e["P"], N=e["N"], UV=e["UV"], ID=np.zeros(n), F=e["F"], gasto=np.zeros(n), luz=np.ones(n), mancha=np.zeros(n), J=cabeca, W=np.tile([1., 0, 0, 0], (n, 1)))
    gravar(classe, {"mon_" + tipo: pele, "mon_eye": olho, "mon_gear": equip})
    if foto:
        tingir()
        bpy.data.objects.remove(corpo)
        o = K._malha("foto", K.c["P"], f)
        o.data.uv_layers.new(name="UVMap").data.foreach_set("uv", K.c["UV"][~some].astype(np.float32).ravel())
        o.data.polygons.foreach_set("use_smooth", np.ones(len(f), bool))
        vestir_foto(o, tipo)
        q = K._malha("olhos", e["P"], e["F"])
        q.data.materials.append(material("olho"))
        q.data.polygons.foreach_set("use_smooth", np.ones(len(e["F"]), bool))
        n = q.data.materials[0].node_tree.nodes["Principled BSDF"].inputs
        n["Base Color"].default_value, n["Emission Color"].default_value, n["Emission Strength"].default_value = (.5, .2, .02, 1), (1, .35, .03, 1), 1.0
        for x in bpy.context.scene.objects:
            x.hide_render = False
        a, k, h = float(K.c["P"][:, 2].max()), 1.0 if tipo == "orc" else .75, K.J["head"]
        for sufixo, alvo, de, campo in (("frente", (0, 0, a * .50), (-1.3 * k, -4.4 * k, a * .75), 30), ("busto", (0, h.y, h.z - .06 * k), (.60 * k, h.y - 1.7 * k, h.z + .16 * k), 27), ("costas", (0, 0, a * .55), (1.9 * k, 4.0 * k, a * .85), 30)):
            estudio(alvo, de, campo, f"{foto}/{classe}_{sufixo}.jpg", 760, 900)
    log("fim")


if __name__ == "__main__":
    a = sys.argv[sys.argv.index("--") + 1:]
    montar(a[0], a[a.index("foto") + 1] if "foto" in a else None)
