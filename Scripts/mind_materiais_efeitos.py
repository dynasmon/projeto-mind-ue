"""Materiais dos efeitos do combate e da chuva. As contas estão em Shaders/MindFx.ush e MindRain.ush; o que muda de um efeito para outro, em Scripts/importar_efeitos.py."""
import unreal

from mind_comum import EFEITOS
from mind_grafo import Grafo

PASTA = f"{EFEITOS}/Materials"
SOMA = dict(blend_mode=unreal.BlendMode.BLEND_ADDITIVE, two_sided=True)
COBRE = dict(blend_mode=unreal.BlendMode.BLEND_TRANSLUCENT, two_sided=True)
RUIDO = {"noise_tex": ("fx/noise", "LINEAR_COLOR")}
# posição nos dados próprios de cada peça, a mesma de Fx/MindFx.h
COR, RELOGIO, FORMA = 0, 4, 8


def _material(nome, texturas=None, usos=(), **propriedades):
    return Grafo(nome, None, texturas, usos=usos, pasta=PASTA, **propriedades)


def _dados(g):
    return {"Tint": g.ajuste("Tint", (1.0, 1.0, 1.0, 1.0), COR), "Time": g.tempo(), "Clock": g.ajuste("Clock", (0.0, 1.0, 0.0, 1.0), RELOGIO), "Shape": g.ajuste("Shape", (1.0, 1.0, 1.0, 0.0), FORMA)}


def _parado(g):
    """Posição do vértice antes de ser levado para o lugar dele."""
    return g.no("WorldPosition", world_position_shader_offset=unreal.WorldPositionIncludedOffsets.WPT_EXCLUDE_ALL_SHADER_OFFSETS)


def _eixo(g, direcao):
    return g.no("Transform", {"": g.valor(direcao)}, transform_source_type=unreal.MaterialVectorCoordTransformSource.TRANSFORMSOURCE_LOCAL, transform_type=unreal.MaterialVectorCoordTransform.TRANSFORM_WORLD)


def _canto(g):
    return g.no("Custom", {"Uv": g.uv()}, description="Canto do quadrado", output_type=("tipo", 2), inputs=("entradas", ("Uv",)), code="return float2(Uv.x - 0.5, 0.5 - Uv.y);")


def _particula(g, olhar):
    """Leva cada quadrado ao lugar da partícula dele. Devolve, para o pixel, a cor e o par (sorteio, idade)."""
    dados, qual = _dados(g), g.uv(canal=1)
    s = g.codigo("MindFx.ush", "MindParticle", 3, {
        "Corner": _canto(g), "Index": g.canais(qual, "r"), "Count": g.canais(qual, "g"), "WorldPosition": _parado(g), "Pivot": g.pivo(), "Forward": _eixo(g, (1.0, 0.0, 0.0)), "CameraPosition": g.no("CameraPositionWS"), "Time": dados["Time"],
        "Clock": dados["Clock"], "Emitter": dados["Shape"], "Tint": dados["Tint"], "Timing": g.ajuste("Timing", (1.0, 1.0)), "Motion": g.ajuste("Motion", (45.0, 100.0, 300.0, -980.0)), "Drag": g.ajuste("Drag", (0.0, 0.0, 0.0)),
        "Source": g.ajuste("Source", (0.0, 0.0, 0.0, 0.0)), "Size": g.canais(g.ajuste("Size", (10.0, 10.0)), "rg"), "Sizes": g.ajuste("Sizes", (1.0, 1.0, 1.0, 0.5)), "Scales": g.canais(g.ajuste("Scales", (1.0, 1.0)), "rg"),
        "RampA": g.ajuste("RampA", (1.0, 1.0, 1.0, 1.0)), "RampB": g.ajuste("RampB", (1.0, 1.0, 1.0, 1.0)), "RampC": g.ajuste("RampC", (1.0, 1.0, 1.0, 0.0)), "RampMiddle": g.ajuste("RampMiddle", 0.5), "Look": g.valor(float(olhar)),
    }, {"Tone": 4, "Detail": 2})
    g.liga(s["return"], "WORLD_POSITION_OFFSET")
    return g.no("VertexInterpolator", {"": s["Tone"]}), g.no("VertexInterpolator", {"": s["Detail"]})


def _faisca(nome, olhar):
    g = _material(nome, **SOMA)
    cor, _ = _particula(g, olhar)
    g.aceso(g.codigo("MindFx.ush", "MindSpark", 3, {"Uv": g.uv(), "Tone": cor, "Energy": g.ajuste("Energy", 5.0)}))
    return g


