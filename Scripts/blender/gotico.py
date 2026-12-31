"""Vocabulário gótico em pedra: arcos, molduras, colunelos com capitel, crochês, pináculos, rendilhados e cordões. Usado pela catedral e pela rua."""
from oficina import *

LADRILHO = {"cath_wall": 2.6, "cath_base": 2.5, "cath_trim": 1.5, "cath_roof": 3.0, "cath_iron": 1.0, "cath_dark": 1.0}
PAREDE, BASE, LISA, TELHA, FERRO, ESCURO = "cath_wall", "cath_base", "cath_trim", "cath_roof", "cath_iron", "cath_dark"
LT = LADRILHO[LISA]


def arco(l, hs, n=22, k=1.0, fora=0.0):
    """Arco ogival: pé esquerdo, ápice, pé direito. `k`: raio sobre a largura. `fora`: afasta a curva, com o mesmo centro."""
    R = l * k + fora
    cx = l * k - l / 2
    a = math.acos(cx / R) if cx < R else 0.0
    L = [(-l / 2 - fora, 0.0)] + [(cx - R * math.cos(a * i / n), hs + R * math.sin(a * i / n)) for i in range(n + 1)]
    return L + [(-x, z) for x, z in L[-2::-1]]


def apice(l, hs, k=1.0, fora=0.0):
    return max(z for _, z in arco(l, hs, 4, k, fora))


def trifolio(l, hs, n=9):
    """Arco de três lóbulos."""
    a = l / 2
    c1, r1, c2, r2 = (-a * 0.44, hs), a * 0.56, (0.0, hs + a * 0.72), a * 0.54
    # onde os dois círculos se cruzam fica a ponta entre os lóbulos
    d = math.hypot(c2[0] - c1[0], c2[1] - c1[1])
    b = math.atan2(c2[1] - c1[1], c2[0] - c1[0])
    q1, q2 = math.acos(max(-1, min(1, (d * d + r1 * r1 - r2 * r2) / (2 * d * r1)))), math.acos(max(-1, min(1, (d * d + r2 * r2 - r1 * r1) / (2 * d * r2))))
    fim, ini = b + q1, b + math.pi - q2
    L = [(-a, 0.0)] + [(c1[0] + r1 * math.cos(math.pi + (fim - math.pi) * i / n), c1[1] + r1 * math.sin(math.pi + (fim - math.pi) * i / n)) for i in range(n + 1)]
    L += [(c2[0] + r2 * math.cos(ini + (math.pi / 2 - ini) * i / n), c2[1] + r2 * math.sin(ini + (math.pi / 2 - ini) * i / n)) for i in range(1, n + 1)]
    return L + [(-x, z) for x, z in L[-2::-1]]


def circulo(cx, cz, r, n=48):
    """No sentido dos ponteiros, para o lado de fora das molduras ser o de fora do círculo."""
    return [(cx + r * math.cos(-2 * math.pi * i / n), cz + r * math.sin(-2 * math.pi * i / n)) for i in range(n)]


def lobulado(cx, cz, r, lobulos=4, n=12, giro0=0.0, afasta=0.52):
    """Contorno de vários lóbulos dentro de um círculo de raio r."""
    c, f = r * afasta, r * (1 - afasta)
    f = max(f, c * math.sin(math.pi / lobulos) * 1.02)
    P = []
    for i in range(lobulos * n):
        t = -2 * math.pi * i / (lobulos * n)
        a = (t + math.pi / lobulos) % (2 * math.pi / lobulos) - math.pi / lobulos
        q = c * math.cos(a) + math.sqrt(max(f * f - (c * math.sin(a)) ** 2, 0))
        P.append((cx + q * math.cos(t + giro0), cz + q * math.sin(t + giro0)))
    return P


def volta(cu, cy, r, a0, a1, n=8):
    """Trecho redondo de um perfil. Ângulos em graus: 90 aponta para quem olha, 180 para o vão."""
    return [(cu + r * math.cos(math.radians(a0 + (a1 - a0) * i / n)), cy - r * math.sin(math.radians(a0 + (a1 - a0) * i / n))) for i in range(n + 1)]


def perfil_ordem(passo, fundo):
    """Uma arquivolta: rolo no vão, caveto e rolo fino na borda."""
    p, k = passo + 0.02, passo / 0.34
    return ([(0, fundo + 0.03), (0, 0.19 * k), (0.018 * k, 0.17 * k)] + volta(0.088 * k, 0.082 * k, 0.074 * k, 222, -12, 13) + [(0.168 * k, 0.060 * k)] + volta(0.214 * k, 0.026 * k, 0.046 * k, -170, -10, 7)
            + [(0.262 * k, 0.012 * k)] + volta(0.300 * k, 0.012 * k, 0.034 * k, 175, 5, 7) + [(p, 0.02), (p, fundo + 0.03)])


