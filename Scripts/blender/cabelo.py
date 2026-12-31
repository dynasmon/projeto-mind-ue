"""O cabelo comprido do herói em alta: cada tira do original vira um feixe de mechas finas, com os fios desenhados um a um.

    blender -b --factory-startup -P Scripts/blender/cabelo.py

O corte é o mesmo: cada mecha segue a linha de uma tira do original, e os pesos dos ossos (a cabeça e as sete correntes que balançam) vêm dela."""
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from mathutils import Vector as V3
from mathutils.bvhtree import BVHTree

from heroi import ORIGINAL, PECAS, Glb
from oficina import *
from ruido import perlin

COLUNAS, LINHAS, LADO = 8, 20, 2048
rng = np.random.default_rng(11)


def ler_malha(nome):
    """Pontos, UV (de baixo para cima), pesos por osso, a que tira pertence cada ponto e as faces."""
    g = Glb(ORIGINAL)
    p, ossos = g.parte(nome), g.ossos()
    P_ = p["P"]
    W = np.zeros((len(P_), len(ossos)))
    np.add.at(W, (np.arange(len(P_))[:, None], p["J"]), p["W"])
    A = np.concatenate([p["F"][:, [0, 1]], p["F"][:, [1, 2]]])
    ilha = np.arange(len(P_))
    while True:
        m = np.minimum(ilha[A[:, 0]], ilha[A[:, 1]])
        nova = ilha.copy()
        np.minimum.at(nova, A[:, 0], m)
        np.minimum.at(nova, A[:, 1], m)
        nova = nova[nova]
        if (nova == ilha).all():
            return P_, np.stack([p["UV"][:, 0], 1 - p["UV"][:, 1]], 1), W, ossos, ilha, p["F"].tolist()
        ilha = nova


# --- os fios ---------------------------------------------------------------------------------------------------------------------------
# coluna: fios, quanto se espalham, quanto as pontas se juntam, quanto o comprimento varia e raio do fio em pontos
MECHAS = ((190, .42, .50, .14, 1.60), (170, .42, .62, .17, 1.60), (150, .44, .38, .20, 1.60), (120, .42, .58, .25, 1.60), (92, .42, .48, .30, 1.60), (50, .40, .45, .34, 1.60), (14, .34, .20, .42, 1.60))


def coluna(largura, n, abre, junta, sorte, raio, fechada=False):
    """Uma mecha vista de frente, da raiz (em cima) à ponta: brilho e transparência de cada ponto e para onde o fio corre."""
    t = (np.arange(LADO) + .5) / LADO
    tom, alfa, lado, fora = (np.zeros((LADO, largura)) for _ in range(4))
    feixes = rng.uniform(.20, .80, 5)
    linhas = np.arange(LADO)
    for i in range(n):
        k = i % len(feixes)
        fase = rng.uniform(0, 6.28, 4)
        dono = feixes[k] + .035 * np.sin(t * 5.1 + k * 2.1) + .018 * np.sin(t * 13 + k)
        folga = rng.normal() * abre * (1 - junta * t ** 1.3) * .55
        x = (.5 + (dono - .5) * (1 - .55 * t) + folga + .012 * np.sin(t * rng.uniform(8, 22) + fase[0]) + .006 * np.sin(t * rng.uniform(30, 60) + fase[1])) * largura
        fim = 1.2 if fechada else 1 - abs(rng.normal()) * sorte
        r = raio * rng.uniform(.70, 1.25) * np.clip((fim - t) / .16, 0, 1) ** .6 * (1 if fechada else np.clip(t / .012, 0, 1))
        frente = i / n
        claro = math.exp(rng.normal() * .30) * (.42 + .75 * frente)
        s = np.gradient(x) * 6.4 / 16 + rng.normal() * .10
        f = rng.normal() * .22
        base = np.floor(x).astype(int)
        for d in range(-3, 4):
            q = base + d
            cobre = np.clip(r + .5 - np.abs(q + .5 - x), 0, 1) * ((q >= 1) & (q < largura - 1))
            q = np.clip(q, 0, largura - 1)
            for v, novo in ((tom, claro * (1 - .22 * np.abs(q + .5 - x) / np.maximum(r, .6))), (lado, s), (fora, f)):
                v[linhas, q] = v[linhas, q] * (1 - cobre) + novo * cobre
            alfa[linhas, q] = 1 - (1 - alfa[linhas, q]) * (1 - cobre)
    if fechada:
        tom, alfa = np.where(alfa > .05, tom, .3), np.ones_like(alfa)
    # por baixo do recorte continua a cor dos fios vizinhos: a borda não fica preta quando a imagem encolhe
    cheio, peso = tom * alfa, alfa.copy()
    for passo in (1, 2, 4, 8, 16, 32):
        cheio = cheio + .5 * (np.roll(cheio, passo, 1) + np.roll(cheio, -passo, 1))
        peso = peso + .5 * (np.roll(peso, passo, 1) + np.roll(peso, -passo, 1))
    return np.where(alfa > .5, tom, cheio / np.maximum(peso, 1e-4) * .9), alfa, lado, fora