def faisca():
    return _faisca("M_Spark", 1)


def brasa():
    return _faisca("M_Ember", 0)


def palha():
    g = _material("M_Straw", two_sided=True, tangent_space_normal=False)
    cor, _ = _particula(g, 2)
    lado = g.no("Custom", {"WorldPosition": g.posicao(), "ToCamera": g.no("CameraVectorWS")}, description="Face virada para a câmera", output_type=("tipo", 3), inputs=("entradas", ("WorldPosition", "ToCamera")),
                code="const float3 Side = normalize(cross(ddx(WorldPosition), ddy(WorldPosition)));\nreturn dot(Side, ToCamera) < 0.0 ? -Side : Side;")
    g.superficie(BaseColor=g.canais(cor, "rgb"), Metallic=g.valor(0.0), Specular=g.valor(0.3), Roughness=g.valor(0.9), Normal=lado)
    return g


def sangue():
    g = _material("M_Blood", two_sided=True, tangent_space_normal=False, blend_mode=unreal.BlendMode.BLEND_MASKED)
    cor, _ = _particula(g, 1)
    s = g.codigo("MindFx.ush", "MindBlood", 3, {"Uv": g.uv(), "Tone": cor, "ToCamera": g.no("CameraVectorWS")}, {"Normal": 3, "Mask": 1})
    g.superficie(BaseColor=s["return"], Metallic=g.valor(0.0), Specular=g.valor(0.9), Roughness=g.valor(0.10), Normal=s["Normal"])
    g.liga(s["Mask"], "OPACITY_MASK")
    return g


def gota():
    g = _material("M_Drop", **COBRE)
    cor, _ = _particula(g, 1)
    s = g.no("Custom", {"Uv": g.uv(), "Tone": cor}, description="Gota", output_type=("tipo", 3), inputs=("entradas", ("Uv", "Tone")), additional_outputs=("saidas", (("Opacity", 1),)),
             code="const float2 Q = abs(Uv - 0.5) * 2.0;\nOpacity = Tone.a * (1.0 - smoothstep(0.35, 1.0, Q.x)) * (1.0 - smoothstep(0.55, 1.0, Q.y));\nreturn Tone.rgb * Opacity;")
    g.veu(s["return"], s["Opacity"])
    return g


def _perto(g, distancia):
    """Some onde encosta em alguma superfície, em vez de mostrar o corte do quadrado."""
    return g.no("DepthFade", {"Opacity": g.valor(1.0), "FadeDistance": distancia})


def fumaca():
    g = _material("M_Smoke", {"albedo_texture": ("fx/smoke", "COLOR")}, **COBRE)
    cor, _ = _particula(g, 0)
    s = g.no("Custom", {"Texel": g.amostra("albedo_texture", g.uv())["RGBA"], "Tone": cor, "Near": _perto(g, g.valor(40.0))}, description="Fumaça", output_type=("tipo", 3), inputs=("entradas", ("Texel", "Tone", "Near")),
             additional_outputs=("saidas", (("Opacity", 1),)), code="Opacity = saturate(Texel.a * Tone.a * Near);\nreturn Texel.rgb * Tone.rgb * Opacity;")
    g.veu(s["return"], s["Opacity"])
    return g


def fumo():
    g = _material("M_Wisp", RUIDO, **COBRE)
    cor, detalhe = _particula(g, 0)
    sorteio, uv, tempo = g.canais(detalhe, "r"), g.uv(), g.tempo()
    ler = lambda qual, canal: g.amostra("noise_tex", g.codigo("MindFx.ush", "MindWispUv", 2, {"Uv": uv, "Index": sorteio, "Time": tempo, "Which": g.valor(float(qual))}))[canal]
    s = g.codigo("MindFx.ush", "MindWisp", 3, {
        "Uv": uv, "Tone": cor, "WarpX": ler(0, "R"), "WarpY": ler(1, "G"), "BodyWide": ler(2, "R"), "BodyFine": ler(3, "A"), "Ridge": ler(4, "R"), "Energy": g.ajuste("Energy", 3.0), "Dark": g.ajuste("Dark", 0.0),
        "Near": _perto(g, g.no("Multiply", {"A": g.ajuste("Soft", 0.5), "B": g.valor(100.0)}))}, {"Opacity": 1})
    g.veu(s["return"], s["Opacity"])
    return g