def perfil_moldura(s=1.0, fundo=0.05):
    """Moldura saliente em volta dos vãos: chanfro, rolo, caveto e pingadeira."""
    q = [(-0.03, fundo), (-0.03, -0.045), (-0.01, -0.07)] + volta(0.055, -0.095, 0.05, 200, 10, 9) + [(0.112, -0.085)] + volta(0.150, -0.085, 0.034, -172, -8, 6) + [(0.190, -0.105), (0.215, -0.150), (0.262, -0.150), (0.292, -0.100), (0.300, -0.03), (0.300, fundo)]
    return [(u * s, y * s if y < 0 else y) for u, y in q]


def perfil_barra(l, frente, tras):
    """Mainel de rendilhado: chanfros e um rolo na frente. Simétrico."""
    m = (frente + tras) / 2
    q = [(l, tras), (l, m), (l * 0.62, m - (m - frente) * 0.45)] + volta(0, frente + l * 0.42, l * 0.42, 0, 180, 7) + [(-l * 0.62, m - (m - frente) * 0.45), (-l, m), (-l, tras)]
    return q[::-1]


def perfil_cordao(s=1.0):
    """Cordão com pingadeira: (altura, y)."""
    return [(0, 0.05), (0, -0.045 * s), (0.018 * s, -0.065 * s)] + volta(0.050 * s, -0.095 * s, 0.040 * s, 195, 35, 8) + [(0.095 * s, -0.105 * s), (0.112 * s, -0.190 * s), (0.150 * s, -0.205 * s), (0.185 * s, -0.190 * s), (0.270 * s, -0.01), (0.270 * s, 0.05)]


def _folha():
    p = Peca("folha")
    B = np.array([(0, 0, -0.16), (0.50, 0, -0.10), (1.12, 0, 0.30), (0.98, 0, 0.92), (0.50, 0, 0.70)], float)
    t = np.linspace(0, 1, 9)
    C = sum(math.comb(4, i) * (t ** i * (1 - t) ** (4 - i))[:, None] * B[i] for i in range(5))
    D = np.gradient(C, axis=0)
    D /= np.linalg.norm(D, axis=1, keepdims=True)
    lado = np.array([0, 1.0, 0])
    cima = np.cross(D, lado)
    L = 0.30 * (0.42 + 0.58 * np.sin(np.pi * np.minimum(t * 1.02 + 0.10, 1))) * (1 + 0.20 * np.cos(t * 5.2 * np.pi))
    a = np.linspace(0, 2 * np.pi, 10, endpoint=False)
    s, n = np.cos(a), np.sin(a)
    e = 0.085 * (1 - 0.35 * t)
    fora = -cima
    S = C[:, None] + lado * (s[None] * L[:, None])[..., None] + fora[:, None] * (n[None] * e[:, None] - 0.10 * (np.abs(s)[None] ** 2) * L[:, None] / 0.3 + np.where(n > 0.2, -0.045 * np.exp(-(s * 3.4) ** 2), 0)[None])[..., None]
    p.grade(S, LISA, ladrilho=1.0, tampas=(False, True))
    c = C[-1] + np.array([-0.02, 0, -0.02])
    g = np.linspace(0, np.pi, 6)
    p.torno([(0.175 * math.sin(x) + 1e-4, -0.165 * math.cos(x)) for x in g], LISA, T(c), n=8)
    return p.como_molde()


FOLHA = _folha()


def folhas(b, M, pontos, direcoes, tamanhos, alto=1.0):
    """Crochês: folhas enroladas que saem de `pontos` para `direcoes` (no plano deitado)."""
    m = []
    for p, d, s in zip(pontos, direcoes, tamanhos if hasattr(tamanhos, "__len__") else [tamanhos] * len(pontos)):
        m.append(T(p) @ giro(math.degrees(math.atan2(d[1], d[0]))) @ escala(s, s, s * alto))
    if m:
        b.carimbo(FOLHA, m, LISA, M, ladrilho=LT / 0.35)


