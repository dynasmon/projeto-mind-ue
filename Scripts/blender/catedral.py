"""A catedral: mesma planta, mesmas alturas e mesma silhueta do original, com cada peça refeita em pedra de verdade.

    blender -b --factory-startup -P Scripts/blender/catedral.py -- nave|torre

A fachada olha para -Y; x para a direita, z para cima; y=0 é o plano da parede da nave. A torre serve aos dois lados."""
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from gotico import *

QUAL = sys.argv[sys.argv.index("--") + 1:]
LP, LB, LR = LADRILHO[PAREDE], LADRILHO[BASE], LADRILHO[TELHA]
N0 = T((0, 0, 0.8))  # o piso da plataforma
FULL = 4.2 + 2 * 0.34 * 6


def portal(b, M, l, hs, ordens, passo=0.34, fundo=0.38, leoes=None, semente=0):
    """Portal recuado: arquivoltas em cima, colunelos embaixo, lintel com quadrifólios e tímpano com rosácea."""
    for i in range(ordens):
        ll, y = l + 2 * passo * (ordens - i - 1), fundo * i
        P = arco(l, hs, 24, 0.95, passo * (ordens - i - 1))
        b.varrer(P[1:-1], [(u, q + y) for u, q in perfil_ordem(passo, fundo)], LISA, M, ladrilho=LT, junta=0.46, semente=semente + i)
        for s in (-1, 1):  # ombreira chanfrada, atrás do colunelo
            x0, x1 = s * ll / 2, s * (ll / 2 + passo + 0.02)
            q = [(x0, y + fundo + 0.03), (x0, y + 0.10), (x0 + s * 0.05, y + 0.05), (x1, y + 0.02), (x1, y + fundo + 0.03)]
            if not i:  # a de fora avança sobre a parede e cobre o corte do vão
                q[3:] = [(x1 + s * 0.02, -0.03), (x1 + s * 0.09, -0.03), (x1 + s * 0.09, y + fundo + 0.03)]
            n = 8
            b.grade([[(a, c, hs * j / n) for a, c in q] for j in range(n + 1)], LISA, M, ladrilho=LT)
            coluna(b, M, s * (ll / 2 + 0.13), y - 0.02, 0.10, hs, 0.085)
            b.caixa((s * (ll / 2 + 0.13), y + 0.02, 0.05), (0.46, 0.46, 0.12), LISA, M, 0.015, LT, i)
    # pingadeira em volta do arco de fora: cobre também o encontro com a parede
    cheio = l + 2 * passo * ordens
    b.varrer(arco(l, hs, 26, 0.95, passo * ordens - 0.03)[1:-1], perfil_moldura(1.0), LISA, M, ladrilho=LT, junta=0.55, semente=semente + 31)
    for s in (-1, 1):
        b.caixa((s * (cheio / 2 + 0.10), -0.06, hs - 0.02), (0.34, 0.26, 0.20), LISA, M, 0.03, LT, 77)
    yb = fundo * ordens
    # tímpano
    b.poligono([(x, yb, z) for x, z in arco(l + 0.1, hs, 18, 0.95)], LISA, M, LT)
    b.varrer([(-l / 2 - 0.1, hs - 0.12), (l / 2 + 0.1, hs - 0.12)], [(0, yb), (0, yb - 0.20), (0.03, yb - 0.24), (0.31, yb - 0.24), (0.34, yb - 0.29), (0.40, yb - 0.29), (0.43, yb - 0.22), (0.43, yb)], LISA, M, ladrilho=LT, junta=1.0)
    n = int(l / 0.42)
    for i in range(n):
        x = -l / 2 + l * (i + 0.5) / n
        b.varrer(circulo(x, hs + 0.05, 0.145, 20), [(-0.022, yb - 0.235), (-0.022, yb - 0.262), (0, yb - 0.275), (0.022, yb - 0.262), (0.022, yb - 0.235)], LISA, M, True, LT)
        b.varrer(lobulado(x, hs + 0.05, 0.115, 4, 6, math.pi / 4), [(-0.012, yb - 0.235), (-0.012, yb - 0.256), (0.012, yb - 0.256), (0.012, yb - 0.235)], LISA, M, True, LT)
    r, zc = l * 0.17, hs + l * 0.36 + 0.06
    pb = perfil_barra(0.075, yb - 0.20, yb + 0.01)
    b.varrer(circulo(0, zc, r + 0.03, 36), pb, LISA, M, True, LT)
    vidro = circulo(0, zc, r, 32)
    b.tampa([(x, yb - 0.03, z) for x, z in vidro], "cath_rose", M, uv=[(0.5 + 0.5 * (x / r), 0.5 + 0.5 * ((z - zc) / r)) for x, z in vidro])
    for q, m in ((0.66, 0.030), (0.28, 0.026)):
        b.varrer(circulo(0, zc, r * q, 28), perfil_barra(m, yb - 0.12, yb - 0.02), LISA, M, True, LT)
    for i in range(12):
        t = 2 * math.pi * i / 12
        b.varrer([(r * 0.28 * math.cos(t), zc + r * 0.28 * math.sin(t)), (r * math.cos(t), zc + r * math.sin(t))], perfil_barra(0.022, yb - 0.11, yb - 0.02), LISA, M, ladrilho=LT)
    for s in (-1, 1):
        cx = s * l * 0.285
        for q, m in ((arco(l * 0.25, l * 0.15, 12, 1.0), 0.050), (trifolio(l * 0.25 - 0.13, l * 0.15 - 0.03, 8), 0.026)):
            b.varrer([(x + cx, z + hs + 0.33) for x, z in q], perfil_barra(m, yb - 0.17 if m > 0.03 else yb - 0.10, yb + 0.01), LISA, M, ladrilho=LT)
    if leoes is not None:
        z = apice(l, hs, 0.95, passo * ordens)
        b.carimbo(leoes, [T((0, -0.02, z + 0.02)) @ escala(1.15 if l > 4 else 0.85)], LISA, M, ladrilho=LT / 1.2)
    return yb


