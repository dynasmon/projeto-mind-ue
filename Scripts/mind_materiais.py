"""Materiais-mestre da praça: um para cada shader da Godot. As contas estão em Shaders/*.ush; aqui ficam só as ligações."""
import math

import unreal

from mind_comum import dados, linear
from mind_grafo import Grafo, shader_de


def _plano(g, posicao, tempo, escala, x=0.0, y=0.0, por_segundo=0.0):
    """UV em metros do mundo, igual aos `p * escala + deslocamento` do shader do chão."""
    return g.no("Custom", {"WorldPosition": posicao, "Time": tempo}, description="UV no plano do chão", include_file_paths=["/Project/MindCommon.ush"], output_type=("tipo", 2),
                code=f"return MindMeters(WorldPosition).xz * {escala} + float2({x}, {y}) + Time * {por_segundo};", inputs=("entradas", ("WorldPosition", "Time")))


def cenario():
    g = Grafo("M_Surface", "env_pbr", {"albedo_tex": ("stone_wall_diff", "COLOR"), "normal_tex": ("stone_wall_nor", "NORMAL"), "arm_tex": ("stone_wall_arm", "MASKS"), "noise_tex": ("noise", "LINEAR_COLOR"), "ripple_tex": ("ripples", "LINEAR_COLOR")})
    uv = g.no("Multiply", {"A": g.uv(), "B": g.parametro("uv_scale")})
    posicao, tempo = g.posicao(), g.tempo()
    escorre = g.codigo("MindSurface.ush", "MindRunUv", 4, {"WorldPosition": posicao, "Time": tempo})
    ruido = g.codigo("MindSurface.ush", "MindSurfaceNoiseUv", 4, {"WorldPosition": posicao})
    s = g.codigo("MindSurface.ush", "MindSurface", 3, {
        "Albedo": g.amostra("albedo_tex", uv)["RGB"], "Arm": g.amostra("arm_tex", uv)["RGB"], "NormalMap": g.amostra("normal_tex", uv)["RGB"],
        "Macro": g.amostra("noise_tex", g.canais(ruido, "rg"))["RGBA"], "Streak": g.amostra("noise_tex", g.canais(ruido, "ba"))["A"],
        "VertexColor": g.no("VertexColor"), "VertexNormal": g.no("VertexNormalWS"), "WorldPosition": posicao,
        "Tint": g.parametro("tint"), "Desaturate": g.parametro("desaturate"), "NormalStrength": g.parametro("normal_strength"), "RoughMul": g.parametro("rough_mul"),
        "MetalMul": g.parametro("metal_mul"), "VertexAo": g.parametro("vertex_ao"), "EdgeWear": g.parametro("edge_wear"), "Grime": g.parametro("grime"),
        "Porosity": g.parametro("porosity"), "WetRough": g.parametro("wet_rough"), "Wetness": g.global_("Wetness"),
        "PoolNoise": g.canais(g.amostra("noise_tex", _plano(g, posicao, tempo, 0.055))["RGB"], "rg"), "RunA": g.amostra("noise_tex", g.canais(escorre, "rg"))["R"], "RunB": g.amostra("noise_tex", g.canais(escorre, "ba"))["R"],
        "DropA": g.amostra("ripple_tex", _plano(g, posicao, tempo, 0.42))["RGBA"], "DropB": g.amostra("ripple_tex", _plano(g, posicao, tempo, 0.55, 0.55, 0.3))["RGBA"],
        "CameraPosition": g.no("CameraPositionWS"), "Time": tempo, "Rain": g.global_("Rain"),
    }, {"Normal": 3, "Metallic": 1, "Specular": 1, "Roughness": 1, "Occlusion": 1})
    g.superficie(BaseColor=s["return"], Metallic=s["Metallic"], Specular=s["Specular"], Roughness=s["Roughness"], Normal=s["Normal"])
    g.liga(s["Occlusion"], "AMBIENT_OCCLUSION")
    return g


