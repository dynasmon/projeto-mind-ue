"""A rua: calçadas de laje, muros dos becos, pedestais, braseiros e os prédios do horizonte. As medidas são as do original.

    blender -b --factory-startup -P Scripts/blender/rua.py -- calcada muros pedestal braseiro horizonte

Aqui x é o leste e y o norte da praça (o contrário do z da Godot): a catedral fica em y = 24."""
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from gotico import *

TIJOLO, LAJE = "bld_brick", "st_slab"
LADRILHO.update({TIJOLO: 2.5, LAJE: 1.5})
LTJ = LADRILHO[TIJOLO]
REFERENCIA = os.environ.get("MIND_REFERENCIA", "C:/Users/natha/Project-Mind/ProjetoMind-Migracao")


def pronta(b, distancia=0.8, amostras=40, forca=1.3):
    nome = b.nome
    o = b.objeto(42)
    pintar(o, desgaste(o, forca), oclusao(o, distancia, amostras) ** 1.15)
    exportar(o, nome)


def calcada():
    """Lajes soltas e guias de granito. Também cobre o fundo dos becos e atrás dos portões, onde o original acabava no vazio."""
    b = Peca("sidewalk")
    alto = 0.16
    pisos = [(-19.2, -13.3, -25.6, 24.6), (13.3, 19.2, -25.6, 24.6), (-13.3, -1.9, -25.6, -20.3), (1.9, 13.3, -25.6, -20.3),
             (-21.4, -19.2, 5.6, 9.4), (-21.4, -19.2, -9.4, -5.6), (19.2, 21.4, 5.6, 9.4), (19.2, 21.4, -9.4, -5.6)]
    for i, (x0, x1, y0, y1) in enumerate(pisos):
        lajes(b, x0, x1, y0, y1, alto, 0.12, LAJE, (1.05, 0.74), 300 + i, 0.009, 0.0018)
        b.caixa(((x0 + x1) / 2, (y0 + y1) / 2, 0.05), (x1 - x0, y1 - y0, 0.18), ESCURO, None, 0.001)
    b.caixa((0, 48.3, 0.07), (92, 47.4, 0.18), LAJE, None, 0.001, LT)  # atrás dos portões, até os prédios do horizonte
    guias = [((13.0, 17.8), (13.0, -20.0)), ((-13.0, -20.0), (-13.0, 17.8)), ((-1.6, -20.0), (-13.0, -20.0)), ((13.0, -20.0), (1.6, -20.0)), ((-1.6, -25.6), (-1.6, -20.0)), ((1.6, -20.0), (1.6, -25.6))]
    rng = np.random.default_rng(5)
    for p0, p1 in guias:
        p0, p1 = np.array(p0), np.array(p1)
        d = p1 - p0
        c = np.linalg.norm(d)
        n = max(1, int(round(c / 1.25)))
        a = math.degrees(math.atan2(d[1], d[0]))
        fora = np.array([-d[1], d[0]]) / c
        meio = p0 + d * ((np.arange(n) + 0.5) / n)[:, None] + fora * 0.15
        e = rng.uniform(-0.004, 0.005, n)
        G = np.array([np.array((giro(a + rng.uniform(-0.25, 0.25)) @ giro(rng.normal(0, 0.15), "X")).to_3x3()) for _ in range(n)])
        b.blocos(np.column_stack([meio, 0.0825 - 0.04 + e / 2]), np.stack([np.full(n, c / n - 0.010), np.full(n, 0.30), 0.245 + e], 1), LAJE, None, 0.022, LT, giros=G, semente=int(abs(p0[0]) * 7))
    pronta(b, 0.35)