def empena(b, M, l, z, h, sai=0.35, crochetes=9, rosa=True, semente=0):
    """Frontão sobre o portal: molduras em três planos, rosácea ou trifólio e florão no alto."""
    y0 = -sai
    A = [(-l / 2, z), (0, z + h), (l / 2, z)]
    q = [(-0.02, y0 + 0.30), (-0.02, y0 - 0.02), (0.01, y0 - 0.05)] + volta(0.075, y0 - 0.075, 0.055, 200, 15, 8) + [(0.15, y0 - 0.07)] + volta(0.185, y0 - 0.075, 0.030, -170, -10, 5) + [(0.225, y0 - 0.13), (0.25, y0 - 0.20), (0.32, y0 - 0.20), (0.36, y0 - 0.13), (0.37, y0 - 0.02), (0.37, y0 + 0.30)]
    b.varrer(A, q, LISA, M, ladrilho=LT, junta=0.62, semente=semente)
    b.parede(M @ T((0, y0 + 0.06, 0)), -l / 2, l / 2, z, z + h, PAREDE, ALTURA_P, 0.022, 0.05, LP, inclina=lambda Z: 1 - (Z - z) / h, furos=[circulo(0, z + h * 0.38, h * 0.15, 24)] if rosa else ())
    n = crochetes * 2
    u = (np.arange(n) + 0.7) / (n + 0.6)
    for s in (-1, 1):
        d = math.hypot(h, l / 2)
        folhas(b, M, [(s * (l / 2 * (1 - k) + 0.33 * h / d), y0 - 0.08, z + h * k + 0.33 * (l / 2) / d) for k in u], [(s, 0)] * n, 0.25 if h > 4 else 0.19)
    florao(b, M @ T((0, y0 - 0.05, z + h + 0.32)), 0.95 if h > 4 else 0.7)
    zc, r = z + h * (0.38 if rosa or h < 5 else 0.47), h * 0.15
    if rosa:
        b.varrer(circulo(0, zc, r, 36), [(u, v + y0 + 0.02) for u, v in perfil_moldura(0.9, 0.12)], LISA, M, True, LT, junta=0.4)
        vidro = circulo(0, zc, r, 32)
        b.tampa([(x, y0 + 0.02, k) for x, k in vidro], "cath_rose", M, uv=[(0.5 + 0.5 * (x / r), 0.5 + 0.5 * ((k - zc) / r)) for x, k in vidro])
        for a, m in ((0.66, 0.030), (0.28, 0.026)):
            b.varrer(circulo(0, zc, r * a, 28), perfil_barra(m, y0 - 0.06, y0 + 0.03), LISA, M, True, LT)
        for i in range(12):
            t = 2 * math.pi * i / 12
            b.varrer([(r * 0.28 * math.cos(t), zc + r * 0.28 * math.sin(t)), (r * math.cos(t), zc + r * math.sin(t))], perfil_barra(0.022, y0 - 0.05, y0 + 0.03), LISA, M, ladrilho=LT)
        # três trifólios cegos em volta
        for cx, cz, k in ((-l * 0.235, z + h * 0.16, 0.42), (l * 0.235, z + h * 0.16, 0.42), (0, z + h * 0.70, 0.36)):
            b.varrer(circulo(cx, cz, k, 24), [(p, v + y0 + 0.05) for p, v in perfil_moldura(0.42, 0.06)], LISA, M, True, LT)
            b.varrer(lobulado(cx, cz, k * 0.88, 3, 8, math.pi / 2), perfil_barra(0.030, y0 - 0.01, y0 + 0.07), LISA, M, True, LT)
    else:
        b.varrer(circulo(0, zc, h * 0.17, 28), [(u, v + y0 + 0.05) for u, v in perfil_moldura(0.62, 0.08)], LISA, M, True, LT)
        b.varrer(lobulado(0, zc, h * 0.155, 4, 8, math.pi / 4), perfil_barra(0.035, y0 - 0.02, y0 + 0.08), LISA, M, True, LT)


