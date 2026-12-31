"""Oficina das peças definitivas: malhas montadas em numpy, com UV em ladrilhos de textura, relevo tirado da altura das pedras,
desgaste das quinas e sombra de contato na cor dos vértices. Roda dentro do Blender 4.5.

Eixos do Blender: x para a direita, y para dentro (a frente das peças olha para -Y), z para cima, em metros."""
import json
import math
import os
import sys
import time

import bpy
import numpy as np
from mathutils import Matrix, Vector

ACERVO = os.environ.get("MIND_ACERVO", "C:/Dev/Acervo")
LIVRE, FEITO = f"{ACERVO}/polyhaven", f"{ACERVO}/feito"
INICIO = time.time()
T = Matrix.Translation


def log(*partes):
    print(">>", f"{time.time() - INICIO:5.1f}s", *partes, flush=True)


def limpar():
    bpy.ops.wm.read_factory_settings(use_empty=True)


def giro(graus, eixo="Z"):
    return Matrix.Rotation(math.radians(graus), 4, eixo)


def escala(x, y=None, z=None):
    return Matrix.Diagonal((x, x if y is None else y, x if z is None else z, 1.0))


def suave(x, a, b):
    t = np.clip((x - a) / (b - a), 0.0, 1.0)
    return t * t * (3.0 - 2.0 * t)


# --- imagens -------------------------------------------------------------------------------------------------------------------
def imagem(arquivo, lado=None):
    """Pixels em float, linha 0 embaixo, reduzidos pela média para `lado` pontos."""
    im = bpy.data.images.load(arquivo, check_existing=True)
    im.colorspace_settings.name = "Non-Color"
    largura, altura = im.size
    p = np.empty(largura * altura * im.channels, np.float32)
    im.pixels.foreach_get(p)
    p = p.reshape(altura, largura, im.channels)
    while lado and p.shape[0] >= lado * 2:
        p = (p[0::2, 0::2] + p[1::2, 0::2] + p[0::2, 1::2] + p[1::2, 1::2]) * 0.25
    return p


def altura_de(textura, lado=512):
    """Mapa de altura de uma textura do acervo, com a face das pedras em 0 e o fundo das juntas em -1."""
    pasta = f"{LIVRE}/texturas/{textura}"
    arquivo = next(f"{pasta}/{textura}_disp.{e}" for e in ("png", "jpg") if os.path.exists(f"{pasta}/{textura}_disp.{e}"))
    h = imagem(arquivo, lado)[..., 0]
    fundo, face = np.percentile(h, 1.0), np.percentile(h, 62.0)
    return (h - face) / max(face - fundo, 1e-4)


def ler_altura(mapa, u, v):
    """Leitura bilinear que dá a volta nas bordas."""
    a, l = mapa.shape
    x, y = (u % 1.0) * l - 0.5, (v % 1.0) * a - 0.5
    x0, y0 = np.floor(x).astype(int), np.floor(y).astype(int)
    fx, fy = x - x0, y - y0
    c = lambda i, j: mapa[j % a, i % l]
    return (c(x0, y0) * (1 - fx) + c(x0 + 1, y0) * fx) * (1 - fy) + (c(x0, y0 + 1) * (1 - fx) + c(x0 + 1, y0 + 1) * fx) * fy


