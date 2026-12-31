"""Esculpir e pintar direto no mapa de uma peça: para cada ponto da imagem, onde ele fica no corpo."""
import os

import bpy
import numpy as np


class Mapa:
    """`partes`: listas de P, N, UV (de cima para baixo) e F, mais o que houver por vértice, abertas numa imagem de `lado` pontos."""

    def __init__(s, partes, lado):
        s.lado = lado
        base, s.v = 0, {}
        F = []
        for p in partes:
            F.append(p["F"] + base)
            base += len(p["P"])
        s.F = np.concatenate(F)
        for k in partes[0]:
            if k != "F":
                s.v[k] = np.concatenate([p[k] for p in partes])
        U = s.v["UV"][s.F] * lado - .5
        a, b, c = U[:, 0], U[:, 1], U[:, 2]
        s.area = (b[:, 0] - a[:, 0]) * (c[:, 1] - a[:, 1]) - (c[:, 0] - a[:, 0]) * (b[:, 1] - a[:, 1])
        x0, x1 = np.floor(U.min(1)).astype(int), np.ceil(U.max(1)).astype(int)
        tam = (x1 - x0 + 1).max(1)
        dono, B = np.full(lado * lado, -1, np.int32), np.zeros((lado * lado, 2), np.float32)
        k = 8
        feitos = np.abs(s.area) < 1e-9
        while not feitos.all():
            q = np.nonzero(~feitos & (tam <= k))[0]
            gx, gy = np.meshgrid(np.arange(k), np.arange(k))
            passo = max(1, 6_000_000 // (k * k))
            for i in range(0, len(q), passo):
                t = q[i:i + passo]
                X, Y = x0[t, 0][:, None] + gx.ravel(), x0[t, 1][:, None] + gy.ravel()
                w1 = ((X - a[t, 0][:, None]) * (c[t, 1] - a[t, 1])[:, None] - (c[t, 0] - a[t, 0])[:, None] * (Y - a[t, 1][:, None])) / s.area[t][:, None]
                w2 = ((b[t, 0] - a[t, 0])[:, None] * (Y - a[t, 1][:, None]) - (X - a[t, 0][:, None]) * (b[t, 1] - a[t, 1])[:, None]) / s.area[t][:, None]
                dentro = (w1 >= -1e-4) & (w2 >= -1e-4) & (w1 + w2 <= 1.0001) & (X >= 0) & (X < lado) & (Y >= 0) & (Y < lado)
                j = Y[dentro] * lado + X[dentro]
                dono[j] = np.broadcast_to(t[:, None], X.shape)[dentro]
                B[j, 0], B[j, 1] = w1[dentro], w2[dentro]
            feitos[q] = True
            k *= 2
        s.onde = np.nonzero(dono >= 0)[0]
        s.tri, s.b = dono[s.onde], B[s.onde]
        # metros por ponto da imagem em cada direção
        P = s.v["P"][s.F]
        e1, e2 = P[:, 1] - P[:, 0], P[:, 2] - P[:, 0]
        d = np.where(np.abs(s.area) < 1e-9, 1, s.area)[:, None]
        s.eu, s.ev = (e1 * (c - a)[:, 1:2] - e2 * (b - a)[:, 1:2]) / d, (e2 * (b - a)[:, 0:1] - e1 * (c - a)[:, 0:1]) / d
        s.tu, s.tv = np.linalg.norm(s.eu, axis=1), np.linalg.norm(s.ev, axis=1)

    def ler(s, nome):
        """O valor de um dado dos vértices em cada ponto coberto."""
        v = s.v[nome][s.F[s.tri]].astype(np.float32)
        w = np.stack([1 - s.b[:, 0] - s.b[:, 1], s.b[:, 0], s.b[:, 1]], 1)
        return (v * w.reshape(w.shape + (1,) * (v.ndim - 2))).sum(1)

    def imagem(s, valor, espalhar=True):
        """Os valores dos pontos cobertos numa imagem; o resto continua a cor da beirada mais próxima."""
        valor = np.asarray(valor, np.float32).reshape(len(s.onde), -1)
        im, cheio = np.zeros((s.lado * s.lado, valor.shape[1]), np.float32), np.zeros(s.lado * s.lado, np.float32)
        im[s.onde], cheio[s.onde] = valor, 1
        im, cheio = im.reshape(s.lado, s.lado, -1), cheio.reshape(s.lado, s.lado)
        return preencher(im, cheio) if espalhar else im

    def relevo(s, h, forca=1.0):
        """Mapa de normais (Y para cima) de um relevo em metros."""
        im = s.imagem(h)[..., 0]
        gx, gy = (np.roll(im, -1, 1) - np.roll(im, 1, 1)) / 2, (np.roll(im, 1, 0) - np.roll(im, -1, 0)) / 2
        x = -gx.ravel()[s.onde] / np.maximum(s.tu[s.tri], 1e-7) * forca
        y = -gy.ravel()[s.onde] / np.maximum(s.tv[s.tri], 1e-7) * forca
        n = np.stack([x, y, np.ones_like(x)], 1)
        return n / np.linalg.norm(n, axis=1, keepdims=True)

    def amostrar(s, im, uv=None):
        """Lê uma imagem (linha 0 em cima, de qualquer lado) nos pontos cobertos, com filtro. Com `uv`, no lugar que eles tinham em outro mapa."""
        A, L = im.shape[:2]
        if uv is None:
            uv = np.stack([((s.onde % s.lado) + .5) / s.lado, ((s.onde // s.lado) + .5) / s.lado], 1)
        x, y = uv[:, 0] * L - .5, uv[:, 1] * A - .5
        i, j = np.floor(x).astype(int), np.floor(y).astype(int)
        fx, fy = (x - i).astype(np.float32)[:, None], (y - j).astype(np.float32)[:, None]
        g = lambda a, b: im[np.clip(b, 0, A - 1), np.clip(a, 0, L - 1)].reshape(len(x), -1)
        return (g(i, j) * (1 - fx) + g(i + 1, j) * fx) * (1 - fy) + (g(i, j + 1) * (1 - fx) + g(i + 1, j + 1) * fx) * fy


    def trocar_de_mapa(s, n, nome):
        """Uma normal lida em outro mapa (as UV em `nome`), virada para as direções deste."""
        U, P = s.v[nome][s.F], s.v["P"][s.F]
        b, c, e1, e2 = U[:, 1] - U[:, 0], U[:, 2] - U[:, 0], P[:, 1] - P[:, 0], P[:, 2] - P[:, 0]
        d = b[:, 0] * c[:, 1] - c[:, 0] * b[:, 1]
        d = np.where(np.abs(d) < 1e-12, 1, d)[:, None]
        un = lambda v: v / np.maximum(np.linalg.norm(v, axis=1, keepdims=True), 1e-12)
        au, av, eu, ev = un((e1 * c[:, 1:2] - e2 * b[:, 1:2]) / d), un((e2 * b[:, 0:1] - e1 * c[:, 0:1]) / d), un(s.eu), un(s.ev)
        dot = lambda p, q: (p * q).sum(1)[s.tri]
        # o verde da normal aponta contra o V, que aqui corre para baixo
        x, y = n[:, 0], -n[:, 1]
        r = np.stack([x * dot(au, eu) + y * dot(av, eu), -(x * dot(au, ev) + y * dot(av, ev)), n[:, 2]], 1)
        return r / np.linalg.norm(r, axis=1, keepdims=True)


def preencher(im, cheio):
    """Completa o que não foi pintado com a média dos vizinhos, do perto para o longe."""
    if cheio.all() or im.shape[0] <= 1:
        return im
    c = cheio[..., None]
    p, q = im * c, c
    menor, peso = (p[0::2, 0::2] + p[1::2, 0::2] + p[0::2, 1::2] + p[1::2, 1::2]), (q[0::2, 0::2] + q[1::2, 0::2] + q[0::2, 1::2] + q[1::2, 1::2])
    menor = preencher(menor / np.maximum(peso, 1e-6), (peso[..., 0] > 0).astype(np.float32))
    return np.where(c > 0, im, menor.repeat(2, 0).repeat(2, 1))


def borrar(im, r):
    """Média com raio `r`, em três passadas."""
    for _ in range(3):
        for eixo in (0, 1):
            s = np.cumsum(np.concatenate([im.take(range(-r - 1, 0), eixo), im, im.take(range(0, r), eixo)], eixo), eixo, dtype=np.float64)
            n = im.shape[eixo]
            im = ((s.take(range(2 * r + 1, 2 * r + 1 + n), eixo) - s.take(range(0, n), eixo)) / (2 * r + 1)).astype(np.float32)
    return im


def ler_imagem(arquivo):
    """Linha 0 em cima, como nos mapas daqui."""
    i = bpy.data.images.load(arquivo, check_existing=False)
    i.colorspace_settings.name = "Non-Color"
    i.alpha_mode = "CHANNEL_PACKED"
    L, A = i.size
    q = np.empty(L * A * i.channels, np.float32)
    i.pixels.foreach_get(q)
    n = i.channels
    bpy.data.images.remove(i)
    return q.reshape(A, L, n)[::-1].copy()


def gravar_imagem(q, arquivo):
    A, L = q.shape[:2]
    if q.shape[2] == 3:
        q = np.concatenate([q, np.ones((A, L, 1), q.dtype)], 2)
    os.makedirs(os.path.dirname(arquivo), exist_ok=True)
    i = bpy.data.images.new("mapa", L, A, alpha=True)
    i.colorspace_settings.name, i.alpha_mode = "Non-Color", "CHANNEL_PACKED"
    i.pixels.foreach_set(np.clip(q[::-1], 0, 1).astype(np.float32).ravel())
    i.filepath_raw, i.file_format = arquivo, "PNG"
    i.save()
    bpy.data.images.remove(i)


def metade(im):
    return (im[0::2, 0::2] + im[1::2, 0::2] + im[0::2, 1::2] + im[1::2, 1::2]) * .25


def cor_da_normal(n):
    return n * .5 + .5


def somar_normais(a, b):
    r = np.stack([a[:, 0] + b[:, 0], a[:, 1] + b[:, 1], a[:, 2] * b[:, 2]], 1)
    return r / np.linalg.norm(r, axis=1, keepdims=True)
