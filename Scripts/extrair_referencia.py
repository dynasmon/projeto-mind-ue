"""Tira do pacote de referência o que os JSON dele não trazem e grava em Dados/.

    python Scripts/extrair_referencia.py <pasta ProjetoMind-Migracao>

  shaders.json       uniforms de cada shader usado, com tipo e valor padrão
  globais.json       valores que todos os shaders leem: água, chuva, relâmpago e relógio do céu (project.godot)
  ambiente.json      céu, neblina, exposição e brilho (scenes/env_night.tres)
  praca_extra.json   propriedades da cena que não estão em praca.json: camadas, sombras, cores das luminárias, sonda
  malhas.json        de cada GLB da praça: triângulos, tamanho, materiais e cor média dos vértices
  personagens.json   herói, armas, bonecos, inimigos, portal e corpos dos feitiços: ossos em repouso, partes e duração dos clipes

Usa só a biblioteca padrão. O Python que vem com a Unreal serve: Engine/Binaries/ThirdParty/Python3/Win64/python.exe
"""
import json
import re
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from mind_glb import Glb

DADOS = Path(__file__).resolve().parent.parent / "Dados"
# o que já está em praca.json, ou não muda o que se vê
JA_NO_JSON = {"transform", "mesh", "shape", "light_color", "light_energy", "light_volumetric_fog_energy", "light_projector", "shadow_enabled",
              "omni_range", "omni_attenuation", "spot_range", "spot_attenuation", "spot_angle"}


# os que já viraram material na Unreal
SHADERS = ("coals", "env_pbr", "flame", "ground", "lamp_glass", "light_cone", "sky", "skyline", "stained_glass", "window",
           "hero_skin", "hero_cloth", "hero_hair", "weapon", "monster", "monster_eye", "dummy")
# modelo: arquivo em godot/assets
MODELOS = {"hero": "hero/hero", "hero_anims": "hero/hero_anims", "hero_magic_anims": "hero/hero_magic_anims", "weapons": "weapons/weapons", "mage_staff": "weapons/mage_staff", "mage_hands": "weapons/mage_hands",
           "dummies": "env/dummies", "portal": "magic/portal", "shapes": "magic/shapes", "hand": "magic/hand",
           **{nome: f"monsters/{nome}" for nome in ("goblin_ladino", "goblin_lanceiro", "goblin_xama", "goblin_anims", "ork_bruto", "ork_berserker", "ork_chefe", "orc_anims")}}

# o material comum da Godot não tem arquivo de shader: os parâmetros usados, com o valor padrão do manual
MATERIAL_COMUM = {
    "albedo_color": {"tipo": "vec4", "cor": True, "padrao": [1.0, 1.0, 1.0, 1.0]},
    "albedo_texture": {"tipo": "sampler2D", "cor": True, "padrao": None},
    "normal_texture": {"tipo": "sampler2D", "cor": False, "padrao": None},
    "metallic": {"tipo": "float", "cor": False, "padrao": 0.0},
    "metallic_specular": {"tipo": "float", "cor": False, "padrao": 0.5},
    "roughness": {"tipo": "float", "cor": False, "padrao": 1.0},
}


def valor(texto):
    """Um valor do formato .tscn/.gdshader em JSON: número, lógico, texto ou lista de números."""
    texto = texto.strip()
    if texto in ("true", "false", "null"):
        return json.loads(texto)
    if texto.startswith('"'):
        return json.loads(texto)
    if texto.startswith("&"):
        return json.loads(texto[1:])
    chamada = re.fullmatch(r"(\w+)\((.*)\)", texto, re.S)
    if chamada:
        if chamada[1] in ("ExtResource", "SubResource"):
            return {chamada[1]: json.loads(chamada[2])}
        numeros = [float(n) for n in chamada[2].split(",")]
        tamanho = re.fullmatch(r"vec(\d)", chamada[1])
        return numeros * int(tamanho[1]) if tamanho and len(numeros) == 1 else numeros
    return float(texto)


