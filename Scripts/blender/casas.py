"""Os oito prédios da praça: mesma planta, mesmos andares e mesmas janelas do original. As janelas e portas são as do kit do acervo, em alta;
paredes, cantarias, cornijas, sacadas, telhados e chaminés são feitos aqui.

    blender -b --factory-startup -P Scripts/blender/casas.py -- bld_w1 bld_e2 ...

A fachada olha para -Y e o térreo começa em z=0."""
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from gotico import *

QUAIS = sys.argv[sys.argv.index("--") + 1:]
TIJOLO, TIJOLINHO, REBOCO, BLOCO = "bld_brick", "bld_brick_fine", "bld_plaster", "bld_stone"
LADRILHO.update({TIJOLO: 2.5, TIJOLINHO: 1.2, REBOCO: 3.2, BLOCO: 3.0})
LR = LADRILHO[TELHA]
KIT = "modular_urban_apartments_facade"
NOMES = {"plaster": "fac_plaster", "trim_01": "fac_trim1", "trim_02": "fac_trim2", "objects": "fac_objects", "glass": "fac_glass"}
A, B, C, D = ["small", "large", "small", "double"], ["double", "small", "large", "small"], ["large"] * 4, ["small", "double", "small", "double"]
# módulos de 3 m, andares, padrão das janelas, portas (módulo → tamanho), parede de cima, módulos com escada de incêndio, janelas (módulo, andar) com aparelho de ar ou luminária na frente
PREDIOS = {
    "bld_w1": (4, 5, [A, B], {1: "large", 3: "small"}, TIJOLO, (), {(0, 2), (2, 3), (2, 1)}),
    "bld_w2": (4, 7, [C, A], {0: "small", 2: "large"}, REBOCO, (1, 2), {(0, 4), (0, 1)}),
    "bld_w3": (4, 5, [B, D], {2: "large"}, TIJOLINHO, (), {(1, 1), (3, 3)}),
    "bld_e1": (4, 6, [D, C], {1: "large", 2: "small"}, REBOCO, (), {(2, 2), (0, 1), (2, 1)}),
    "bld_e2": (4, 5, [B, A], {2: "large", 0: "small"}, TIJOLO, (), {(3, 2), (1, 3), (2, 1)}),
    "bld_e3": (4, 7, [A, D], {1: "large"}, TIJOLINHO, (1, 2), {(1, 1)}),
    "bld_s1": (5, 5, [B, C], {1: "small", 3: "large"}, TIJOLINHO, (), set()),
    "bld_s2": (5, 6, [A, B], {2: "large"}, TIJOLO, (), set()),
}


def ler_kit():
    """Cada módulo do kit em moldes por material, e os vãos de cada parede dele: (x0, x1, z0, z1)."""
    antes = set(bpy.data.objects)
    bpy.ops.import_scene.gltf(filepath=f"{LIVRE}/modelos/{KIT}/{KIT}.gltf")
    moldes, vaos = {}, {}
    for o in [o for o in bpy.data.objects if o not in antes and o.type == "MESH"]:
        nome = o.name.replace(KIT + "_", "").split(".")[0]
        P, F, UV = molde(o)
        if nome.startswith("wall_"):
            vaos[nome] = achar_vaos(P, F)
        else:
            mat = vetor(o.data.loop_triangles, "material_index", 1, np.int32)
            partes = []
            for i, m in enumerate(o.data.materials):
                s = mat == i
                usados = np.unique(F[s])
                novo = np.zeros(len(P), int)
                novo[usados] = np.arange(len(usados))
                partes.append((NOMES[next(k for k in NOMES if m.name.split(".")[0].endswith(k))], (P[usados], novo[F[s]], UV[s])))
            moldes[nome] = partes
    for o in [o for o in bpy.data.objects if o not in antes]:
        bpy.data.objects.remove(o)
    return moldes, vaos


