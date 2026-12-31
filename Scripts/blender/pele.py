"""A pele do herói em alta: o mesmo rosto, com poros, dobras, veias, zonas de cor e sombra nas cavidades, pintados num mapa de 4096 pontos.

    blender -b --factory-startup -P Scripts/blender/pele.py"""
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from heroi import ORIGINAL, PECAS, Glb
from mapas import *
from oficina import *
from ruido import *

LADO = 4096
ANTES = f"{os.environ['MIND_REFERENCIA']}/godot/assets/hero/tex"
DEPOIS = f"{FEITO}/texturas/hero"
CORPO = ("body__h0", "body__h2", "body__h3", "body__h8", "body__h10", "body__h16", "body__h32")


def monte3(P, c, r):
    """Mancha macia nos dois lados do rosto: `r` pode mudar por eixo."""
    c, r = np.asarray(c, np.float32), np.broadcast_to(np.asarray(r, np.float32), 3)
    q = np.stack([np.abs(P[:, 0]) - abs(c[0]) if c[0] else P[:, 0], P[:, 1] - c[1], P[:, 2] - c[2]], 1) / r
    return np.exp(-(q * q).sum(1))


def traco(P, pontos, largura, perto=None):
    """Um sulco ao longo de uma linha espelhada nos dois lados, sumindo nas pontas."""
    Q = P.copy()
    Q[:, 0] = np.abs(Q[:, 0])
    d, t = ao_traco(Q, curva(pontos, 6))
    return monte(d, largura) * np.sin(np.clip(t, .02, .98) * np.pi) ** .6


def sombra_de_contato(partes):
    """Quanto céu cada vértice vê, com os olhos no lugar, e quanto disso sobra com o cabelo por cima."""
    limpar()

    def por(nome, P, F):
        me = bpy.data.meshes.new(nome)
        me.from_pydata(P.tolist(), [], F.tolist())
        me.materials.append(bpy.data.materials.new("m"))
        me.update()
        o = bpy.data.objects.new(nome, me)
        bpy.context.scene.collection.objects.link(o)
        return o
    base, F = 0, []
    for p in partes:
        F.append(p["F"] + base)
        base += len(p["P"])
    o = por("corpo", np.concatenate([p["P"] for p in partes]), np.concatenate(F))
    a = oclusao(o, .07, 96)
    cabelo = np.load(f"{PECAS}/hair_long.npz", allow_pickle=True)
    fios = por("cabelo", cabelo["P"], cabelo["F"])
    c = oclusao(o, .14, 128, [fios]) / np.maximum(oclusao(o, .14, 128), .05)
    base = 0
    for p in partes:
        p["luz"], p["cabelo"] = a[base:base + len(p["P"])], c[base:base + len(p["P"])]
        base += len(p["P"])