def galeria(b, M, x0, x1, z, n, h=1.5, fundo=0.30, nichos=False, semente=0):
    """Arcada cega de três lóbulos, com colunelos e fundo de pedra."""
    l = (x1 - x0) / n
    for i in range(n):
        cx = x0 + l * (i + 0.5)
        b.varrer([(x + cx, q + z) for x, q in arco(l * 0.80, h * 0.52, 12, 0.9)], [(-0.02, 0.10), (-0.02, -0.05), (0.01, -0.085)] + volta(0.045, -0.095, 0.032, 200, -20, 6) + [(0.085, -0.075), (l * 0.10 + 0.005, -0.075), (l * 0.10 + 0.005, 0.10)], LISA, M, ladrilho=LT)
        b.varrer([(x + cx, q + z) for x, q in trifolio(l * 0.70, h * 0.50, 7)], perfil_barra(0.030, -0.03, 0.05), LISA, M, ladrilho=LT)
        if nichos:  # consolo octogonal onde a estátua pisa
            b.torno([(0.02, -0.10), (0.10, -0.03), (0.24, 0.02), (0.25, 0.06), (0.0, 0.06)], LISA, M @ T((cx, 0.12, z)) @ giro(22.5), n=8, ladrilho=LT)
    for i in range(n + 1):
        coluna(b, M, x0 + l * i, -0.10, z, z + h * 0.60, 0.050, 10, False, True)
    zt = z + apice(l * 0.80, h * 0.52, 0.9)
    b.varrer([(x0, zt + 0.02), (x1, zt + 0.02)], [(-0.10, 0.12), (-0.10, -0.015), (0.0, -0.03), (0.06, -0.03), (0.06, 0.12)], LISA, M, ladrilho=LT, junta=0.9)
    b.parede(M @ T((0, fundo, 0)), x0 - 0.2, x1 + 0.2, z - 0.15, zt + 0.3, PAREDE, ALTURA_P, 0.018, 0.07, LP, desloca=(0.3 * semente, 0.0))


def contraforte(b, M, l, estagios, semente=0):
    """Contraforte com cunhais, silharia e glacis de lajes a cada recuo."""
    z0 = 0.0
    for i, (z, d) in enumerate(estagios):
        nd = estagios[i + 1][1] if i + 1 < len(estagios) else 0.0
        g = max(0.38, (d - nd) * 1.6)
        x = l / 2
        desl, passo = (0.37 * semente, 0.0), 0.08 if z > 7 else 0.03
        b.parede(M @ T((0, -d, 0)), -x, x, z0, z, PAREDE, ALTURA_P, 0.022, passo, LP, desloca=desl)
        for s in (-1, 1):
            b.parede(M @ T((s * x, -d / 2 + 0.05, 0)) @ giro(90 * s), -(d + 0.1) / 2, (d + 0.1) / 2, z0, z, PAREDE, ALTURA_P, 0.022, passo, LP, desloca=desl)
            cunhais(b, M, s * x, -d, z0 + (0.0 if i else 1.25), z - 0.12, s, -1, semente=semente + i * 7 + (s > 0))
        # glacis: três lajes em escama, cada uma com a sua pingadeira
        n = 3
        for j in range(n):
            a, c = j / n, (j + 1) / n
            ya, yc = -d + (d - nd) * a - 0.05, -d + (d - nd) * c - 0.02
            za, zc = z + g * a, z + g * c
            q = [(ya, za - 0.03), (ya - 0.015, za + 0.02), (ya, za + 0.055), (yc, zc + 0.055), (yc + 0.12, zc - 0.05), (ya + 0.12, za - 0.05)]
            b.grade([[(xx, p, k) for p, k in q] for xx in (-x - 0.06, x + 0.06)], LISA, M, ladrilho=LT, tampas=(True, True), liso=False)
        for s in (-1, 1):
            b.poligono([(s * x, -d, z), (s * x, -nd, z), (s * x, -nd, z + g)], LISA, M, LT, para=(s, 0, 0))
        b.varrer([(-x - 0.09, z - 0.13), (x + 0.09, z - 0.13)], [(k, v - d) for k, v in perfil_cordao(0.55)], LISA, M, ladrilho=LT, tampas=(True, True))
        for s in (-1, 1):
            b.varrer([(-(d + 0.02) / 2, z - 0.13), ((d + 0.02) / 2, z - 0.13)], perfil_cordao(0.55), LISA, M @ T((s * x, -d / 2 - 0.02, 0)) @ giro(90 * s), ladrilho=LT, tampas=(True, True))
        z0 = z
    # embasamento de pedra bruta
    d = estagios[0][1]
    rodape(b, M @ T((0, -d, 0)), -l / 2 - 0.09, l / 2 + 0.09)
    for s in (-1, 1):
        rodape(b, M @ T((s * l / 2, -d / 2 + 0.05, 0)) @ giro(90 * s), -(d + 0.1) / 2 - 0.09, (d + 0.1) / 2)