def florao(b, M, s=1.0):
    """Remate das empenas e agulhas: haste, duas coroas de folhas e botão."""
    b.torno([(0.05 * s, 0), (0.06 * s, 0.05 * s), (0.11 * s, 0.09 * s), (0.115 * s, 0.13 * s), (0.055 * s, 0.17 * s), (0.045 * s, 0.34 * s), (0.075 * s, 0.38 * s), (0.045 * s, 0.42 * s), (0.04 * s, 0.60 * s), (0.10 * s, 0.68 * s), (0.115 * s, 0.76 * s), (0.08 * s, 0.86 * s), (0.02 * s, 0.94 * s), (0.001, 1.02 * s)], LISA, M, n=12, ladrilho=LT)
    for z, t, g in ((0.20, 0.24, 0), (0.44, 0.17, 45)):
        a = [math.radians(g + 90 * i) for i in range(4)]
        folhas(b, M, [(0.03 * s * math.cos(x), 0.03 * s * math.sin(x), z * s) for x in a], [(math.cos(x), math.sin(x)) for x in a], t * s)


def coluna(b, M, x, y, z0, z1, r=0.085, n=16, anel=True, folha=True, base=True):
    """Colunelo: base ática sobre plinto, anel no meio, capitel de crochês e ábaco."""
    k = r / 0.085
    hc, hb = 0.36 * k, 0.34 * k if base else 0.0
    za, zc = z0 + hb, z1 - hc
    if base:
        b.torno([(0.205 * k, 0), (0.205 * k, 0.12 * k), (0.185 * k, 0.14 * k)], LISA, M @ T((x, y, z0)) @ giro(22.5), n=8, ladrilho=LT)
        b.torno([(0.17 * k, 0.13 * k)] + [(0.150 * k + 0.028 * k * math.cos(q), 0.168 * k + 0.028 * k * math.sin(q)) for q in np.linspace(-1.5, 1.5, 6)] + [(0.128 * k, 0.215 * k), (0.122 * k, 0.24 * k)] + [(0.112 * k + 0.018 * k * math.cos(q), 0.272 * k + 0.018 * k * math.sin(q)) for q in np.linspace(-1.5, 1.5, 5)] + [(0.092 * k, 0.31 * k), (r, 0.34 * k)], LISA, M @ T((x, y, z0)), n=n, ladrilho=LT)
    meio = (za + zc) / 2
    aro = [] if not anel or zc - za < 0.9 else [(r, meio - 0.05 * k), (r * 1.18, meio - 0.045 * k), (r * 1.34, meio - 0.02 * k), (r * 1.34, meio + 0.02 * k), (r * 1.18, meio + 0.045 * k), (r, meio + 0.05 * k)]
    b.torno([(r, za)] + aro + [(r, zc)], LISA, M @ T((x, y, 0)), n=n, ladrilho=LT)
    b.torno([(r, 0), (r * 1.32, 0.012 * k), (r * 1.32, 0.036 * k), (r * 1.04, 0.05 * k), (r * 1.10, 0.12 * k), (r * 1.42, 0.215 * k), (r * 1.95, 0.275 * k)], LISA, M @ T((x, y, zc)), n=n, ladrilho=LT)
    b.torno([(0.0, 0.275 * k), (0.200 * k, 0.275 * k), (0.222 * k, 0.295 * k), (0.222 * k, 0.325 * k), (0.202 * k, 0.345 * k), (0.202 * k, 0.36 * k), (0.0, 0.36 * k)], LISA, M @ T((x, y, zc)) @ giro(22.5), n=8, ladrilho=LT)
    if folha:
        for z, t, g, q in ((0.055, 0.135, 0, 8), (0.150, 0.125, 22.5, 8)):
            a = [math.radians(g + 360 / q * i) for i in range(q)]
            R = r * (1.02 if z < 0.1 else 1.12)
            folhas(b, M, [(x + R * math.cos(v), y + R * math.sin(v), zc + z * k) for v in a], [(math.cos(v), math.sin(v)) for v in a], t * k, 0.95)


def cordao(b, M, x0, x1, z, s=1.0, modilhoes=0.0, semente=0):
    """Cordão horizontal de pedras, com modilhões embaixo a cada `modilhoes` metros."""
    P = perfil_cordao(s)
    b.varrer([(x0, z), (x1, z)], P, LISA, M, ladrilho=LT, junta=1.05, semente=semente, tampas=(True, True))
    if modilhoes:
        n = max(2, int(round((x1 - x0) / modilhoes)))
        x = x0 + (np.arange(n) + 0.5) * (x1 - x0) / n
        c = np.stack([x, np.full(n, -0.055 * s), np.full(n, z - 0.085 * s)], 1)
        b.blocos(c, (0.15 * s, 0.17 * s, 0.17 * s), LISA, M, 0.022 * s, LT, semente=semente + 1)
        b.blocos(c + (0, 0.03 * s, -0.125 * s), (0.11 * s, 0.10 * s, 0.10 * s), LISA, M, 0.028 * s, LT, semente=semente + 2)