def blocos(caminho):
    """Divide um .tscn/.tres em (cabeçalho, propriedades)."""
    atual, saida = None, []
    for linha in caminho.read_text(encoding="utf-8").splitlines():
        if linha.startswith("["):
            tipo = re.match(r"\[(\w+)", linha)[1]
            campos = {k: json.loads(v) for k, v in re.findall(r'(\w+)=("(?:[^"\\]|\\.)*")', linha)}
            atual = (tipo, campos, {})
            saida.append(atual)
        elif atual and " = " in linha:
            chave, texto = linha.split(" = ", 1)
            try:
                atual[2][chave] = valor(texto)
            except (ValueError, json.JSONDecodeError):
                atual[2][chave] = {"texto": texto}
    return saida


def shaders(raiz):
    saida = {"StandardMaterial3D": MATERIAL_COMUM}
    for nome in SHADERS:
        texto = (raiz / f"godot/shaders/{nome}.gdshader").read_text(encoding="utf-8")
        uniforms = {}
        for tipo, chave, dicas, padrao in re.findall(r"^(?:instance )?uniform (\w+) (\w+)\s*(?::\s*([^=;]+?))?\s*(?:=\s*([^;]+))?;", texto, re.M):
            uniforms[chave] = {"tipo": tipo, "cor": "source_color" in dicas, "padrao": valor(padrao) if padrao else None}
        saida[f"res://shaders/{nome}.gdshader"] = uniforms
    return saida


def globais(raiz):
    texto = (raiz / "godot/project.godot").read_text(encoding="utf-8").split("[shader_globals]")[1].split("\n[")[0]
    return {chave: json.loads(conteudo)["value"] for chave, conteudo in re.findall(r"^(\w+)=(\{.*?^\})", texto, re.M | re.S)}


def ambiente(raiz):
    recursos = blocos(raiz / "godot/scenes/env_night.tres")
    return {k: v for tipo, _, valores in recursos if tipo == "resource" for k, v in valores.items() if k != "sky"}


def praca_extra(raiz):
    recursos = blocos(raiz / "godot/scenes/world.tscn")
    materiais = {c["id"]: v for tipo, c, v in recursos if tipo == "sub_resource" and c.get("type") == "ShaderMaterial"}
    malhas = {c["id"]: v for tipo, c, v in recursos if tipo == "sub_resource" and c.get("type", "").endswith("Mesh")}
    saida = {}
    for tipo, campos, valores in recursos:
        if tipo != "node" or "parent" not in campos:
            continue
        nome = campos["name"] if campos["parent"] == "." else f'{campos["parent"]}/{campos["name"]}'
        extra = {k: v for k, v in valores.items() if k not in JA_NO_JSON and not k.startswith("metadata/") and not isinstance(v, dict)}
        # parâmetros do material exclusivo desta peça: cor do feixe, semente da chama
        dono = valores.get("material_override") or malhas.get((valores.get("mesh") or {}).get("SubResource"), {}).get("material")
        for chave, conteudo in materiais.get((dono or {}).get("SubResource"), {}).items():
            if chave.startswith("shader_parameter/") and conteudo is not None and not isinstance(conteudo, dict):
                extra[chave] = conteudo
        if extra:
            saida[nome] = extra
    return saida


