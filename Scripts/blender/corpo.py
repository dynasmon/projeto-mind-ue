"""O corpo dos goblins e dos orks em alta: a malha inteira de antes, dividida e esculpida, com a pele pintada e cozida em 4K.

    blender -b --factory-startup -P Scripts/blender/corpo.py -- <orc|goblin> [foto <pasta>]

Grava em ACERVO/feito/personagens o corpo de jogo (<tipo>_corpo.npz) e em feito/texturas/monsters as três imagens da pele."""
import os
import struct
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from oficina import *
from ruido import *
from mathutils.bvhtree import BVHTree
from mathutils.kdtree import KDTree

FONTES = os.environ["MIND_REFERENCIA"]  # a pasta ProjetoMind-Migracao
SAIDA, PELES = f"{FEITO}/personagens", f"{FEITO}/texturas/monsters"
GRUPOS = ("lips", "ears", "fingernails", "toenails", "scalp", "nipple")
CLASSES = {"orc": ("ork_bruto", "ork_berserker", "ork_chefe"), "goblin": ("goblin_ladino", "goblin_lanceiro", "goblin_xama")}
TRIANGULOS = {"orc": 26000, "goblin": 20000}
LADO = 4096
COR_DE_ANTES = {"orc": (.288, .316, .235), "goblin": (.338, .350, .223)}  # média de fontes: <tipo>_albedo.png nos vértices do modelo


def ler_glb(arquivo):
    """(json, {material: {atributo: valores, "I": triângulos}}) de um GLB de uma malha só, nos eixos do Blender."""
    with open(arquivo, "rb") as origem:
        d = origem.read()
    n = struct.unpack_from("<I", d, 12)[0]
    j, b = json.loads(d[20:20 + n]), memoryview(d)[20 + n + 8:]
    tipos, larg = {5121: np.uint8, 5123: np.uint16, 5125: np.uint32, 5126: np.float32}, {"SCALAR": 1, "VEC2": 2, "VEC3": 3, "VEC4": 4, "MAT4": 16}

    def ler(i):
        a = j["accessors"][i]
        v = j["bufferViews"][a["bufferView"]]
        return np.frombuffer(b, tipos[a["componentType"]], a["count"] * larg[a["type"]], v.get("byteOffset", 0) + a.get("byteOffset", 0)).reshape(a["count"], -1)
    partes = {}
    for p in j["meshes"][0]["primitives"]:
        q = {k: ler(i) for k, i in p["attributes"].items()} | {"I": ler(p["indices"]).reshape(-1, 3)}
        for k in ("POSITION", "NORMAL"):
            q[k] = q[k][:, [0, 2, 1]] * np.array([1, -1, 1], np.float32)
        partes[j["materials"][p["material"]]["name"]] = q
    return j, partes


def ossos(j):
    """Nome de cada junta, na ordem em que os pesos a contam."""
    return [j["nodes"][i]["name"] for i in j["skins"][0]["joints"]]


class Mapa:
    """A malha de partida (fontes/monsters/<tipo>_map.npz): quadrados, UV por canto, regiões e juntas."""

    def __init__(self, tipo):
        z = np.load(f"{FONTES}/fontes/monsters/{tipo}_map.npz")
        self.tipo, self.co = tipo, z["co"].astype(np.float64)
        t, w = z["tri"].reshape(-1, 2, 3), z["uvt"].reshape(-1, 2, 3, 2)
        # cada quadrado virou dois triângulos: (0,1,2)(0,2,3) ou, com a diagonal trocada, (0,1,3)(1,2,3)
        reto = (t[:, 0, 0] == t[:, 1, 0]) & (t[:, 0, 2] == t[:, 1, 1])
        self.quads = np.where(reto[:, None], np.stack([t[:, 0, 0], t[:, 0, 1], t[:, 0, 2], t[:, 1, 2]], 1), np.stack([t[:, 0, 0], t[:, 0, 1], t[:, 1, 1], t[:, 0, 2]], 1))
        self.uv = np.where(reto[:, None, None], np.stack([w[:, 0, 0], w[:, 0, 1], w[:, 0, 2], w[:, 1, 2]], 1), np.stack([w[:, 0, 0], w[:, 0, 1], w[:, 1, 1], w[:, 0, 2]], 1))
        self.J = dict(zip([str(n) for n in z["names"]], z["joints"].astype(np.float64)))
        self.regioes = {g: z[g].astype(np.float32) for g in GRUPOS}

    def objeto(self, nome, niveis):
        """A malha dividida `niveis` vezes, com as regiões em atributos."""
        me = bpy.data.meshes.new(nome)
        me.from_pydata(self.co.tolist(), [], self.quads.tolist())
        me.uv_layers.new(name="UVMap").data.foreach_set("uv", self.uv.astype(np.float32).ravel())
        for g, v in self.regioes.items():
            me.attributes.new(g, "FLOAT", "POINT").data.foreach_set("value", v)
        me.update()
        me.polygons.foreach_set("use_smooth", np.ones(len(me.polygons), bool))
        o = bpy.data.objects.new(nome, me)
        bpy.context.scene.collection.objects.link(o)
        dividir(o, niveis)
        return o


def dividir(o, niveis):
    """Subdivide. Os primeiros vértices do resultado são os que já existiam, na mesma ordem."""
    if niveis:
        m = o.modifiers.new("s", "SUBSURF")
        m.levels = m.render_levels = niveis
        m.uv_smooth = "PRESERVE_BOUNDARIES"
        aplicar(o)


def atributo(o, nome):
    return vetor(o.data.attributes[nome].data, "value", 1)


def alisar(co, E, vezes):
    """Média com os vizinhos, `vezes` vezes."""
    n, grau = len(co), np.maximum(np.bincount(E.ravel(), minlength=len(co)), 1)[:, None]
    for _ in range(vezes):
        co = np.stack([np.bincount(E[:, 0], co[E[:, 1], i], n) + np.bincount(E[:, 1], co[E[:, 0], i], n) for i in range(3)], 1) / grau
    return co


