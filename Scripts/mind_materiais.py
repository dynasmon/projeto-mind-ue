"""Materiais-mestre da praça: um para cada shader da Godot. As contas estão em Shaders/*.ush; aqui ficam só as ligações.

Os valores padrão dos parâmetros vêm de Dados/shaders.json e os de cada instância, de Dados/materiais.json.
"""
import math

import unreal

from mind_comum import MATERIAIS, abrir_ou_criar, atual, carregar, dados, gravar, linear, marca, pascal, textura

mel = unreal.MaterialEditingLibrary
SHADERS = {caminho.split("/")[-1][: -len(".gdshader")]: valores for caminho, valores in dados("shaders.json").items()}
# parâmetros do StandardMaterial3D usados na praça, com o valor padrão da Godot
SHADERS["standard"] = {
    "albedo_color": {"tipo": "vec4", "cor": True, "padrao": [1.0, 1.0, 1.0, 1.0]},
    "albedo_texture": {"tipo": "sampler2D", "cor": True, "padrao": None},
    "normal_texture": {"tipo": "sampler2D", "cor": False, "padrao": None},
    "metallic": {"tipo": "float", "cor": False, "padrao": 0.0},
    "metallic_specular": {"tipo": "float", "cor": False, "padrao": 0.5},
    "roughness": {"tipo": "float", "cor": False, "padrao": 1.0},
}
COLECAO = f"{MATERIAIS}/MPC_World"
# globais dos shaders (project.godot): água no chão, chuva, relâmpago e relógio das nuvens
GLOBAIS = {"Wetness": 0.85, "Rain": 0.8, "Flash": 0.0, "SkyTime": 0.0}


def _estrutura(classe, **campos):
    valor = classe()
    for chave, conteudo in campos.items():
        valor.set_editor_property(chave, conteudo)
    return valor


class Saida:
    """Uma saída de um nó do grafo."""

    def __init__(self, no, nome=""):
        self.no, self.nome = no, nome

    def __getitem__(self, nome):
        return Saida(self.no, nome)


