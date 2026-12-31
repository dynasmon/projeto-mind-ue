"""As oito superfícies que os inimigos e as armas do herói repetem de perto, e a íris dos olhos.

    blender -b --factory-startup -P Scripts/blender/acabamento.py [-- pele ferro ...]

Cada imagem guarda, em quatro canais lineares: R e G a inclinação da superfície (direção de U e de V, 0,5 é plano),
B a aspereza e A o tom, os dois com 0,5 no meio. O jogo as empilha num conjunto só (T_Acabamento) e escolhe a camada pela paleta."""
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from oficina import *

N, PASTA = 1024, f"{FEITO}/texturas/gear"
ORDEM = ("ferro", "aco", "couro", "madeira", "osso", "pano", "fibra", "pele")
LADRILHO = dict(ferro=.34, aco=.40, couro=.30, madeira=.42, osso=.22, pano=.20, fibra=.24, pele=.085)  # metros que cada imagem cobre


def _sorte(i, j, s):
    h = (i.astype(np.uint32) * np.uint32(374761393) + j.astype(np.uint32) * np.uint32(668265263) + np.uint32(s * 1274126177 & 0xFFFFFFFF))
    h = (h ^ (h >> np.uint32(13))) * np.uint32(1274126177)
    return (h ^ (h >> np.uint32(16))) & np.uint32(0xFFFFFF)


V, U = np.meshgrid((np.arange(N) + .5) / N, (np.arange(N) + .5) / N, indexing="ij")


def onda(fu, fv=None, s=0, du=0., dv=0.):
    """Ruído de gradiente que emenda nas bordas: `fu` e `fv` são ciclos inteiros pela imagem."""
    fv = fv or fu
    x, y = (U + du) * fu, (V + dv) * fv
    i, j = np.floor(x).astype(np.int64), np.floor(y).astype(np.int64)
    a, b = x - i, y - j
    p, q = a * a * a * (a * (a * 6 - 15) + 10), b * b * b * (b * (b * 6 - 15) + 10)
    r = np.zeros((N, N))
    for di in (0, 1):
        for dj in (0, 1):
            g = _sorte((i + di) % fu, (j + dj) % fv, s) * (2 * math.pi / 0x1000000)
            r += (p if di else 1 - p) * (q if dj else 1 - q) * (np.cos(g) * (a - di) + np.sin(g) * (b - dj))
    return r * 1.5


def soma(fu, fv=None, s=0, oitavas=5, ganho=.5, **k):
    return sum(onda(fu * 2 ** o, (fv or fu) * 2 ** o, s + o, **k) * ganho ** o for o in range(oitavas))


def pontos(f, s=0, du=0., dv=0., fv=None):
    """Distância ao ponto mais próximo e ao segundo, com um número por célula."""
    fv = fv or f
    x, y = (U + du) * f, (V + dv) * fv
    i, j = np.floor(x).astype(np.int64), np.floor(y).astype(np.int64)
    a, b, r = np.full((N, N), 9.), np.full((N, N), 9.), np.zeros((N, N))
    for di in (-1, 0, 1):
        for dj in (-1, 0, 1):
            h = _sorte((i + di) % f, (j + dj) % fv, s)
            q = (i + di + (h & np.uint32(4095)) / 4096 - x) ** 2 + (j + dj + (h >> np.uint32(12)) / 4096 - y) ** 2
            perto = q < a
            b, r, a = np.where(perto, a, np.minimum(b, q)), np.where(perto, _sorte((i + di) % f, (j + dj) % fv, s + 9) / 0x1000000, r), np.where(perto, q, a)
    return np.sqrt(a), np.sqrt(b), r


def riscos(n, s, longo=(.05, .30), largo=.7, giro_=None):
    """Riscos finos e retos em direções soltas. Largura em pontos da imagem."""
    rng = np.random.default_rng(s)
    c = np.zeros((N, N))
    for _ in range(n):
        x, y, a, l = rng.random() * N, rng.random() * N, (rng.random() * math.pi if giro_ is None else giro_ + rng.normal() * .25), rng.uniform(*longo) * N
        t = np.arange(0, l, .5)
        px, py = x + np.cos(a) * t + np.sin(t * .01) * 2, y + np.sin(a) * t
        f = np.sin(np.pi * t / l) * rng.uniform(.3, 1)
        for o in (0, 1):
            np.maximum.at(c, ((py + o * largo * np.cos(a)).astype(int) % N, (px - o * largo * np.sin(a)).astype(int) % N), f)
    return c