# --- escultura -----------------------------------------------------------------------------------------------------------------
class Escultura:
    """Altura somada à pele, ponto a ponto. Os traços são desenhados de frente, de costas ou de lado e caem sobre a superfície."""

    def __init__(self, P, N, bvh, k):
        self.P, self.N, self.bvh, self.k = P, N, bvh, k
        self.h = np.zeros(len(P))
        self.torto = np.stack([perlin(P, 26 / k, 50 + i) for i in range(3)], 1) * 0.0045 * k

    def pousar(self, pontos, vista):
        """Pontos 2D (x ou y, z) levados até a pele por um raio: 'f' frente, 'c' costas, 'l' e 'r' lados (de dentro para fora: o braço fica no caminho)."""
        origem, dir_ = {"f": (lambda a, z: (a, -1.5, z), (0, 1, 0)), "c": (lambda a, z: (a, 1.5, z), (0, -1, 0)), "l": (lambda a, z: (0.01, a, z), (1, 0, 0)), "r": (lambda a, z: (-0.01, a, z), (-1, 0, 0))}[vista]
        saida = [self.bvh.ray_cast(Vector(origem(a, z)), Vector(dir_))[0] for a, z in curva(pontos, 6)]
        return np.array([p[:] for p in saida if p is not None])

    def perto(self, Q, folga):
        a, b = Q.min(0) - folga, Q.max(0) + folga
        return np.nonzero(((self.P > a) & (self.P < b)).all(1))[0]

    def traco(self, pontos, vista, fundo, largura, borda=0.45, espelho=True, torto=1.0, afina=0.6):
        """Um sulco de `fundo` metros (negativo: uma crista) com as beiradas erguidas."""
        saida = []
        for lado in ((1, -1) if espelho else (1,)):
            v = vista if lado > 0 else {"l": "r", "r": "l"}.get(vista, vista)
            Q = self.pousar([(a * lado, z) if vista in "fc" else (a, z) for a, z in pontos], v)
            if len(Q) < 2:
                continue
            i = self.perto(Q, largura * 5)
            d, t = ao_traco(self.P[i] + self.torto[i] * torto, Q)
            f = fundo * np.maximum(np.sin(np.pi * np.clip(t, 0.02, 0.98)), 0) ** afina
            f = f * (0.8 + 0.4 * perlin(self.P[i], 60 / self.k, 91))
            self.h[i] -= f * monte(d, largura)
            self.h[i] += f * borda * monte(d - largura * 2.0, largura * 0.9)
            saida.append((i, d, t))
        return saida

    def volume(self, centro, raio, altura, vista="f", espelho=True, achata=(1, 1, 1)):
        for lado in ((1, -1) if espelho else (1,)):
            v = vista if lado > 0 else {"l": "r", "r": "l"}.get(vista, vista)
            Q = self.pousar([(centro[0] * lado, centro[1])] * 2 if vista in "fc" else [centro] * 2, v)
            if len(Q):
                i = self.perto(Q[:1], raio * 3 * max(1 / a for a in achata))
                self.h[i] += altura * monte(np.linalg.norm((self.P[i] - Q[0]) * np.asarray(achata), axis=1), raio)

    def rugas(self, junta, eixo, raio, fundo, passo, semente):
        """Dobras atravessadas ao membro, em volta de uma junta."""
        k = self.k
        eixo = np.asarray(eixo) / np.linalg.norm(eixo)
        i = self.perto(np.asarray(junta)[None], raio * 2.2)
        V = self.P[i] + self.torto[i] * 1.2 - junta
        s = V @ eixo
        lado = V - s[:, None] * eixo
        f = np.stack([s / passo, *(lado @ np.eye(3)[q] * 9 / k for q in (0, 1))], 1)
        c = np.maximum(cristas(f, 1.0, semente), 0) ** 4
        self.h[i] -= c * fundo * monte(np.linalg.norm(V, axis=1), raio)

    def veias(self, a, b, giros, largura, altura, semente, t0=0.05, t1=0.95):
        """Veias que descem o membro de `a` a `b`, serpenteando em volta dos ângulos dados (graus)."""
        a, b = np.asarray(a, float), np.asarray(b, float)
        L = np.linalg.norm(b - a)
        d = (b - a) / L
        u = np.cross(d, (0, 1, 0))
        u /= np.linalg.norm(u)
        w = np.cross(d, u)
        i = self.perto(np.stack([a, b]), 0.16 * self.k)
        V = self.P[i] - a
        t = V @ d / L
        r = np.hypot(V @ u, V @ w)
        ang = np.arctan2(V @ w, V @ u)
        rng = np.random.default_rng(semente)
        soma = np.zeros(len(i))
        for g in giros:
            f1, f2, p1, p2 = rng.uniform(3, 5), rng.uniform(8, 13), *rng.uniform(0, 6.28, 2)
            c = math.radians(g) + 0.32 * np.sin(t * f1 + p1) + 0.13 * np.sin(t * f2 + p2)
            dc = (0.32 * f1 * np.cos(t * f1 + p1) + 0.13 * f2 * np.cos(t * f2 + p2)) / L
            dist = np.abs((ang - c + np.pi) % (2 * np.pi) - np.pi) * r / np.sqrt(1 + (r * dc) ** 2)
            forte = suave(t, t0, t0 + 0.15) * (1 - suave(t, t1 - 0.15, t1)) * (0.55 + 0.45 * np.sin(t * 7 + p2)) * (r < 0.16 * self.k)
            soma = np.maximum(soma, monte(dist, largura) * forte)
        self.h[i] += soma * altura
        v = np.zeros(len(self.P))
        v[i] = soma
        return v


def regioes(m, o, P, N):
    """Máscaras de 0 a 1 de cada parte do corpo, por vértice."""
    J, orc = m.J, m.tipo == "orc"
    x, y, z = P.T
    R = {g: np.clip(atributo(o, g), 0, 1) for g in GRUPOS}
    longe = lambda n: np.linalg.norm(P - J[n], axis=1)
    R["cabeca"] = suave(z, J["neck_01"][2] - 0.01, J["head"][2] + 0.01) * (np.abs(x) < 0.34)
    R["rosto"] = R["cabeca"] * suave(-y, 0.08, 0.16)
    R["costas"] = suave(N[:, 1], -0.15, 0.6)
    R["braco"] = suave(np.abs(x), abs(J["upperarm_l"][0]) * 0.95, abs(J["upperarm_l"][0]) * 1.35) * (z > J["thigh_l"][2] * 0.8)
    R["mao"] = np.maximum(suave(0.14 - longe("middle_01_l"), 0, 0.06), suave(0.14 - longe("middle_01_r"), 0, 0.06))
    R["perna"] = suave(J["calf_l"][2] - z, -0.05, 0.25)
    R["pe"] = suave(J["foot_l"][2] + 0.03 - z, 0, 0.08)
    R["unha"] = np.maximum(R["fingernails"], R["toenails"])
    R["barriga"] = suave(-N[:, 1], 0.1, 0.7) * suave(z, J["pelvis"][2] - 0.05, J["pelvis"][2] + 0.1) * (1 - suave(z, J["spine_03"][2] + 0.15, J["spine_03"][2] + 0.25)) * (1 - R["braco"])
    R["junta"] = np.clip(sum(monte(longe(n), 0.085 if orc else 0.05) for n in ("lowerarm_l", "lowerarm_r", "calf_l", "calf_r")), 0, 1)
    R["nos"] = np.clip(sum(monte(longe(f"{d}_0{q}_{s}"), 0.016 if orc else 0.012) for d in ("index", "middle", "ring", "pinky") for q in (1, 2, 3) for s in "lr"), 0, 1)
    return R