def muro(b, p0, p1, h, pilares=True, semente=0):
    """Muro de tijolo com embasamento, pingadeira de pedra e pontas de ferro. A face da praça é a da esquerda de quem vai de p0 a p1, olhando para -y do próprio muro."""
    p0, p1 = np.array(p0), np.array(p1)
    d = p1 - p0
    c, e = float(np.linalg.norm(d)), 0.36
    M = T((*p0, 0)) @ giro(math.degrees(math.atan2(d[1], d[0])))
    b.pano(M, 0, c, 0, h, TIJOLO, ALT, 0.020, 0.042, LTJ, desloca=(0.31 * semente, 0))
    b.pano(M @ T((c, e, 0)) @ giro(180), 0, c, 0, h, TIJOLO, ALT, 0.020, 0.12, LTJ, desloca=(0.17 * semente, 0))
    for x, s in ((0, -1), (c, 1)):
        b.poligono([(x, 0, 0), (x, e, 0), (x, e, h), (x, 0, h)], TIJOLO, M, LTJ, para=(s, 0, 0))
    n = max(1, int(round(c / 0.95)))
    x = c * (np.arange(n) + 0.5) / n
    q = [(-0.08, h), (-0.09, h + 0.05), (e / 2 - 0.05, h + 0.17), (e / 2 + 0.05, h + 0.17), (e + 0.09, h + 0.05), (e + 0.08, h)]
    for k in x:  # pingadeira de duas águas, pedra por pedra
        b.grade([[(xx, p, z) for p, z in q] for xx in (k - c / n / 2 + 0.004, k + c / n / 2 - 0.004)], LISA, M, ladrilho=LT, tampas=(True, True), liso=False)
    b.blocos(np.stack([x, np.full(n, -0.045), np.full(n, 0.22)], 1), (c / n - 0.008, 0.10, 0.44), BASE, M, 0.02, LADRILHO[BASE], semente=semente)
    b.varrer([(0, h - 0.42), (c, h - 0.42)], perfil_cordao(0.42), LISA, M, ladrilho=LT, junta=0.9)
    m = int(c / 0.17)
    for i in range(m):
        b.torno([(0.011, 0), (0.011, 0.24), (0.026, 0.27), (0.020, 0.30), (0.002, 0.42)], FERRO, M @ T((c * (i + 0.5) / m, e / 2, h + 0.15)), n=6)
    b.blocos([(c / 2, e / 2, h + 0.30)], [(c, 0.018, 0.026)], FERRO, M, 0.003)
    if pilares:
        for k in ((0.18, c - 0.18) if c > 1.4 else (c / 2,)):
            pilar(b, M @ T((k, e / 2, 0)), 0.52, 0.56, h + 0.36, semente)


def pilar(b, M, l, p, h, semente=0, bola=0.19):
    for a, (x, y) in enumerate(((l, p), (p, l), (l, p), (p, l))):
        b.pano(M @ giro(90 * a) @ T((0, -y / 2, 0)), -x / 2, x / 2, 0, h, TIJOLO, ALT, 0.016, 0.05, LTJ, desloca=(0.13 * a + 0.3 * semente, 0))
    b.blocos([(0, 0, 0.25), (0, 0, h * 0.55), (0, 0, h + 0.02), (0, 0, h + 0.12)], [(l + 0.14, p + 0.14, 0.50), (l + 0.04, p + 0.04, 0.10), (l + 0.10, p + 0.10, 0.10), (l + 0.24, p + 0.24, 0.12)], LISA, M, 0.025, LT, semente=semente)
    k = bola / 0.19
    b.torno([(0.16 * k, 0.18), (0.17 * k, 0.21), (0.07 * k, 0.27), (0.06 * k, 0.31), (0.13 * k, 0.36), (0.185 * k, 0.45 * k + 0.02), (0.19 * k, 0.52 * k), (0.15 * k, 0.62 * k), (0.07 * k, 0.69 * k), (0.03 * k, 0.72 * k), (0.045 * k, 0.76 * k), (0.001, 0.84 * k)], LISA, M @ T((0, 0, h)), n=20, ladrilho=LT)


def muros():
    b = Peca("walls")
    n = 0
    for y in (7.5, -7.5):
        muro(b, (-21.4, y + 1.6), (-21.4, y - 1.6), 5.2, False, n)
        muro(b, (21.4, y - 1.6), (21.4, y + 1.6), 5.2, False, n + 1)
        n += 2
    for p0, p1, h, q in (((-19.6, 25.4), (-19.6, 20.9), 5.6, True), ((19.6, 20.9), (19.6, 25.4), 5.6, True), ((19.4, -21.6), (16.5, -21.6), 5.0, True), ((-16.5, -21.6), (-19.4, -21.6), 5.0, True),
                          ((19.5, -21.7), (19.5, -20.9), 5.0, False), ((-19.5, -20.9), (-19.5, -21.7), 5.0, False)):
        muro(b, p0, p1, h, q, n)
        n += 1
    for s in (-1, 1):  # pilares do portão do sul
        pilar(b, T((s * 1.95, -25.45, 0)), 0.75, 0.75, 3.7, n + (s > 0), 0.34)
    pronta(b, 1.0)