class Grafo:
    """Descreve um material como dados e só depois o constrói, para não refazer o que não mudou."""

    def __init__(self, nome, shader, texturas=None, usos=("NANITE",), **propriedades):
        self.nome, self.uniforms, self.texturas, self.usos, self.propriedades = nome, SHADERS[shader], texturas or {}, usos, propriedades
        self.nos, self.fios, self.raiz = [], [], []

    def no(self, classe, _liga=None, **propriedades):
        self.nos.append((classe, propriedades))
        saida = Saida(len(self.nos) - 1)
        for entrada, origem in (_liga or {}).items():
            self.fios.append((origem.no, origem.nome, saida.no, entrada))
        return saida

    # --- entradas ---
    def posicao(self):
        return self.no("WorldPosition")

    def tempo(self):
        return self.no("Time")

    def uv(self):
        return self.no("TextureCoordinate")

    def valor(self, numero):
        return self.no("Constant", r=numero) if isinstance(numero, float) else self.no("Constant3Vector", constant=("cor", tuple(numero)))

    def canais(self, origem, quais):
        return self.no("ComponentMask", {"": origem}, **{canal: canal in quais for canal in "rgba"})

    def global_(self, nome):
        return self.no("CollectionParameter", collection=("asset", COLECAO), parameter_name=nome)

    def parametro(self, chave, por_peca=None):
        """Parâmetro com o nome e o valor padrão do uniform da Godot. `por_peca`: posição nos dados próprios de cada ator."""
        uniform = self.uniforms[chave]
        padrao = uniform["padrao"]
        extra = {} if por_peca is None else {"use_custom_primitive_data": True, "primitive_data_index": por_peca}
        if uniform["tipo"] in ("float", "bool"):
            return self.no("ScalarParameter", parameter_name=pascal(chave), default_value=float(padrao), **extra)
        cor = linear(padrao).to_tuple() if uniform["cor"] else tuple((padrao + [0.0, 0.0])[:4])
        vetor = self.no("VectorParameter", parameter_name=pascal(chave), default_value=("cor", cor), **extra)
        return self.canais(vetor, "rg") if uniform["tipo"] == "vec2" else vetor

    def amostra(self, chave, uv=None, dx=None, dy=None):
        """Leitura de uma textura do material. A imagem padrão é só um exemplo; cada instância põe a sua."""
        arquivo, amostrador = self.texturas[chave]
        liga = {"UVs": uv} if uv else {}
        extra = {}
        if dx:
            liga.update({"DDX(UVs)": dx, "DDY(UVs)": dy})
            extra["mip_value_mode"] = unreal.TextureMipValueMode.TMVM_DERIVATIVE
        return self.no("TextureSampleParameter2D", liga, parameter_name=pascal(chave), texture=("asset", textura(arquivo)),
                       sampler_type=getattr(unreal.MaterialSamplerType, "SAMPLERTYPE_" + amostrador), **extra)

    def codigo(self, arquivo, funcao, tamanho, entradas, saidas=None):
        """Chama uma função de Shaders/<arquivo>: as entradas e as saídas entram na ordem em que estão aqui."""
        saidas = saidas or {}
        return self.no("Custom", entradas, description=funcao, include_file_paths=[f"/Project/{arquivo}"], output_type=("tipo", tamanho),
                       code=f"return {funcao}({', '.join([*entradas, *saidas])});", inputs=("entradas", tuple(entradas)), additional_outputs=("saidas", tuple(saidas.items())))

    # --- saídas ---
    def superficie(self, **entradas):
        nomes = {"EmissiveColor": "Emissive Color"}
        material = self.no("SubstrateShadingModels", {nomes.get(k, k): v for k, v in entradas.items()})
        self.liga(material, "FRONT_MATERIAL")

    def aceso(self, cor):
        self.liga(self.no("SubstrateUnlitBSDF", {"EmissiveColor": cor}), "FRONT_MATERIAL")

    def liga(self, origem, propriedade):
        self.raiz.append((origem.no, origem.nome, propriedade))

    # --- construção ---
    def _converter(self, valor):
        if not isinstance(valor, tuple):
            return valor
        tipo, conteudo = valor
        largura = {1: "CMOT_FLOAT1", 2: "CMOT_FLOAT2", 3: "CMOT_FLOAT3", 4: "CMOT_FLOAT4"}
        if tipo == "cor":
            return unreal.LinearColor(*conteudo)
        if tipo == "asset":
            return carregar(conteudo)
        if tipo == "tipo":
            return getattr(unreal.CustomMaterialOutputType, largura[conteudo])
        if tipo == "entradas":
            return [_estrutura(unreal.CustomInput, input_name=nome) for nome in conteudo]
        return [_estrutura(unreal.CustomOutput, output_name=nome, output_type=getattr(unreal.CustomMaterialOutputType, largura[n])) for nome, n in conteudo]

    def construir(self):
        caminho = f"{MATERIAIS}/{self.nome}"
        assinatura = marca(self.nos, self.fios, self.raiz, self.usos, self.propriedades)
        if atual(caminho, assinatura):
            return False
        material = abrir_ou_criar(caminho, unreal.Material, unreal.MaterialFactoryNew())
        mel.delete_all_material_expressions(material)
        for chave, valor in self.propriedades.items():
            material.set_editor_property(chave, valor)
        nos = []
        for indice, (classe, propriedades) in enumerate(self.nos):
            no = mel.create_material_expression(material, getattr(unreal, "MaterialExpression" + classe), -1600 + 260 * (indice // 8), 220 * (indice % 8))
            for chave, valor in propriedades.items():
                no.set_editor_property(chave, self._converter(valor))
            nos.append(no)
        # "return" é a primeira saída do nó Custom, que só ganha nome quando há outras
        for origem, saida, destino, entrada in self.fios:
            if not mel.connect_material_expressions(nos[origem], saida.replace("return", ""), nos[destino], entrada):
                raise RuntimeError(f"{self.nome}: não ligou {self.nos[origem][0]}.{saida} em {self.nos[destino][0]}.{entrada} {mel.get_material_expression_input_names(nos[destino])}")
        for origem, saida, propriedade in self.raiz:
            if not mel.connect_material_property(nos[origem], saida.replace("return", ""), getattr(unreal.MaterialProperty, "MP_" + propriedade)):
                raise RuntimeError(f"{self.nome}: não ligou {self.nos[origem][0]}.{saida} em {propriedade}")
        for uso in self.usos:
            mel.set_material_usage(material, getattr(unreal.MaterialUsage, "MATUSAGE_" + uso))
        mel.recompile_material(material)
        gravar(material, assinatura)
        return True


def colecao():
    """Os valores que mudam a praça inteira de uma vez: água, chuva, relâmpago e relógio do céu."""
    assinatura = marca(GLOBAIS)
    if atual(COLECAO, assinatura):
        return
    asset = abrir_ou_criar(COLECAO, unreal.MaterialParameterCollection, unreal.MaterialParameterCollectionFactoryNew())
    existentes = {str(p.get_editor_property("parameter_name")): p for p in asset.get_editor_property("scalar_parameters")}
    lista = []
    for nome, valor in GLOBAIS.items():
        parametro = existentes.get(nome) or unreal.CollectionScalarParameter()
        parametro.set_editor_property("parameter_name", nome)
        parametro.set_editor_property("default_value", valor)
        lista.append(parametro)
    asset.set_editor_property("scalar_parameters", lista)
    gravar(asset, assinatura)


def cenario():
    g = Grafo("M_Surface", "env_pbr", {"albedo_tex": ("stone_wall_diff", "COLOR"), "normal_tex": ("stone_wall_nor", "NORMAL"), "arm_tex": ("stone_wall_arm", "MASKS"), "noise_tex": ("noise", "LINEAR_COLOR")})
    uv = g.no("Multiply", {"A": g.uv(), "B": g.parametro("uv_scale")})
    posicao = g.posicao()
    ruido = g.codigo("MindSurface.ush", "MindSurfaceNoiseUv", 4, {"WorldPosition": posicao})
    s = g.codigo("MindSurface.ush", "MindSurface", 3, {
        "Albedo": g.amostra("albedo_tex", uv)["RGB"], "Arm": g.amostra("arm_tex", uv)["RGB"], "NormalMap": g.amostra("normal_tex", uv)["RGB"],
        "Macro": g.amostra("noise_tex", g.canais(ruido, "rg"))["RGBA"], "Streak": g.amostra("noise_tex", g.canais(ruido, "ba"))["A"],
        "VertexColor": g.no("VertexColor"), "VertexNormal": g.no("VertexNormalWS"), "WorldPosition": posicao,
        "Tint": g.parametro("tint"), "Desaturate": g.parametro("desaturate"), "NormalStrength": g.parametro("normal_strength"), "RoughMul": g.parametro("rough_mul"),
        "MetalMul": g.parametro("metal_mul"), "VertexAo": g.parametro("vertex_ao"), "EdgeWear": g.parametro("edge_wear"), "Grime": g.parametro("grime"),
        "Porosity": g.parametro("porosity"), "WetRough": g.parametro("wet_rough"), "Wetness": g.global_("Wetness"),
    }, {"Normal": 3, "Metallic": 1, "Specular": 1, "Roughness": 1, "Occlusion": 1})
    g.superficie(BaseColor=s["return"], Metallic=s["Metallic"], Specular=s["Specular"], Roughness=s["Roughness"], Normal=s["Normal"])
    g.liga(s["Occlusion"], "AMBIENT_OCCLUSION")
    return g


def chao():
    g = Grafo("M_Ground", "ground", {"albedo_tex": ("cobble_diff", "COLOR"), "normal_tex": ("cobble_nor", "NORMAL"), "arm_tex": ("cobble_arm", "MASKS"), "height_tex": ("cobble_disp", "LINEAR_COLOR"),
                                     "noise_tex": ("noise", "LINEAR_COLOR"), "ripple_tex": ("ripples", "LINEAR_COLOR")}, tangent_space_normal=False)
    posicao, tempo, lado, mosaico, chuva = g.posicao(), g.tempo(), g.parametro("tile_m"), g.parametro("medallion"), g.global_("Rain")

    def plano(escala, x=0.0, y=0.0, por_segundo=0.0):
        """UV em metros do mundo, igual aos `p * escala + deslocamento` do shader."""
        return g.no("Custom", {"WorldPosition": posicao, "Time": tempo}, description="UV no plano do chão", include_file_paths=["/Project/MindCommon.ush"], output_type=("tipo", 2),
                    code=f"return MindMeters(WorldPosition).xz * {escala} + float2({x}, {y}) + Time * {por_segundo};", inputs=("entradas", ("WorldPosition", "Time")))

    # a emenda do mosaico não pode mudar o nível de detalhe da textura: as derivadas vêm da UV reta
    uv = g.codigo("MindGround.ush", "MindGroundUv", 2, {"WorldPosition": posicao, "TileM": lado, "Medallion": mosaico})
    reta = g.no("Custom", {"WorldPosition": posicao, "TileM": lado}, description="UV reta", include_file_paths=["/Project/MindCommon.ush"], output_type=("tipo", 2),
                code="return MindMeters(WorldPosition).xz / TileM;", inputs=("entradas", ("WorldPosition", "TileM")))
    derivadas = {"dx": g.no("DDX", {"Value": reta}), "dy": g.no("DDY", {"Value": reta})}
    s = g.codigo("MindGround.ush", "MindGround", 3, {
        "Albedo": g.amostra("albedo_tex", uv, **derivadas)["RGB"], "Arm": g.amostra("arm_tex", uv, **derivadas)["RGB"], "Height": g.amostra("height_tex", uv, **derivadas)["R"],
        "NormalMap": g.amostra("normal_tex", uv, **derivadas)["RGB"],
        "Wide": g.amostra("noise_tex", plano(0.021))["RGBA"], "Fine": g.amostra("noise_tex", plano(0.083, 0.37, 0.37))["RGBA"], "Waves": g.amostra("noise_tex", plano(0.16, por_segundo=0.012))["RGBA"],
        "DropA": g.amostra("ripple_tex", plano(0.42))["RGBA"], "DropB": g.amostra("ripple_tex", plano(0.55, 0.55, 0.3))["RGBA"], "DropC": g.amostra("ripple_tex", plano(0.36, 0.23, 0.71))["RGBA"],
        "WorldPosition": posicao, "CameraPosition": g.no("CameraPositionWS"), "Time": tempo, "Tint": g.parametro("tint"), "PuddleLevel": g.parametro("puddle_level"),
        "NormalStrength": g.parametro("normal_strength"), "Medallion": mosaico, "Wetness": g.global_("Wetness"), "Rain": chuva,
    }, {"Normal": 3, "Specular": 1, "Roughness": 1, "Occlusion": 1})
    g.superficie(BaseColor=s["return"], Metallic=g.valor(0.0), Specular=s["Specular"], Roughness=s["Roughness"], Normal=s["Normal"])
    g.liga(s["Occlusion"], "AMBIENT_OCCLUSION")
    return g


def vitral():
    g = Grafo("M_StainedGlass", "stained_glass", {"tex": ("rose_glass", "COLOR"), "noise_tex": ("noise", "LINEAR_COLOR")}, two_sided=True)
    entradas = {"WorldPosition": g.posicao(), "Time": g.tempo()}
    comum = dict(include_file_paths=["/Project/MindCommon.ush"], output_type=("tipo", 2), inputs=("entradas", tuple(entradas)))
    lento = g.no("Custom", entradas, description="Ruído que anda", code="return MindMeters(WorldPosition).xy * 0.045 + Time * float2(0.010, 0.016);", **comum)
    fixo = g.no("Custom", entradas, description="Ruído parado", code="return MindMeters(WorldPosition).xy * 0.11;", **comum)
    s = g.codigo("MindGlass.ush", "MindStainedGlass", 3, {
        "Glass": g.amostra("tex", g.uv())["RGBA"], "NoiseSlow": g.amostra("noise_tex", lento)["R"], "NoiseFixed": g.amostra("noise_tex", fixo)["G"],
        "Energy": g.parametro("energy"), "Flicker": g.parametro("flicker"), "Flash": g.global_("Flash"),
    }, {"BaseColor": 3, "Metallic": 1, "Specular": 1, "Roughness": 1})
    g.superficie(BaseColor=s["BaseColor"], Metallic=s["Metallic"], Specular=s["Specular"], Roughness=s["Roughness"], EmissiveColor=s["return"])
    return g


def janela():
    g = Grafo("M_Window", "window")

    def local(posicao):
        return g.no("TransformPosition", {"": posicao}, transform_source_type=unreal.MaterialPositionTransformSource.TRANSFORMPOSSOURCE_WORLD, transform_type=unreal.MaterialPositionTransformSource.TRANSFORMPOSSOURCE_LOCAL)

    s = g.codigo("MindGlass.ush", "MindWindow", 3, {
        "LocalPosition": local(g.posicao()), "LocalCamera": local(g.no("CameraPositionWS")),
        "LocalNormal": g.no("Transform", {"": g.no("VertexNormalWS")}, transform_source_type=unreal.MaterialVectorCoordTransformSource.TRANSFORMSOURCE_WORLD, transform_type=unreal.MaterialVectorCoordTransform.TRANSFORM_LOCAL),
        "Room": g.parametro("room"), "LitChance": g.parametro("lit_chance"), "Energy": g.parametro("energy"), "Seed": g.parametro("seed"),
        "WarmA": g.parametro("warm_a"), "WarmB": g.parametro("warm_b"), "Cold": g.parametro("cold"),
    })
    g.superficie(BaseColor=g.valor((0.015, 0.018, 0.022)), Metallic=g.valor(0.0), Specular=g.valor(0.98), Roughness=g.valor(0.07), EmissiveColor=s["return"])
    return g


def luminaria():
    g = Grafo("M_LampGlass", "lamp_glass", two_sided=True)
    # cor e força vêm de cada ator: um material serve a todas as luminárias
    s = g.codigo("MindGlass.ush", "MindLampGlass", 3, {
        "Normal": g.no("PixelNormalWS"), "ToCamera": g.no("CameraVectorWS"), "FrontFace": g.no("TwoSidedSign"),
        "LampColor": g.parametro("lamp_color", 0), "LampPower": g.parametro("lamp_power", 4), "Energy": g.parametro("energy"), "IsBulb": g.parametro("is_bulb"),
    }, {"BaseColor": 3})
    g.superficie(BaseColor=s["BaseColor"], Metallic=g.valor(0.0), Specular=g.valor(0.5), Roughness=g.valor(0.25), EmissiveColor=s["return"])
    return g


def brasas():
    g = Grafo("M_Coals", "coals", {"noise_tex": ("noise", "LINEAR_COLOR")})
    uv = g.codigo("MindFire.ush", "MindCoalsUv", 4, {"WorldPosition": g.posicao(), "Time": g.tempo()})
    s = g.codigo("MindFire.ush", "MindCoals", 3, {"NoiseA": g.amostra("noise_tex", g.canais(uv, "rg"))["R"], "NoiseB": g.amostra("noise_tex", g.canais(uv, "ba"))["G"]})
    g.superficie(BaseColor=g.valor((0.03, 0.02, 0.02)), Metallic=g.valor(0.0), Specular=g.valor(0.5), Roughness=g.valor(1.0), EmissiveColor=s["return"])
    return g


def chama():
    g = Grafo("M_Flame", "flame", {"noise_tex": ("noise", "LINEAR_COLOR")}, usos=(), blend_mode=unreal.BlendMode.BLEND_ADDITIVE, two_sided=True)
    uv, semente = g.uv(), g.parametro("seed", 0)
    pivo = g.no("TransformPosition", {"": g.valor((0.0, 0.0, 0.0))}, transform_source_type=unreal.MaterialPositionTransformSource.TRANSFORMPOSSOURCE_LOCAL, transform_type=unreal.MaterialPositionTransformSource.TRANSFORMPOSSOURCE_WORLD)
    posicao = g.no("WorldPosition", world_position_shader_offset=unreal.WorldPositionIncludedOffsets.WPT_EXCLUDE_ALL_SHADER_OFFSETS)
    giro = g.codigo("MindFire.ush", "MindFlameOffset", 3, {"Uv": uv, "Pivot": pivo, "CameraPosition": g.no("CameraPositionWS"), "WorldPosition": posicao, "Size": g.parametro("size")})
    ruido = g.codigo("MindFire.ush", "MindFlameNoiseUv", 4, {"Uv": uv, "Time": g.tempo(), "Seed": semente})
    s = g.codigo("MindFire.ush", "MindFlame", 3, {
        "Uv": uv, "NoiseWide": g.amostra("noise_tex", g.canais(ruido, "rg"))["R"], "NoiseFine": g.amostra("noise_tex", g.canais(ruido, "ba"))["G"], "Energy": g.parametro("energy"),
    }, {"Opacity": 1})
    g.aceso(g.no("Multiply", {"A": s["return"], "B": s["Opacity"]}))
    g.liga(giro["return"], "WORLD_POSITION_OFFSET")
    return g


def feixe():
    g = Grafo("M_LightCone", "light_cone", {"noise_tex": ("noise", "LINEAR_COLOR")}, usos=(), blend_mode=unreal.BlendMode.BLEND_ADDITIVE, two_sided=True)
    uv = g.codigo("MindFire.ush", "MindLightConeUv", 2, {"WorldPosition": g.posicao(), "Time": g.tempo()})
    s = g.codigo("MindFire.ush", "MindLightCone", 1, {
        "Uv": g.uv(), "Normal": g.no("PixelNormalWS"), "ToCamera": g.no("CameraVectorWS"), "Noise": g.amostra("noise_tex", uv)["R"], "Strength": g.parametro("strength")})
    g.aceso(g.no("Multiply", {"A": g.parametro("color", 0), "B": s["return"]}))
    return g


def ceu():
    ambiente = dados("ambiente.json")
    g = Grafo("M_Sky", "sky", {"noise_tex": ("noise", "LINEAR_COLOR")}, usos=(), is_sky=True, two_sided=True)
    lua = g.parametro("moon_dir")
    direcao = g.no("Multiply", {"A": g.no("CameraVectorWS"), "B": g.valor(-1.0)})
    detalhe = g.codigo("MindSky.ush", "MindSkyDetailUv", 4, {"ViewDirection": direcao, "MoonDirection": lua})
    nuvens = [g.amostra("noise_tex", g.codigo("MindSky.ush", "MindSkyCloudUv", 2, {"ViewDirection": direcao, "SkyTime": g.global_("SkyTime"), "Layer": g.valor(float(camada))})) for camada in range(3)]
    s = g.codigo("MindSky.ush", "MindSky", 3, {
        "ViewDirection": direcao, "Crater": g.amostra("noise_tex", g.canais(detalhe, "rg"))["R"], "Star": g.amostra("noise_tex", g.canais(detalhe, "ba"))["A"],
        "CloudA": nuvens[0]["R"], "CloudB": nuvens[1]["G"], "CloudC": nuvens[2]["A"], "MoonDirection": lua, "MoonColor": g.parametro("moon_color"),
        "Zenith": g.parametro("zenith"), "Horizon": g.parametro("horizon"), "City": g.parametro("city"), "Cover": g.parametro("cover"), "Energy": g.parametro("energy"), "Flash": g.global_("Flash"),
    })
    # a luz do céu é capturada deste mesmo material: na captura entra também a cor ambiente fixa do original
    fixa = g.no("VectorParameter", parameter_name="AmbientColor", default_value=("cor", linear(ambiente["ambient_light_color"]).to_tuple()))
    forca = g.no("ScalarParameter", parameter_name="AmbientEnergy", default_value=ambiente["ambient_light_energy"])
    parte = g.no("ScalarParameter", parameter_name="SkyContribution", default_value=ambiente["ambient_light_sky_contribution"])
    # na Godot só uma parte da neblina constante cobre o céu; aqui a neblina volumétrica soma as duas, então o céu compensa o que ela tira a mais
    volumetrica, constante = ambiente["volumetric_fog_density"] * ambiente["volumetric_fog_length"], ambiente["fog_density"] * ambiente["volumetric_fog_length"]
    visto = g.no("ScalarParameter", parameter_name="ThroughFog", default_value=(1 - ambiente["fog_sky_affect"]) * math.exp(-volumetrica) / math.exp(-volumetrica - constante))
    entradas = {"Sky": s["return"], "AmbientColor": fixa, "AmbientEnergy": forca, "SkyContribution": parte, "ThroughFog": visto}
    g.aceso(g.no("Custom", entradas, description="Luz ambiente na captura do céu", output_type=("tipo", 3), inputs=("entradas", tuple(entradas)),
                 code="return ResolvedView.RealTimeReflectionCapture > 0.0 ? lerp(AmbientColor, Sky, SkyContribution) * AmbientEnergy : Sky * ThroughFog;"))
    return g


def horizonte():
    g = Grafo("M_Skyline", "skyline")
    base = g.parametro("base")
    s = g.codigo("MindSky.ush", "MindSkyline", 3, {
        "WorldPosition": g.posicao(), "VertexNormal": g.no("VertexNormalWS"), "Base": base, "Warm": g.parametro("warm"), "Cold": g.parametro("cold"), "Energy": g.parametro("energy"), "Lit": g.parametro("lit")})
    g.superficie(BaseColor=base, Metallic=g.valor(0.0), Specular=g.valor(0.0), Roughness=g.valor(1.0), EmissiveColor=s["return"])
    return g


def _especular(g):
    # F0 da Godot: 0,16 s²; da Unreal: 0,08 s
    return g.no("Custom", {"Specular": g.parametro("metallic_specular")}, description="Especular da Godot", include_file_paths=["/Project/MindCommon.ush"], output_type=("tipo", 1),
                code="return MindSpecular(Specular);", inputs=("entradas", ("Specular",)))


def liso():
    g = Grafo("M_Plain", "standard")
    g.superficie(BaseColor=g.parametro("albedo_color"), Metallic=g.parametro("metallic"), Specular=_especular(g), Roughness=g.parametro("roughness"))
    return g


def recorte():
    aparelho = "pp_exterior_aircon_unit_rusted_02"
    g = Grafo("M_Cutout", "standard", {"albedo_texture": (f"{aparelho}_diff", "COLOR"), "normal_texture": (f"{aparelho}_nor", "NORMAL")}, blend_mode=unreal.BlendMode.BLEND_MASKED, two_sided=True, opacity_mask_clip_value=0.5)
    cor = g.amostra("albedo_texture", g.uv())
    g.superficie(BaseColor=g.no("Multiply", {"A": cor["RGB"], "B": g.parametro("albedo_color")}), Metallic=g.parametro("metallic"), Specular=_especular(g), Roughness=g.parametro("roughness"), Normal=g.amostra("normal_texture", g.uv())["RGB"])
    g.liga(cor["A"], "OPACITY_MASK")
    return g


def rosacea():
    """A luz que atravessa o vitral: a imagem dele projetada pelo foco LuzRosacea."""
    g = Grafo("M_RoseLight", "stained_glass", {"tex": ("rose_glass", "COLOR")}, usos=(), material_domain=unreal.MaterialDomain.MD_LIGHT_FUNCTION)
    g.liga(g.no("SubstrateLightFunction", {"Color": g.amostra("tex", g.uv())["RGB"]}), "FRONT_MATERIAL")
    return g


MESTRES = {"env_pbr": cenario, "ground": chao, "stained_glass": vitral, "window": janela, "lamp_glass": luminaria, "coals": brasas, "flame": chama, "light_cone": feixe, "sky": ceu, "skyline": horizonte}


def mestre_de(material):
    """Nome do material-mestre de uma entrada de materiais.json."""
    if material["tipo"] == "ShaderMaterial":
        return MESTRES[material["shader"].split("/")[-1][: -len(".gdshader")]]().nome
    return "M_Cutout" if material["parametros"].get("transparency") == 2 else "M_Plain"


def instancia(nome, material):
    """MI_<nome> com só os parâmetros que o original muda."""
    caminho, mestre = f"{MATERIAIS}/MI_{nome}", mestre_de(material)
    uniforms = SHADERS["standard" if material["tipo"] == "StandardMaterial3D" else material["shader"].split("/")[-1][: -len(".gdshader")]]
    valores = {chave: valor for chave, valor in material["parametros"].items() if chave in uniforms}
    assinatura = marca(mestre, valores)
    if atual(caminho, assinatura):
        return False
    asset = abrir_ou_criar(caminho, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    mel.clear_all_material_instance_parameters(asset)
    mel.set_material_instance_parent(asset, carregar(f"{MATERIAIS}/{mestre}"))
    existentes = {str(n) for lista in (mel.get_scalar_parameter_names, mel.get_vector_parameter_names, mel.get_texture_parameter_names) for n in lista(asset)}
    for chave, valor in valores.items():
        uniform, parametro = uniforms[chave], pascal(chave)
        if parametro not in existentes:
            raise RuntimeError(f"MI_{nome}: {mestre} não tem o parâmetro {parametro}")
        if uniform["tipo"] == "sampler2D":
            mel.set_material_instance_texture_parameter_value(asset, parametro, carregar(textura(valor)))
        elif uniform["tipo"] in ("float", "bool"):
            mel.set_material_instance_scalar_parameter_value(asset, parametro, float(valor))
        else:
            mel.set_material_instance_vector_parameter_value(asset, parametro, linear(valor) if uniform["cor"] else unreal.LinearColor(*(valor + [0.0, 0.0])[:4]))
    mel.update_material_instance(asset)
    gravar(asset, assinatura)
    return True