def tracos_do_ork(e, J, veias):
    # rosto: medidas tiradas da malha, com os olhos em (±0,0355; 1,830) e a boca em z = 1,763
    e.volume((0.030, 1.853), 0.016, 0.0055, achata=(0.6, 1, 1))
    e.volume((0.058, 1.846), 0.013, 0.0045)
    e.volume((0.066, 1.806), 0.017, 0.0055)
    e.volume((0.0, 1.722), 0.016, 0.0040, espelho=False)
    e.volume((0.030, 1.735), 0.014, -0.0025)
    e.volume((0.020, 1.843), 0.009, -0.0035)
    e.traco([(0.010, 1.846), (0.011, 1.860), (0.008, 1.878)], "f", 0.0036, 0.0040)
    e.traco([(0.003, 1.834), (0.018, 1.838), (0.028, 1.846)], "f", 0.0022, 0.0028)
    for n, z0 in enumerate((1.868, 1.881, 1.894, 1.905)):
        e.traco([(0.0, z0 - 0.004), (0.022, z0 + 0.002), (0.044, z0 - 0.003), (0.066 - 0.004 * n, z0 - 0.010)], "f", 0.0026 - 0.0003 * n, 0.0032)
    for z0 in (1.822, 1.815, 1.808):
        e.traco([(0.0, z0), (0.012, z0 - 0.002), (0.021, z0 - 0.008)], "f", 0.0014, 0.0020)
    # nariz: a ponta, as asas e as duas ventas
    e.volume((0.0, 1.7975), 0.0105, 0.0060, espelho=False)
    e.volume((0.030, 1.7965), 0.0095, 0.0050)
    e.traco([(0.012, 1.810), (0.0165, 1.800), (0.0150, 1.7885)], "f", 0.0042, 0.0026, 0.5)
    e.traco([(0.026, 1.811), (0.038, 1.804), (0.0425, 1.793)], "f", 0.0040, 0.0028, 0.5)
    e.volume((0.0215, 1.7880), 0.0060, -0.0085, achata=(.75, 1, 1.2))
    e.traco([(0.013, 1.817), (0.034, 1.809), (0.057, 1.819)], "f", 0.0022, 0.0026)
    e.traco([(0.020, 1.808), (0.039, 1.799), (0.066, 1.811)], "f", 0.0024, 0.0032)
    for alvo in ((0.079, 1.846), (0.083, 1.834), (0.081, 1.821), (0.077, 1.811)):
        e.traco([(0.058, 1.829), ((0.058 + alvo[0]) / 2, (1.829 + alvo[1]) / 2 + 0.001), alvo], "f", 0.0017, 0.0021)
    e.traco([(0.037, 1.797), (0.053, 1.783), (0.062, 1.764), (0.059, 1.742)], "f", 0.0046, 0.0046, 0.6)
    e.traco([(0.049, 1.758), (0.054, 1.743), (0.046, 1.726)], "f", 0.0028, 0.0036)
    e.traco([(0.067, 1.785), (0.074, 1.764), (0.070, 1.740)], "f", 0.0024, 0.0040)
    e.traco([(0.0, 1.744), (0.018, 1.742), (0.034, 1.746)], "f", 0.0028, 0.0036)
    e.traco([(0.0, 1.732), (0.001, 1.714)], "f", 0.0024, 0.0034, espelho=False)
    for z0, d in ((1.690, 0.0040), (1.668, 0.0036), (1.645, 0.0026)):
        e.traco([(0.0, z0), (0.05, z0 + 0.006), (0.10, z0 + 0.022)], "f", d, 0.0060)
        e.traco([(0.0, z0 + 0.10), (0.05, z0 + 0.10), (0.09, z0 + 0.11)], "c", d, 0.0060)
    # tronco: músculos cortados fundo, como os de quem carrega ferro o dia todo
    e.traco([(0.0, 1.635), (0.0, 1.55), (0.0, 1.462)], "f", 0.0050, 0.012, 0.3, False)
    e.traco([(0.0, 1.455), (0.001, 1.34), (0.0, 1.225)], "f", 0.0060, 0.011, 0.35, False)
    for z0, l, d in ((1.397, 0.092, 0.0055), (1.328, 0.098, 0.0055), (1.262, 0.090, 0.0045)):
        e.traco([(0.010, z0), (l * 0.5, z0 + 0.006), (l, z0 + 0.002)], "f", d, 0.0085, 0.5)
    for z0, l in ((1.432, .046), (1.362, .050), (1.295, .048), (1.222, .040)):
        e.volume((l, z0), .030, .0070, achata=(.8, 1, 1.25))
    e.traco([(0.100, 1.440), (0.116, 1.34), (0.108, 1.22), (0.078, 1.12)], "f", 0.0060, 0.014, 0.3)
    e.traco([(0.190, 1.180), (0.125, 1.090), (0.060, 1.030)], "f", 0.0060, 0.012, 0.3)
    e.traco([(0.012, 1.452), (0.095, 1.428), (0.180, 1.452), (0.245, 1.520)], "f", 0.0065, 0.012, 0.35)
    e.traco([(0.030, 1.668), (0.130, 1.668), (0.270, 1.662)], "f", -0.0060, 0.011, 0.35)
    for n in range(4):
        e.traco([(-0.135 + 0.012 * n, 1.440 - 0.047 * n), (-0.080, 1.412 - 0.047 * n), (-0.030, 1.420 - 0.047 * n)], "l", 0.0055, 0.0095, 0.55)
    e.traco([(0.0, 1.690), (0.0, 1.50), (0.0, 1.30), (0.0, 1.130)], "c", 0.0085, 0.017, 0.35, False)
    e.traco([(0.060, 1.630), (0.082, 1.545), (0.120, 1.462), (0.190, 1.452)], "c", 0.0060, 0.013, 0.45)
    e.traco([(0.215, 1.600), (0.150, 1.555), (0.090, 1.560)], "c", 0.0045, 0.012, 0.4)
    e.traco([(0.055, 1.400), (0.062, 1.270), (0.052, 1.150)], "c", 0.0050, 0.013, 0.4)
    e.traco([(0.235, 1.500), (0.190, 1.360), (0.110, 1.240)], "c", 0.0045, 0.013, 0.3)
    # cicatrizes: rasgos fundos com pontos de costura
    talhos = [([(-0.175, 1.570), (-0.075, 1.450), (0.020, 1.330)], "f", 0.0050, 0.0052), ([(0.105, 1.500), (0.150, 1.400), (0.178, 1.300)], "f", 0.0042, 0.0044),
              ([(-0.066, 1.905), (-0.052, 1.862), (-0.047, 1.812), (-0.056, 1.776)], "f", 0.0040, 0.0036), ([(0.290, 1.600), (0.200, 1.480), (0.140, 1.330)], "c", 0.0048, 0.0048), ([(-0.120, 1.520), (-0.050, 1.360), (-0.030, 1.210)], "c", 0.0046, 0.0046)]
    for s, n in (("l", 1), ("r", -1)):
        A, B, C = J[f"upperarm_{s}"], J[f"lowerarm_{s}"], J[f"hand_{s}"]
        veias.append(e.veias(A, B, (60, 118), 0.0042, 0.0034, 11 + n))
        veias.append(e.veias(B, C, (20, 75, 140, 200, 290), 0.0040, 0.0034, 21 + n, 0.12, 1.12))
        veias.append(e.veias(J[f"calf_{s}"], J[f"foot_{s}"], (40, 130, 215), 0.0042, 0.0026, 31 + n))
        veias.append(e.veias(J[f"thigh_{s}"], J[f"calf_{s}"], (80, 160), 0.0045, 0.0022, 41 + n, 0.35, 0.95))
    return talhos