def achar_vaos(P, F):
    """Os vãos são as beiradas soltas da parede que não estão no contorno do módulo."""
    chave = np.round(P[:, [0, 2]], 3)
    _, junto = np.unique(chave, axis=0, return_inverse=True)
    junto = junto.ravel()
    G = junto[F]
    pontos = np.zeros((junto.max() + 1, 2))
    pontos[junto] = chave
    G = G[(G[:, 0] != G[:, 1]) & (G[:, 1] != G[:, 2]) & (G[:, 0] != G[:, 2])]
    G = G[np.abs(np.cross(pontos[G[:, 1]] - pontos[G[:, 0]], pontos[G[:, 2]] - pontos[G[:, 0]])) > 1e-7]
    E = np.sort(np.concatenate([G[:, [0, 1]], G[:, [1, 2]], G[:, [2, 0]]]), 1)
    E, n = np.unique(E, axis=0, return_counts=True)
    E = E[n == 1]
    a, b = pontos[E[:, 0]], pontos[E[:, 1]]
    fora = np.zeros(len(E), bool)
    for eixo, valor in ((0, -3.0), (0, 0.0), (1, 0.0), (1, 3.0)):
        fora |= (np.abs(a[:, eixo] - valor) < 2e-3) & (np.abs(b[:, eixo] - valor) < 2e-3)
    E = E[~fora]
    pai = {}

    def raiz(i):
        while pai.setdefault(i, i) != i:
            i = pai[i]
        return i
    for i, j in E:
        pai[raiz(i)] = raiz(j)
    grupos = {}
    for i in np.unique(E):
        grupos.setdefault(raiz(i), []).append(pontos[i])
    return [(g[:, 0].min(), g[:, 0].max(), g[:, 1].min(), g[:, 1].max()) for g in map(np.array, grupos.values())]


def grade_de_ferro(b, F, x0, x1, z, h=0.92, sai=0.24):
    """Guarda-corpo de ferro batido sobre uma laje com duas mísulas: raso, para o herói não atravessar quando corre na parede."""
    b.caixa(((x0 + x1) / 2, -sai / 2, z - 0.045), (x1 - x0 + 0.10, sai + 0.05, 0.09), LISA, F, 0.02, LT)
    for x in (x0 + 0.16, x1 - 0.16):
        b.blocos([(x, -0.09, z - 0.17), (x, -0.055, z - 0.30)], [(0.13, 0.18, 0.16), (0.11, 0.11, 0.12)], LISA, F, 0.03, LT)
    y = -sai + 0.02
    b.blocos([((x0 + x1) / 2, y, z + 0.07), ((x0 + x1) / 2, y, z + h), ((x0 + x1) / 2, y, z + h - 0.16)], [(x1 - x0, 0.022, 0.028), (x1 - x0 + 0.02, 0.045, 0.028), (x1 - x0, 0.018, 0.022)], FERRO, F, 0.005)
    for x in (x0, x1):
        b.blocos([(x, y / 2, z + 0.07), (x, y / 2, z + h)], [(0.022, sai, 0.028), (0.045, sai, 0.028)], FERRO, F, 0.005)
    n = max(4, int(round((x1 - x0) / 0.125)))
    for i in range(n + 1):
        x = x0 + (x1 - x0) * i / n
        b.tubo([(x, y, z + 0.02), (x, y, z + h)], 0.0085, FERRO, F, 6, tampas=(False, False))
        if i < n:
            m = x + (x1 - x0) / n / 2
            if i % 2:
                b.tubo([(m + 0.048 * math.sin(t) * (1 - t / 16), y, z + 0.40 + 0.115 * math.cos(t) * (1 - t / 22)) for t in np.linspace(0, 9.0, 22)], 0.0065, FERRO, F, 5)
            b.varrer(circulo(m, z + h - 0.08, 0.046, 12), [(-0.006, y - 0.007), (0.006, y - 0.007), (0.006, y + 0.007), (-0.006, y + 0.007)], FERRO, F, True)