def rodape(b, M, x0, x1, alto=1.12, sai=0.09):
    b.parede(M @ T((0, -sai, 0)), x0, x1, 0, alto, BASE, ALTURA_B, 0.045, 0.025, LB)
    b.varrer([(x0 - 0.02, alto - 0.03), (x1 + 0.02, alto - 0.03)], [(0, 0.03), (0, -sai - 0.05)] + volta(0.055, -sai - 0.045, 0.045, 200, 60, 6) + [(0.11, -sai - 0.05), (0.20, -0.01), (0.20, 0.03)], LISA, M, ladrilho=LT, junta=1.0, tampas=(True, True))


def nave():
    b = Peca("cathedral")
    LEAO = leao(0.62)
    portal(b, N0, 4.2, 3.6, 6, leoes=LEAO)
    b.parede(N0, -7.2, 7.2, 0, 9.0, PAREDE, ALTURA_P, 0.024, 0.032, LP, furos=[arco(4.2, 3.6, 24, 0.95, 0.34 * 6)])
    for s in (-1, 1):
        x0, x1 = sorted((s * (FULL / 2 + 0.25), s * 7.2))
        rodape(b, N0, x0, x1)
    zt = 3.6 + apice(FULL, 0, 0.95)
    empena(b, N0, FULL + 1.5, zt - 3.05, 5.7, 0.42, 9)
    for s in (-1, 1):
        pinaculo(b, N0 @ T((s * (FULL / 2 + 1.05), -0.45, 0)), 0.62, 6.4, 2.6)
    cordao(b, N0, -7.2, 7.2, 9.0, 1.15, 0.48, 1)
    galeria(b, N0, -7.0, 7.0, 9.42, 14, 1.65, nichos=True)
    b.caixa((0, 0.13, 9.30), (14.4, 0.40, 0.24), LISA, N0, 0.02, LT)
    cordao(b, N0, -7.2, 7.2, 11.05, 1.1, 0.0, 2)
    # parede da rosácea
    zc, R = 15.6, 3.55
    b.parede(N0, -7.2, 7.2, 11.2, 20.0, PAREDE, ALTURA_P, 0.024, 0.06, LP, furos=[circulo(0, zc, R + 0.12, 48)], desloca=(0.2, 0.0))
    b.varrer(circulo(0, zc, R, 72), [(-0.02, 0.75), (-0.02, 0.05), (0.01, 0.0)] + volta(0.085, -0.03, 0.07, 200, 5, 9) + [(0.17, -0.03)] + volta(0.225, -0.055, 0.045, -172, -8, 6) + [(0.28, -0.08), (0.30, -0.16), (0.33, -0.20)] + volta(0.40, -0.20, 0.055, 190, 0, 8) + [(0.47, -0.17), (0.54, -0.12), (0.62, -0.09), (0.64, 0.05)], LISA, N0, True, LT, junta=0.5)
    # coroa de folhas em volta
    a = np.linspace(0, 2 * np.pi, 48, endpoint=False)
    b.carimbo(FOLHA, [T((math.cos(t) * (R + 0.60), -0.08, zc + math.sin(t) * (R + 0.60))) @ giro(-math.degrees(t), "Y") @ escala(0.19, 0.24, 0.19) for t in a], LISA, N0, ladrilho=LT / 0.35)
    g = lambda m, f=0.27, t=0.50: perfil_barra(m, f, t)
    for q, m in ((0.985, 0.10), (0.675, 0.085), (0.27, 0.075), (0.09, 0.05)):
        b.varrer(circulo(0, zc, R * q, 72 if q > 0.5 else 40), g(m), LISA, N0, True, LT, junta=0.55 if q > 0.5 else 0)
    raio = lambda t, r0, r1: [(math.cos(t) * r0 * R, zc + math.sin(t) * r0 * R), (math.cos(t) * r1 * R, zc + math.sin(t) * r1 * R)]
    for i in range(24):
        t = 2 * math.pi * i / 24
        b.varrer(raio(t, 0.27, 0.665), g(0.046, 0.30), LISA, N0, ladrilho=LT)
        for q in (0.30, 0.565):  # base e capitel dos raios
            b.varrer(raio(t, q, q + 0.022), g(0.066, 0.275), LISA, N0, ladrilho=LT, tampas=(True, True))
        # um arco de três lóbulos fecha cada pétala
        m, meio = t + math.pi / 24, 0.60 * R
        l = 2 * meio * math.sin(math.pi / 24) - 0.09
        P = trifolio(l, 0.0, 7)[1:-1]
        c, s = math.cos(m), math.sin(m)
        b.varrer([(c * (meio * 0.985 + z) + s * x, zc + s * (meio * 0.985 + z) - c * x) for x, z in P], g(0.026, 0.33, 0.48), LISA, N0, ladrilho=LT)
    for i in range(12):
        t = 2 * math.pi * i / 12
        b.varrer(raio(t, 0.09, 0.27), g(0.036, 0.31), LISA, N0, ladrilho=LT)
        b.varrer(raio(t, 0.67, 0.99), g(0.055), LISA, N0, ladrilho=LT)
        cx, cz = 0.81 * R * math.sin(t + math.pi / 12), zc - 0.81 * R * math.cos(t + math.pi / 12)
        b.varrer(circulo(cx, cz, 0.128 * R, 32), g(0.052), LISA, N0, True, LT)
        b.varrer(lobulado(cx, cz, 0.112 * R, 6, 6), g(0.022, 0.35, 0.48), LISA, N0, True, LT)
    vidro = circulo(0, zc, R, 72)
    b.tampa([(x, 0.52, z) for x, z in vidro], "cath_rose", N0, uv=[(0.5 + 0.5 * x / R, 0.5 + 0.5 * (z - zc) / R) for x, z in vidro])
    # quadrifólios nos cantos da parede
    for sx in (-1, 1):
        for cz in (12.75, 18.55):
            b.varrer(circulo(sx * 5.72, cz, 0.86, 40), perfil_moldura(0.62), LISA, N0, True, LT, junta=0.4)
            b.varrer(lobulado(sx * 5.72, cz, 0.80, 4, 10, math.pi / 4), perfil_barra(0.055, -0.06, 0.04), LISA, N0, True, LT)
            b.carimbo(LEAO, [T((sx * 5.72, -0.0, cz)) @ escala(0.85)], LISA, N0, ladrilho=LT / 1.2)
    cordao(b, N0, -7.2, 7.2, 20.0, 1.3, 0.48, 3)
    galeria(b, N0, -7.0, 7.0, 20.45, 18, 1.35, semente=1)
    b.caixa((0, 0.13, 20.33), (14.4, 0.40, 0.24), LISA, N0, 0.02, LT)
    cordao(b, N0, -7.2, 7.2, 21.8, 1.2, 0.0, 4)
    # empena da nave: lancetas cegas em degraus
    G = N0 @ T((0, 0.4, 0))
    empena(b, G, 13.4, 22.0, 9.0, 0.05, 14, False, 5)
    for i in range(-3, 4):
        h = (2.45, 2.45, 2.15, 1.25)[abs(i)]
        b.varrer([(x + i * 1.35, q + 22.45) for x, q in arco(1.0, h - 0.87, 12, 1.0)], perfil_moldura(0.55), LISA, G, ladrilho=LT, junta=0.5)
        b.varrer([(x + i * 1.35, q + 22.45) for x, q in trifolio(0.84, h - 0.98, 7)], perfil_barra(0.035, -0.05, 0.03), LISA, G, ladrilho=LT)
    pinaculo(b, N0 @ T((0, 0.2, 31.0)), 0.55, 0.9, 2.4, 5, False)
    for s in (-1, 1):
        b.poligono([(s * 6.9, 0.4, 22), (0, 0.4, 31.2), (0, 14, 31.2), (s * 6.9, 14, 22)], TELHA, N0, LR, para=(s, 0, 1))
        # parapeito da galeria de cima
        for x in np.linspace(s * 1.2, s * 6.9, 5):
            pinaculo(b, N0 @ T((x, 0.08, 22.05)), 0.24, 0.55, 0.9, 3, False)
    # escadaria e plataforma
    for i in range(5):
        yf, hw = -6.2 + 0.6 * i, 15.3 - 0.4 * i
        yk = 3.2 if i == 4 else yf + 1.4
        z = 0.16 * (i + 1)
        b.caixa((0, (yf + yk) / 2 + 0.02, z - 0.10), (hw * 2 - 0.06, yk - yf - 0.02, 0.16), ESCURO, None, 0.004)
        lajes(b, -hw, hw, yf, yf + 0.70, z, 0.158, LISA, (1.32, 0.70), 40 + i, 0.016)
        lajes(b, -hw, hw, yf + 0.70, yk, z, 0.158, LISA, (1.05, 0.70 if i < 4 else 0.78), 60 + i, 0.010)
    for s in (-1, 1):
        lajes(b, s * 14.95 - 0.45, s * 14.95 + 0.45, -3.9, 0.7, 0.80, 0.80, LISA, (0.9, 1.15), 80, 0.03)
    # muros laterais com arco e grade
    for s in (-1, 1):
        M = T((s * 17.35, 1.2, 0))
        b.parede(M, -2.4, 2.4, 0, 6.2, BASE, ALTURA_B, 0.05, 0.03, LB, furos=[arco(2.4, 2.8, 18, 1.0)])
        b.varrer(arco(2.4, 2.8, 18, 1.0), [(0.0, 0.72), (0.0, -0.02), (0.10, -0.02), (0.10, 0.72)], LISA, M, ladrilho=LT, junta=0.45)
        moldura(b, M, 0, 0, 2.4, 2.8)
        cordao(b, M, -2.4, 2.4, 6.0, 1.1, 0.42, 6)
        for i in range(8):
            b.caixa((-2.1 + i * 0.6, 0.1, 6.62), (0.34, 0.5, 0.72), LISA, M, 0.025, LT, i)
            b.caixa((-2.1 + i * 0.6, 0.1, 7.02), (0.42, 0.58, 0.09), LISA, M, 0.025, LT, i + 9)
        pinaculo(b, M @ T((-s * 2.3, -0.1, 0)), 0.7, 6.2, 2.4)
        for i in range(9):
            x = -1.1 + i * 0.275
            b.tubo([(x, 0.35, 0), (x, 0.35, 4.3)], 0.021, FERRO, M, 8, tampas=(False, False))
        for z in (0.45, 1.6, 2.75):
            b.blocos([(0, 0.35, z)], (2.36, 0.022, 0.06), FERRO, M, 0.004)
    entregar(b, "cathedral")