def moldura(b, M, cx, z, l, hs, k=1.0, s=1.0, semente=0):
    b.varrer([(x + cx, q + z) for x, q in arco(l, hs, 20, k)], perfil_moldura(s), LISA, M, ladrilho=LT, junta=0.42, semente=semente)


def rendilhado(b, M, cx, z, l, hs, k=1.0, y=0.42):
    """Janela geminada: duas lancetas de três lóbulos, óculo de quatro e barras de ferro para o vitral."""
    p, fino = perfil_barra(0.062, y - 0.12, y + 0.07), perfil_barra(0.042, y - 0.07, y + 0.05)
    h2 = hs * 0.86
    b.varrer([(x + cx, q + z) for x, q in arco(l - 0.10, hs, 18, k)], p, LISA, M, ladrilho=LT, junta=0.6)
    for s in (-1, 1):
        b.varrer([(x + cx + s * l / 4, q + z) for x, q in arco(l / 2 - 0.04, h2, 12, 1.0)], p, LISA, M, ladrilho=LT, junta=0.6)
        b.varrer([(x + cx + s * l / 4, q + z) for x, q in trifolio(l / 2 - 0.16, h2 - 0.05)][1:-1], fino, LISA, M, ladrilho=LT)
    r, zc = l * 0.205, z + hs + l * k * 0.42
    b.varrer(circulo(cx, zc, r, 28), p, LISA, M, True, LT)
    b.varrer(lobulado(cx, zc, r * 0.80, 4, 8, math.pi / 4), fino, LISA, M, True, LT)
    n = int(hs / 0.62)
    b.blocos([(cx, y + 0.075, z + 0.62 * (i + 1)) for i in range(n)], (l, 0.022, 0.028), FERRO, M, 0.004)