def verga(b, F, x0, x1, z, alto=0.30, semente=0):
    """Verga de pedra em cunhas, com fecho saliente."""
    l = x1 - x0 + 0.30
    n = max(5, int(round(l / 0.24)) | 1)
    i = np.arange(n) - n // 2
    larg = l / n
    meio, q = (x0 + x1) / 2, Peca("verga")
    C = np.stack([meio + i * larg, np.where(i == 0, -0.035, -0.012), np.where(i == 0, z + alto / 2 + 0.03, z + alto / 2)], 1)
    q.blocos(C, np.stack([np.full(n, larg - 0.007), np.where(i == 0, 0.17, 0.10), np.where(i == 0, alto + 0.08, alto)], 1), LISA, None, 0.012, LT, semente=semente)
    P, faces, w = (q.pedacos[0][k] for k in range(3))
    P = P.astype(np.float64)
    P[:, 0] = meio + (P[:, 0] - meio) * (1 + 0.20 * (P[:, 2] - z) / alto)  # as juntas abrem para cima, como num arco
    b.por(P, faces, w, LISA, F, False)


def janela(b, F, kit, vaos, tipo, camada, x, z, pedra, semente):
    """Janela do kit no módulo cujo canto direito é x, com a guarnição de pedra. Devolve os vãos dela, para abrir a parede."""
    nome = f"window_centered_{tipo}_0{camada}"
    for mat, m in kit[nome]:
        b.carimbo(m, [T((x, 0, z))], mat, F)
    furos = [(x + a, x + c, z + d, z + e) for a, c, d, e in vaos[f"wall_window_centered_{tipo}_0{camada}"] if c - a > 0.5 and e - d > 0.5]
    for k, (a, c, d, e) in enumerate(furos):
        forro(b, F, a, c, d, e)
        if camada > 1:
            b.caixa(((a + c) / 2, -0.055, d - 0.055), (c - a + 0.30, 0.21, 0.10), LISA, F, 0.02, LT, semente + k)
        if pedra:
            verga(b, F, a, c, e + (0.13 if camada < 3 else 0.0), 0.30, semente + k)
        else:
            guarnicao(b, F, a, c, d, e, camada < 2)
    return furos


def forro(b, F, a, c, d, e, fundo=0.24):
    b.grade([[(a, y, d), (a, y, e), (c, y, e), (c, y, d)] for y in (-0.004, fundo)], LISA, F, ladrilho=LT, dentro=True, liso=False)


def guarnicao(b, F, a, c, d, e, ate_o_chao=False, l=0.15):
    """Moldura reta em volta do vão."""
    perfil = [(0.0, 0.03), (0.0, -0.020), (l * 0.30, -0.028), (l * 0.42, -0.050), (l * 0.85, -0.058), (l, -0.040), (l, 0.03)]
    b.varrer([(a, d - (0.55 if ate_o_chao else 0.0)), (a, e), (c, e), (c, d - (0.55 if ate_o_chao else 0.0))], perfil, LISA, F, ladrilho=LT, junta=0.8)
    b.caixa(((a + c) / 2, -0.045, e + l * 0.62), (0.19, 0.13, l * 1.75), LISA, F, 0.02, LT)


def cornija(b, F, x0, x1, z, semente=0):
    """Cornija de pedra com modilhões e platibanda."""
    b.varrer([(x0, z), (x1, z)], [(0, 0.10), (0, -0.05), (0.05, -0.07), (0.09, -0.07), (0.11, -0.03), (0.30, -0.03), (0.32, -0.09), (0.36, -0.12), (0.40, -0.30), (0.47, -0.33), (0.52, -0.33), (0.58, -0.36), (0.62, -0.34), (0.66, -0.12), (0.66, 0.10)], LISA, F, ladrilho=LT, junta=1.1, semente=semente, tampas=(True, True))
    n = int((x1 - x0) / 0.42)
    x = x0 + (np.arange(n) + 0.5) * (x1 - x0) / n
    b.blocos(np.stack([x, np.full(n, -0.14), np.full(n, z + 0.30)], 1), (0.13, 0.26, 0.11), LISA, F, 0.03, LT, semente=semente)
    b.blocos(np.stack([x, np.full(n, -0.07), np.full(n, z + 0.20)], 1), (0.11, 0.13, 0.11), LISA, F, 0.03, LT, semente=semente + 1)