def fios():
    """T_hair_long_albedo e T_hair_long_normal, em oito colunas; a última cobre o couro cabeludo."""
    larg = LADO // COLUNAS
    partes = [coluna(larg, *m) for m in MECHAS] + [coluna(larg, 170, .9, 0., 0., 1.5, True)]
    tom, alfa, lado, fora = (np.concatenate([p[i] for p in partes], 1) for i in range(4))
    cor = np.stack([.074 * tom ** .9, .064 * tom ** .9, .066 * tom ** .9, alfa], 2)
    nor = np.stack([.5 + .5 * np.clip(lado, -.9, .9), .5 + .5 * np.clip(fora, -.9, .9), np.ones_like(tom), np.ones_like(tom)], 2)
    os.makedirs(f"{FEITO}/texturas/hero", exist_ok=True)
    for nome, q in (("albedo", cor), ("normal", nor)):
        im = bpy.data.images.new(nome, LADO, LADO, alpha=True)
        im.colorspace_settings.name, im.alpha_mode = "Non-Color", "CHANNEL_PACKED"
        im.pixels.foreach_set(np.clip(q[::-1], 0, 1).astype(np.float32).ravel())
        im.filepath_raw, im.file_format = f"{FEITO}/texturas/hero/hair_long_{nome}.png", "PNG"
        im.save()
    log("fios", "cobertura por coluna", [round(float(p[1].mean()), 2) for p in partes])


# --- as mechas -------------------------------------------------------------------------------------------------------------------------
def catmull(P_, m=None):
    """Pontos numa curva que passa por todos os de P_, mais juntos onde ela vira, e a posição de cada um na lista de partida. Sem `m`, tantos quantos a curva pede."""
    q = np.concatenate([[2 * P_[0] - P_[1]], P_, [2 * P_[-1] - P_[-2]]])
    fino = np.linspace(0, len(P_) - 1, (len(P_) - 1) * 12 + 1)
    i = np.minimum(fino.astype(int), len(P_) - 2)
    f = (fino - i)[:, None]
    a, b, c, d = q[i], q[i + 1], q[i + 2], q[i + 3]
    C = .5 * (2 * b + (c - a) * f + (2 * a - 5 * b + 4 * c - d) * f ** 2 + (3 * b - a - 3 * c + d) * f ** 3)
    passo = np.diff(C, axis=0)
    s = np.concatenate([[0], np.cumsum(np.linalg.norm(passo, axis=1))])
    passo /= np.maximum(np.linalg.norm(passo, axis=1, keepdims=True), 1e-9)
    vira = np.concatenate([[0], np.arccos(np.clip((passo[1:] * passo[:-1]).sum(1), -1, 1)), [0]])
    peso = s / .060 + np.cumsum(vira) / .42
    m = m or int(np.clip(round(peso[-1]) + 1, 4, LINHAS))
    onde = np.interp(np.linspace(0, peso[-1], m), peso, fino)
    return np.stack([np.interp(onde, fino, C[:, k]) for k in range(3)], 1), onde, s[-1]


def percurso(eixo):
    """De 0 na raiz a 1 na ponta, pelo comprimento."""
    s = np.concatenate([[0], np.cumsum(np.linalg.norm(np.diff(eixo, axis=0), axis=1))])
    return s / s[-1]


def cabeca():
    p = Glb(ORIGINAL).parte("body__h0")
    return BVHTree.FromPolygons(p["P"].tolist(), [f for f in p["F"].tolist() if p["P"][f, 2].mean() > 1.5])


def camisa():
    """O pano dos ombros e das costas, já com o caimento novo: o cabelo cai por cima dele."""
    p = [np.load(f"{PECAS}/shirt__{n}.npz") for n in ("h0", "h4")]
    soma = np.cumsum([0] + [len(q["P"]) for q in p])
    P_ = np.concatenate([q["P"] for q in p])
    F = np.concatenate([q["F"] + s for q, s in zip(p, soma)])
    return BVHTree.FromPolygons(P_.tolist(), F[P_[F][:, :, 2].mean(1) > 1.2].tolist())