def pele():
    g = Glb(ORIGINAL)
    ossos = g.ossos()
    partes = [g.parte(n) for n in CORPO]
    for p in partes:
        p["dedos"] = (p["W"] * np.isin(p["J"], [i for i, o in enumerate(ossos) if o.startswith(("hand", "thumb", "index", "middle", "ring", "pinky"))])).sum(1)
        del p["J"], p["W"]
    sombra_de_contato(partes)
    m = Mapa(partes, LADO)
    P, N, luz, mao = m.ler("P"), m.ler("N"), m.ler("luz"), m.ler("dedos")
    # os fios têm vãos que a malha não tem: a sombra deles pesa menos do que a conta diz
    fios = np.clip(m.ler("cabelo"), 0, 1) ** .7
    log("mapa", f"{len(m.onde) / LADO ** 2:.0%} coberto")
    x, y, z = P.T
    ax = np.abs(x)
    cabeca = suave(z, 1.44, 1.50) * (ax < .2)
    frente = suave(-y, .055, .10) * cabeca * suave(z, 1.60, 1.625)

    # --- cor de partida, aumentada duas vezes com um grão fino por cima ---
    cor = m.amostrar(ler_imagem(f"{ANTES}/skin_albedo.png")[..., :3])
    tom = cor @ np.array([.30, .59, .11], np.float32)
    vermelho = cor[:, 0] - cor[:, 1]
    labio = suave(vermelho, .22, .34) * monte3(P, (0, -.165, 1.669), (.034, .03, .016)) ** .35 * (np.abs(z - 1.668) < .019) * (ax < .033) * (y < -.145)

    # --- relevo, em metros ---
    h = np.zeros(len(P), np.float32)
    s = np.nonzero((cabeca > .01) | (mao > .05))[0]
    Q = P[s]
    fundo = np.zeros(len(P), np.float32)
    # poros: mais abertos no nariz, nas maçãs e na testa
    aberto = np.clip(.35 + .9 * monte3(Q, (0, -.175, 1.705), (.022, .03, .02)) + .75 * monte3(Q, (.036, -.14, 1.700), (.024, .04, .022)) + .5 * monte3(Q, (0, -.155, 1.79), (.045, .03, .025)) + .45 * monte3(Q, (0, -.16, 1.635), (.022, .03, .014)), 0, 1.3)
    d, e, sorte = celulas(Q, 640, 3)
    poro = np.exp(-(d / .30) ** 2) * (.4 + .6 * sorte) * aberto * (1 - labio[s])
    h[s] -= poro * 62e-6
    fundo[s] += poro * .20
    # a trama fina da pele, mais funda no pescoço e nas mãos
    d2, e2, _ = celulas(Q * np.array([1, 1, 1.35], np.float32), 760, 9)
    trama = np.exp(-((e2 - d2) / .16) ** 2) * (1 - labio[s])
    forca = .45 + .9 * mao[s] + .7 * suave(-z[s], -1.62, -1.58)
    h[s] -= trama * forca * 16e-6
    fundo[s] += trama * .10 * forca
    h[s] += fbm(Q, 150, 21, 3) * 85e-6 * (1 - labio[s]) + fbm(Q, 520, 25, 2) * 20e-6
    # dobras de expressão: leves, num rosto jovem
    vinco = np.zeros(len(P), np.float32)
    f = np.nonzero(frente > .01)[0]
    R = P[f]
    onda = fbm(R * np.array([1, .1, .1], np.float32), 34, 5, 2) * .0022
    for zt, larg, forca_ in ((1.7835, .034, .35), (1.7955, .040, .50), (1.8075, .036, .32)):
        vinco[f] += monte(R[:, 2] - zt - onda + R[:, 0] ** 2 * 1.1, .00085) * suave(-np.abs(R[:, 0]), -larg, -larg * .55) * forca_
    for pontos, larg, forca_ in (
        ([(.0175, -.158, 1.6935), (.0235, -.152, 1.684), (.0285, -.145, 1.672), (.0300, -.141, 1.663)], .0024, 1.35),
        ([(.0062, -.160, 1.748), (.0058, -.162, 1.757), (.0072, -.161, 1.766)], .0011, .7),
        ([(.0175, -.149, 1.7335), (.0245, -.149, 1.7265), (.0330, -.146, 1.7245), (.0425, -.139, 1.7285)], .0013, 1.0),
        ([(.0190, -.150, 1.7270), (.0275, -.149, 1.7185), (.0385, -.143, 1.7155)], .0030, .8),
        ([(.0480, -.131, 1.7405), (.0560, -.122, 1.7440)], .0008, .6), ([(.0482, -.130, 1.7375), (.0565, -.121, 1.7370)], .0008, .7), ([(.0475, -.131, 1.7345), (.0545, -.122, 1.7300)], .0008, .5),
        ([(.0305, -.143, 1.6660), (.0325, -.139, 1.6580)], .0013, .9),
        ([(0, -.160, 1.6500), (.009, -.159, 1.6505), (.016, -.155, 1.6525)], .0018, .8),
    ):
        vinco[f] += traco(R, pontos, larg) * forca_
    vinco *= frente
    h -= vinco * 165e-6
    fundo += np.clip(vinco, 0, 1.4) * .30
    # lábios: gomos de cima para baixo e a linha da boca funda
    gomo = cristas(P * np.array([1, .25, .12], np.float32), 620, 31) * labio
    h -= np.clip(gomo, 0, 1) ** 3 * 75e-6
    boca = monte(z - 1.6683 - .0014 * np.cos(np.clip(ax / .030, 0, 1) * 5.2), .0011) * suave(-ax, -.0265, -.0215) * (y < -.148)
    fundo += boca * .9 + np.clip(gomo, 0, 1) ** 3 * .16
    # mãos: dobras nas juntas, tendões e veias no dorso
    dorso = np.zeros(len(P), np.float32)
    q = np.nonzero(mao > .05)[0]
    for lado in ("_l", "_r"):
        onde = {o: np.array(c)[:3] for o, c in posicoes(g).items() if o.endswith(lado) or o.endswith(lado[1:])}
        meu = q[(P[q, 0] * onde["hand" + lado][0]) > 0]
        p, n = P[meu], N[meu]
        cima = normal_do_dorso(onde, lado)
        d_ = suave(n @ cima, .15, .55)
        dorso[meu] = d_
        for dedo in ("thumb", "index", "middle", "ring", "pinky"):
            for junta, r, forca_ in ((1, .0075, .5), (2, .0068, 1.), (3, .0052, .9)):
                c = onde.get(f"{dedo}_0{junta}{lado}")
                fim = onde.get(f"{dedo}_0{junta + 1}{lado}", None)
                de = onde.get(f"{dedo}_0{junta - 1}{lado}", onde["hand" + lado]) if fim is None else c
                ate = c if fim is None else fim
                eixo = (ate - de) / np.linalg.norm(ate - de)
                t, perto = (p - c) @ eixo, np.linalg.norm(p - c, axis=1)
                k = monte(t, r) * suave(-perto, -.017, -.012)
                ruga = (.5 + .5 * np.cos((t + fbm(p, 210, 60 + junta, 2) * .0014) / .0019 * 2 * np.pi)) ** 2 * suave(perlin(p, 300, 90 + junta), -.45, .25)
                h[meu] -= k * ruga * forca_ * (.35 + .65 * d_) * 120e-6
                fundo[meu] += k * ruga * forca_ * .20
                cor[meu] += (k * forca_ * .022)[:, None] * np.array([1.0, -.55, -.60], np.float32) * (.3 + .7 * d_)[:, None]
        for dedo in ("index", "middle", "ring", "pinky"):
            dt, _ = ao_segmento(p, onde["hand" + lado] * .82 + onde[f"{dedo}_01{lado}"] * .18, onde[f"{dedo}_01{lado}"])
            h[meu] += monte(dt, .0036) * d_ * 420e-6
        veias = np.clip(cristas(p, 46, 71) - .55, 0, 1) ** 1.5 * d_ * suave(np.linalg.norm(p - onde["middle_01" + lado], axis=1), .012, .035)
        h[meu] += veias * 520e-6
        cor[meu] += (veias * .30)[:, None] * np.array([-.075, -.020, .012], np.float32)

    # --- cor ---
    def zona(peso, tinta):
        nonlocal cor
        cor = cor + peso[:, None] * np.array(tinta, np.float32)
    rubor = np.array([.045, -.040, -.038], np.float32)
    zona(monte3(P, (0, -.182, 1.7005), (.013, .016, .011)) * .95 + monte3(P, (.015, -.165, 1.696), (.007, .012, .008)) * .9, rubor)
    zona(monte3(P, (.043, -.130, 1.703), (.024, .035, .018)) * .85, rubor)
    zona(suave(ax, .076, .084) * suave(z, 1.685, 1.70) * (z < 1.76) * .95, rubor)
    zona(monte3(P, (0, -.163, 1.633), (.014, .02, .010)) * .5, rubor)
    # olheiras e canto interno dos olhos
    zona(monte3(P, (.031, -.148, 1.7285), (.017, .02, .0075)) * .9 + monte3(P, (.017, -.148, 1.739), (.006, .012, .008)) * .8, (-.085, -.100, -.070))
    zona(monte3(P, (.031, -.150, 1.7535), (.016, .02, .006)) * .5, (-.060, -.075, -.065))
    # sombra da barba feita: fria e com o ponto de cada pelo
    barba = np.clip(monte3(P, (0, -.155, 1.640), (.042, .06, .024)) * 1.15 + monte3(P, (0, -.170, 1.6825), (.024, .03, .0065)) + monte3(P, (.060, -.095, 1.655), (.020, .05, .030)) * .9 + monte3(P, (0, -.115, 1.600), (.055, .05, .022)) * .5, 0, 1) * (1 - labio) * suave(-z, -1.705, -1.685)
    b = np.nonzero(barba > .02)[0]
    db, _, sb = celulas(P[b], 780, 45)
    pelo = np.zeros(len(P), np.float32)
    pelo[b] = np.exp(-(db / .27) ** 2) * (sb > .30)
    zona(barba * .60, (-.082, -.062, -.040))
    zona(barba * pelo, (-.150, -.135, -.115))
    # manchas largas, pintas e o grão que a imagem aumentada perdeu
    mancha = fbm(P, 42, 81, 3)
    zona(mancha * .8, (.022, -.006, -.010))
    cor *= (1 + fbm(P, 190, 85, 2) * .035)[:, None]
    c_ = np.nonzero((cabeca > .5) & (labio < .1))[0]
    dp, _, sp = celulas(P[c_], 62, 51)
    pinta = np.exp(-(dp / (.05 + .07 * ((sp * 91) % 1))) ** 2) * (sp > .86)
    cor[c_] *= 1 - pinta[:, None] * np.array([.24, .38, .46], np.float32)
    # lábios um pouco mais fechados na cor
    cor = cor * (1 - labio[:, None] * np.array([.10, .22, .20], np.float32))
    # as cavidades escurecem puxando para o vermelho, como a pele faz
    luz = np.clip(luz, 0, 1)
    a = np.clip((luz - .10) / .78, 0, 1)
    cor = np.clip(cor, .01, 1) * np.stack([a ** .22, a ** .42, a ** .46], 1)
    cor *= 1 - np.clip(fundo, 0, 1)[:, None] * np.array([.30, .42, .46], np.float32)

    # --- brilho ---
    oleo = np.clip(monte3(P, (0, -.178, 1.712), (.013, .02, .024)) + monte3(P, (0, -.158, 1.79), (.040, .03, .020)) * .8 + monte3(P, (0, -.160, 1.635), (.014, .02, .010)) * .5, 0, 1)
    asp = .505 - oleo * .085 - labio * .17 + barba * .05 + np.clip(fundo, 0, 1) * .14 + fbm(P, 95, 91, 3) * .035 + suave(tom, .75, .55) * .02 + (1 - a) * .06
    asp += mao * .03

    n = m.relevo(h, 1.0)
    gravar_imagem(m.imagem(cor), f"{DEPOIS}/skin_albedo.png")
    gravar_imagem(cor_da_normal(m.imagem(n)), f"{DEPOIS}/skin_normal.png")
    gravar_imagem(metade(m.imagem(np.stack([a, np.clip(asp, .25, .85), fios], 1))), f"{DEPOIS}/skin_orm.png")
    log("cabelo", "sombra na testa, na bochecha e no pescoço", *[float(np.median(fios[monte3(P, c, r) > .5])).__round__(2) for c, r in (((.02, -.155, 1.79), .012), ((.040, -.14, 1.70), .012), ((.05, -.06, 1.58), .015))])
    log("pele", "inclinação média do relevo", round(float(np.abs(n[s, :2]).mean()), 3), "lábios", int((labio > .5).sum()), "cor média", cor[cabeca > .5].mean(0).round(3))


def posicoes(g):
    """Onde cada osso do esqueleto do jogo fica na pose de vínculo, nos eixos do Blender."""
    if not hasattr(g, "_onde"):
        M = np.linalg.inv(g.ler(g.json["skins"][0]["inverseBindMatrices"]).reshape(-1, 4, 4).transpose(0, 2, 1).astype(float))
        g._onde = {o: (M[i][0, 3], -M[i][2, 3], M[i][1, 3]) for i, o in enumerate(g.ossos())}
    return g._onde


def normal_do_dorso(onde, lado):
    """Para onde aponta o dorso da mão: para longe do polegar dobrado."""
    a, b, c = onde["hand" + lado], onde["index_01" + lado], onde["pinky_01" + lado]
    n = np.cross(b - a, c - a)
    n /= np.linalg.norm(n)
    meio = (onde["index_01" + lado] + onde["pinky_01" + lado]) / 2
    ponta = (onde["index_03" + lado] + onde["ring_03" + lado]) / 2
    # os dedos em repouso caem para o lado da palma
    q = ponta - meio - (meio - a) * ((ponta - meio) @ (meio - a)) / ((meio - a) @ (meio - a))
    return n if n @ q < 0 else -n


if __name__ == "__main__":
    pele()