def chamine(b, M, l=1.25, h=2.6, semente=0):
    b.pano(M @ T((0, -0.36, 0)), -l / 2, l / 2, -1.5, h, TIJOLO, ALT[TIJOLO], 0.012, 0.09, LADRILHO[TIJOLO], desloca=(0.3 * semente, 0))
    b.pano(M @ giro(180) @ T((0, -0.36, 0)), -l / 2, l / 2, -1.5, h, TIJOLO, ALT[TIJOLO], 0.012, 0.09, LADRILHO[TIJOLO])
    for s in (-1, 1):
        b.pano(M @ giro(90 * s) @ T((0, -l / 2, 0)), -0.36, 0.36, -1.5, h, TIJOLO, ALT[TIJOLO], 0.012, 0.09, LADRILHO[TIJOLO])
    b.blocos([(0, 0, h - 0.42), (0, 0, h + 0.05), (0, 0, h + 0.17)], [(l + 0.10, 0.82, 0.10), (l + 0.14, 0.86, 0.12), (l + 0.26, 0.98, 0.13)], LISA, M, 0.025, LT)
    n = 3 if l > 1 else 2
    for i in range(n):
        x = (i - (n - 1) / 2) * l / n
        alto = 0.55 + 0.17 * ((i + semente) % 2)
        b.torno([(0.15, 0), (0.15, 0.05), (0.125, 0.09), (0.105, alto * 0.7), (0.115, alto * 0.72), (0.115, alto * 0.78), (0.105, alto * 0.8), (0.12, alto - 0.04), (0.135, alto), (0.10, alto), (0.09, alto - 0.12)], TIJOLINHO, M @ T((x, 0, h + 0.22)), n=14, ladrilho=1.2)


def telhado(b, C0, kit, W, fundo, z, mods, semente):
    """Mansarda de ardósia com lucarnas, cumeeira de ferro e chaminés."""
    h, recuo, y0 = 3.0, 1.25, 0.42
    comp = math.hypot(h, recuo)
    tomba = math.degrees(math.atan2(recuo, h))
    F = C0 @ T((0, y0, z)) @ giro(-tomba, "X")
    lucarnas = [i for i in range(mods) if (i + semente) % 2 == 0 or mods < 4]
    b.pano(F, -W / 2, W / 2, 0, comp, TELHA, ALT[TELHA], 0.02, 0.09, LR, desloca=(0.17 * semente, 0))
    for s in (-1, 1):  # oitões
        b.poligono([(s * W / 2, y0, z - 0.7), (s * W / 2, y0, z), (s * W / 2, y0 + recuo, z + h), (s * W / 2, fundo, z + h), (s * W / 2, fundo, z - 0.7)], TIJOLO, C0, LADRILHO[TIJOLO], para=(s, 0, 0))
    b.poligono([(-W / 2, y0 + recuo, z + h), (W / 2, y0 + recuo, z + h), (W / 2, fundo, z + h + 0.35), (-W / 2, fundo, z + h + 0.35)], TELHA, C0, LR, para=(0, 0, 1))
    b.caixa((0, y0 + recuo, z + h + 0.02), (W + 0.06, 0.24, 0.13), LISA, C0, 0.04, LT)
    b.caixa((0, 0.22, z - 0.02), (W, 0.50, 0.08), LISA, C0, 0.01, LT)
    n = int(W / 0.30)  # crista de ferro
    for i in range(n):
        x = -W / 2 + W * (i + 0.5) / n
        b.torno([(0.012, 0), (0.012, 0.22), (0.030, 0.25), (0.030, 0.27), (0.004, 0.40)], FERRO, C0 @ T((x, y0 + recuo, z + h + 0.08)), n=6)
        b.varrer(circulo(x, z + h + 0.17, 0.085, 14), [(-0.008, -0.008), (0.008, -0.008), (0.008, 0.008), (-0.008, 0.008)], FERRO, C0 @ T((0, y0 + recuo, 0)), True)
    for i in lucarnas:
        L = C0 @ T((-W / 2 + 0.18 + 3 * i + 1.5 if W > 12 else 0, y0 - 0.02, z + 0.12))
        b.pano(L, -0.72, 0.72, 0, 2.02, REBOCO, None, 0, 0.3, 3.2, vaos=[(-0.40, 0.40, 0.22, 1.86)])
        for mat, m in kit["window_centered_small_03"]:
            b.carimbo(m, [T((1.5, 0, -0.27))], mat, L)
        forro(b, L, -0.40, 0.40, 0.22, 1.86)
        for s in (-1, 1):
            b.poligono([(s * 0.72, 0, 0), (s * 0.72, 0, 2.02), (s * 0.72, 1.2, 2.02), (s * 0.72, 1.2, 0)], TELHA, L, LR, para=(s, 0, 0))
            b.caixa((s * 0.60, -0.03, 1.02), (0.20, 0.12, 2.0), LISA, L, 0.02, LT)
            b.poligono([(s * 0.95, -0.16, 2.06), (0, -0.16, 2.92), (0, 1.6, 2.92), (s * 0.95, 1.6, 2.06)], TELHA, L, LR, para=(s, 0, 1))
        b.varrer([(-0.92, 2.02), (0, 2.86), (0.92, 2.02)], [(-0.02, 0.12), (-0.02, -0.10), (0.03, -0.17), (0.09, -0.18), (0.12, -0.12), (0.12, 0.12)], LISA, L, ladrilho=LT)
        b.poligono([(-0.90, -0.02, 2.0), (0.90, -0.02, 2.0), (0, -0.02, 2.84)], REBOCO, L, 3.2)
        b.varrer(circulo(0, 2.30, 0.17, 20), perfil_moldura(0.22, 0.03), LISA, L, True, LT)
        florao(b, L @ T((0, -0.06, 2.92)), 0.42)
    for s in (-1, 1):
        chamine(b, C0 @ T((s * (W / 2 - 0.42), 3.1, z + h)) @ giro(90), 1.25 if s > 0 else 0.95, 1.5, semente + (s > 0))