def tracos_do_goblin(e, J, veias):
    # olhos em (±0,041; 1,163), boca em z = 1,082, nariz comprido que cai sobre ela
    e.volume((0.034, 1.186), 0.014, 0.0045, achata=(0.6, 1, 1))
    e.volume((0.066, 1.180), 0.012, 0.0040)
    e.volume((0.068, 1.138), 0.013, 0.0060)
    e.volume((0.060, 1.105), 0.015, -0.0050)
    e.volume((0.092, 1.200), 0.022, -0.0050)
    e.volume((0.0, 1.118), 0.010, 0.0030, espelho=False)
    e.traco([(0.008, 1.176), (0.010, 1.190), (0.007, 1.206)], "f", 0.0030, 0.0030)
    for z0, l, d in ((1.205, .074, .0024), (1.217, .062, .0015), (1.231, .078, .0020), (1.246, .055, .0011), (1.259, .066, .0014)):
        e.traco([(0.0, z0 - 0.004), (l * .3, z0 + 0.003), (l * .65, z0 - 0.002), (l, z0 - 0.012)], "f", d, 0.0028)
    for z0 in (1.160, 1.153, 1.146, 1.138):
        e.traco([(0.0, z0), (0.010, z0 - 0.002), (0.017, z0 - 0.007)], "f", 0.0015, 0.0018)
    for n in range(3):
        e.traco([(0.016 + 0.003 * n, 1.145 - 0.0065 * n), (0.040, 1.137 - 0.0075 * n), (0.066 + 0.002 * n, 1.148 - 0.0065 * n)], "f", 0.0021, 0.0022)
    for alvo in ((0.090, 1.180), (0.094, 1.168), (0.093, 1.154), (0.088, 1.142)):
        e.traco([(0.066, 1.162), ((0.066 + alvo[0]) / 2, (1.162 + alvo[1]) / 2 + 0.001), alvo], "f", 0.0016, 0.0018)
    e.traco([(0.020, 1.128), (0.034, 1.114), (0.046, 1.094), (0.044, 1.070)], "f", 0.0040, 0.0036, 0.6)
    e.traco([(0.030, 1.126), (0.048, 1.112), (0.058, 1.090), (0.054, 1.064)], "f", 0.0030, 0.0034, 0.5)
    e.traco([(0.074, 1.128), (0.070, 1.104), (0.060, 1.078)], "f", 0.0024, 0.0036)
    e.traco([(0.0, 1.064), (0.014, 1.063), (0.026, 1.068)], "f", 0.0022, 0.0026)
    for z0 in (1.022, 0.992):
        e.traco([(0.0, z0), (0.03, z0 + 0.004), (0.055, z0 + 0.014)], "f", 0.0014, 0.0034)
        e.traco([(0.0, z0 + 0.03), (0.03, z0 + 0.03), (0.055, z0 + 0.036)], "c", 0.0024, 0.0034)
    e.traco([(0.012, 1.035), (0.016, 1.000), (0.010, 0.965)], "f", -0.0040, 0.0050, 0.4)
    # tronco magro: costelas, clavículas e vértebras à mostra, com a barriga caída
    e.traco([(0.012, 0.955), (0.060, 0.962), (0.118, 0.958)], "f", -0.0055, 0.0060, 0.5)
    e.traco([(0.0, 0.930), (0.0, 0.850), (0.0, 0.790)], "f", 0.0040, 0.0070, 0.4, False)
    for n in range(6):
        z0 = 0.905 - 0.0225 * n
        e.traco([(0.014, z0), (0.050, z0 + 0.004), (0.085, z0 - 0.006)], "f", 0.0034, 0.0052, 0.6)
        e.traco([(-0.075, z0 - 0.006), (-0.030, z0 + 0.004), (0.020, z0 + 0.012), (0.060, z0 + 0.016)], "l", 0.0040, 0.0056, 0.6)
        e.traco([(0.030, z0 + 0.018), (0.070, z0 + 0.012), (0.105, z0 + 0.004)], "c", 0.0030, 0.0056, 0.5)
    e.traco([(0.010, 0.796), (0.050, 0.770), (0.080, 0.735)], "f", 0.0040, 0.0060, 0.4)
    for n in range(13):
        e.volume((0.0, 0.985 - 0.0265 * n), 0.0085, 0.0042, "c", False, (0.8, 1, 1.1))
    e.traco([(0.0, 0.985), (0.0, 0.80), (0.0, 0.620)], "c", 0.0045, 0.014, 0.3, False)
    e.traco([(0.030, 0.940), (0.042, 0.890), (0.075, 0.850), (0.100, 0.880)], "c", 0.0050, 0.0075, 0.6)
    talhos = [([(0.050, 1.262), (0.036, 1.205), (0.030, 1.160), (0.036, 1.128)], "f", 0.0032, 0.0028), ([(-0.066, 0.905), (-0.020, 0.860), (0.018, 0.800)], "f", 0.0034, 0.0034), ([(0.060, 0.900), (0.0, 0.830), (-0.040, 0.770)], "c", 0.0034, 0.0034)]
    for s, n in (("l", 1), ("r", -1)):
        A, B, C = J[f"upperarm_{s}"], J[f"lowerarm_{s}"], J[f"hand_{s}"]
        veias.append(e.veias(A, B, (70,), 0.0024, 0.0018, 11 + n))
        veias.append(e.veias(B, C, (30, 100, 180, 270), 0.0024, 0.0020, 21 + n, 0.10, 1.12))
        veias.append(e.veias(J[f"calf_{s}"], J[f"foot_{s}"], (40, 150), 0.0024, 0.0016, 31 + n))
    return talhos


def esculpir(m):
    """Devolve o corpo dividido três vezes, já esculpido, com tudo o que a pintura precisa."""
    orc, k, J = m.tipo == "orc", 1.0 if m.tipo == "orc" else 0.72, m.J
    o = m.objeto("alta", 1)
    # 1. músculos: a forma de antes, com o que ela tinha de relevo exagerado em duas escalas
    me = o.data
    co, no, E = vetor(me.vertices, "co", 3).astype(np.float64), vetor(me.vertices, "normal", 3).astype(np.float64), vetor(me.edges, "vertices", 2, np.int32)
    n1 = len(co)
    curto, longo = alisar(co, E, 5), alisar(co, E, 45)
    R = regioes(m, o, co, no)
    rel1, rel2 = ((co - curto) * no).sum(1), ((co - longo) * no).sum(1)
    solto = np.clip(1 - R["cabeca"] - R["mao"] - R["pe"] - R["lips"], 0, 1)
    co += no * (np.clip(rel1, -0.004, 0.004) * 0.9 + np.clip(rel2, -0.018, 0.018) * (0.42 if orc else 0.30))[:, None] * solto[:, None]
    co += no * (np.clip(rel1, -0.003, 0.003) * 0.5 * R["cabeca"] * (1 - R["ears"]) * (1 - R["lips"]))[:, None]
    me.vertices.foreach_set("co", co.astype(np.float32).ravel())
    me.update()
    dividir(o, 2)
    me = o.data
    P, N = vetor(me.vertices, "co", 3).astype(np.float64), vetor(me.vertices, "normal", 3).astype(np.float64)
    log("dividido", len(P))
    # 2. traços, sobre uma cópia mais leve para os raios
    me.calc_loop_triangles()
    F = vetor(me.loop_triangles, "vertices", 3, np.int32)
    bvh = BVHTree.FromPolygons(P.tolist(), F.tolist())
    e = Escultura(P, N, bvh, k)
    veias = []
    talhos = (tracos_do_ork if orc else tracos_do_goblin)(e, J, veias)
    log("traços")
    R = regioes(m, o, P, N)
    cicatriz = np.zeros(len(P))
    for pontos, vista, fundo, largura in talhos:
        for i, d, t in e.traco(pontos, vista, fundo, largura, 0.7, False, 1.4, 0.35):
            comprimento = np.linalg.norm(np.diff(np.array(pontos), axis=0), axis=1).sum()
            q = (t * comprimento / (0.021 * k)) % 1 - 0.5
            ponto = monte(q, 0.13) * np.exp(-((d / (largura * 3.4)) ** 4)) * (t > 0.05) * (t < 0.95)
            e.h[i] += ponto * fundo * 0.55
            cicatriz[i] = np.maximum(cicatriz[i], np.maximum(monte(d, largura * 1.7), ponto * 0.7))
    veia = np.max(veias, 0) * (1 - R["unha"])
    # 3. dobras nas juntas e nos dedos
    for s in "lr":
        e.rugas(J[f"lowerarm_{s}"], J[f"hand_{s}"] - J[f"upperarm_{s}"], 0.075 * k, 0.0030 * k, 0.0105 * k, 3)
        e.rugas(J[f"calf_{s}"], J[f"foot_{s}"] - J[f"thigh_{s}"], 0.085 * k, 0.0032 * k, 0.0120 * k, 4)
        e.rugas(J[f"hand_{s}"], J[f"hand_{s}"] - J[f"lowerarm_{s}"], 0.050 * k, 0.0024 * k, 0.0085 * k, 5)
        e.rugas(J[f"foot_{s}"], J[f"ball_{s}"] - J[f"foot_{s}"], 0.070 * k, 0.0024 * k, 0.0095 * k, 6)
        e.rugas(J[f"upperarm_{s}"] - np.array([0, 0, 0.05 * k]), J[f"lowerarm_{s}"] - J[f"upperarm_{s}"], 0.080 * k, 0.0018 * k, 0.0140 * k, 7)
        for d in ("index", "middle", "ring", "pinky", "thumb"):
            for q in (2, 3):
                e.rugas(J[f"{d}_0{q}_{s}"], J[f"{d}_03_{s}"] - J[f"{d}_01_{s}"], 0.014 * k, 0.0016 * k, 0.0042 * k, 8 + q)
    e.h += R["nos"] * 0.0018 * k * np.clip(N[:, 2] + 0.4, 0, 1)
    # 4. couro grosso: placas rasas nas costas e nos ombros, verrugas e caroços soltos
    Q = P + e.torto * 1.5
    grosso = np.clip(0.30 + 0.65 * R["costas"] + 0.35 * R["braco"] - 0.45 * R["barriga"] - 0.55 * R["rosto"] - R["mao"] * 0.3, 0.05, 1) * (1 - np.maximum(R["unha"], R["lips"])) * (1 - 0.8 * R["ears"])
    e.h += fbm(P, 16 / k, 9, 3) * 0.0020 * k * (1 - R["unha"]) * (1 - 0.6 * R["rosto"])
    a, b, _ = celulas(Q * np.array([1.0, 1.0, 1.35]), 95 / k, 2)
    vinco = 1 - suave(b - a, 0.0, 0.34)
    e.h -= vinco * 0.00050 * k * grosso * np.clip(0.35 + 1.3 * fbm(P, 7, 19, 2), 0, 1)
    a, _, r = celulas(P, 24 / k, 8)
    onde = np.clip(R["costas"] * 0.9 + R["braco"] * 0.35 + 0.5 * R["cabeca"] * (1 - R["ears"]) + 0.1, 0, 1) * (1 - R["barriga"]) * (1 - R["unha"]) * (1 - R["lips"])
    onde *= suave(perlin(P, 5 / k, 77), -0.10, 0.25)
    tam = 0.12 + 0.16 * ((r * 57) % 1)
    verruga = (r > (0.80 if orc else 0.70)) * np.sqrt(np.clip(1 - (a / tam) ** 2, 0, 1)) * onde
    e.h += verruga * 0.0036 * k * (0.5 + 0.5 * ((r * 57) % 1)) - (r > (0.80 if orc else 0.70)) * monte(a - tam * 1.15, 0.035) * 0.0007 * k * onde
    a, _, r = celulas(P, 70 / k, 12)
    e.h += (r > 0.86) * np.sqrt(np.clip(1 - (a / 0.26) ** 2, 0, 1)) * 0.0011 * k * (1 - R["unha"]) * (1 - R["lips"])
    e.h -= np.maximum(cristas(Q * np.array([150, 40, 34]) / k, 1.0, 25), 0) ** 3 * 0.0011 * k * R["lips"]
    e.h -= np.maximum(cristas(Q * np.array([160, 160, 20]) / k, 1.0, 29), 0) ** 2 * 0.0005 * k * R["unha"]
    # pálpebras: não podem afundar, ou o olho atravessa
    for c in olhos(m)[0]:
        e.h = np.where(np.linalg.norm(P - c, axis=1) < (0.0245 if orc else 0.0275), np.clip(e.h, 0.0002, 0.0012), e.h)
    P2 = P + N * e.h[:, None]
    me.vertices.foreach_set("co", P2.astype(np.float32).ravel())
    me.update()
    log("esculpido: altura de", round(float(e.h.min()) * 1000, 1), "a", round(float(e.h.max()) * 1000, 1), "mm")
    return dict(o=o, P=P2, N=N, h=e.h, R=R, veia=veia, cicatriz=cicatriz, verruga=np.clip(verruga * 1.4, 0, 1), vinco=vinco * grosso, grosso=grosso, n1=n1, k=k, orc=orc, J=J)


