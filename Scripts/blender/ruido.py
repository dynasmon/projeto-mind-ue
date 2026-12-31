"""Ruídos em numpy para esculpir pele, pano e metal: valem para qualquer lista de pontos no espaço."""
import numpy as np


def _mistura(i, j, k, semente):
    h = (i.astype(np.uint32) * np.uint32(374761393) + j.astype(np.uint32) * np.uint32(668265263) + k.astype(np.uint32) * np.uint32(2147483647) + np.uint32(semente * 1274126177 & 0xFFFFFFFF))
    h = (h ^ (h >> np.uint32(13))) * np.uint32(1274126177)
    return h ^ (h >> np.uint32(16))


_DIR = np.array([(1, 1, 0), (-1, 1, 0), (1, -1, 0), (-1, -1, 0), (1, 0, 1), (-1, 0, 1), (1, 0, -1), (-1, 0, -1), (0, 1, 1), (0, -1, 1), (0, 1, -1), (0, -1, -1), (1, 1, 0), (-1, 1, 0), (0, -1, 1), (0, -1, -1)], np.float32)


def perlin(P, f, semente=0):
    """Ruído de gradiente, de -1 a 1. `f`: ciclos por metro, um número ou um por eixo."""
    Q = np.asarray(P, np.float64) * f + 100.0
    I = np.floor(Q)
    d = (Q - I).astype(np.float32)
    I = I.astype(np.int64)
    s = d * d * d * (d * (d * 6 - 15) + 10)
    soma = np.zeros(len(Q), np.float32)
    for a in (0, 1):
        for b in (0, 1):
            for c in (0, 1):
                g = _DIR[_mistura(I[:, 0] + a, I[:, 1] + b, I[:, 2] + c, semente) & 15]
                peso = (s[:, 0] if a else 1 - s[:, 0]) * (s[:, 1] if b else 1 - s[:, 1]) * (s[:, 2] if c else 1 - s[:, 2])
                soma += peso * (g[:, 0] * (d[:, 0] - a) + g[:, 1] * (d[:, 1] - b) + g[:, 2] * (d[:, 2] - c))
    return soma


def fbm(P, f, semente=0, oitavas=4, ganho=0.5):
    f = np.asarray(f, np.float64)
    return sum(perlin(P, f * 2.0**k, semente + k) * ganho**k for k in range(oitavas))


def cristas(P, f, semente=0):
    """1 nas linhas onde o ruído troca de sinal, caindo para os lados: dobras e veias."""
    return 1.0 - np.abs(perlin(P, f, semente)) * 1.9


def celulas(P, f, semente=0):
    """Distâncias aos dois pontos mais próximos de uma nuvem irregular e um número sorteado por célula."""
    Q = np.asarray(P, np.float64) * f + 100.0
    I = np.floor(Q).astype(np.int64)
    d = (Q - I).astype(np.float32)
    n = len(Q)
    a, b, r = np.full(n, 9.0, np.float32), np.full(n, 9.0, np.float32), np.zeros(n, np.float32)
    for i in (-1, 0, 1):
        for j in (-1, 0, 1):
            for k in (-1, 0, 1):
                h = _mistura(I[:, 0] + i, I[:, 1] + j, I[:, 2] + k, semente)
                x = i + (h & np.uint32(1023)).astype(np.float32) / 1023 - d[:, 0]
                y = j + ((h >> np.uint32(10)) & np.uint32(1023)).astype(np.float32) / 1023 - d[:, 1]
                z = k + ((h >> np.uint32(20)) & np.uint32(1023)).astype(np.float32) / 1023 - d[:, 2]
                q = x * x + y * y + z * z
                perto = q < a
                b = np.where(perto, a, np.minimum(b, q))
                r = np.where(perto, (_mistura(I[:, 0] + i, I[:, 1] + j, I[:, 2] + k, semente + 77) & np.uint32(1023)).astype(np.float32) / 1023, r)
                a = np.where(perto, q, a)
    return np.sqrt(a), np.sqrt(b), r


def suave(x, a, b):
    t = np.clip((x - a) / (b - a), 0.0, 1.0)
    return t * t * (3.0 - 2.0 * t)


def monte(d, r):
    return np.exp(-((d / r) ** 2))


def ao_segmento(P, a, b):
    """Distância de cada ponto ao segmento e onde, de 0 a 1, cai o pé dela."""
    a, b = np.asarray(a, float), np.asarray(b, float)
    d = b - a
    t = np.clip((P - a) @ d / max(d @ d, 1e-12), 0, 1)
    return np.linalg.norm(P - a - t[:, None] * d, axis=1), t


def ao_traco(P, pontos):
    """Distância a uma linha quebrada e a posição, de 0 a 1, ao longo dela."""
    Q = np.asarray(pontos, float)
    c = np.concatenate([[0.0], np.cumsum(np.linalg.norm(np.diff(Q, axis=0), axis=1))])
    melhor, onde = np.full(len(P), 1e9), np.zeros(len(P))
    for i in range(len(Q) - 1):
        d, t = ao_segmento(P, Q[i], Q[i + 1])
        perto = d < melhor
        melhor, onde = np.where(perto, d, melhor), np.where(perto, (c[i] + t * (c[i + 1] - c[i])) / c[-1], onde)
    return melhor, onde


def curva(pontos, n=12):
    """Catmull-Rom que passa por todos os pontos."""
    P = np.asarray(pontos, float)
    if len(P) < 3:
        return P
    Q = np.vstack([2 * P[0] - P[1], P, 2 * P[-1] - P[-2]])
    saida = []
    for i in range(1, len(Q) - 2):
        t = np.linspace(0, 1, n, endpoint=False)[:, None]
        a, b, c, d = Q[i - 1:i + 3]
        saida.append(0.5 * (2 * b + (c - a) * t + (2 * a - 5 * b + 4 * c - d) * t**2 + (3 * b - a - 3 * c + d) * t**3))
    return np.vstack([*saida, P[-1:]])