def calha(b, F, x, z):
    """Tubo de queda com funil, braçadeiras e curva no pé."""
    y = -0.10
    b.tubo([(x, y, z - 0.35), (x, y, 0.42), (x, y - 0.02, 0.30), (x, y - 0.10, 0.22)], 0.048, FERRO, F, 10)
    b.caixa((x, y, z - 0.22), (0.24, 0.19, 0.26), FERRO, F, 0.03)
    for k in np.arange(0.9, z - 0.6, 1.5):
        b.torno([(0.048, -0.03), (0.060, -0.025), (0.060, 0.025), (0.048, 0.03)], FERRO, F @ T((x, y, k)), n=12)
        b.caixa((x, y / 2, k), (0.13, 0.10, 0.03), FERRO, F, 0.004)


def predio(nome):
    mods, andares, padrao, portas, parede, escadas, ares = PREDIOS[nome]
    semente = sorted(PREDIOS).index(nome)
    b, kit, vaos = Peca(nome), KIT_M, KIT_V
    C0 = Matrix.Identity(4)
    W, fundo = mods * 3.0, 6.0
    X = lambda i: -W / 2 + 3 * (i + 1)
    top, pedra = andares * 3.0, parede != REBOCO
    meia = W / 2 + 0.18
    furos0, furos = [], []
    for i in range(mods):  # térreo
        porta = portas.get(i)
        if porta:
            for mat, m in kit[f"door_centered_{porta}_01"]:
                b.carimbo(m, [T((X(i), 0, 0))], mat, C0)
            for a, c, d, e in vaos[f"wall_door_centered_{porta}_01"]:
                furos0.append((X(i) + a, X(i) + c, d, e))
                forro(b, C0, *furos0[-1])
                b.caixa((X(i) + (a + c) / 2, -0.16, 0.10), (c - a + 0.5, 0.42, 0.20), LISA, C0, 0.02, LT)
        else:
            furos0 += janela(b, C0, kit, vaos, "double", 1, X(i), 0.0, True, i)
            b.caixa((X(i) - 1.5, -0.045, 0.22), (2.72, 0.13, 0.44), LISA, C0, 0.03, LT, i)
    b.pano(C0, -meia, meia, 0, 3.0, BLOCO, ALT[BLOCO], 0.020, 0.045, LADRILHO[BLOCO], vaos=furos0, desloca=(0.21 * semente, 0))
    cordao(b, C0, -meia - 0.03, meia + 0.03, 2.90, 0.52, 0, semente)
    for f in range(1, andares):
        camada, linha = 3 if f == andares - 1 else 1 if f == 1 else 2, padrao[f % len(padrao)]
        for i in range(mods):
            tipo, z = linha[i % len(linha)], f * 3.0
            novos = janela(b, C0, kit, vaos, tipo, camada, X(i), z, pedra, f * 10 + i)
            furos += novos
            livre = i not in escadas and (i, f) not in ares and not (f == 1 and i in portas)
            if livre and tipo == "large" and f < andares - 1:
                grade_de_ferro(b, C0, min(q[0] for q in novos) - 0.12, max(q[1] for q in novos) + 0.12, z + (0.10 if camada == 1 else 0.36), 0.80 if camada == 1 else 0.62)
        if f in (1, andares - 1) or f % 2 == 0:
            if f < andares - 1:
                cordao(b, C0, -meia - 0.02, meia + 0.02, (f + 1) * 3.0 - 0.09, 0.42, 0, semente + f)
    b.pano(C0, -meia, meia, 3.0, top, parede, ALT[parede], 0.014, 0.085, LADRILHO[parede], vaos=furos, desloca=(0.13 * semente, 0))
    # cunhais nos cantos; no reboco, pilastras entre os módulos
    for s in (-1, 1):
        cunhais(b, C0, s * meia, 0, 0.0, 2.88, s, -1, 0.52, 0.34, 0.41, 0.035, semente)
        cunhais(b, C0, s * meia, 0, 3.06, top, s, -1, 0.42, 0.26, 0.30, 0.022, semente + 3)
    if not pedra:
        for i in range(1, mods):
            x = -W / 2 + 3 * i
            b.caixa((x, -0.02, (3.05 + top) / 2), (0.24, 0.10, top - 3.05), REBOCO, C0, 0.015, 3.2, i)
            for f in range(1, andares):
                b.blocos([(x, -0.035, f * 3.0 + 2.80), (x, -0.045, f * 3.0 + 2.72)], [(0.30, 0.13, 0.05), (0.27, 0.11, 0.08)], LISA, C0, 0.012, LT)
    cornija(b, C0, -meia, meia, top - 0.02, semente)
    calha(b, C0, meia - 0.13, top)
    # becos
    for s in (-1, 1):
        F = Matrix(((0, -s, 0, s * meia), (s, 0, 0, 0), (0, 0, 1, 0), (0, 0, 0, 1)))  # a frente da parede olha para o beco
        q, passo = [], 0.12
        lado = (0.0, fundo) if s > 0 else (-fundo, 0.0)
        for f in range(andares):
            for k in range(2):
                if not (f + k) % 3:
                    x = (k + 1) * 3.0 if s > 0 else -k * 3.0
                    q += janela(b, F, kit, vaos, "small", 1 if f < 2 else 2, x, f * 3.0, True, f + k)
        b.pano(F, lado[0], lado[1], 0, top, TIJOLO if parede == REBOCO else parede, ALT[TIJOLO if parede == REBOCO else parede], 0.014, 0.11, LADRILHO[TIJOLO if parede == REBOCO else parede], vaos=q, desloca=(0.4, 0))
        cornija(b, F, lado[0], lado[1], top - 0.02, semente + 7)
    telhado(b, C0, kit, 2 * meia, fundo, top + 0.62, mods, semente)
    log("montado", nome, sum(len(p[1]) for p in b.pedacos))
    o = b.objeto(42)
    ao = oclusao(o, 1.1, 32)
    vidro = np.zeros(len(o.data.vertices), bool)
    pintar(o, desgaste(o), ao ** 1.15)
    exportar(o, nome)


limpar()
ALT = {TIJOLO: altura_de("castle_brick_07"), TIJOLINHO: altura_de("church_bricks_03"), REBOCO: altura_de("plastered_wall_04"), BLOCO: altura_de("large_sandstone_blocks"), TELHA: altura_de("roof_slates_03")}
KIT_M, KIT_V = ler_kit()
for nome in QUAIS or PREDIOS:
    predio(nome)