def torre():
    """Uma torre inteira, com o eixo em x=0. A frente fica 0,9 m adiante da nave."""
    b = Peca("cathedral_tower")
    LEAO = leao(0.62)
    W = 7.6
    h = W / 2
    C = T((0, h - 0.9, 0.8))
    for f in range(4):
        F = C @ giro(90 * f) @ T((0, -h, 0))
        frente, visivel = f == 0, f != 2
        passo = 0.032 if frente else 0.05 if visivel else 0.4
        mapa = ALTURA_P if visivel else None
        d = (0.21 * f, 0.0)
        if frente:
            cheio = 3.4 + 2 * 0.34 * 2
            b.parede(F, -h, h, 0, 9.0, PAREDE, mapa, 0.024, passo, LP, furos=[arco(3.4, 2.7, 24, 0.95, 0.34 * 2)], desloca=d)
            portal(b, F, 3.4, 2.7, 2, 0.34, 0.34, LEAO, 3)
            empena(b, F, 5.6, 5.0, 3.1, 0.30, 6, False, 7)
            for s in (-1, 1):
                x0, x1 = sorted((s * (cheio / 2 + 0.25), s * h))
                rodape(b, F, x0, x1)
        else:
            b.parede(F, -h, h, 0, 9.0, PAREDE, mapa, 0.024, passo, LP, furos=[[(x, z + 2.2) for x, z in arco(1.7, 3.6)]] if visivel else (), desloca=d)
            if visivel:
                janela(b, F, 0, 2.2, 1.7, 3.6)
                rodape(b, F, -h, h)
        b.parede(F, -h, h, 9.0, 19.6, PAREDE, mapa, 0.024, max(passo, 0.07), LP, furos=[[(x + c, z + 10.4) for x, z in arco(1.75, 5.8)] for c in (-1.35, 1.35)] if visivel else (), desloca=d)
        b.parede(F, -h, h, 19.6, 31.0, PAREDE, mapa, 0.024, max(passo, 0.09), LP, furos=[[(x + c, z + 22.2) for x, z in arco(1.9, 5.4)] for c in (-1.45, 1.45)] if visivel else (), desloca=d)
        cordao(b, F, -h, h, 9.0, 1.2, 0.46 if visivel else 0, f)
        cordao(b, F, -h, h, 19.6, 1.3, 0.46 if visivel else 0, f + 4)
        cordao(b, F, -h, h, 21.4, 1.0, 0, f + 8)
        cordao(b, F, -h, h, 31.0, 1.5, 0.46 if visivel else 0, f + 12)
        if not visivel:
            continue
        for c in (-1.35, 1.35):
            janela(b, F, c, 10.4, 1.75, 5.8)
        galeria(b, F, -h + 0.7, h - 0.7, 20.0, 8, 1.4, 0.02, semente=f)
        for c in (-1.45, 1.45):  # campanário: venezianas de pedra
            moldura(b, F, c, 22.2, 1.9, 5.4, 1.0, 1.0, f)
            b.varrer([(x + c, z + 22.2) for x, z in arco(1.9, 5.4, 18)], [(0.0, 0.92), (0.0, -0.02), (0.10, -0.02), (0.10, 0.92)], LISA, F, ladrilho=LT, junta=0.5)
            rendilhado(b, F, c, 22.2, 1.9, 5.4, y=0.45)
            n = 11
            g = np.array(giro(-36, "X").to_3x3())
            b.blocos([(c, 0.78, 22.55 + j * 0.50) for j in range(n)], (1.88, 0.46, 0.055), LISA, F, 0.012, LT, giros=np.repeat(g[None], n, 0))
        # parapeito aberto
        n = 9
        for i in range(n):
            x = -h + 0.55 + i * (W - 1.1) / (n - 1)
            b.caixa((x, 0.10, 31.95), (0.17, 0.22, 1.22), LISA, F, 0.02, LT, i)
            if i < n - 1:
                l = (W - 1.1) / (n - 1) - 0.17
                b.varrer([(q + x + (W - 1.1) / (n - 1) / 2, z + 31.35) for q, z in trifolio(l, 0.62, 7)], perfil_barra(0.045, 0.02, 0.18), LISA, F, ladrilho=LT)
        b.varrer([(-h, 32.50), (h, 32.50)], [(0, 0.26), (0, -0.05), (0.03, -0.09), (0.09, -0.11), (0.15, -0.09), (0.20, -0.02), (0.20, 0.26)], LISA, F, ladrilho=LT, junta=1.0)
    # escuro atrás das venezianas e laje do alto
    b.caixa((0, 0, 25.8), (W - 2.0, W - 2.0, 11), ESCURO, C, 0.0)
    b.caixa((0, 0, 31.2), (W, W, 0.3), LISA, C, 0.02, LT)
    for sx in (-1, 1):
        for sy in (-1, 1):
            K = C @ T((sx * h, sy * h, 0))
            if sy < 0:
                contraforte(b, K, 1.25, [(6.0, 1.35), (12.5, 1.0), (19.5, 0.70), (27.0, 0.45)], 1 + (sx > 0))
                contraforte(b, K @ giro(90 * sx), 1.25, [(6.0, 1.15), (12.5, 0.85), (19.5, 0.60), (27.0, 0.40)], 3 + (sx > 0))
                for z, k in ((20.4, 1.0), (31.6, 1.15)):
                    gargula(b, K @ T((-sx * 0.12, 0.12, z)) @ giro(45 * sx) @ escala(k), LEAO)
            pinaculo(b, K @ T((-sx * 0.15, -sy * 0.15, 30.6)), 1.0, 2.6, 4.4, 7)
    agulha(b, C)
    entregar(b, "cathedral_tower")