def chao():
    # relevo de verdade: 3 cm do fundo da junta à pedra mais alta, com a face média das pedras no nível em que se pisa
    relevo = dict(enable_tessellation=True, displacement_scaling=("estrutura", ("DisplacementScaling", ("magnitude", 3.0), ("center", 0.7))))
    g = Grafo("M_Ground", "ground", {"albedo_tex": ("cobble_diff", "COLOR"), "normal_tex": ("cobble_nor", "NORMAL"), "arm_tex": ("cobble_arm", "MASKS"), "height_tex": ("cobble_disp", "LINEAR_COLOR"),
                                     "noise_tex": ("noise", "LINEAR_COLOR"), "ripple_tex": ("ripples", "LINEAR_COLOR")}, tangent_space_normal=False, **relevo)
    posicao, tempo, lado, mosaico, chuva = g.posicao(), g.tempo(), g.parametro("tile_m"), g.parametro("medallion"), g.global_("Rain")

    def plano(*lugar, **opcoes):
        return _plano(g, posicao, tempo, *lugar, **opcoes)

    # a emenda do mosaico não pode mudar o nível de detalhe da textura: as derivadas vêm da UV reta
    uv = g.codigo("MindGround.ush", "MindGroundUv", 2, {"WorldPosition": posicao, "TileM": lado, "Medallion": mosaico})
    reta = g.no("Custom", {"WorldPosition": posicao, "TileM": lado}, description="UV reta", include_file_paths=["/Project/MindCommon.ush"], output_type=("tipo", 2),
                code="return MindMeters(WorldPosition).xz / TileM;", inputs=("entradas", ("WorldPosition", "TileM")))
    derivadas = {"dx": g.no("DDX", {"Value": reta}), "dy": g.no("DDY", {"Value": reta})}
    camera, poca, molhado = g.no("CameraPositionWS"), g.parametro("puddle_level"), g.global_("Wetness")
    nivel = g.codigo("MindGround.ush", "MindReliefMip", 1, {"WorldPosition": posicao, "CameraPosition": camera, "TileM": lado, "Texels": g.valor(2048.0)})
    zero = g.valor(0.0)
    g.liga(g.codigo("MindGround.ush", "MindGroundRelief", 1, {
        "Height": g.amostra("height_tex", uv, nivel=nivel)["R"], "Wide": g.amostra("noise_tex", plano(0.021), nivel=zero)["RGBA"], "Fine": g.amostra("noise_tex", plano(0.083, 0.37, 0.37), nivel=zero)["RGBA"],
        "WorldPosition": posicao, "TileM": lado, "Medallion": mosaico, "PuddleLevel": poca, "Wetness": molhado}), "DISPLACEMENT")
    s = g.codigo("MindGround.ush", "MindGround", 3, {
        "Albedo": g.amostra("albedo_tex", uv, **derivadas)["RGB"], "Arm": g.amostra("arm_tex", uv, **derivadas)["RGB"], "Height": g.amostra("height_tex", uv, **derivadas)["R"],
        "NormalMap": g.amostra("normal_tex", uv, **derivadas)["RGB"],
        "Wide": g.amostra("noise_tex", plano(0.021))["RGBA"], "Fine": g.amostra("noise_tex", plano(0.083, 0.37, 0.37))["RGBA"], "Waves": g.amostra("noise_tex", plano(0.16, por_segundo=0.012))["RGBA"],
        "DropA": g.amostra("ripple_tex", plano(0.42))["RGBA"], "DropB": g.amostra("ripple_tex", plano(0.55, 0.55, 0.3))["RGBA"], "DropC": g.amostra("ripple_tex", plano(0.36, 0.23, 0.71))["RGBA"],
        "WorldPosition": posicao, "CameraPosition": camera, "Time": tempo, "Tint": g.parametro("tint"), "PuddleLevel": poca,
        "NormalStrength": g.parametro("normal_strength"), "TileM": lado, "Medallion": mosaico, "Wetness": molhado, "Rain": chuva, **{f"Ripple{i}": g.global_(f"Ripple{i}") for i in range(8)},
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
    g = Grafo("M_Plain", "StandardMaterial3D")
    g.superficie(BaseColor=g.parametro("albedo_color"), Metallic=g.parametro("metallic"), Specular=_especular(g), Roughness=g.parametro("roughness"))
    return g


def recorte():
    aparelho = "pp_exterior_aircon_unit_rusted_02"
    g = Grafo("M_Cutout", "StandardMaterial3D", {"albedo_texture": (f"{aparelho}_diff", "COLOR"), "normal_texture": (f"{aparelho}_nor", "NORMAL")}, blend_mode=unreal.BlendMode.BLEND_MASKED, two_sided=True, opacity_mask_clip_value=0.5)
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
        return MESTRES[shader_de(material)]().nome
    return "M_Cutout" if material["parametros"].get("transparency") == 2 else "M_Plain"