_OLHOS = {}


def olhos(m):
    """Centros e raio dos olhos, medidos no modelo de antes."""
    if m.tipo not in _OLHOS:
        P = ler_glb(f"{FONTES}/godot/assets/monsters/{CLASSES[m.tipo][0]}.glb")[1]["mon_eye"]["POSITION"]
        lados = [P[P[:, 0] * s > 0].astype(np.float64) for s in (1, -1)]
        raio = float((lados[0].max(0) - lados[0].min(0)).max() / 2)
        # a malha de antes era só a calota da frente: o centro sai da ponta dela
        _OLHOS[m.tipo] = [np.array([(q[:, 0].max() + q[:, 0].min()) / 2, q[:, 1].min() + raio, (q[:, 2].max() + q[:, 2].min()) / 2]) for q in lados], raio
    return _OLHOS[m.tipo]


# --- pintura -------------------------------------------------------------------------------------------------------------------
def pintura(s, m):
    """Cor de base, máscara da pintura de guerra e aspereza, por vértice. As cores são as de antes: verde-cinza no ork, verde-oliva no goblin."""
    P, N, R, J, k, orc = s["P"], s["N"], s["R"], s["J"], s["k"], s["orc"]
    x, y, z = P.T
    c = lambda *v: np.array(v, float)
    base, escuro, claro, quente = (c(.345, .390, .285), c(.160, .200, .155), c(.505, .505, .385), c(.47, .265, .215)) if orc else (c(.405, .430, .270), c(.200, .240, .140), c(.575, .550, .375), c(.51, .295, .235))
    f1, f2, f3 = fbm(P, 5.5, 60), fbm(P, 17, 70, 4), fbm(P, 60, 80, 3)
    cor = np.repeat(base[None], len(P), 0)
    junta = lambda a, t: cor * (1 - np.clip(t, 0, 1)[:, None]) + np.asarray(a) * np.clip(t, 0, 1)[:, None]
    cor = junta(escuro, np.clip(suave(f1, -.05, .45) * .50 + R["costas"] * .42 + R["braco"] * .08 + R["scalp"] * .30, 0, .9))
    cor = junta(claro, np.clip(R["barriga"] * .62 + suave(-N[:, 2], .35, .9) * .20 + .28 * R["rosto"] * suave(-f1, .0, .3) + .3 * suave(-f2, .25, .6), 0, .78))
    # manchas de bicho: ilhas escuras de borda irregular nas costas e nos braços, com pintas menores em volta
    a, b, r = celulas(P + 0.02 * np.stack([f1, f2, f3], 1), 13 / k, 15)
    cor = junta(escuro * .72, (r > .50) * (1 - suave(a + f2 * .30, .16, .44)) * (.26 + .48 * np.maximum(R["costas"], R["braco"])) * (1 - R["barriga"] * .8))
    a, _, r = celulas(P, 62 / k, 16)
    cor = junta(escuro * .62, (r > .70) * (1 - suave(a, .14, .30)) * .50 * np.clip(R["costas"] + R["braco"] * .7 + R["cabeca"] * .5, 0, 1))
    # sangue perto da pele: orelhas, nariz, nós dos dedos, cotovelos e joelhos
    nariz = np.array([0, P[:, 1].min(), J["head"][2] + .03]) if orc else np.array([0, -0.27, 1.125])
    sangue = (.70 if orc else .55) * R["ears"] * (1 if orc else suave(np.abs(x), .10, .30) * .8 + .2) + .55 * R["lips"] + .42 * monte(np.linalg.norm(P - nariz, axis=1), .055 * k) + .22 * R["mao"] + .45 * R["nos"] + .30 * R["junta"] + .30 * s["verruga"] + .55 * R["nipple"]
    cor = junta(quente, np.clip(sangue, 0, .85) * .60)
    cor = junta(c(.235, .125, .135) if orc else c(.33, .15, .15), R["lips"] * .72)
    cor = junta(escuro * .62 + c(.0, .01, .04), s["veia"] * .42)
    cor = junta(c(.66, .455, .405) if orc else c(.70, .49, .41), s["cicatriz"] * .72)
    fundo_do_olho = sum(monte(np.linalg.norm((P - o_) * np.array([1, .5, 1.2]), axis=1), .036 if orc else .038) for o_ in olhos(m)[0])
    cor = junta(c(.105, .068, .066), np.clip(fundo_do_olho * .75, 0, .70) * R["cabeca"])
    cor = cor * (1 + .16 * f2 + .10 * f3)[:, None]
    # o que está fundo guarda sujeira; o que está saltado perde a cor
    rel = s["h"] - fbm(P, 16 / k, 9, 3) * 0.0020 * k
    cor = cor * np.clip(1 + np.clip(rel / (.0022 * k), -1, .7) * .34, .45, 1.3)[:, None]
    sujo = np.clip(R["pe"] * .85 + R["perna"] * .30 + R["mao"] * .38 + suave(f1 + f2 * .5, .25, .7) * .30, 0, .9) * (.55 + .45 * suave(-rel / (.0015 * k), -.3, .6))
    cor = junta(c(.105, .085, .068), sujo * .70)
    cor = junta(c(.155, .130, .090), R["unha"] * .92)
    cor = cor * (1 - .45 * R["unha"] * suave(perlin(P, 90, 33), .0, .5))[:, None]
    # pintura de guerra: o mesmo desenho de antes, com falhas de pincel
    s3, hd = J["spine_03"], J["head"]
    fz = z - hd[2]
    faixa = lambda d, meia, borda: suave(-d, -meia, -meia + borda)
    maximo = lambda *q: np.max(q, 0)
    ax = np.abs(x)
    frente = suave(-N[:, 1], .05, .4) * (1 - R["braco"])
    if orc:
        guerra = maximo(faixa(np.abs(fz - .112 - .25 * ax + .012 * f2), .021, .006) * R["rosto"], *(faixa(np.abs(ax - .032 - .018 * i + .006 * f2), .0062, .0024) * suave(fz, -.075 + .012 * i, -.055 + .012 * i) * (1 - suave(fz, .09, .10)) * R["rosto"] for i in range(3)),
                        *(faixa(np.abs((z - s3[2] - .10 + .045 * i) - ax * .62 + .010 * f2), .0105, .0035) * suave(-ax, -.22, -.18) * frente for i in range(3)),
                        *(faixa(np.abs(np.linalg.norm(P - J["upperarm" + l], axis=1) - .16 - .034 * i + .006 * f2), .0095, .0035) * (np.sign(x) == np.sign(J["upperarm" + l][0])) * R["braco"] for i in range(3) for l in ("_l", "_r")))
    else:
        guerra = maximo(faixa(np.abs(fz - .095 + .008 * f2), .030, .008) * R["rosto"], *(faixa(np.abs(ax - .024 - .016 * i + .004 * f2), .0050, .0020) * suave(fz, -.045, -.03) * (1 - suave(fz, .06, .07)) * R["rosto"] for i in range(2)),
                        *(faixa(np.abs((z - s3[2] - .05 + .03 * i) + ax * .5 + .006 * f2), .0065, .0025) * suave(-ax, -.10, -.08) * frente for i in range(4)),
                        *(faixa(np.abs(np.linalg.norm(P - J["lowerarm" + l], axis=1) - .05 - .022 * i + .004 * f2), .0060, .0022) * (np.sign(x) == np.sign(J["lowerarm" + l][0])) * R["braco"] for i in range(4) for l in ("_l", "_r")))
    guerra = guerra * (.62 + .38 * suave(rel / (.001 * k), -.8, .2)) * (1 - R["lips"] * .6)
    aspera = np.clip(.57 + .08 * f2 + .16 * sujo - .04 * suave(N[:, 2], .3, .9) - .16 * R["lips"] - .20 * R["unha"] - .14 * s["cicatriz"] - .10 * R["rosto"] - .08 * np.clip(rel / (.002 * k), 0, 1) + .12 * np.clip(-rel / (.002 * k), 0, 1), .26, .92)
    return np.clip(cor, 0, 1), np.clip(guerra, 0, 1), aspera