def janela(b, F, c, z, l, hs):
    """Lanceta geminada com vitral, moldura e peitoril em declive."""
    moldura(b, F, c, z, l, hs, 1.0, 0.95)
    b.varrer([(x + c, q + z) for x, q in arco(l, hs, 18)], [(0.0, 0.58), (0.0, 0.10), (0.05, 0.04), (0.12, -0.01), (0.12, 0.58)], LISA, F, ladrilho=LT, junta=0.55)
    rendilhado(b, F, c, z, l, hs, y=0.36)
    b.poligono([(c - l / 2, -0.02, z), (c + l / 2, -0.02, z), (c + l / 2, 0.58, z + 0.16), (c - l / 2, 0.58, z + 0.16)], LISA, F, LT, para=(0, -0.3, 1))
    b.varrer([(c - l / 2 - 0.22, z - 0.20), (c + l / 2 + 0.22, z - 0.20)], perfil_cordao(0.75), LISA, F, ladrilho=LT, tampas=(True, True))
    P = [(x + c, q + z) for x, q in arco(l, hs, 18)]
    zt = z + apice(l, hs)
    b.poligono([(x, 0.49, q) for x, q in P], "cath_lancet", F)
    # a imagem ocupa a janela inteira
    p = b.pedacos[-1]
    q = p[0][p[1]]  # posições já no mundo da peça: volta para o plano da janela
    inv = np.array(F.inverted())
    q = q @ inv[:3, :3].T + inv[:3, 3]
    p[2][..., 0], p[2][..., 1] = (q[..., 0] - c + l / 2) / l, (q[..., 2] - z) / (zt - z)