def figura():
    """Clarão, impacto e anel: um quadrado de frente para a câmera ou deitado no chão."""
    g = _material("M_Sprite", {"tex": ("fx/flare", "LINEAR_COLOR"), **RUIDO}, **SOMA)
    d = _dados(g)
    lugar = g.codigo("MindFx.ush", "MindSpriteOffset", 3, {"Corner": _canto(g), "WorldPosition": _parado(g), "Pivot": g.pivo(), "CameraPosition": g.no("CameraPositionWS"), "Time": d["Time"], "Clock": d["Clock"], "Shape": d["Shape"],
                                                            "Push": g.no("Multiply", {"A": g.ajuste("SoftPush", 0.25), "B": g.valor(100.0)})})
    g.liga(lugar["return"], "WORLD_POSITION_OFFSET")
    ruido = g.codigo("MindFx.ush", "MindRingUv", 4, {"Uv": g.uv(), "Time": d["Time"], "Clock": d["Clock"]})
    g.aceso(g.codigo("MindFx.ush", "MindSprite", 3, {
        "Alpha": g.amostra("tex", g.uv())["A"], "NoiseWide": g.amostra("noise_tex", g.canais(ruido, "rg"))["R"], "NoiseFine": g.amostra("noise_tex", g.canais(ruido, "ba"))["A"], "Rough": g.ajuste("Rough", 0.0), **d, "Energy": g.ajuste("Energy", 3.0)}))
    return g


def crescente():
    g = _material("M_Crescent", {"tex": ("fx/slash", "LINEAR_COLOR"), **RUIDO}, **SOMA)
    d = _dados(g)
    g.liga(g.codigo("MindFx.ush", "MindCrescentOffset", 3, {"WorldPosition": _parado(g), "Pivot": g.pivo(), "Time": d["Time"], "Clock": d["Clock"]})["return"], "WORLD_POSITION_OFFSET")
    uv = g.codigo("MindFx.ush", "MindCrescentUv", 4, {"Uv": g.uv(), "Time": d["Time"], "Clock": d["Clock"]})
    g.aceso(g.codigo("MindFx.ush", "MindCrescent", 3, {"Uv": g.uv(), "Slash": g.amostra("tex", g.canais(uv, "rg"))["R"], "Noise": g.amostra("noise_tex", g.canais(uv, "ba"))["R"], **d, "Energy": g.ajuste("Energy", 3.2)}))
    return g


def rastro():
    g = _material("M_BladeTrail", {"tex": ("fx/slash", "LINEAR_COLOR")}, **SOMA)
    uv, marca = g.uv(), g.no("VertexColor")
    riscos = g.amostra("tex", g.codigo("MindFx.ush", "MindTrailUv", 2, {"Uv": uv, "Mark": marca}))["B"]
    g.aceso(g.codigo("MindFx.ush", "MindTrail", 3, {"Uv": uv, "TintRg": g.uv(canal=1), "TintB": g.uv(canal=2), "Mark": marca, "Streaks": riscos, "Energy": g.ajuste("Energy", 2.4)}))
    return g


def fantasma():
    g = _material("M_Ghost", RUIDO, usos=("SKELETAL_MESH",), blend_mode=unreal.BlendMode.BLEND_TRANSLUCENT)
    d, parada = _dados(g), g.parada()
    ler = lambda qual, canal: g.amostra("noise_tex", g.codigo("MindFx.ush", "MindGhostUv", 2, {"Local": parada, "Time": d["Time"], "Which": g.valor(float(qual))}))[canal]
    s = g.codigo("MindFx.ush", "MindGhost", 3, {"Normal": g.no("VertexNormalWS"), "ToCamera": g.no("CameraVectorWS"), "NoiseWide": ler(0, "R"), "NoiseFine": ler(1, "A"), "Tint": d["Tint"], "Time": d["Time"], "Clock": d["Clock"], "Energy": g.ajuste("Energy", 1.7)}, {"Opacity": 1})
    g.veu(s["return"], s["Opacity"])
    return g