def pedestal():
    """Base octogonal das estátuas, com oito painéis de quadrifólio."""
    b = Peca("pedestal")
    k = math.cos(math.pi / 8)
    oito = lambda perfil: b.torno([(r / k, z) for r, z in perfil], LISA, giro(22.5), n=8, ladrilho=LT)
    oito([(0.98, 0), (0.98, 0.15), (0.965, 0.17), (0.90, 0.19), (0.90, 0.32)])
    oito([(0.90, 0.32), (0.895, 0.335), (0.84, 0.36), (0.80, 0.37), (0.775, 0.40), (0.785, 0.44), (0.765, 0.475), (0.74, 0.485), (0.74, 1.20)])
    oito([(0.74, 1.20), (0.75, 1.215), (0.785, 1.225), (0.785, 1.25), (0.77, 1.265), (0.80, 1.30), (0.86, 1.335), (0.905, 1.35), (0.915, 1.37), (0.915, 1.44), (0.90, 1.46), (0.86, 1.50), (0.0, 1.50)])
    lado = 2 * 0.74 * math.tan(math.pi / 8)
    for i in range(8):
        F = giro(45 * i) @ T((0, -0.74, 0))
        b.varrer([(-lado / 2 + 0.05, 0.54), (-lado / 2 + 0.05, 1.15), (lado / 2 - 0.05, 1.15), (lado / 2 - 0.05, 0.54)], [(0.0, 0.01), (0.0, -0.022), (0.012, -0.030), (0.034, -0.030), (0.045, -0.012), (0.045, 0.01)], LISA, F, True, LT)
        b.varrer(circulo(0, 0.845, 0.20, 32), perfil_moldura(0.17, 0.02), LISA, F, True, LT)
        b.varrer(lobulado(0, 0.845, 0.185, 4, 8, math.pi / 4), perfil_barra(0.018, -0.022, 0.01), LISA, F, True, LT)
        b.torno([(0.045, 0), (0.05, 0.012), (0.03, 0.03), (0.0, 0.034)], LISA, F @ T((0, 0.0, 0.845)) @ giro(90, "X"), n=12, ladrilho=LT)
        for t in range(6):
            a = 2 * math.pi * t / 6
            b.carimbo(FOLHA, [T((0.03 * math.cos(a), -0.01, 0.845 + 0.03 * math.sin(a))) @ giro(-math.degrees(a), "Y") @ escala(0.055, 0.07, 0.05)], LISA, F, ladrilho=LT / 0.35)
    pronta(b, 0.5)


def braseiro():
    """Cesto de ferro batido em três pés, com brasas."""
    b = Peca("brazier")
    rng = np.random.default_rng(3)
    b.torno([(0.02, 0.78), (0.20, 0.80), (0.30, 0.86), (0.36, 0.95), (0.35, 0.96), (0.28, 0.88), (0.19, 0.83), (0.0, 0.82)], "st_iron", n=36)
    for z, r, g in ((0.965, 0.375, 0.016), (1.075, 0.425, 0.012), (1.185, 0.462, 0.020)):
        b.tubo([(r * math.cos(t), r * math.sin(t), z) for t in np.linspace(0, 2 * np.pi, 48, endpoint=False)], g, "st_iron", None, 8, True)
    for i in range(24):  # varas do cesto, com a ponta virada para fora
        a = 2 * math.pi * i / 24
        q = np.array([(0.345, 0.93), (0.385, 0.99), (0.425, 1.08), (0.455, 1.18), (0.475, 1.25), (0.50, 1.31), (0.515, 1.325), (0.52, 1.31)])
        b.tubo([(r * math.cos(a), r * math.sin(a), z) for r, z in q], np.array([0.010] * 5 + [0.008, 0.006, 0.004]), "st_iron", None, 6)
    for i in range(3):
        a = math.radians(120 * i + 30)
        q = np.array([(0.33, 0.93), (0.44, 0.86), (0.50, 0.75), (0.44, 0.63), (0.28, 0.54), (0.19, 0.44), (0.19, 0.32), (0.28, 0.18), (0.42, 0.08), (0.52, 0.025), (0.585, 0.02), (0.61, 0.05), (0.59, 0.085), (0.555, 0.075)])
        t = np.linspace(0, len(q) - 1, 44)
        q = np.stack([np.interp(t, np.arange(len(q)), q[:, k]) for k in (0, 1)], 1)
        for _ in range(3):  # arredonda a curva
            q[1:-1] = (q[:-2] + q[1:-1] * 2 + q[2:]) / 4
        b.tubo([(r * math.cos(a), r * math.sin(a), z) for r, z in q], 0.024 - 0.010 * np.linspace(0, 1, 44) ** 3, "st_iron", None, 10)
        b.torno([(0.0, -0.03), (0.03, -0.02), (0.038, 0), (0.03, 0.02), (0.0, 0.03)], "st_iron", T((0.19 * math.cos(a), 0.19 * math.sin(a), 0.38)), n=12)
    b.tubo([(0.215 * math.cos(t), 0.215 * math.sin(t), 0.38) for t in np.linspace(0, 2 * np.pi, 40, endpoint=False)], 0.013, "st_iron", None, 8, True)
    b.torno([(0.0, 1.10), (0.16, 1.12), (0.30, 1.09), (0.40, 1.03), (0.36, 0.95)], "st_coals", n=28)
    n = 150
    a, r = rng.uniform(0, 2 * np.pi, n), 0.385 * rng.random(n) ** 0.55
    s = rng.uniform(0.035, 0.075, n)
    C = np.stack([r * np.cos(a), r * np.sin(a), 1.115 - 0.16 * (r / 0.4) ** 2 + rng.uniform(0, 0.055, n) * (1 - r / 0.42)], 1)
    G = np.array([np.array((giro(x) @ giro(y, "X") @ giro(z, "Y")).to_3x3()) for x, y, z in rng.uniform(0, 360, (n, 3))])
    b.blocos(C, np.stack([s, s * 0.78, s * 0.66], 1), "st_coals", None, s * 0.22, 0.4, giros=G)
    pronta(b, 0.3, 48)