def malha(caminho):
    dados = caminho.read_bytes()
    tamanho = struct.unpack_from("<I", dados, 12)[0]
    gltf = json.loads(dados[20:20 + tamanho])
    binario = 20 + tamanho + 8

    def leitor(indice):
        acesso = gltf["accessors"][indice]
        vista = gltf["bufferViews"][acesso["bufferView"]]
        n = {"SCALAR": 1, "VEC2": 2, "VEC3": 3, "VEC4": 4}[acesso["type"]]
        letra, bytes_ = {5121: ("B", 1), 5123: ("H", 2), 5125: ("I", 4), 5126: ("f", 4)}[acesso["componentType"]]
        inicio = binario + vista.get("byteOffset", 0) + acesso.get("byteOffset", 0)
        passo = vista.get("byteStride", n * bytes_)
        escala = {"B": 255.0, "H": 65535.0}.get(letra, 1.0) if acesso.get("normalized") else 1.0
        return [[c / escala for c in struct.unpack_from(f"<{n}{letra}", dados, inicio + i * passo)] for i in range(acesso["count"])]

    assert len(gltf["meshes"]) == 1, f"{caminho.name}: mais de uma malha"
    assert not any({"rotation", "scale", "translation", "matrix"} & no.keys() for no in gltf["nodes"]), f"{caminho.name}: há nó com transformação"
    triangulos, menor, maior, materiais, uvs, cor, vertices = 0, [1e9] * 3, [-1e9] * 3, [], 0, [0.0, 0.0, 0.0], 0
    for parte in gltf["meshes"][0]["primitives"]:
        atributos = parte["attributes"]
        posicao = gltf["accessors"][atributos["POSITION"]]
        triangulos += gltf["accessors"][parte["indices"]]["count"] // 3
        menor = [min(a, b) for a, b in zip(menor, posicao["min"])]
        maior = [max(a, b) for a, b in zip(maior, posicao["max"])]
        materiais.append(gltf["materials"][parte["material"]]["name"])
        uvs = max(uvs, sum(a.startswith("TEXCOORD_") for a in atributos))
        if "COLOR_0" in atributos:
            # média por canto de triângulo: não depende de como cada motor junta vértices iguais
            cores = leitor(atributos["COLOR_0"])
            for (i,) in leitor(parte["indices"]):
                for eixo in range(3):
                    cor[eixo] += cores[int(i)][eixo]
                vertices += 1
    return {"triangulos": triangulos, "min_m": menor, "max_m": maior, "materiais": materiais, "uvs": uvs,
            "cor_media": [round(c / vertices, 5) for c in cor] if vertices else None}


def modelo(caminho):
    """Partes, ossos e clipes de um GLB. Posições em metros, nos eixos da Godot."""
    glb = Glb(caminho)
    nos = glb.json["nodes"]
    pais = {filho: no["name"] for no in nos for filho in no.get("children", [])}
    partes = {}
    for no in nos:
        if "mesh" not in no:
            continue
        primitivas = glb.json["meshes"][no["mesh"]]["primitives"]
        limites = [glb.json["accessors"][parte["attributes"]["POSITION"]] for parte in primitivas]
        partes[no["name"]] = {"triangulos": sum(glb.json["accessors"][parte["indices"]]["count"] // 3 for parte in primitivas),
                              "min_m": [min(a["min"][i] for a in limites) for i in range(3)], "max_m": [max(a["max"][i] for a in limites) for i in range(3)],
                              "materiais": [glb.json["materials"][parte["material"]]["name"] for parte in primitivas if "material" in parte]}
    ossos = {nos[i]["name"]: {"pai": pais.get(i), "posicao_m": nos[i].get("translation", [0.0] * 3), "giro": nos[i].get("rotation", [0.0, 0.0, 0.0, 1.0])} for pele in glb.json.get("skins", []) for i in pele["joints"]}
    clipes = {a["name"]: round(max(glb.json["accessors"][s["input"]]["max"][0] for s in a["samplers"]), 6) for a in glb.json.get("animations", [])}
    return {"partes": partes, "ossos": ossos, "clipes": clipes}


def gravar(nome, dados):
    with open(DADOS / nome, "w", encoding="utf-8", newline="\n") as arquivo:
        json.dump(dados, arquivo, ensure_ascii=False, indent=1, sort_keys=True)
        arquivo.write("\n")
    print(f"{nome}: {len(dados)} entradas")


if __name__ == "__main__":
    pacote = Path(sys.argv[1])
    gravar("shaders.json", shaders(pacote))
    gravar("globais.json", globais(pacote))
    gravar("ambiente.json", ambiente(pacote))
    gravar("praca_extra.json", praca_extra(pacote))
    gravar("malhas.json", {g.stem: malha(g) for g in sorted((pacote / "malhas_praca").glob("*.glb"))})
    gravar("personagens.json", {nome: modelo(pacote / f"godot/assets/{arquivo}.glb") for nome, arquivo in MODELOS.items()})
