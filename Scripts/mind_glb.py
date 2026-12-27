"""Lê, corrige e grava arquivos GLB antes de entregá-los à Unreal. Só biblioteca padrão."""
import json
import math
import struct

TIPOS = {"SCALAR": 1, "VEC2": 2, "VEC3": 3, "VEC4": 4, "MAT4": 16}
LETRAS = {5121: ("B", 1), 5123: ("H", 2), 5125: ("I", 4), 5126: ("f", 4)}


class Glb:
    def __init__(self, arquivo=None):
        if not arquivo:
            self.json, self.dados = {"asset": {"version": "2.0"}, "accessors": [], "bufferViews": []}, bytearray()
            return
        with open(arquivo, "rb") as origem:
            conteudo = origem.read()
        tamanho = struct.unpack_from("<I", conteudo, 12)[0]
        self.json = json.loads(conteudo[20:20 + tamanho])
        self.dados = bytearray(conteudo[20 + tamanho + 8:])

    def ler(self, indice):
        """Os valores de um accessor: uma tupla por elemento."""
        acesso = self.json["accessors"][indice]
        vista = self.json["bufferViews"][acesso["bufferView"]]
        n = TIPOS[acesso["type"]]
        letra, bytes_ = LETRAS[acesso["componentType"]]
        inicio, passo = vista.get("byteOffset", 0) + acesso.get("byteOffset", 0), vista.get("byteStride", n * bytes_)
        return [struct.unpack_from(f"<{n}{letra}", self.dados, inicio + i * passo) for i in range(acesso["count"])]

    def novo(self, valores, tipo, componente=5126):
        """Guarda uma lista de tuplas num accessor novo e devolve o índice dele."""
        self.dados += b"\0" * (-len(self.dados) % 4)
        inicio = len(self.dados)
        for valor in valores:
            self.dados += struct.pack(f"<{TIPOS[tipo]}{LETRAS[componente][0]}", *valor)
        self.json["bufferViews"].append({"buffer": 0, "byteOffset": inicio, "byteLength": len(self.dados) - inicio})
        self.json["accessors"].append({"bufferView": len(self.json["bufferViews"]) - 1, "componentType": componente, "count": len(valores), "type": tipo,
                                       "min": [min(v[i] for v in valores) for i in range(TIPOS[tipo])], "max": [max(v[i] for v in valores) for i in range(TIPOS[tipo])]})
        return len(self.json["accessors"]) - 1

    def gravar(self, arquivo):
        self.dados += b"\0" * (-len(self.dados) % 4)
        self.json["buffers"] = [{"byteLength": len(self.dados)}]
        texto = json.dumps(self.json, ensure_ascii=False).encode()
        texto += b" " * (-len(texto) % 4)
        with open(arquivo, "wb") as destino:
            destino.write(struct.pack("<4sII", b"glTF", 2, 28 + len(texto) + len(self.dados)) + struct.pack("<I4s", len(texto), b"JSON") + texto + struct.pack("<I4s", len(self.dados), b"BIN\0") + self.dados)

    @classmethod
    def malha(cls, nome, posicoes, normais, uvs, triangulos, cor=None):
        """Uma malha só, feita por conta, nos eixos do glTF (metros, Y para cima). `uvs`: uma lista por canal. `cor`: a mesma em todos os vértices."""
        glb = cls()
        atributos = {"POSITION": glb.novo(posicoes, "VEC3"), "NORMAL": glb.novo(normais, "VEC3"), **{f"TEXCOORD_{i}": glb.novo(uv, "VEC2") for i, uv in enumerate(uvs)}}
        if cor:
            atributos["COLOR_0"] = glb.novo([cor] * len(posicoes), "VEC4")
        indices = glb.novo([(i,) for triangulo in triangulos for i in triangulo], "SCALAR", 5125)
        glb.json.update(scene=0, scenes=[{"nodes": [0]}], nodes=[{"mesh": 0, "name": nome}], materials=[{"name": nome}],
                        meshes=[{"name": nome, "primitives": [{"attributes": atributos, "indices": indices, "material": 0}]}])
        return glb

    # --- esqueleto ---
    def no(self, nome):
        return next(i for i, no in enumerate(self.json["nodes"]) if no.get("name") == nome)

    def giro_global(self, nome):
        """Rotação de repouso de um osso no espaço do modelo, em quaternion (x, y, z, w)."""
        pais = {filho: i for i, no in enumerate(self.json["nodes"]) for filho in no.get("children", [])}
        indice, giro = self.no(nome), (0.0, 0.0, 0.0, 1.0)
        while indice is not None:
            giro = vezes(self.json["nodes"][indice].get("rotation", (0.0, 0.0, 0.0, 1.0)), giro)
            indice = pais.get(indice)
        return giro

    # --- animações ---
    def clipe(self, nome):
        return next(a for a in self.json["animations"] if a["name"] == nome)

    def canal(self, clipe, osso, caminho):
        alvo = {"node": self.no(osso), "path": caminho}
        return next(c for c in clipe["channels"] if c["target"] == alvo)


# --- quaternions (x, y, z, w) ---
def vezes(a, b):
    ax, ay, az, aw = a
    bx, by, bz, bw = b
    return (aw * bx + ax * bw + ay * bz - az * by, aw * by - ax * bz + ay * bw + az * bx, aw * bz + ax * by - ay * bx + az * bw, aw * bw - ax * bx - ay * by - az * bz)


def inverso(q):
    return (-q[0], -q[1], -q[2], q[3])


def girar(q, v):
    return vezes(vezes(q, (*v, 0.0)), inverso(q))[:3]


def em_torno(eixo, graus):
    metade = math.radians(graus) / 2
    norma = math.sqrt(sum(c * c for c in eixo))
    return (*(c / norma * math.sin(metade) for c in eixo), math.cos(metade))