def agulha(b, C):
    """Agulha octogonal de ardósia, nervuras de pedra com crochês, lucarnas e cruz."""
    A, r0, zb, H = 8, 2.75, 31.4, 17.5
    anel = lambda r, z: [(r * math.cos(2 * math.pi * (i + 0.5) / A), r * math.sin(2 * math.pi * (i + 0.5) / A), z) for i in range(A)]
    b.grade([anel(r0 * 1.12, zb), anel(r0 * 1.05, zb + 1.72)], LISA, C, ladrilho=LT, liso=False)
    b.grade([anel(r0 * 1.05, zb + 1.72), anel(r0 * 1.14, zb + 1.80), anel(r0 * 1.17, zb + 1.90), anel(r0 * 1.14, zb + 2.02), anel(r0 * 1.0, zb + 2.17)], LISA, C, ladrilho=LT, liso=False)
    ap = r0 * math.cos(math.pi / A)
    meio = r0 * math.sin(math.pi / A)
    tomba = math.atan2(ap - 0.055, H)
    alt = H / math.cos(tomba)
    for i in range(A):
        g = 360 / A * (i + 1)
        F = C @ T((0, 0, zb + 2.15)) @ giro(g + 90) @ T((0, -ap, 0)) @ giro(-math.degrees(tomba), "X")
        b.parede(F, -meio, meio, 0, alt, TELHA, ALTURA_T, 0.022, 0.08, LR, inclina=lambda Z: 1 - Z / alt * 0.975, desloca=(0.13 * i, 0.31 * i))
        a = 2 * math.pi * (i + 0.5) / A
        d = (math.cos(a), math.sin(a))
        z = np.linspace(0, 1, 9)
        b.tubo([(d[0] * (r0 * (1 - t) + 0.06 * t), d[1] * (r0 * (1 - t) + 0.06 * t), zb + 2.15 + H * t) for t in z], 0.115 - 0.055 * z, LISA, C, 10, ladrilho=LT)
        q = np.arange(1, 15) / 15.2
        folhas(b, C, [(d[0] * (r0 * (1 - t) + 0.10), d[1] * (r0 * (1 - t) + 0.10), zb + 2.15 + H * t) for t in q], [d] * 14, [0.46 * (1.1 - t * 0.6) for t in q])
        if i % 2:
            L = C @ T((0, 0, zb + 2.15)) @ giro(g + 90) @ T((0, -r0 * 0.90, 0.2))
            b.caixa((0, 0.1, 0.8), (0.95, 0.7, 1.6), LISA, L, 0.02, LT, i)
            b.varrer([(x, k + 0.15) for x, k in arco(0.60, 0.95, 10, 1.0)], [(u, v - 0.25) for u, v in perfil_moldura(0.42, 0.06)], LISA, L, ladrilho=LT)
            P = [(x, k + 0.15) for x, k in arco(0.60, 0.95, 10, 1.0)]
            zt = max(k for _, k in P)
            b.poligono([(x, -0.262, k) for x, k in P], "cath_lancet", L)
            p = b.pedacos[-1]
            inv = np.array(L.inverted())
            q2 = p[0][p[1]] @ inv[:3, :3].T + inv[:3, 3]
            p[2][..., 0], p[2][..., 1] = (q2[..., 0] + 0.30) / 0.60, (q2[..., 2] - 0.15) / (zt - 0.15)
            b.varrer([(-0.62, 1.52), (0, 2.52), (0.62, 1.52)], [(-0.02, 0.92), (-0.02, -0.33), (0.03, -0.37), (0.09, -0.37), (0.12, -0.30), (0.12, 0.92)], LISA, L, ladrilho=LT)
            b.poligono([(-0.6, -0.27, 1.50), (0.6, -0.27, 1.50), (0, -0.27, 2.48)], LISA, L, LT)
            florao(b, L @ T((0, -0.30, 2.60)), 0.42)
    b.torno([(0.06, 0), (0.22, 0.15), (0.26, 0.35), (0.08, 0.55), (0.07, 0.9), (0.001, 0.92)], FERRO, C @ T((0, 0, zb + 2.1 + H)), n=16)
    b.caixa((0, 0, zb + H + 3.6), (0.09, 0.09, 1.7), FERRO, C, 0.012)
    b.caixa((0, 0, zb + H + 3.9), (0.95, 0.09, 0.09), FERRO, C, 0.012)
    for p in ((0.5, zb + H + 3.9), (-0.5, zb + H + 3.9), (0, zb + H + 4.47)):
        b.torno([(0.001, -0.07), (0.05, -0.05), (0.07, 0), (0.05, 0.05), (0.001, 0.07)], FERRO, C @ T((p[0], 0, p[1])), n=10)