def bordas(v):
    return (np.roll(v, 1, 0) + np.roll(v, -1, 0) + np.roll(v, 1, 1) + np.roll(v, -1, 1) + 4 * v) / 8


def guardar(nome, altura, aspera, tom, metros=None, normal=None):
    """`altura` em metros; aspereza e tom viram média 0,5."""
    if normal is None:
        p = (metros or LADRILHO[nome]) / N
        gu, gv = (np.roll(altura, -1, 1) - np.roll(altura, 1, 1)) / (2 * p), (np.roll(altura, -1, 0) - np.roll(altura, 1, 0)) / (2 * p)
        m = 1 / np.sqrt(1 + gu * gu + gv * gv)
        nu, nv = -gu * m, -gv * m
    else:
        nu, nv = normal
    nivel = lambda v: np.clip(v - v.mean() + .5, 0, 1)
    q = np.stack([.5 + nu * .5, .5 + nv * .5, nivel(aspera), nivel(tom)], 2).astype(np.float32)
    im = bpy.data.images.new(nome, N, N, alpha=True)
    im.colorspace_settings.name = "Non-Color"
    im.alpha_mode = "CHANNEL_PACKED"
    im.pixels.foreach_set(q[::-1].ravel())
    os.makedirs(PASTA, exist_ok=True)
    im.filepath_raw, im.file_format = f"{PASTA}/acab_{nome}.png", "PNG"
    im.save()
    log(nome, "inclinação média", round(float(np.sqrt(nu ** 2 + nv ** 2).mean()), 3), "aspereza", round(float(q[..., 2].std()), 3), "tom", round(float(q[..., 3].std()), 3))


def do_acervo(textura, lado=N):
    """Normal, aspereza e tom de uma textura do acervo, sem as manchas largas."""
    achar = lambda mapa: next(f"{LIVRE}/texturas/{textura}/{textura}_{mapa}.{e}" for e in ("jpg", "png") if os.path.exists(f"{LIVRE}/texturas/{textura}/{textura}_{mapa}.{e}"))
    nor, arm, cor = (imagem(achar(m), lado)[::-1] for m in ("nor", "arm", "diff"))
    return -(1 - 2 * nor[..., 0]), -(2 * nor[..., 1] - 1), arm[..., 1], cor[..., :3].mean(2)