def pinaculo(b, M, s=0.5, h=2.2, H=2.6, crochetes=5, almofadas=True):
    """Pináculo: corpo com nichos cegos, quatro empenas com crochês e agulha com florão."""
    r = s / 2
    b.caixa((0, 0, h / 2), (s, s, h), LISA, M, 0.02, LT)
    for i in range(4):
        F = M @ giro(90 * i) @ T((0, -r, 0))
        if almofadas and h > 1.2:
            alto = min(h * 0.82, 2.4)
            for j in range(max(1, int(h // (alto + 0.35)))):
                z = h - 0.18 - (j + 1) * alto - j * 0.28
                b.varrer([(x, q + z) for x, q in trifolio(s * 0.56, alto - s * 0.62, 6)], [(0, 0.02), (0, -0.018), (0.02, -0.034), (0.045, -0.034), (0.065, -0.014), (0.065, 0.02)], LISA, F, ladrilho=LT)
        e = s * 1.18
        b.varrer([(-e / 2, h + 0.10), (0, h + 0.10 + s * 1.28), (e / 2, h + 0.10)], [(-0.03, 0.10), (-0.03, -0.045 * s / 0.5), (0.02, -0.075 * s / 0.5), (0.075 * s / 0.5, -0.075 * s / 0.5), (0.095 * s / 0.5, -0.02), (0.095 * s / 0.5, 0.10)], LISA, F, ladrilho=LT)
        b.poligono([(-e / 2, 0.0, h + 0.10), (e / 2, 0.0, h + 0.10), (0, 0.0, h + 0.10 + s * 1.28)], LISA, F, LT)
        # as águas da empena entram na agulha
        for q in (-1, 1):
            b.poligono([(q * e / 2, -0.02, h + 0.12), (0, -0.02, h + 0.12 + s * 1.28), (0, r, h + 0.12 + s * 1.28), (q * e / 2, r, h + 0.12)], LISA, F, LT, para=(q, 0, 1))
        folhas(b, F, [(q * e / 2 * (1 - u) + q * 0.02, -0.03, h + 0.16 + s * 1.28 * u) for q in (-1, 1) for u in (0.33, 0.68)], [(q, 0) for q in (-1, 1) for _ in range(2)], 0.17 * s / 0.5)
    b.caixa((0, 0, h + 0.05), (s * 1.26, s * 1.26, 0.13), LISA, M, 0.03, LT, 2)
    z0, rr = h + 0.12, r * 0.90
    q = [(-1, -1), (1, -1), (1, 1), (-1, 1)]
    b.grade([[(x * rr, y * rr, z0) for x, y in q], [(x * 0.018, y * 0.018, z0 + H) for x, y in q]], LISA, M, ladrilho=LT)
    pts, dirs, tam = [], [], []
    for i in range(1, crochetes + 1):
        u = i / (crochetes + 0.8)
        e = rr * (1 - u) + 0.018 * u
        for x, y in q:
            pts.append((x * e, y * e, z0 + H * u)); dirs.append((x, y)); tam.append(0.20 * s / 0.5 * (1.12 - u * 0.5))
    folhas(b, M, pts, dirs, tam)
    florao(b, M @ T((0, 0, z0 + H - 0.05)), s / 0.62)


def cunhais(b, M, x, y, z0, z1, sx, sy, longo=0.44, curto=0.27, alto=0.335, sai=0.012, semente=0):
    """Pedras de canto alternadas. (x, y): a quina; sx, sy: para que lado ela aponta."""
    n = max(1, int(round((z1 - z0) / alto)))
    h = (z1 - z0) / n
    j = np.arange(n)
    a, c = np.where(j % 2, longo, curto), np.where(j % 2, curto, longo)
    rng = np.random.default_rng(semente)
    s = sai + rng.uniform(-0.004, 0.006, n)
    C = np.stack([x + sx * (s - (a + s) / 2 + s * 0), y + sy * (s - (c + s) / 2), z0 + (j + 0.5) * h], 1)
    b.blocos(C, np.stack([a + s, c + s, np.full(n, h - 0.006)], 1), LISA, M, 0.014, LT, semente=semente + 9)


def leao(altura=0.5):
    """A cabeça de leão do acervo, sem o pedestal, como molde: olha para -Y, com o meio da nuca na origem."""
    o = modelo("lion_head")
    p, f, uv = molde(o)
    fora = p[f][:, :, 2].max(1) < 0.052
    f, uv = f[~fora], uv[~fora]
    usados = np.unique(f)
    novo = np.zeros(len(p), int); novo[usados] = np.arange(len(usados))
    p, f = p[usados], novo[f]
    k = altura / (p[:, 2].max() - p[:, 2].min())
    p = (p - [(p[:, 0].max() + p[:, 0].min()) / 2, p[:, 1].max(), (p[:, 2].max() + p[:, 2].min()) / 2]) * k
    bpy.data.objects.remove(o)
    return p, f, uv


def gargula(b, M, LEAO, comprimento=1.15):
    """Bica de pedra com cabeça de leão. Sai da origem para -Y."""
    t = np.linspace(0, 1, 12)
    P = np.stack([np.zeros(12), 0.15 - (comprimento + 0.1) * t, -0.10 * np.sin(np.pi * t) + 0.12 * t], 1)
    b.tubo(P, 0.21 - 0.06 * t + 0.03 * np.sin(t * 9.0) * (t > 0.2), LISA, M, n=12, ladrilho=LT)
    for s in (-1, 1):  # asas recolhidas
        for i in range(4):
            q = 0.18 + 0.13 * i
            b.carimbo(FOLHA, [T((s * 0.13, -comprimento * q, 0.05)) @ giro(90 if s > 0 else 90) @ giro(s * 62, "X") @ escala(0.44 - 0.05 * i, 0.55, 0.30)], LISA, M, ladrilho=LT / 0.35)
    b.carimbo(LEAO, [T((0, -comprimento + 0.06, 0.10)) @ giro(10, "X")], LISA, M, ladrilho=LT / 1.2)


def lajes(b, x0, x1, y0, y1, z, alto, material, lado=(0.95, 0.70), semente=0, quina=0.012, solta=0.0022):
    """Pedras de piso com junta de 5 mm, cada uma um fio mais alta ou mais baixa."""
    rng = np.random.default_rng(semente)
    ny = max(1, int(round((y1 - y0) / lado[1])))
    C, D = [], []
    for j in range(ny):
        h = (y1 - y0) / ny
        n = max(1, int(round((x1 - x0) / lado[0])))
        c = np.cumsum(rng.uniform(0.72, 1.28, n))
        c = np.concatenate([[0], c / c[-1]]) * (x1 - x0) + x0
        for a, d in zip(c, c[1:]):
            C.append(((a + d) / 2, y0 + h * (j + 0.5), z - alto / 2 + rng.uniform(-solta, solta)))
            D.append((d - a - 0.005, h - 0.005, alto))
    g = np.array([np.array((giro(rng.normal(0, 0.12), "X") @ giro(rng.normal(0, 0.12), "Y")).to_3x3()) for _ in C])
    b.blocos(C, D, material, None, quina, LT, giros=g, semente=semente + 3)