def estatua():
    """A rainha velada do acervo, sem a base larga, para os nichos da fachada."""
    o = modelo("gothic_statue")
    p, f, uv = molde(o)
    c = np.array([0.0, 0.0])
    corpo = p[(p[:, 2] > p[:, 2].max() * 0.7)]
    c = (corpo[:, :2].max(0) + corpo[:, :2].min(0)) / 2
    q = p[f].mean(1)
    dx, dy = q[:, 0] - c[0], q[:, 1] - c[1]
    chao = p[:, 2].min()
    fica = (np.hypot(dx / 0.47, dy / 0.42) < 1) & (q[:, 2] > chao + 0.05)
    f, uv = f[fica], uv[fica]
    usados = np.unique(f)
    novo = np.zeros(len(p), int); novo[usados] = np.arange(len(usados))
    b = Peca("statue_niche")
    P = p[usados] - (c[0], c[1], chao + 0.05)
    b.por(P, novo[f], uv, "cath_statue")
    b.torno([(0.0, -0.16), (0.30, -0.16), (0.42, -0.10), (0.44, -0.02), (0.40, 0.012), (0.0, 0.012)], "cath_trim", giro(22.5), n=8, ladrilho=LT)
    o2 = b.objeto(60)
    bpy.data.objects.remove(o)
    pintar(o2, desgaste(o2, 0.6), oclusao(o2, 0.4, 48) ** 1.1)
    exportar(o2)


def entregar(b, nome):
    log("montada", nome, sum(len(p[1]) for p in b.pedacos), "triângulos em", len(b.pedacos), "pedaços")
    o = b.objeto(42)
    log("malha", triangulos(o))
    ao = oclusao(o, 1.5, 40)
    log("sombra de contato", round(float(ao.mean()), 3))
    r = desgaste(o)
    pintar(o, r, ao ** 1.2)
    exportar(o, nome)
    if os.environ.get("MIND_BLEND"):
        bpy.ops.wm.save_as_mainfile(filepath=f"{FEITO}/{nome}.blend")


limpar()
ALTURA_P, ALTURA_B, ALTURA_T = altura_de("medieval_blocks_03"), altura_de("stone_brick_wall_001"), altura_de("roof_slates_03")
for q in QUAL:
    {"nave": nave, "torre": torre, "estatua": estatua}[q]()