def plano(v, k=5):
    """Tira do tom o que é mais largo que 1/2**k da imagem."""
    m = v.reshape(2 ** k, N // 2 ** k, 2 ** k, N // 2 ** k).mean((1, 3))
    x = (np.arange(N) + .5) / N * 2 ** k - .5
    i, f = np.floor(x).astype(int), x - np.floor(x)
    f = f * f * (3 - 2 * f)
    a = m[i % 2 ** k] * (1 - f)[:, None] + m[(i + 1) % 2 ** k] * f[:, None]
    return v - (a[:, i % 2 ** k] * (1 - f) + a[:, (i + 1) % 2 ** k] * f)


def ferro():
    martelo, _, _ = pontos(9, 1)
    cova, _, sorte = pontos(46, 2, du=.01 * onda(5, s=3))
    fina, _, s2 = pontos(120, 4)
    casca = np.clip(soma(7, s=20) * 1.6 + .1, 0, 1)
    c = np.where(sorte > .45, np.clip(1 - cova / .42, 0, 1), 0) ** 1.2 * (.35 + casca)
    f = np.where(s2 > .5, np.clip(1 - fina / .5, 0, 1), 0)
    h = .0016 * np.minimum(martelo, .75) ** 2 - .00042 * c - .00010 * f + .00022 * soma(24, s=30) + .00030 * casca * soma(40, s=34, oitavas=3)
    guardar("ferro", h, .12 * c + .20 * casca + .07 * soma(30, s=31), -.30 * c - .10 * f + .10 * soma(18, s=33) - .08 * casca)


def aco():
    martelo, _, _ = pontos(7, 1)
    r1, r2 = riscos(420, 3), riscos(900, 4, (.02, .10), .4)
    h = .0007 * np.minimum(martelo, .75) ** 2 - .000060 * bordas(r1) - .000030 * r2 + .000030 * soma(40, s=8) + .000010 * onda(500, 60, s=9)
    guardar("aco", h, .20 * bordas(r1) + .11 * r2 + .10 * soma(9, s=6) + .04 * soma(70, s=7, oitavas=3), .12 * bordas(r1) + .07 * r2 + .06 * soma(6, s=11))


def couro():
    nu, nv, asp, tom = do_acervo("brown_leather")
    dobra = soma(6, 6, s=3, oitavas=4)
    vinco = np.clip(1 - np.abs(onda(7, 5, s=12) + .35 * onda(18, s=13)) * 7, 0, 1) * np.clip(onda(3, s=14) * 2 + .4, 0, 1)
    p = LADRILHO["couro"] / N
    h = .0016 * dobra - .00055 * vinco
    gu, gv = (np.roll(h, -1, 1) - np.roll(h, 1, 1)) / (2 * p), (np.roll(h, -1, 0) - np.roll(h, 1, 0)) / (2 * p)
    guardar("couro", None, plano(asp) * .9 + .10 * dobra + .10 * vinco, plano(tom) * 1.6 + .10 * dobra - .16 * vinco, normal=(np.clip(nu * 1.1 - gu, -.9, .9), np.clip(nv * 1.1 - gv, -.9, .9)))


def madeira():
    torto = .012 * onda(3, 2, s=40)
    veio = soma(48, 3, s=1, oitavas=4, du=torto)
    fino = onda(200, 6, s=6, du=torto)
    fenda = np.clip(1 - np.abs(onda(20, 2, s=9, du=torto)) * 11, 0, 1) * np.clip(onda(5, 3, s=10) * 2.4, 0, 1)
    h = .00042 * veio + .00008 * fino - .0015 * fenda
    guardar("madeira", h, .10 * veio + .12 * fenda, .20 * veio + .07 * fino - .42 * fenda + .10 * soma(4, 3, s=30))


def osso():
    poro, _, sorte = pontos(90, 2)
    p = np.where(sorte > .6, np.clip(1 - poro / .42, 0, 1), 0) * np.clip(onda(5, s=4) * 2 + .5, 0, 1)
    a, b, _ = pontos(7, 5, du=.03 * onda(9, s=7), dv=.03 * onda(9, s=8))
    trinca = np.clip(1 - (b - a) / .035, 0, 1) * np.clip(onda(4, s=6) * 3 + .1, 0, 1)
    h = .00055 * soma(7, s=9) - .00016 * p - .0005 * trinca + .00005 * onda(240, 30, s=12)
    guardar("osso", h, .16 * p + .20 * trinca + .10 * soma(9, s=13), -.24 * p - .55 * trinca + .17 * soma(5, s=14))


def pano():
    fios = 120
    torto = .0030 * soma(14, s=3, oitavas=3)
    x, y = (U + torto) * fios, (V + np.roll(torto, 300, 1)) * fios
    ix, iy = np.floor(x).astype(np.int64) % fios, np.floor(y).astype(np.int64) % fios
    fx, fy = x % 1 - .5, y % 1 - .5
    cima = (ix + iy) % 2 == 0
    gx, gy = _sorte(ix, ix * 0, 5) / 0x1000000, _sorte(iy, iy * 0 + 3, 6) / 0x1000000
    fio = np.where(cima, np.cos(fx * math.pi / (.75 + .5 * gx)) * (.55 + .45 * np.cos(fy * math.pi)), np.cos(fy * math.pi / (.75 + .5 * gy)) * (.55 + .45 * np.cos(fx * math.pi)))
    fio = np.clip(fio, 0, 1)
    gasto = np.clip(soma(5, s=20) * 2.2 - .55, 0, 1)
    h = .00055 * fio * (1 - .6 * gasto) + .0011 * soma(5, s=22, oitavas=4) + .00012 * onda(260, s=23)
    guardar("pano", h, .06 * (1 - fio) + .08 * soma(8, s=24), .20 * (fio - .5) + .14 * (np.where(cima, gx, gy) - .5) + .16 * soma(5, s=25) - .22 * gasto)


def fibra():
    torto = .010 * onda(4, 2, s=2)
    mecha = soma(26, 2, s=3, oitavas=3, du=torto)
    fio = soma(120, 4, s=6, oitavas=3, du=torto * 1.2)
    h = .00060 * mecha + .00028 * fio
    guardar("fibra", h, -.10 * fio + .10 * mecha, .26 * mecha + .22 * fio)


def pele():
    a, b, r = pontos(34, 2, du=.010 * onda(9, s=3), dv=.010 * onda(9, s=4))
    c, d, _ = pontos(74, 5, du=.006 * onda(20, s=6), dv=.006 * onda(20, s=7))
    grande, miudo = np.clip((b - a) / .22, 0, 1), np.clip((d - c) / .26, 0, 1)
    poro, _, s = pontos(58, 8)
    p = np.where(s > .35, np.clip(1 - poro / .30, 0, 1), 0)
    ruga = np.clip(1 - np.abs(soma(10, 7, s=11, oitavas=3)) * 5, 0, 1)
    h = .000085 * grande ** .7 + .000045 * miudo ** .7 - .000105 * p - .000085 * ruga + .000040 * soma(60, s=12, oitavas=3)
    guardar("pele", h, -.10 * grande + .16 * p + .05 * soma(20, s=13), .10 * grande + .05 * miudo - .20 * p - .10 * ruga + .07 * soma(12, s=14))


def olho(lado=512):
    """Íris em cinza (o jogo a tinge), pupila em fenda e esclera suja com veias. A: o que brilha no escuro."""
    y, x = np.meshgrid((np.arange(lado) + .5) / lado * 2 - 1, (np.arange(lado) + .5) / lado * 2 - 1, indexing="ij")
    r, a = np.hypot(x, y), np.arctan2(y, x)
    P_ = np.stack([np.cos(a) * 3, np.sin(a) * 3, r * 2.2], 2).reshape(-1, 3)
    from ruido import fbm, monte, perlin
    raia = (perlin(P_, 9, 3) * .6 + perlin(P_, 22, 4) * .5).reshape(lado, lado)
    R = .60
    iris = suave(-r, -R, -R + .05)
    fenda = suave(-(np.abs(x) / np.maximum(.115 * np.sqrt(np.maximum(1 - (y / (R * .86)) ** 2, 0)) + .002, .002)), -1.25, -.75) * (np.abs(y) < R * .86)
    anel = suave(r, R * .62, R) ** 1.6
    brilho = np.clip((.62 + .55 * raia) * (1 - .80 * anel) + .35 * monte(r - R * .36, .12), .03, 1) * (1 - fenda)
    q = np.stack([x * 2, y * 2, x * 0], 2).reshape(-1, 3)
    veia = np.clip(1 - np.abs(perlin(q * np.array([1, 1, 1]), 3.2, 8) + .4 * perlin(q, 9, 9)).reshape(lado, lado) * 12, 0, 1) * suave(r, R, 1)
    branco = np.array([.50, .40, .22]) * (1 - .55 * suave(r, .72, 1.0))[..., None] * (1 + .25 * fbm(q, 4, 5).reshape(lado, lado))[..., None]
    branco = branco * (1 - veia[..., None] * .7) + np.array([.34, .05, .03]) * veia[..., None] * .7
    cor = branco * (1 - iris[..., None]) + brilho[..., None] * iris[..., None]
    q = np.concatenate([np.clip(cor, 0, 1), (iris * np.clip(brilho * 1.3, 0, 1))[..., None]], 2).astype(np.float32)
    im = bpy.data.images.new("olho", lado, lado, alpha=True)
    im.colorspace_settings.name = "Non-Color"
    im.alpha_mode = "CHANNEL_PACKED"
    im.pixels.foreach_set(q[::-1].ravel())
    os.makedirs(f"{FEITO}/texturas/monsters", exist_ok=True)
    im.filepath_raw, im.file_format = f"{FEITO}/texturas/monsters/olho.png", "PNG"
    im.save()
    log("olho")


if __name__ == "__main__":
    pedido = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
    for nome in pedido or (*ORDEM, "olho"):
        globals()[nome]()