# --- malha ---------------------------------------------------------------------------------------------------------------------
class Peca:
    """Junta pedaços: cada um traz vértices, triângulos, UV por canto, material e a cor de partida (desgaste)."""

    def __init__(self, nome):
        self.nome, self.pedacos, self.materiais = nome, [], []

    def por(self, P, F, UV, material, M=None, liso=True, dentro=False):
        """P (n,3); F (m,3); UV (m,3,2). `dentro`: vira as faces."""
        P, F, UV = np.asarray(P, np.float64).reshape(-1, 3), np.asarray(F, np.int64).reshape(-1, 3), np.asarray(UV, np.float64).reshape(-1, 3, 2)
        vira = dentro
        if M is not None:
            m = np.array(M)
            P = P @ m[:3, :3].T + m[:3, 3]
            vira ^= bool(np.linalg.det(m[:3, :3]) < 0)
        if vira:
            F, UV = F[:, ::-1], UV[:, ::-1]
        if material not in self.materiais:
            self.materiais.append(material)
        self.pedacos.append((P.astype(np.float32), F, UV.astype(np.float32), self.materiais.index(material), liso))

    # superfícies em grade: secs (k, n, 3), k estações de n pontos
    def grade(self, secs, material, M=None, fechada=True, ladrilho=1.0, uv=None, liso=True, dentro=False, tampas=(False, False), u0=0.0, v0=0.0):
        S = np.asarray(secs, np.float64)
        k, n = S.shape[:2]
        if fechada:
            S = np.concatenate([S, S[:, :1]], 1)
        m = S.shape[1]
        if uv is None:
            U = np.concatenate([np.zeros((k, 1)), np.cumsum(np.linalg.norm(np.diff(S, axis=1), axis=2), 1)], 1)
            passo = np.linalg.norm(np.diff(S, axis=0), axis=2).mean(1)
            V = np.concatenate([[0.0], np.cumsum(passo)])[:, None].repeat(m, 1)
            U = U.mean(0, keepdims=True).repeat(k, 0)
            uv = np.stack([V / ladrilho + v0, U / ladrilho + u0], 2)
        i = (np.arange(k - 1)[:, None] * m + np.arange(m - 1)[None]).ravel()
        F = np.concatenate([np.stack([i, i + 1, i + m + 1], 1), np.stack([i, i + m + 1, i + m], 1)])
        w = np.asarray(uv).reshape(-1, 2)
        A, eixo = S.reshape(-1, 3), S[:, :-1].mean(1)
        if fechada:  # a pele de um tubo olha para fora do eixo dele
            N = np.cross(A[F[:, 1]] - A[F[:, 0]], A[F[:, 2]] - A[F[:, 0]])
            q = F[:, 0] // m
            if (N * (A[F].mean(1) - (eixo[q] + eixo[q + 1]) / 2)).sum() < 0:
                F = F[:, ::-1]
        self.por(A, F, w[F], material, M, liso, dentro)
        for qual, vizinha, q in ((0, 1, tampas[0]), (k - 1, k - 2, tampas[1])):
            if q:
                self.tampa(np.asarray(secs)[qual], material, M, ladrilho, para=eixo[qual] - eixo[vizinha])

    def tampa(self, pontos, material, M=None, ladrilho=1.0, para=(0, -1, 0), uv=None):
        """Polígono convexo, em leque a partir do centro, olhando para o lado de `para`."""
        P = np.asarray(pontos, np.float64)
        n, c = len(P), P.mean(0)
        a, b = P[0] - c, P[max(1, n // 4)] - c
        e1 = a / max(np.linalg.norm(a), 1e-9)
        e2 = b - e1 * (b @ e1)
        e2 /= max(np.linalg.norm(e2), 1e-9)
        Q = np.vstack([P, c])
        w = np.stack([(Q - c) @ e1, (Q - c) @ e2], 1) / ladrilho if uv is None else np.vstack([uv, np.mean(uv, 0)])
        i = np.arange(n)
        F = np.stack([i, (i + 1) % n, np.full(n, n)], 1)
        if np.cross(Q[F[:, 1]] - Q[F[:, 0]], Q[F[:, 2]] - Q[F[:, 0]]).sum(0) @ np.asarray(para, float) < 0:
            F = F[:, ::-1]
        self.por(Q, F, w[F], material, M, False)

    def poligono(self, pontos, material, M=None, ladrilho=1.0, para=(0, -1, 0)):
        """Qualquer polígono plano, mesmo côncavo, olhando para o lado de `para`."""
        from mathutils.geometry import tessellate_polygon
        P = np.asarray(pontos, np.float64)
        F = np.array(tessellate_polygon([[Vector(p) for p in P]]))
        n = np.cross(P[F[:, 1]] - P[F[:, 0]], P[F[:, 2]] - P[F[:, 0]]).sum(0)
        eixo = int(np.argmax(np.abs(n)))
        w = P[:, [e for e in range(3) if e != eixo]] / ladrilho
        if n @ np.asarray(para, float) < 0:
            F = F[:, ::-1]
        self.por(P, F, w[F], material, M, False)

    def torno(self, perfil, material, M=None, n=24, ladrilho=1.0, gomos=None, tampas=(False, False)):
        """Perfil [(raio, z)] girado; `gomos` = (quantos, fundo) faz caneluras."""
        t = np.linspace(0, 2 * np.pi, n, endpoint=False)
        r, z = np.array(perfil, np.float64).T
        k = np.ones(n) if not gomos else 1 - gomos[1] * np.abs(np.sin(t * gomos[0] / 2))
        S = np.stack([r[:, None] * np.cos(t) * k, r[:, None] * np.sin(t) * k, np.broadcast_to(z[:, None], (len(z), n))], 2)
        self.grade(S, material, M, True, ladrilho, tampas=tampas)

    def tubo(self, pontos, raio, material, M=None, n=10, fechado=False, ladrilho=1.0, tampas=(True, True)):
        """Vara que segue uma curva; `raio` pode ser um por ponto."""
        P = np.asarray(pontos, np.float64)
        k = len(P)
        R = np.broadcast_to(np.asarray(raio, np.float64), (k,))
        D = np.roll(P, -1, 0) - np.roll(P, 1, 0) if fechado else np.gradient(P, axis=0)
        D /= np.maximum(np.linalg.norm(D, axis=1, keepdims=True), 1e-9)
        a = np.cross(D[0], (0, 0, 1.0))
        if np.linalg.norm(a) < 1e-3:
            a = np.cross(D[0], (0, 1.0, 0))
        A = []
        for d in D:
            a = a - d * (a @ d)
            a = a / np.linalg.norm(a)
            A.append(a)
        A = np.array(A)
        B = np.cross(D, A)
        t = np.linspace(0, 2 * np.pi, n, endpoint=False)
        S = P[:, None] + (A[:, None] * np.cos(t)[None, :, None] + B[:, None] * np.sin(t)[None, :, None]) * R[:, None, None]
        if fechado:
            S = np.concatenate([S, S[:1]])
        self.grade(S, material, M, True, ladrilho, tampas=(False, False) if fechado else tampas)

    def blocos(self, centros, medidas, material, M=None, quina=0.012, ladrilho=1.0, giros=None, uv_livre=True, semente=1):
        """Muitas pedras de quinas chanfradas de uma vez. `giros`: matrizes 3x3 por pedra. Cada pedra tira a textura de um lugar."""
        C, D = np.atleast_2d(np.asarray(centros, np.float64)), np.atleast_2d(np.asarray(medidas, np.float64))
        n = len(C)
        D = np.broadcast_to(D, (n, 3)) / 2
        b = np.minimum(np.broadcast_to(np.asarray(quina, np.float64), (n,)), D.min(1) * 0.45)
        V, F, N = _BLOCO
        sinal, face = V[:, :3], V[:, 3].astype(int)
        L = np.repeat((D - b[:, None])[:, None], len(V), 1)
        L[:, np.arange(len(V)), face] = D[:, face]
        P = sinal[None] * L
        rng = np.random.default_rng(semente)
        onde = rng.random((n, 1, 2)) if uv_livre else np.zeros((n, 1, 2))
        # UV de cada triângulo pela face para onde ele olha mais
        Q = P[:, F]
        eixo = np.argmax(np.abs(N), 1)
        w = np.empty((n, len(F), 3, 2))
        for e, (i, j) in ((0, (1, 2)), (1, (0, 2)), (2, (0, 1))):
            s = eixo == e
            w[:, s] = Q[:, s][..., [i, j]]
        w = w / ladrilho + onde[:, None]
        if giros is not None:
            P = np.einsum("nij,nvj->nvi", np.asarray(giros), P)
        P = P + C[:, None]
        faces = (F[None] + np.arange(n)[:, None, None] * len(V)).reshape(-1, 3)
        self.por(P.reshape(-1, 3), faces, w.reshape(-1, 3, 2), material, M, False)

    def caixa(self, centro, medidas, material, M=None, quina=0.012, ladrilho=1.0, semente=1):
        self.blocos([centro], [medidas], material, M, quina, ladrilho, semente=semente)

    def carimbo(self, molde, matrizes, material, M=None, liso=True, ladrilho=1.0):
        """Repete uma malha pronta (P, F, UV) em cada matriz 4x4."""
        P, F, UV = molde
        m = np.array([np.array(q) for q in matrizes], np.float64)
        if M is not None:
            m = np.array(M) @ m
        for espelho in (False, True):
            s = (np.linalg.det(m[:, :3, :3]) < 0) == espelho
            q = m[s]
            if len(q):
                R = np.einsum("nij,vj->nvi", q[:, :3, :3], P) + q[:, None, :3, 3]
                f = (F[None] + np.arange(len(q))[:, None, None] * len(P)).reshape(-1, 3)
                w = np.broadcast_to(UV[None] / ladrilho, (len(q), *UV.shape)).reshape(-1, 3, 2)
                self.por(R.reshape(-1, 3), f[:, ::-1] if espelho else f, w[:, ::-1] if espelho else w, material, None, liso)

    def varrer(self, caminho, perfil, material, M=None, fechado=False, ladrilho=1.0, junta=0.0, liso=True, semente=0, tampas=(False, False), v0=0.0):
        """Moldura: o perfil [(para fora, y)] segue um caminho [(x, z)]. `junta`: comprimento das pedras de que ela é feita."""
        P = np.asarray(caminho, np.float64)
        n = len(P)
        prox, ant = np.roll(P, -1, 0) - P, P - np.roll(P, 1, 0)
        if not fechado:
            prox[-1], ant[0] = ant[-1], prox[0]
        norma = lambda d: d / np.maximum(np.linalg.norm(d, axis=1, keepdims=True), 1e-9)
        prox, ant = norma(prox), norma(ant)
        n1, n0 = np.stack([-prox[:, 1], prox[:, 0]], 1), np.stack([-ant[:, 1], ant[:, 0]], 1)
        meio = norma(n1 + n0)
        abre = 1.0 / np.maximum((meio * n0).sum(1), 0.45)
        if fechado:
            P, meio, abre = np.vstack([P, P[:1]]), np.vstack([meio, meio[:1]]), np.append(abre, abre[0])
        s = np.concatenate([[0.0], np.cumsum(np.linalg.norm(np.diff(P, axis=0), axis=1))])
        cava = np.zeros(len(s))
        if junta and s[-1] > junta * 1.4:
            # cada junta são três estações: a do meio entra 7 mm na pedra
            quantas = max(1, round(s[-1] / junta))
            rng = np.random.default_rng(semente + 5)
            onde = (np.arange(1, quantas) + rng.uniform(-0.12, 0.12, quantas - 1)) * s[-1] / quantas
            novos = np.concatenate([onde - 0.007, onde, onde + 0.007])
            fundo = np.concatenate([np.zeros(len(onde)), np.ones(len(onde)), np.zeros(len(onde))])
            t = np.concatenate([s, novos])
            ordem = np.argsort(t, kind="stable")
            interpola = lambda q: np.stack([np.interp(t, s, q[:, i]) for i in range(q.shape[1])], 1)[ordem] if q.ndim == 2 else np.interp(t, s, q)[ordem]
            P, meio, abre, cava, s = interpola(P), norma(interpola(meio)), interpola(abre), np.concatenate([cava, fundo])[ordem], t[ordem]
        Q = np.asarray(perfil, np.float64)
        centro = (Q.max(0) + Q.min(0)) / 2
        meia = (Q.max(0) - Q.min(0)) / 2
        encolhe = 1.0 - 0.009 / np.maximum(meia, 0.02)
        u = np.where(cava[:, None] > 0, (Q[:, 0] - centro[0]) * encolhe[0] + centro[0], Q[:, 0]) * abre[:, None]
        y = np.where(cava[:, None] > 0, (Q[:, 1] - centro[1]) * encolhe[1] + centro[1], Q[:, 1][None])
        S = np.stack([P[:, 0:1] + meio[:, 0:1] * u, y, P[:, 1:2] + meio[:, 1:2] * u], 2)
        volta = np.concatenate([[0.0], np.cumsum(np.linalg.norm(np.diff(np.vstack([Q, Q[:1]]), axis=0), axis=1))])
        uv = np.stack(np.broadcast_arrays(s[:, None] / ladrilho + v0, volta[None] / ladrilho), 2)
        self.grade(S, material, M, True, ladrilho, uv=uv, liso=liso, tampas=tampas)

    def parede(self, M, x0, x1, z0, z1, material, mapa=None, fundo=0.02, passo=0.045, ladrilho=2.6, furos=(), folga=0.05, desloca=(0.0, 0.0), inclina=None, dentro=False):
        """Pano de parede em y=0, olhando para -Y, com o relevo das pedras. Some onde há furo (polígono em x, z), que a moldura cobre.
        As bordas ficam no plano, para as paredes vizinhas se encontrarem sem fresta."""
        nx, nz = max(2, int(round((x1 - x0) / passo)) + 1), max(2, int(round((z1 - z0) / passo)) + 1)
        X, Z = np.meshgrid(np.linspace(x0, x1, nx), np.linspace(z0, z1, nz))
        if inclina:  # estreita para cima: faces das agulhas
            X = X * inclina(Z)
        u, v = X / ladrilho + desloca[0], Z / ladrilho + desloca[1]
        Y = np.zeros_like(X)
        if mapa is not None:
            borda = np.minimum(np.minimum(np.arange(nx), np.arange(nx)[::-1])[None], np.minimum(np.arange(nz), np.arange(nz)[::-1])[:, None])
            Y = -np.clip(ler_altura(mapa, u, v), -1.4, 0.7) * fundo * np.clip(borda / 2.0, 0, 1)
        i = (np.arange(nz - 1)[:, None] * nx + np.arange(nx - 1)[None])
        fica = np.ones(i.shape, bool)
        cx, cz = (X[:-1, :-1] + X[1:, 1:]) / 2, (Z[:-1, :-1] + Z[1:, 1:]) / 2
        for furo in furos:
            fica &= ~dentro_de(np.asarray(furo, np.float64), cx, cz, folga)
        i = i[fica]
        F = np.concatenate([np.stack([i, i + 1, i + nx + 1], 1), np.stack([i, i + nx + 1, i + nx], 1)])
        w = np.stack([u.ravel(), v.ravel()], 1)
        self.por(np.stack([X.ravel(), Y.ravel(), Z.ravel()], 1), F, w[F], material, M, True, dentro)

    def pano(self, M, x0, x1, z0, z1, material, mapa=None, fundo=0.015, passo=0.09, ladrilho=2.5, vaos=(), desloca=(0.0, 0.0)):
        """Parede em y=0 com vãos retos (x0, x1, z0, z1): as linhas da grade passam pelas beiradas deles, sem serrilhado."""
        def linhas(a, b, marcas):
            q = np.linspace(a, b, max(2, int(round((b - a) / passo)) + 1))
            m = np.array(sorted({round(float(k), 4) for k in marcas if a + 1e-3 < k < b - 1e-3}))
            if len(m):
                q = np.concatenate([q[np.abs(q[:, None] - m[None]).min(1) > passo * 0.35], m])
            return np.unique(np.concatenate([q, [a, b]]))
        xs, zs = linhas(x0, x1, [k for v in vaos for k in v[:2]]), linhas(z0, z1, [k for v in vaos for k in v[2:]])
        X, Z = np.meshgrid(xs, zs)
        nz, nx = X.shape
        u, v = X / ladrilho + desloca[0], Z / ladrilho + desloca[1]
        Y = np.zeros_like(X)
        if mapa is not None:
            Y = -np.clip(ler_altura(mapa, u, v), -1.4, 0.7) * fundo
            Y[[0, -1]] = 0
            Y[:, [0, -1]] = 0
        fica = np.ones((nz - 1, nx - 1), bool)
        cx, cz = (X[:-1, :-1] + X[1:, 1:]) / 2, (Z[:-1, :-1] + Z[1:, 1:]) / 2
        for a, b, c, d in vaos:
            fica &= ~((cx > a) & (cx < b) & (cz > c) & (cz < d))
            Y[(X > a - 1e-3) & (X < b + 1e-3) & (Z > c - 1e-3) & (Z < d + 1e-3)] = 0
        i = (np.arange(nz - 1)[:, None] * nx + np.arange(nx - 1)[None])[fica]
        F = np.concatenate([np.stack([i, i + 1, i + nx + 1], 1), np.stack([i, i + nx + 1, i + nx], 1)])
        w = np.stack([u.ravel(), v.ravel()], 1)
        self.por(np.stack([X.ravel(), Y.ravel(), Z.ravel()], 1), F, w[F], material, M, True)

    def como_molde(self):
        base = np.cumsum([0] + [len(p[0]) for p in self.pedacos])
        return tuple(np.concatenate(q).astype(t) for q, t in (([p[0] for p in self.pedacos], np.float64), ([p[1] + b for p, b in zip(self.pedacos, base)], np.int64), ([p[2] for p in self.pedacos], np.float64)))

    # --- entrega -----
    def objeto(self, angulo=40.0, une=2e-5):
        """Vira objeto do Blender, com as normais por ângulo."""
        base = np.cumsum([0] + [len(p[0]) for p in self.pedacos])
        P = np.concatenate([p[0] for p in self.pedacos])
        F = np.concatenate([p[1] + b for p, b in zip(self.pedacos, base)])
        UV = np.concatenate([p[2] for p in self.pedacos])
        mat = np.concatenate([np.full(len(p[1]), p[3], np.int32) for p in self.pedacos])
        # triângulos sem área atrapalham as normais e o Nanite
        area = np.linalg.norm(np.cross(P[F[:, 1]] - P[F[:, 0]], P[F[:, 2]] - P[F[:, 0]]), axis=1)
        bom = area > 1e-9
        F, UV, mat = F[bom], UV[bom], mat[bom]
        o = malha_de(self.nome, P, F, UV, mat, self.materiais)
        unir(o, une)
        normais(o, angulo)
        self.pedacos = []
        return o


def _molde_de_bloco():
    """24 cantos (sinal de cada eixo e a face a que o canto pertence) e os 44 triângulos de uma caixa chanfrada."""
    V, idx = [], {}
    for sx in (-1, 1):
        for sy in (-1, 1):
            for sz in (-1, 1):
                for f in range(3):
                    idx[(sx, sy, sz, f)] = len(V)
                    V.append((sx, sy, sz, f))
    F = []
    for f in range(3):
        a, b = [e for e in range(3) if e != f]
        for s in (-1, 1):
            q = []
            for sa, sb in ((-1, -1), (1, -1), (1, 1), (-1, 1)):
                c = [0, 0, 0]
                c[f], c[a], c[b] = s, sa, sb
                q.append(idx[(*c, f)])
            F += [(q[0], q[1], q[2]), (q[0], q[2], q[3])]
    for a, b in ((0, 1), (0, 2), (1, 2)):  # quinas entre as faces a e b
        e = 3 - a - b
        for sa in (-1, 1):
            for sb in (-1, 1):
                q = []
                for f, se in ((a, -1), (a, 1), (b, 1), (b, -1)):
                    c = [0, 0, 0]
                    c[a], c[b], c[e] = sa, sb, se
                    q.append(idx[(*c, f)])
                F += [(q[0], q[1], q[2]), (q[0], q[2], q[3])]
    for sx in (-1, 1):
        for sy in (-1, 1):
            for sz in (-1, 1):
                F.append(tuple(idx[(sx, sy, sz, f)] for f in range(3)))
    V, F = np.array(V, float), np.array(F)
    L = np.full((24, 3), 0.8)
    L[np.arange(24), V[:, 3].astype(int)] = 1.0
    P = V[:, :3] * L
    N = np.cross(P[F[:, 1]] - P[F[:, 0]], P[F[:, 2]] - P[F[:, 0]])
    vira = (N * P[F].mean(1)).sum(1) < 0
    F[vira] = F[vira][:, ::-1]
    N[vira] *= -1
    return V, F, N


_BLOCO = _molde_de_bloco()


def dentro_de(poligono, x, z, folga=0.0):
    """Pontos dentro do polígono (regra par-ímpar), com uma folga para fora."""
    P, Q = poligono, np.roll(poligono, -1, 0)
    dentro = np.zeros(x.shape, bool)
    perto = np.full(x.shape, 1e9)
    for (xa, za), (xb, zb) in zip(P, Q):
        cruza = (za > z) != (zb > z)
        with np.errstate(divide="ignore", invalid="ignore"):
            dentro ^= cruza & (x < (xb - xa) * (z - za) / (zb - za) + xa)
        if folga:
            d = np.array([xb - xa, zb - za])
            t = np.clip(((x - xa) * d[0] + (z - za) * d[1]) / max(d @ d, 1e-12), 0, 1)
            perto = np.minimum(perto, np.hypot(x - xa - t * d[0], z - za - t * d[1]))
    return dentro | (perto < folga) if folga else dentro


def material(nome):
    m = bpy.data.materials.get(nome)
    if not m:
        m = bpy.data.materials.new(nome)
        m.use_nodes = True
    return m


def malha_de(nome, P, F, UV, mat, materiais):
    me = bpy.data.meshes.new(nome)
    me.vertices.add(len(P))
    me.vertices.foreach_set("co", np.asarray(P, np.float32).ravel())
    me.loops.add(len(F) * 3)
    me.loops.foreach_set("vertex_index", np.asarray(F, np.int32).ravel())
    me.polygons.add(len(F))
    me.polygons.foreach_set("loop_start", np.arange(0, len(F) * 3, 3, dtype=np.int32))
    me.polygons.foreach_set("material_index", np.asarray(mat, np.int32))
    uv = me.uv_layers.new(name="UVMap")
    uv.data.foreach_set("uv", np.asarray(UV, np.float32).ravel())
    me.update(calc_edges=True)
    for m in materiais:
        me.materials.append(material(m))
    o = bpy.data.objects.new(nome, me)
    bpy.context.scene.collection.objects.link(o)
    return o


def aplicar(o):
    bpy.context.view_layer.update()
    me = bpy.data.meshes.new_from_object(o.evaluated_get(bpy.context.evaluated_depsgraph_get()))
    o.modifiers.clear()
    velha = o.data
    o.data = me
    me.name = o.name
    bpy.data.meshes.remove(velha)


def unir(o, distancia):
    m = o.modifiers.new("w", "WELD")
    m.merge_threshold = distancia
    aplicar(o)


def normais(o, angulo=40.0, pesadas=True):
    o.data.polygons.foreach_set("use_smooth", np.ones(len(o.data.polygons), bool))
    o.data.set_sharp_from_angle(angle=math.radians(angulo))
    if pesadas:
        m = o.modifiers.new("n", "WEIGHTED_NORMAL")
        m.keep_sharp, m.weight = True, 60
        aplicar(o)


def triangulos(o):
    n = np.empty(len(o.data.polygons), np.int32)
    o.data.polygons.foreach_get("loop_total", n)
    return int((n - 2).sum())


def vetor(colecao, campo, largura, tipo=np.float32):
    v = np.empty(len(colecao) * largura, tipo)
    colecao.foreach_get(campo, v)
    return v.reshape(-1, largura) if largura > 1 else v


def desgaste(o, forca=1.3):
    """0 no plano e 1 nas quinas que apontam para fora, por vértice."""
    me = o.data
    co, no, E = vetor(me.vertices, "co", 3), vetor(me.vertices, "normal", 3), vetor(me.edges, "vertices", 2, np.int32)
    d = co[E[:, 1]] - co[E[:, 0]]
    L = np.linalg.norm(d, axis=1)
    c = -((d * no[E[:, 0]]).sum(1) - (d * no[E[:, 1]]).sum(1)) / np.maximum(L, 1e-6) * 0.5
    n = len(co)
    soma = np.bincount(E[:, 0], c, n) + np.bincount(E[:, 1], c, n)
    return np.clip(soma / np.maximum(np.bincount(E.ravel(), minlength=n), 1) * forca, 0, 1)


def cycles(amostras=32):
    sc = bpy.context.scene
    sc.render.engine = "CYCLES"
    p = bpy.context.preferences.addons["cycles"].preferences
    p.compute_device_type = "OPTIX"
    p.get_devices()
    for d in p.devices:
        d.use = d.type == "OPTIX"
    sc.cycles.device = "GPU"
    sc.cycles.samples = amostras
    sc.cycles.use_denoising = False
    if not sc.world:
        sc.world = bpy.data.worlds.new("w")
    return sc


def oclusao(o, distancia=1.5, amostras=48, outros=()):
    """Sombra de contato por vértice, calculada pela placa de vídeo. `outros` fazem sombra sem receber."""
    me = o.data
    sc = cycles(amostras)
    sc.world.light_settings.distance = distancia
    for m in me.materials:  # sem estes nós o cozimento não tem o que ler
        m.use_nodes = True
    cor = me.color_attributes.new("AO", "FLOAT_COLOR", "POINT")
    me.color_attributes.active_color = cor
    for x in bpy.context.scene.objects:
        x.select_set(x is o)
        x.hide_render = not (x is o or x in outros)
    bpy.context.view_layer.objects.active = o
    sc.render.bake.target = "VERTEX_COLORS"
    bpy.ops.object.bake(type="AO", target="VERTEX_COLORS")
    a = vetor(o.data.color_attributes["AO"].data, "color", 4)[:, 0]
    o.data.color_attributes.remove(o.data.color_attributes["AO"])
    return np.clip(a, 0, 1)


def pintar(o, vermelho, verde, azul=None, alfa=None):
    """COLOR_0: R desgaste das quinas, G luz que chega, B o que brilha, A livre."""
    n = len(o.data.vertices)
    C = np.ones((n, 4), np.float32)
    C[:, 0], C[:, 1] = vermelho, verde
    C[:, 2] = 0.0 if azul is None else azul
    if alfa is not None:
        C[:, 3] = alfa
    a = o.data.color_attributes.new("Col", "BYTE_COLOR", "POINT")
    a.data.foreach_set("color", C.ravel())
    o.data.color_attributes.active_color = a
    o.data.color_attributes.render_color_index = list(o.data.color_attributes).index(a)


def exportar(o, nome=None, cores=True, **mais):
    """Grava o GLB e a ficha dele, no formato de Dados/malhas.json, para os testes conferirem a importação."""
    nome = nome or o.name
    os.makedirs(f"{FEITO}/malhas", exist_ok=True)
    arquivo = f"{FEITO}/malhas/{nome}.glb"
    for x in bpy.context.scene.objects:
        x.select_set(x is o)
    bpy.context.view_layer.objects.active = o
    o.name = o.data.name = nome
    opcoes = dict(filepath=arquivo, export_format="GLB", use_selection=True, export_animations=False, export_image_format="NONE", export_materials="EXPORT", export_yup=True,
                  export_apply=False, export_vertex_color="ACTIVE" if cores else "NONE", export_all_vertex_colors=False, export_normals=True, export_tangents=False)
    opcoes.update(mais)
    bpy.ops.export_scene.gltf(**opcoes)
    ficha(nome, arquivo)
    log(nome, triangulos(o), "triângulos", f"{os.path.getsize(arquivo) / 1e6:.1f} MB")
    return arquivo


def ficha(nome, arquivo):
    """Lê de volta o que foi gravado: é o arquivo, e não a cena, que a Unreal vai receber."""
    import struct
    with open(arquivo, "rb") as origem:
        dados = origem.read()
    n = struct.unpack_from("<I", dados, 12)[0]
    j, bin_ = json.loads(dados[20:20 + n]), memoryview(dados)[20 + n + 8:]
    tipos = {5121: np.uint8, 5123: np.uint16, 5125: np.uint32, 5126: np.float32}
    larg = {"SCALAR": 1, "VEC2": 2, "VEC3": 3, "VEC4": 4}

    def ler(i):
        a = j["accessors"][i]
        v = j["bufferViews"][a["bufferView"]]
        q = np.frombuffer(bin_, tipos[a["componentType"]], a["count"] * larg[a["type"]], v.get("byteOffset", 0) + a.get("byteOffset", 0)).reshape(a["count"], -1)
        return q / np.iinfo(q.dtype).max if a.get("normalized") else q

    tri, soma, cantos, mn, mx, mats, uvs = 0, np.zeros(3), 0, np.full(3, 1e9), np.full(3, -1e9), [], 0
    tem_cor = False
    for parte in j["meshes"][0]["primitives"]:
        at = parte["attributes"]
        P, I = ler(at["POSITION"]), ler(parte["indices"]).ravel().astype(np.int64)
        P = P[np.unique(I)]
        mn, mx = np.minimum(mn, P.min(0)), np.maximum(mx, P.max(0))
        tri += len(I) // 3
        mats.append(j["materials"][parte["material"]]["name"])
        uvs = max(uvs, sum(k.startswith("TEXCOORD") for k in at))
        if "COLOR_0" in at:
            tem_cor = True
            # a Unreal guarda como estão as cores em inteiros (as do Blender); às em float, as do original, ela soma a curva sRGB
            soma += ler(at["COLOR_0"])[:, :3].astype(np.float64)[I].sum(0)
        cantos += len(I)
    os.makedirs(f"{FEITO}/fichas", exist_ok=True)
    with open(f"{FEITO}/fichas/{nome}.json", "w", encoding="utf-8") as saida:
        json.dump({"cor_media": [float(x) for x in soma / cantos] if tem_cor else None, "materiais": mats, "max_m": [float(x) for x in mx], "min_m": [float(x) for x in mn], "triangulos": tri, "uvs": uvs}, saida, ensure_ascii=False)


def modelo(nome, filtro=None):
    """Um modelo do acervo como um objeto só, na origem dele. `filtro(objeto)` escolhe as partes."""
    antes = set(bpy.data.objects)
    bpy.ops.import_scene.gltf(filepath=f"{LIVRE}/modelos/{nome}/{nome}.gltf")
    novos = [x for x in bpy.data.objects if x not in antes]
    fica = [x for x in novos if x.type == "MESH" and (not filtro or filtro(x))]
    for x in fica:
        m = x.matrix_world.copy()
        x.parent = None
        x.matrix_world = m
    for x in novos:
        if x not in fica:
            bpy.data.objects.remove(x)
    return juntar(fica, nome)


def juntar(objetos, nome):
    for x in bpy.context.scene.objects:
        x.select_set(x in objetos)
    bpy.context.view_layer.objects.active = objetos[0]
    if len(objetos) > 1:
        bpy.ops.object.join()
    o = bpy.context.view_layer.objects.active
    bpy.ops.object.transform_apply(location=True, rotation=True, scale=True)
    o.name = o.data.name = nome
    return o


def molde(o):
    """(P, F, UV) de um objeto, para `carimbo`."""
    me = o.data
    me.calc_loop_triangles()
    P = vetor(me.vertices, "co", 3)
    F = vetor(me.loop_triangles, "vertices", 3, np.int32)
    L = vetor(me.loop_triangles, "loops", 3, np.int32)
    UV = vetor(me.uv_layers[0].data, "uv", 2)[L]
    return P.astype(np.float64), F.astype(np.int64), UV.astype(np.float64)