def onda():
    """Anel que desvia o que está atrás dele, cada cor um pouco mais que a outra."""
    g = _material("M_Shock", RUIDO, **COBRE)
    d = _dados(g)
    lugar = g.codigo("MindFx.ush", "MindSpriteOffset", 3, {"Corner": _canto(g), "WorldPosition": _parado(g), "Pivot": g.pivo(), "CameraPosition": g.no("CameraPositionWS"), "Time": d["Time"], "Clock": g.ajuste("Clock", (0.0, 1.0, 0.0, 1.0), RELOGIO),
                                                            "Shape": g.no("Custom", {"Shape": d["Shape"]}, description="Tamanho fixo", output_type=("tipo", 4), inputs=("entradas", ("Shape",)), code="return float4(Shape.xx * 2.0, 1.0, Shape.w);"), "Push": g.valor(0.0)})
    g.liga(lugar["return"], "WORLD_POSITION_OFFSET")
    uv = g.uv()
    ruido = g.no("Custom", {"Uv": uv, "Time": d["Time"], "Clock": d["Clock"]}, description="Ruído em volta do anel", include_file_paths=["/Project/MindFx.ush"], output_type=("tipo", 2), inputs=("entradas", ("Uv", "Time", "Clock")),
                 code="const float2 P = (Uv - 0.5) * 2.0;\nreturn float2(atan2(P.y, P.x) / MindTau * 3.0, length(P) * 0.6 - MindProgress(Clock, Time));")
    eixos = g.no("Custom", {"WorldPosition": g.posicao(), "Uv": uv}, description="Eixos do quadrado no mundo", output_type=("tipo", 3), inputs=("entradas", ("WorldPosition", "Uv")), additional_outputs=("saidas", (("AxisY", 3),)),
                 code="const float3 Px = ddx(WorldPosition), Py = ddy(WorldPosition);\nconst float2 Ux = ddx(Uv), Uy = ddy(Uv);\nconst float Area = Ux.x * Uy.y - Ux.y * Uy.x;\nAxisY = normalize((Py * Ux.x - Px * Uy.x) * sign(Area) + 1e-6);\nreturn normalize((Px * Uy.y - Py * Ux.y) * sign(Area) + 1e-6);")
    s = g.codigo("MindFx.ush", "MindShock", 3, {"Uv": uv, "Noise": g.amostra("noise_tex", ruido)["R"], "AxisX": eixos["return"], "AxisY": eixos["AxisY"], **d}, {"Bend": 2, "Opacity": 1})
    fundo = lambda vezes, canal: g.canais(g.no("SceneColor", {"OffsetFraction": g.no("Multiply", {"A": s["Bend"], "B": g.valor(-vezes)})}, input_mode=unreal.MaterialSceneAttributeInputMode.OFFSET_FRACTION), canal)
    cor = g.no("Custom", {"R": fundo(0.8, "r"), "G": fundo(1.0, "g"), "B": fundo(1.25, "b"), "Glow": s["return"], "Opacity": s["Opacity"]}, description="Fundo desviado", output_type=("tipo", 3), inputs=("entradas", ("R", "G", "B", "Glow", "Opacity")),
               code="return (float3(R, G, B) + Glow) * Opacity;")
    g.veu(cor, s["Opacity"])
    return g


def marca_no_chao():
    g = _material("M_Mark", RUIDO, material_domain=unreal.MaterialDomain.MD_DEFERRED_DECAL, blend_mode=unreal.BlendMode.BLEND_TRANSLUCENT)
    uv, raio, relogio = g.uv(), g.ajuste("Radius", 1.0), g.ajuste("Clock", (0.0, 1.0, 0.0, 0.2))
    ler = lambda qual, canal: g.amostra("noise_tex", g.codigo("MindFx.ush", "MindMarkUv", 2, {"Uv": uv, "Radius": raio, "Seed": g.canais(relogio, "b"), "Which": g.valor(float(qual))}))[canal]
    s = g.codigo("MindFx.ush", "MindMark", 3, {
        "Uv": uv, "Radius": raio, "NoiseWide": ler(0, "R"), "NoiseFine": ler(1, "A"), "EdgeWide": ler(2, "R"), "EdgeFine": ler(3, "A"), "Drops": ler(4, "G"),
        "Tint": g.canais(g.ajuste("Tint", (0.3, 0.01, 0.02)), "rgb"), "Mode": g.ajuste("Mode", 1.0), "Time": g.tempo(), "Clock": relogio}, {"Opacity": 1, "Glow": 3})
    material = g.no("SubstrateShadingModels", {"BaseColor": s["return"], "Metallic": g.valor(0.0), "Specular": g.valor(0.5), "Roughness": g.ajuste("Roughness", 0.12), "Emissive Color": s["Glow"]})
    g.liga(g.no("SubstrateConvertToDecal", {"DecalMaterial": material, "Coverage": s["Opacity"]}), "FRONT_MATERIAL")
    return g