# --- cozimento -----------------------------------------------------------------------------------------------------------------
class Nos:
    """Atalho para montar materiais do Cycles."""

    def __init__(self, m):
        m.use_nodes = True
        self.n, self.liga = m.node_tree.nodes, m.node_tree.links.new
        self.n.clear()

    def no(self, tipo, entradas=None, **props):
        x = self.n.new("ShaderNode" + tipo)
        for p, v in props.items():
            setattr(x, p, v)
        for e, v in (entradas or {}).items():
            s = x.inputs[e]
            self.liga(v, s) if isinstance(v, bpy.types.NodeSocket) else setattr(s, "default_value", v)
        return x

    def conta(self, op, a, b=0.0, c=0.0):
        return self.no("Math", {0: a, 1: b, 2: c}, operation=op).outputs[0]


def material_da_pele(o, k):
    """Três saídas do mesmo material: a cor, os três canais de superfície e o relevo fino, que entra na normal."""
    m = bpy.data.materials.new("pele_alta")
    g = Nos(m)
    cor, dado, onde = g.no("VertexColor", layer_name="cor").outputs[0], g.no("SeparateColor", {0: g.no("VertexColor", layer_name="dado").outputs[0]}), g.no("NewGeometry").outputs["Position"]
    torto = g.no("VectorMath", {0: onde, 1: g.no("VectorMath", {0: g.no("TexNoise", {"Vector": onde, "Scale": 45 / k, "Detail": 2.0}).outputs["Color"], "Scale": 0.010 * k}, operation="SCALE").outputs[0]}, operation="ADD").outputs[0]
    vinco = lambda escala, largura: g.no("MapRange", {"Value": g.no("TexVoronoi", {"Vector": torto, "Scale": escala / k}, feature="DISTANCE_TO_EDGE").outputs["Distance"], "From Min": 0.0, "From Max": largura}, interpolation_type="SMOOTHSTEP").outputs[0]
    grosso, medio, fino = vinco(150, 0.22), vinco(330, 0.26), vinco(620, 0.26)
    poro = g.no("MapRange", {"Value": g.no("TexVoronoi", {"Vector": onde, "Scale": 430 / k}, feature="F1").outputs["Distance"], "From Min": 0.10, "From Max": 0.42}, interpolation_type="SMOOTHSTEP").outputs[0]
    ondas = g.no("TexNoise", {"Vector": onde, "Scale": 150 / k, "Detail": 4.0, "Roughness": 0.6}).outputs[0]
    forte = dado.outputs[2]  # o quanto o couro é grosso ali
    # rugas finas que correm numa direção, como as de couro esticado: quebram o desenho de célula
    esticada = g.no("TexNoise", {"Vector": g.no("Mapping", {0: torto, 3: (1.0, 1.0, 3.2)}).outputs[0], "Scale": 95 / k, "Detail": 6.0, "Roughness": 0.62, "Distortion": 0.8}).outputs[0]
    onde_forte = g.no("MapRange", {"Value": g.no("TexNoise", {"Vector": onde, "Scale": 14 / k, "Detail": 3.0}).outputs[0], "From Min": 0.40, "From Max": 0.66}, interpolation_type="SMOOTHSTEP").outputs[0]
    soma = g.conta("MULTIPLY", grosso, g.conta("MULTIPLY", g.conta("MULTIPLY", forte, onde_forte), 0.00030 * k))
    soma = g.conta("MULTIPLY_ADD", medio, g.conta("MULTIPLY_ADD", forte, 0.00010 * k, 0.00007 * k), soma)
    soma = g.conta("MULTIPLY_ADD", fino, 0.00007 * k, soma)
    soma = g.conta("MULTIPLY_ADD", poro, 0.00012 * k, soma)
    soma = g.conta("MULTIPLY_ADD", ondas, 0.00055 * k, soma)
    soma = g.conta("MULTIPLY_ADD", esticada, 0.00170 * k, soma)
    # a cor: grão fino, vincos escuros e pontas gastas
    grao = g.no("TexNoise", {"Vector": onde, "Scale": 240 / k, "Detail": 5.0, "Roughness": 0.65}).outputs[0]
    manto = g.no("TexNoise", {"Vector": onde, "Scale": 60 / k, "Detail": 5.0, "Roughness": 0.6}).outputs[0]
    tom = g.conta("MULTIPLY", g.no("MapRange", {"Value": grao, "From Min": 0.28, "From Max": 0.72, "To Min": 0.80, "To Max": 1.20}).outputs[0], g.no("MapRange", {"Value": manto, "From Min": 0.3, "From Max": 0.7, "To Min": 0.86, "To Max": 1.14}).outputs[0])
    tom = g.conta("MULTIPLY", tom, g.no("MapRange", {"Value": g.conta("MULTIPLY_ADD", medio, 0.6, g.conta("MULTIPLY", g.conta("MAXIMUM", grosso, g.conta("SUBTRACT", 1.0, onde_forte)), 0.4)), "To Min": 0.80, "To Max": 1.03}).outputs[0])
    tom = g.conta("MULTIPLY", tom, g.no("MapRange", {"Value": esticada, "From Min": 0.30, "From Max": 0.62, "To Min": 0.78, "To Max": 1.08}).outputs[0])
    luz = g.no("AmbientOcclusion", {"Distance": 0.09 * k}, samples=8, only_local=True).outputs["AO"]
    tom = g.conta("MULTIPLY", tom, g.no("MapRange", {"Value": luz, "To Min": 0.40, "To Max": 1.04}).outputs[0])
    pintada = g.no("Mix", {"Factor": 1.0, 6: cor, 7: g.no("CombineColor", {0: tom, 1: tom, 2: tom}).outputs[0]}, data_type="RGBA", blend_type="MULTIPLY").outputs[2]
    # falhas de pincel na pintura de guerra: riscos no sentido do gesto
    risco = g.no("TexNoise", {"Vector": g.no("Mapping", {0: onde, 3: (1.0, 1.0, 0.25)}).outputs[0], "Scale": 230 / k, "Detail": 4.0, "Roughness": 0.7}).outputs[0]
    guerra = g.no("MapRange", {"Value": g.conta("ADD", dado.outputs[0], g.conta("MULTIPLY", g.conta("SUBTRACT", risco, 0.5), 1.3)), "From Min": 0.38, "From Max": 0.62}, interpolation_type="SMOOTHSTEP").outputs[0]
    guerra = g.conta("MULTIPLY", guerra, g.no("MapRange", {"Value": dado.outputs[0], "From Min": 0.02, "From Max": 0.15}).outputs[0])
    aspera = g.conta("ADD", dado.outputs[1], g.conta("MULTIPLY", g.conta("SUBTRACT", 0.55, medio), 0.16))
    aspera = g.conta("ADD", aspera, g.conta("MULTIPLY", g.conta("SUBTRACT", grao, 0.5), 0.14))
    orm = g.no("CombineColor", {0: luz, 1: aspera, 2: guerra}).outputs[0]
    saida = g.no("OutputMaterial")
    relevo = g.no("Bump", {"Height": soma, "Distance": 1.0, "Strength": 1.0}).outputs[0]
    faces = {"cor": g.no("Emission", {0: pintada}).outputs[0], "orm": g.no("Emission", {0: orm}).outputs[0], "normal": g.no("BsdfDiffuse", {"Normal": relevo}).outputs[0],
             "foto": g.no("BsdfPrincipled", {"Base Color": g.no("Gamma", {0: pintada, 1: 2.2}).outputs[0], "Roughness": aspera, "Normal": relevo, "Subsurface Weight": 0.15, "Subsurface Radius": (0.012, 0.006, 0.004), "Subsurface Scale": 1.0}).outputs[0]}
    o.data.materials.clear()
    o.data.materials.append(m)
    return lambda qual: g.liga(faces[qual], saida.inputs[0])