def mechas():
    P_, uv, W, ossos, ilha, faces = ler_malha("hair_long")
    couro, pano = cabeca(), camisa()
    V_, N_, UV, F, C, Q = [], [], [], [], [], []
    total = 0

    def fita(eixo, lado, larg, w, u0, u1, v0, v1, tom):
        nonlocal total
        m = len(eixo)
        for i, p in enumerate(eixo):
            perto, nrm, _, d = pano.find_nearest(V3(p))
            falta = .007 - (p - np.array(perto[:])) @ np.array(nrm[:])
            if d < .05 and falta > 0:
                eixo[i] = p + np.array(nrm[:]) * falta
        T_ = np.gradient(eixo, axis=0)
        T_ /= np.linalg.norm(T_, axis=1, keepdims=True)
        S = lado - (lado * T_).sum(1, keepdims=True) * T_
        S /= np.linalg.norm(S, axis=1, keepdims=True)
        n = np.cross(S, T_)
        fora = eixo - np.array([0, -.035, 1.76])
        fora[:, 2] *= .35
        n *= np.sign((n * fora).sum(1, keepdims=True)) + 1e-9
        t = percurso(eixo)
        for sg, u in ((-1, u0), (1, u1)):
            V_.append(eixo + S * (larg * sg / 2)[:, None])
            # as beiradas olham um pouco para fora: a fita chata passa por uma mecha redonda
            q = n + S * sg * .55
            N_.append(q / np.linalg.norm(q, axis=1, keepdims=True))
            UV.append(np.stack([np.full(m, u), v0 + (v1 - v0) * t], 1))
            C.append(np.stack([np.full(m, tom), np.ones(m), t], 1))
            Q.append(w)
        i = np.arange(m - 1) + total
        a, b, c, d = i, i + m, i + m + 1, i + 1
        F.append(np.concatenate([np.stack([a, b, c], 1), np.stack([a, c, d], 1)]))
        total += 2 * m

    larg_col = 1 / COLUNAS
    for q in np.unique(ilha):
        s = np.nonzero(ilha == q)[0]
        if len(s) > 100 or len(s) < 6:
            continue
        s = s[np.lexsort((uv[s, 0], -np.round(uv[s, 1], 3)))].reshape(-1, 2)
        meio, lado = (P_[s[:, 0]] + P_[s[:, 1]]) / 2, P_[s[:, 1]] - P_[s[:, 0]]
        larg = np.linalg.norm(lado, axis=1)
        w = (W[s[:, 0]] + W[s[:, 1]]) / 2
        # o topete que voava acima da cabeça se deita
        for i, p in enumerate(meio):
            perto, nrm, _, d = couro.find_nearest(V3(p))
            if d > .034 and p[2] > 1.80:
                meio[i] = np.array(perto[:]) + (p - np.array(perto[:])) * (.034 + (d - .034) * .30) / d
        comp = np.linalg.norm(np.diff(meio, axis=0), axis=1).sum()
        quantas = 3 if comp > .30 else 2 if comp > .07 else 1
        for k in range(quantas):
            estica = 1 + rng.uniform(-.10, .07)
            trilha = meio.copy()
            if estica > 1:
                trilha[-1] += (meio[-1] - meio[-2]) / max(np.linalg.norm(meio[-1] - meio[-2]), 1e-6) * comp * (estica - 1)
            eixo, onde, L = catmull(trilha)
            m = len(eixo)
            le = lambda v: np.stack([np.interp(onde, np.arange(len(v)), v[:, c]) for c in range(v.shape[1])], 1)
            S = le(lado / larg[:, None])
            S /= np.linalg.norm(S, axis=1, keepdims=True)
            t = percurso(eixo)
            T_ = np.gradient(eixo, axis=0)
            T_ /= np.linalg.norm(T_, axis=1, keepdims=True)
            n = np.cross(S, T_)
            r = np.interp(onde, np.arange(len(larg)), larg)
            para_o_lado = ((k + .5) / quantas - .5) * .75 + rng.uniform(-.12, .12)
            onda = np.stack([perlin(np.stack([np.full(m, q * 1.7 + k * 9.1 + e * 31), t * L * 9, np.zeros(m)], 1), 1, 5) for e in (0, 1)], 1)
            eixo = eixo + S * (r * para_o_lado * (1 - .35 * t) + onda[:, 0] * .011 * t)[:, None] + n * (rng.uniform(-.0035, .0035) * (1 + t) + onda[:, 1] * .009 * t)[:, None]
            gira = rng.uniform(-.55, .55) * (.25 + t) + onda[:, 0] * .5 * t
            S = S * np.cos(gira)[:, None] + np.cross(T_, S) * np.sin(gira)[:, None]
            grossa = np.clip(r / quantas * 1.55, .009, .019) * rng.uniform(.8, 1.15) * np.interp(t, (0, .12, .50, .80, 1), (.75, 1, .92, .58, .10))
            c = int(rng.choice(6, p=(.22, .22, .20, .16, .12, .08)))
            a, b = (c + .03) * larg_col, (c + .97) * larg_col
            if rng.random() < .5:
                a, b = b, a
            v0 = max(.01, 1 - L / .34) * rng.uniform(.7, 1)
            fita(eixo, S, grossa, le(w), a, b, v0, .985, rng.uniform(.25, 1) ** .8)
        # um fio solto a cada sete tiras
        if rng.random() < .15 and .10 < comp < .30:
            m = int(np.clip(round(comp / .034), 4, 9))
            eixo, onde, L = catmull(meio, m)
            t = percurso(eixo)
            fora = eixo - np.array([0, -.035, 1.74])
            fora /= np.linalg.norm(fora, axis=1, keepdims=True)
            solta = np.stack([perlin(np.stack([np.full(m, q * 2.3 + e * 17), t * 3.1, np.zeros(m)], 1), 1, 9) for e in range(3)], 1)
            eixo = eixo + fora * (.004 + .012 * t * rng.uniform(.4, 1.3))[:, None] + solta * (.016 * t)[:, None]
            le = lambda v: np.stack([np.interp(onde, np.arange(len(v)), v[:, c]) for c in range(v.shape[1])], 1)
            fita(eixo, le(lado), np.full(m, .010) * (1 - .3 * t), le(w), 6.04 * larg_col, 6.96 * larg_col, max(.01, 1 - L / .34), .985, rng.uniform(.5, 1))
    # a touca por baixo de tudo, com a última coluna
    s = np.nonzero(np.bincount(ilha, minlength=len(ilha))[ilha] > 100)[0]
    me = bpy.data.meshes.new("touca")
    novo = np.full(len(P_), -1)
    novo[s] = np.arange(len(s))
    caras = [tuple(novo[list(f)]) for f in faces if (novo[list(f)] >= 0).all()]
    me.from_pydata(P_[s].tolist(), [], caras)
    me.update()
    n = vetor(me.vertices, "normal", 3).astype(float)
    n *= np.sign(((P_[s] - np.array([0, -.035, 1.74])) * n).sum(1).mean())
    V_.append(P_[s] - n * .002)
    N_.append(n)
    k = (uv[s] - uv[s].min(0)) / np.ptp(uv[s], axis=0)
    UV.append(np.stack([(7.05 + k[:, 0] * .9) * larg_col, .95 - .9 * k[:, 1]], 1))
    C.append(np.stack([np.full(len(s), .12), np.full(len(s), .55), np.zeros(len(s))], 1))
    Q.append(W[s])
    F.append(np.array([(f[0], f[i], f[i + 1]) for f in caras for i in range(1, len(f) - 1)]) + total)
    V_, N_, UV, C, Q, F = (np.concatenate(v) for v in (V_, N_, UV, C, Q, F))
    log("mechas", len(F), "triângulos", len(V_), "vértices")
    return V_, N_, UV, C, Q, F, ossos


def cabelo():
    fios()
    V_, N_, UV, C, Q, F, ossos = mechas()
    me = bpy.data.meshes.new("cabelo")
    me.from_pydata(V_.tolist(), [], F.tolist())
    me.update()
    o = bpy.data.objects.new("cabelo", me)
    bpy.context.scene.collection.objects.link(o)
    # quanto cada mecha está por baixo das outras: dos 15% mais fundos aos 15% de fora
    luz = oclusao(o, .045, 40)
    a, b = np.percentile(luz, (15, 85))
    C[:, 1] = np.minimum(C[:, 1], .30 + .70 * np.clip((luz - a) / (b - a), 0, 1))
    os.makedirs(PECAS, exist_ok=True)
    np.savez(f"{PECAS}/hair_long.npz", P=V_, N=N_, UV=UV, C=C, W=Q, F=F, ossos=ossos)
    log("cabelo", "luz de", round(float(a), 2), "a", round(float(b), 2))
    return o


if __name__ == "__main__":
    limpar()
    cabelo()