# a luz é medida em cada canto do quadrado: os postes, o vitral, o relâmpago e os clarões dos golpes acendem as gotas
ILUMINADO = dict(**SOMA, translucency_lighting_mode=unreal.TranslucencyLightingMode.TLM_VOLUMETRIC_PER_VERTEX_NON_DIRECTIONAL)


def _gotas(g):
    """O que a chuva e os respingos recebem. O mapa de alturas de verdade é posto por World/MindRain."""
    return {"Heights": g.no("TextureObjectParameter", parameter_name="Heights", texture=("asset", "/Engine/EngineResources/Black")), "Corner": _canto(g), "Index": g.canais(g.uv(canal=1), "r")}


def _molhado(g, cor, quanto, pega):
    """`cor` é a da gota no original, já linear; `quanto`, a parte dela que brilha sem luz nenhuma; `pega`, quanto ela espalha da luz que recebe."""
    tinta = g.ajuste("Tint", cor)
    brilho = g.no("Custom", {"Tint": tinta, "Own": g.ajuste("Own", quanto), "Flash": g.global_("Flash")}, description="Brilho próprio e do relâmpago", output_type=("tipo", 3), inputs=("entradas", ("Tint", "Own", "Flash")),
                  code="return Tint.rgb * (Own + 1.2 * Flash);")
    recebe = g.no("Custom", {"Tint": tinta, "Catch": g.ajuste("Catch", pega)}, description="Quanto a gota pega de luz", output_type=("tipo", 3), inputs=("entradas", ("Tint", "Catch")), code="return Tint.rgb * Catch;")
    return dict(BaseColor=recebe, Metallic=g.valor(0.0), Specular=g.valor(0.0), Roughness=g.valor(1.0), EmissiveColor=brilho)


def chuva():
    g = _material("M_Rain", {"tex": ("fx/raindrop", "LINEAR_COLOR")}, **ILUMINADO)
    s = g.codigo("MindRain.ush", "MindRainOffset", 3, {
        **_gotas(g), "Count": g.canais(g.uv(canal=1), "g"), "WorldPosition": _parado(g), "CameraPosition": g.no("CameraPositionWS"), "Drift": g.canais(g.global_("Drift"), "rgb"), "Fall": g.canais(g.global_("Fall"), "rgb"),
        "Rain": g.global_("Rain"), "SideM": g.ajuste("SideM", 64.0), "Box": g.canais(g.ajuste("Box", (2200.0, 2200.0, 1400.0)), "rgb"), "Size": g.canais(g.ajuste("Size", (1.0, 62.0)), "rg"), "Far": g.ajuste("Far", 0.35)}, {"Shown": 1})
    g.liga(s["return"], "WORLD_POSITION_OFFSET")
    cobre = g.no("Custom", {"Alpha": g.amostra("tex", g.uv())["A"], "Shown": g.no("VertexInterpolator", {"": s["Shown"]}), "Strength": g.ajuste("Strength", 0.55)}, description="Quanto a tira cobre", output_type=("tipo", 1),
                 inputs=("entradas", ("Alpha", "Shown", "Strength")), code="return Alpha * Shown * Strength;")
    g.superficie(**_molhado(g, (0.342, 0.477, 0.823), 0.10, 0.5), Opacity=cobre)
    return g


def respingo():
    g = _material("M_Splash", **ILUMINADO)
    s = g.codigo("MindRain.ush", "MindSplashOffset", 3, {
        **_gotas(g), "WorldPosition": _parado(g), "CameraPosition": g.no("CameraPositionWS"), "Time": g.tempo(), "Rain": g.global_("Rain"), "SideM": g.ajuste("SideM", 64.0), "Area": g.ajuste("Area", 1500.0), "Life": g.ajuste("Life", 0.34),
        **{f"Body{i}": g.global_(f"Body{i}") for i in range(4)}}, {"Mark": 3})
    g.liga(s["return"], "WORLD_POSITION_OFFSET")
    cobre = g.codigo("MindRain.ush", "MindSplash", 1, {"Uv": g.uv(), "Mark": g.no("VertexInterpolator", {"": s["Mark"]})})
    g.superficie(**_molhado(g, (0.393, 0.539, 0.888), 0.10, 1.6), Opacity=cobre)
    return g


MESTRES = (faisca, brasa, palha, sangue, gota, fumaca, fumo, figura, crescente, rastro, fantasma, onda, marca_no_chao, chuva, respingo)