def gaiola(m, baixa):
    """De onde saem os raios do forno: longe da pele no tronco, rente a ela entre os dedos, nas orelhas e na boca."""
    me = baixa.data
    P, N = vetor(me.vertices, "co", 3).astype(np.float64), vetor(me.vertices, "normal", 3).astype(np.float64)
    R = regioes(m, baixa, P, N)
    k = 1.0 if m.tipo == "orc" else .72
    curta = np.clip(R["mao"] * 1.6 + R["pe"] + R["ears"] + R["lips"] * 1.5 + 1.2 * sum(monte(np.linalg.norm(P - c, axis=1), .034) for c in olhos(m)[0]), 0, 1)
    o = baixa.copy()
    o.data = me.copy()
    bpy.context.scene.collection.objects.link(o)
    o.data.vertices.foreach_set("co", (P + N * (.015 * k * (1 - curta) + .0035 * k * curta)[:, None]).astype(np.float32).ravel())
    o.data.update()
    o.hide_render = True
    return o


def cozer(alta, baixa, trocar, m_, lado=LADO):
    tipo = m_.tipo
    sc = cycles(6)
    sc.render.bake.use_selected_to_active = True
    sc.render.bake.use_cage, sc.render.bake.cage_object = True, gaiola(m_, baixa)
    sc.render.bake.margin, sc.render.bake.margin_type = 12, "EXTEND"
    sc.render.bake.normal_g = "POS_Y"
    m = bpy.data.materials.new("alvo")
    g = Nos(m)
    alvo = g.no("TexImage")
    baixa.data.materials.clear()
    baixa.data.materials.append(m)
    g.n.active = alvo
    for x in bpy.context.scene.objects:
        x.select_set(x in (alta, baixa))
        x.hide_render = x not in (alta, baixa)
    bpy.context.view_layer.objects.active = baixa
    os.makedirs(PELES, exist_ok=True)
    for mapa, tipo_de_forno, qual, l in (("normal", "NORMAL", "normal", lado), ("albedo", "EMIT", "cor", lado), ("orm", "EMIT", "orm", lado // 2)):
        im = bpy.data.images.new(mapa, l, l, alpha=False, float_buffer=False)
        im.colorspace_settings.name = "Non-Color"  # os números pintados já são os da imagem final
        alvo.image = im
        trocar(qual)
        bpy.ops.object.bake(type=tipo_de_forno)
        if mapa == "albedo":
            igualar(im, baixa, COR_DE_ANTES[tipo])
        im.filepath_raw, im.file_format = f"{PELES}/{tipo}_{mapa}.png", "PNG"
        im.save()
        log(mapa, l, f"{os.path.getsize(im.filepath_raw) / 1e6:.1f} MB")


def igualar(im, o, alvo):
    """Leva a média da pele à da imagem de antes: as tintas de cada inimigo foram escolhidas sobre ela."""
    l = im.size[0]
    px = np.empty(l * l * 4, np.float32)
    im.pixels.foreach_get(px)
    px = px.reshape(l, l, 4)
    uv = (vetor(o.data.uv_layers[0].data, "uv", 2) * l).astype(int).clip(0, l - 1)
    media = px[uv[:, 1], uv[:, 0], :3].mean(0)
    ganho = np.array(alvo) / media
    q = px[:, :, :3] * ganho
    px[:, :, :3] = np.where(q > .7, .7 + .3 * np.tanh((q - .7) / .3), q)
    im.pixels.foreach_set(px.ravel())
    log("cor média", media.round(3), "ganho", ganho.round(2))


# --- corpo de jogo ---------------------------------------------------------------------------------------------------------------
def pesos_de_antes(tipo):
    """Pontos do corpo dos três inimigos de cada espécie e os pesos deles: juntos, cobrem toda a pele que aparece."""
    P, W, nomes = [], [], None
    for classe in CLASSES[tipo]:
        j, partes = ler_glb(f"{FONTES}/godot/assets/monsters/{classe}.glb")
        n, p = ossos(j), partes["mon_" + tipo]
        nomes = nomes or n
        w = np.zeros((len(p["POSITION"]), len(nomes)), np.float32)
        for c in range(4):
            for q in range(len(n)):
                if n[q] in nomes:
                    w[:, nomes.index(n[q])] += p["WEIGHTS_0"][:, c] * (p["JOINTS_0"][:, c] == q)
        P.append(p["POSITION"])
        W.append(w)
    return np.concatenate(P), np.concatenate(W), nomes


def vestir_de_pesos(pontos, tipo, vizinhos=5):
    P, W, nomes = pesos_de_antes(tipo)
    arvore = KDTree(len(P))
    for i, p in enumerate(P):
        arvore.insert(p, i)
    arvore.balance()
    saida = np.zeros((len(pontos), len(nomes)), np.float32)
    for i, p in enumerate(pontos):
        for _, q, d in arvore.find_n(p, vizinhos):
            saida[i] += W[q] / (d * d + 1e-6)
    saida /= saida.sum(1, keepdims=True)
    return saida, nomes


def jogo(s, m):
    """O corpo que o jogo usa: a primeira divisão, com as posições esculpidas, reduzida onde a forma é lisa."""
    o = m.objeto("baixa", 1)
    o.data.vertices.foreach_set("co", s["P"][:s["n1"]].astype(np.float32).ravel())
    o.data.update()
    # o rosto e as mãos guardam mais da malha: é onde a forma muda depressa
    R = regioes(m, o, s["P"][:s["n1"]], s["N"][:s["n1"]])
    c = np.min([np.linalg.norm(s["P"][:s["n1"]] - q, axis=1) for q in olhos(m)[0]], 0)
    forte = np.clip(.45 * R["rosto"] + .35 * R["mao"] + .3 * R["ears"] + .6 * R["lips"] + monte(c, .035), 0, 1)
    g = o.vertex_groups.new(name="guardar")
    for v in range(20):
        g.add(np.nonzero((forte * 19.99).astype(int) == v)[0].tolist(), v / 19, "REPLACE")
    d = o.modifiers.new("d", "DECIMATE")
    d.vertex_group, d.invert_vertex_group, d.vertex_group_factor = "guardar", True, 1.0
    d.ratio = TRIANGULOS[m.tipo] / triangulos(o)
    d.use_collapse_triangulate = True
    aplicar(o)
    o.data.polygons.foreach_set("use_smooth", np.ones(len(o.data.polygons), bool))
    return o


def guardar(o, m):
    me = o.data
    me.calc_loop_triangles()
    P, F, L = vetor(me.vertices, "co", 3), vetor(me.loop_triangles, "vertices", 3, np.int32), vetor(me.loop_triangles, "loops", 3, np.int32)
    W, nomes = vestir_de_pesos(P, m.tipo)
    centros, raio = olhos(m)
    os.makedirs(SAIDA, exist_ok=True)
    np.savez_compressed(f"{SAIDA}/{m.tipo}_corpo.npz", P=P, N=vetor(me.vertices, "normal", 3), F=F, UV=vetor(me.uv_layers[0].data, "uv", 2)[L], W=W, ossos=np.array(nomes), olhos=np.array(centros), raio=raio,
                        **{g: atributo(o, g) for g in ("lips", "ears")})
    log("corpo de jogo", len(P), "vértices", len(F), "triângulos")


def estudio(alvo, de, campo, saida, L=900, A=1100, forca=1.0):
    """Foto de estúdio para conferir a escultura."""
    sc = cycles(48)
    sc.cycles.use_denoising = True
    sc.world.use_nodes = True
    fundo = sc.world.node_tree.nodes["Background"]
    fundo.inputs[0].default_value, fundo.inputs[1].default_value = (0.35, 0.40, 0.50, 1), 0.25 * forca
    for nome, onde, energia, cor, lado in (("a", (2.0, -3.0, 3.2), 220, (1, 0.93, 0.85), 1.2), ("b", (-3.0, -1.0, 2.0), 90, (0.6, 0.75, 1), 1.5), ("c", (0.5, 3.0, 2.8), 200, (0.8, 0.9, 1), 1.0)):
        x = bpy.data.objects.get("luz_" + nome)
        if not x:
            l = bpy.data.lights.new("luz_" + nome, "AREA")
            l.energy, l.color, l.size = energia * forca, cor, lado
            x = bpy.data.objects.new("luz_" + nome, l)
            bpy.context.scene.collection.objects.link(x)
        x.hide_render = False
        x.location = Vector(alvo) + Vector(onde)
        x.rotation_euler = (-Vector(onde)).to_track_quat("-Z", "Y").to_euler()
    cam = bpy.data.objects.get("camera")
    if not cam:
        cam = bpy.data.objects.new("camera", bpy.data.cameras.new("camera"))
        bpy.context.scene.collection.objects.link(cam)
    cam.data.angle = math.radians(campo)
    cam.data.clip_start = 0.01
    cam.location = de
    cam.rotation_euler = (Vector(alvo) - Vector(de)).to_track_quat("-Z", "Y").to_euler()
    sc.camera = cam
    sc.render.resolution_x, sc.render.resolution_y = L, A
    sc.view_settings.view_transform = "AgX"
    sc.render.image_settings.file_format = "JPEG"
    sc.render.filepath = saida
    bpy.ops.render.render(write_still=True)


def vestir_foto(o, tipo, tinta=(1, 1, 1)):
    """O corpo de jogo com as imagens cozidas, para a foto."""
    m = bpy.data.materials.new("foto")
    g = Nos(m)
    tex = lambda mapa, cs: g.no("TexImage", image=_carregar(f"{PELES}/{tipo}_{mapa}.png", cs)).outputs[0]
    orm = g.no("SeparateColor", {0: tex("orm", "Non-Color")})
    p = g.no("BsdfPrincipled", {"Base Color": g.no("Mix", {"Factor": 1.0, 6: tex("albedo", "sRGB"), 7: (*tinta, 1)}, data_type="RGBA", blend_type="MULTIPLY").outputs[2], "Roughness": orm.outputs[1],
                                "Normal": g.no("NormalMap", {1: tex("normal", "Non-Color")}).outputs[0], "Subsurface Weight": 0.15, "Subsurface Radius": (0.012, 0.006, 0.004), "Subsurface Scale": 1.0})
    g.liga(p.outputs[0], g.no("OutputMaterial").inputs[0])
    o.data.materials.clear()
    o.data.materials.append(m)


def por_olhos(m):
    for c in olhos(m)[0]:
        bpy.ops.mesh.primitive_uv_sphere_add(segments=32, ring_count=16, radius=olhos(m)[1], location=c)
        bpy.context.object.data.materials.append(material("olho"))
        bpy.data.materials["olho"].node_tree.nodes["Principled BSDF"].inputs["Base Color"].default_value = (0.5, 0.2, 0.02, 1)


def retratos(m, pasta, h, k):
    estudio((0, h[1] - 0.05, h[2] + 0.04), (-0.42 * k, h[1] - 1.05 * k, h[2] + 0.10), 22, f"{pasta}/{m.tipo}_rosto.jpg", 700, 800)
    estudio((0, h[1] - 0.05, h[2] + 0.04), (0, h[1] - 1.15 * k, h[2] + 0.04), 22, f"{pasta}/{m.tipo}_frente.jpg", 700, 800)
    estudio((0, 0, m.co[:, 2].max() / 2), (-1.4 * k, -4.6 * k, 1.3 * k), 28, f"{pasta}/{m.tipo}_corpo.jpg", 700, 800)
    estudio((0, 0, m.co[:, 2].max() * .72), (1.6 * k, 2.6 * k, 1.9 * k), 28, f"{pasta}/{m.tipo}_costas.jpg", 700, 800)


def _carregar(arquivo, cs):
    im = bpy.data.images.load(arquivo, check_existing=False)
    im.colorspace_settings.name = cs
    return im


if __name__ == "__main__":
    a = sys.argv[sys.argv.index("--") + 1:]
    limpar()
    m = Mapa(a[0])
    s = esculpir(m)
    alta = s["o"]
    cor, guerra, aspera = pintura(s, m)
    n = len(s["P"])
    for nome, canais in (("cor", cor), ("dado", np.stack([guerra, aspera, s["grosso"]], 1))):
        C = np.ones((n, 4), np.float32)
        C[:, :3] = canais
        alta.data.color_attributes.new(nome, "FLOAT_COLOR", "POINT").data.foreach_set("color", C.ravel())
    log("pintado")
    trocar = material_da_pele(alta, s["k"])
    if "previa" in a:
        pasta, h, k = a[a.index("previa") + 1], m.J["head"], 1.0 if a[0] == "orc" else 0.8
        trocar("foto")
        por_olhos(m)
        retratos(m, pasta, h, k)
        log("prévia")
        sys.exit(0)
    baixa = jogo(s, m)
    if "rapido" not in a:
        cozer(alta, baixa, trocar, m)
    guardar(baixa, m)
    if "foto" in a:
        pasta, h, k = a[a.index("foto") + 1], m.J["head"], 1.0 if a[0] == "orc" else 0.8
        alta.hide_render, baixa.hide_render = True, False
        vestir_foto(baixa, m.tipo)
        por_olhos(m)
        retratos(m, pasta, h, k)
    log("fim")