def horizonte():
    """Os quarteirões distantes, nas caixas do original: agora com beirais, telhados íngremes, águas-furtadas e chaminés. A UV conta janelas e
    andares; o que não tem janela fica na UV (0, 0)."""
    b = Peca("skyline")
    antes = set(bpy.data.objects)
    bpy.ops.import_scene.gltf(filepath=f"{REFERENCIA}/malhas_praca/skyline.glb")
    o = next(o for o in bpy.data.objects if o.type == "MESH" and o not in antes)
    unir(o, 1e-3)
    P, F, _ = molde(o)
    P = P @ np.array(o.matrix_world.to_3x3()).T
    pai = np.arange(len(P))
    for _ in range(40):
        novo = pai.copy()
        m = pai[F].min(1)
        for k in range(3):
            np.minimum.at(novo, F[:, k], m)
        if (novo == pai).all():
            break
        pai = novo
    bpy.data.objects.remove(o)
    rng = np.random.default_rng(8)
    quantas = 0

    def pano(M, x0, x1, z0, z1, janelas=True):
        u = max(1, int(round((x1 - x0) / 2.0))) if janelas else 0
        v = max(1, int(round((z1 - z0) / 3.2))) if janelas else 0
        k = 64.0 * rng.integers(1, 60) if janelas else 0
        q = np.array([(x0, 0, z0), (x1, 0, z0), (x1, 0, z1), (x0, 0, z1)])
        w = np.array([(k, 0), (k + u, 0), (k + u, v), (k, v)], float)
        b.por(q, [(0, 1, 2), (0, 2, 3)], w[[(0, 1, 2), (0, 2, 3)]], "st_skyline", M, False)

    def cega(pontos, M, para):
        P_ = np.array(pontos, float)
        n = len(P_)
        T_ = [(0, i, i + 1) for i in range(1, n - 1)]
        N = np.cross(P_[1] - P_[0], P_[2] - P_[0])
        b.por(P_, [t if N @ np.array(para, float) > 0 else t[::-1] for t in T_], np.zeros((len(T_), 3, 2)), "st_skyline", M, False)

    def caixa(M, w, d, z0, z1):
        for i in range(4):
            l, p = (w, d) if i % 2 == 0 else (d, w)
            cega([(-l / 2, -p / 2, z0), (l / 2, -p / 2, z0), (l / 2, -p / 2, z1), (-l / 2, -p / 2, z1)], M @ giro(90 * i), (0, -1, 0))
        cega([(-w / 2, -d / 2, z1), (w / 2, -d / 2, z1), (w / 2, d / 2, z1), (-w / 2, d / 2, z1)], M, (0, 0, 1))

    for raiz in np.unique(pai):
        q = P[pai == raiz]
        if q[:, 2].min() > 0.5 or np.ptp(q[:, 2]) < 8:
            continue
        chao = q[q[:, 2] < 0.1]
        c = (chao.max(0) + chao.min(0)) / 2
        h = q[:, 2].max()
        canto = chao[np.argsort(chao[:, 0] * 1000 + chao[:, 1])]
        lados = canto[1:] - canto[0]
        lados = lados[np.argsort(np.linalg.norm(lados, axis=1))][:2]
        a, w, d = math.atan2(lados[0][1], lados[0][0]), float(np.linalg.norm(lados[0])), float(np.linalg.norm(lados[1]))
        a = (a + math.pi / 4) % (math.pi / 2) - math.pi / 4  # o giro pequeno do original
        if abs(math.cos(a) * lados[0][0] + math.sin(a) * lados[0][1]) < w * 0.7:
            w, d = d, w
        quantas += 1
        M = T((c[0], c[1], 0)) @ giro(math.degrees(a))
        for i in range(4):
            l, p = (w, d) if i % 2 == 0 else (d, w)
            pano(M @ giro(90 * i) @ T((0, -p / 2, 0)), -l / 2, l / 2, 0, h)
        for z, s in ((h, 0.45), (h * 0.52, 0.18), (3.3, 0.22)):
            caixa(M, w + s * 2, d + s * 2, z - 0.25, z + 0.10)
        tipo = rng.integers(0, 4) if h < 32 else 3
        ao_longo = w >= d
        R = M if ao_longo else M @ giro(90)
        c1, l1 = (w, d) if ao_longo else (d, w)
        if tipo == 3 and h > 24:  # torre com agulha
            e = min(w, d) * 0.62
            H = 5.0 + rng.uniform(0, 3)
            for i in range(4):
                pano(M @ giro(90 * i) @ T((0, -e / 2, 0)), -e / 2, e / 2, h, h + H)
                cega([(-e * 0.56, -e * 0.56, h + H), (e * 0.56, -e * 0.56, h + H), (0, 0, h + H + e * 2.6)], M @ giro(90 * i), (0, -1, 0.3))
                for s in (-1, 1):
                    cega([(s * e / 2 - 0.4, -e / 2 - 0.4, h + H), (s * e / 2 + 0.4, -e / 2 - 0.4, h + H), (s * e / 2, -e / 2, h + H + 3.4)], M @ giro(90 * i), (0, -1, 0.2))
            continue
        sobe = l1 * rng.uniform(0.42, 0.62) if tipo else l1 * 0.30
        beiral = 0.5
        for s in (-1, 1):
            cega([(-c1 / 2 - beiral, s * (l1 / 2 + beiral), h + 0.1), (c1 / 2 + beiral, s * (l1 / 2 + beiral), h + 0.1), (c1 / 2 + beiral, 0, h + 0.1 + sobe), (-c1 / 2 - beiral, 0, h + 0.1 + sobe)], R, (0, s, 1))
            k = R @ giro(90 * s) @ T((0, -c1 / 2, 0))
            pano(k, -l1 * 0.17, l1 * 0.17, h, h + sobe * 0.55)  # janela do sótão
            cega([(-l1 / 2, 0.02, h), (l1 / 2, 0.02, h), (0, 0.02, h + sobe)], k, (0, -1, 0))
            for i in range(int(c1 / 3.6)):  # águas-furtadas
                x = -c1 / 2 + 1.8 + 3.6 * i
                if x > c1 / 2 - 1.2 or tipo == 0:
                    continue
                G = R @ giro(0 if s < 0 else 180) @ T((x, -l1 / 2 + 0.7, h + 0.25))
                pano(G, -0.65, 0.65, 0, 1.7)
                for q_ in (-1, 1):
                    cega([(q_ * 0.65, 0, 0), (q_ * 0.65, 2.0, 0.2), (q_ * 0.65, 2.0, 1.7), (q_ * 0.65, 0, 1.7)], G, (q_, 0, 0))
                    cega([(q_ * 0.85, -0.2, 1.65), (0, -0.2, 2.6), (0, 3.0, 2.6), (q_ * 0.85, 2.6, 1.65)], G, (q_, 0, 1))
                cega([(-0.75, -0.01, 1.7), (0.75, -0.01, 1.7), (0, -0.01, 2.55)], G, (0, -1, 0))
        for i in range(rng.integers(1, 4)):  # chaminés
            x, y = rng.uniform(-c1 * 0.42, c1 * 0.42), rng.uniform(-l1 * 0.12, l1 * 0.12)
            K = R @ T((x, y, 0))
            t = h + sobe + rng.uniform(0.9, 2.0)
            caixa(K, 1.5, 0.75, h + sobe * 0.4, t)
            caixa(K, 1.75, 1.0, t, t + 0.22)
            for j in (-0.42, 0.0, 0.42):
                caixa(K @ T((j, 0, 0)), 0.26, 0.26, t + 0.22, t + rng.uniform(0.7, 1.1))
    log("quarteirões", quantas)
    exportar(b.objeto(20), "skyline", cores=False)


limpar()
ALT = altura_de("castle_brick_07")
for q in sys.argv[sys.argv.index("--") + 1:]:
    {"calcada": calcada, "muros": muros, "pedestal": pedestal, "braseiro": braseiro, "horizonte": horizonte}[q]()
