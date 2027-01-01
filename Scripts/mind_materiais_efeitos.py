"""Materiais dos efeitos do combate, dos feitiços, das magias, da chuva e da tela. As contas estão em Shaders/MindFx.ush, MindSpell.ush, MindMage.ush,
MindRain.ush e MindScreen.ush; o que muda de um efeito para outro, em Scripts/importar_efeitos.py."""
import unreal

from mind_comum import EFEITOS
from mind_grafo import PONTILHADO, Grafo

PASTA = f"{EFEITOS}/Materials"
SOMA = dict(blend_mode=unreal.BlendMode.BLEND_ADDITIVE, two_sided=True)
COBRE = dict(blend_mode=unreal.BlendMode.BLEND_ALPHA_COMPOSITE, two_sided=True)
RUIDO = {"noise_tex": ("fx/noise", "LINEAR_COLOR")}
# posição nos dados próprios de cada peça, a mesma de Fx/MindFx.h
COR, RELOGIO, FORMA, ALCANCE = 0, 4, 8, 12


def _material(nome, texturas=None, usos=(), **propriedades):
    return Grafo(nome, None, texturas, usos=usos, pasta=PASTA, **propriedades)


def _dados(g):
    return {"Tint": g.ajuste("Tint", (1.0, 1.0, 1.0, 1.0), COR), "Time": g.tempo(), "Clock": g.ajuste("Clock", (0.0, 1.0, 0.0, 1.0), RELOGIO), "Shape": g.ajuste("Shape", (1.0, 1.0, 1.0, 0.0), FORMA)}


def _plano(g, escala, x=0.0, y=0.0):
    """UV em metros do mundo, igual à do chão da praça."""
    return g.no("Custom", {"WorldPosition": g.posicao()}, description="UV no plano do chão", include_file_paths=["/Project/MindCommon.ush"], output_type=("tipo", 2),
                code=f"return MindMeters(WorldPosition).xz * {escala} + float2({x}, {y});", inputs=("entradas", ("WorldPosition",)))


def _parado(g):
    """Posição do vértice antes de ser levado para o lugar dele."""
    return g.no("WorldPosition", world_position_shader_offset=unreal.WorldPositionIncludedOffsets.WPT_EXCLUDE_ALL_SHADER_OFFSETS)


def _eixo(g, direcao):
    return g.no("Transform", {"": g.valor(direcao)}, transform_source_type=unreal.MaterialVectorCoordTransformSource.TRANSFORMSOURCE_LOCAL, transform_type=unreal.MaterialVectorCoordTransform.TRANSFORM_WORLD)


def _canto(g):
    return g.no("Custom", {"Uv": g.uv()}, description="Canto do quadrado", output_type=("tipo", 2), inputs=("entradas", ("Uv",)), code="return float2(Uv.x - 0.5, 0.5 - Uv.y);")


def _alcance(g):
    """Do começo ao fim de um risco, em cm; nos jatos contínuos, a velocidade da fonte e a hora em que ele fechou."""
    return g.ajuste("Reach", (0.0, 0.0, 0.0, 0.0), ALCANCE)


def _camera(g):
    return g.no("CameraPositionWS")


def _voo(g, dados):
    """O que as partículas de quadrados e as de pedras têm em comum: de onde saem e como voam."""
    qual = g.uv(canal=1)
    quem = {"Index": g.canais(qual, "r"), "Count": g.canais(qual, "g"), "WorldPosition": _parado(g), "Pivot": g.pivo(), "Forward": _eixo(g, (1.0, 0.0, 0.0))}
    quando = {"Time": dados["Time"], "Clock": dados["Clock"], "Emitter": dados["Shape"], "Trail": _alcance(g)}
    como = {"Timing": g.ajuste("Timing", (1.0, 1.0)), "Motion": g.ajuste("Motion", (45.0, 100.0, 300.0, -980.0)), "Drag": g.ajuste("Drag", (0.0, 0.0, 0.0)), "Source": g.ajuste("Source", (0.0, 0.0, 0.0, 0.0))}
    tamanho = {"Sizes": g.ajuste("Sizes", (1.0, 1.0, 1.0, 0.5)), "Scales": g.canais(g.ajuste("Scales", (1.0, 1.0)), "rg")}
    return quem, quando, como, tamanho


def _particula(g, olhar):
    """Leva cada quadrado ao lugar da partícula dele. Devolve, para o pixel, a cor e o par (sorteio, idade)."""
    dados = _dados(g)
    quem, quando, como, tamanho = _voo(g, dados)
    s = g.codigo("MindFx.ush", "MindParticle", 3, {
        "Corner": _canto(g), **quem, "CameraPosition": _camera(g), **quando, "Tint": dados["Tint"], **como, "Size": g.canais(g.ajuste("Size", (10.0, 10.0)), "rg"), **tamanho,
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


def _face(g):
    """Normal da face, tirada da posição: serve ao que gira solto, e sempre olha para a câmera."""
    return g.no("Custom", {"WorldPosition": g.posicao(), "ToCamera": g.no("CameraVectorWS")}, description="Face virada para a câmera", output_type=("tipo", 3), inputs=("entradas", ("WorldPosition", "ToCamera")),
                code="const float3 Side = normalize(cross(ddx(WorldPosition), ddy(WorldPosition)));\nreturn dot(Side, ToCamera) < 0.0 ? -Side : Side;")


def palha():
    g = _material("M_Straw", two_sided=True, tangent_space_normal=False)
    cor, _ = _particula(g, 2)
    g.superficie(BaseColor=g.canais(cor, "rgb"), Metallic=g.valor(0.0), Specular=g.valor(0.3), Roughness=g.valor(0.9), Normal=_face(g))
    return g


def petala():
    g = _material("M_Petal", two_sided=True, tangent_space_normal=False, blend_mode=unreal.BlendMode.BLEND_MASKED)
    cor, _ = _particula(g, 2)
    recorte = g.no("Custom", {"Uv": g.uv()}, description="Contorno da pétala", output_type=("tipo", 1), inputs=("entradas", ("Uv",)),
                   code="const float2 Q = Uv * 2.0 - 1.0;\nreturn abs(Q.x) < sqrt(saturate(1.0 - Q.y * Q.y)) * lerp(1.0, 0.55, Uv.y) ? 1.0 : 0.0;")
    g.superficie(BaseColor=g.canais(cor, "rgb"), Metallic=g.valor(0.0), Specular=g.valor(0.5), Roughness=g.valor(0.55), Normal=_face(g))
    g.liga(recorte, "OPACITY_MASK")
    return g


def pedaco():
    """Pedras e penas: partículas com volume."""
    g = _material("M_Chunk", two_sided=True, tangent_space_normal=False)
    dados = _dados(g)
    quem, quando, como, tamanho = _voo(g, dados)
    g.liga(g.codigo("MindFx.ush", "MindChunk", 3, {**quem, **quando, **como, **tamanho}, {"Age": 1})["return"], "WORLD_POSITION_OFFSET")
    g.superficie(BaseColor=g.canais(dados["Tint"], "rgb"), Metallic=g.valor(0.0), Specular=g.valor(0.4), Roughness=g.ajuste("Rough", 0.85), Normal=_face(g))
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
    g = _material("M_Ghost", RUIDO, usos=("SKELETAL_MESH",), blend_mode=unreal.BlendMode.BLEND_ALPHA_COMPOSITE)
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
    s = g.codigo("MindFx.ush", "MindShock", 3, {"Uv": uv, "Noise": g.amostra("noise_tex", ruido)["R"], "AxisX": eixos["return"], "AxisY": eixos["AxisY"], **d}, {"Bend": 2, "Opacity": 1, "Shade": 1})
    fundo = lambda vezes, canal: g.canais(g.no("SceneColor", {"OffsetFraction": g.no("Multiply", {"A": s["Bend"], "B": g.valor(-vezes)})}, input_mode=unreal.MaterialSceneAttributeInputMode.OFFSET_FRACTION), canal)
    cor = g.no("Custom", {"R": fundo(0.8, "r"), "G": fundo(1.0, "g"), "B": fundo(1.25, "b"), "Shade": s["Shade"], "Glow": s["return"], "Opacity": s["Opacity"]}, description="Fundo desviado", output_type=("tipo", 3), inputs=("entradas", ("R", "G", "B", "Shade", "Glow", "Opacity")),
               code="return (float3(R, G, B) * Shade + Glow) * Opacity;")
    g.veu(cor, s["Opacity"])
    return g


def _decalque(g, cobertura, luz, **superficie):
    """Fecha um decalque. O motor pesa a luz dele duas vezes pela cobertura (medido: metade da cobertura dava um quarto da luz), então aqui ela já sai dividida uma vez."""
    luz = g.no("Divide", {"A": luz, "B": g.no("Max", {"A": cobertura, "B": g.valor(0.01)})})
    material = g.no("SubstrateShadingModels", {"Metallic": g.valor(0.0), "Specular": g.valor(0.5), "Emissive Color": luz, **superficie})
    g.liga(g.no("SubstrateConvertToDecal", {"DecalMaterial": material, "Coverage": cobertura}), "FRONT_MATERIAL")


def marca_no_chao():
    g = _material("M_Mark", RUIDO, material_domain=unreal.MaterialDomain.MD_DEFERRED_DECAL, blend_mode=unreal.BlendMode.BLEND_TRANSLUCENT)
    uv, raio, relogio = g.uv(), g.ajuste("Radius", 1.0), g.ajuste("Clock", (0.0, 1.0, 0.0, 0.2))
    ler = lambda qual, canal, nivel=None: g.amostra("noise_tex", g.codigo("MindFx.ush", "MindMarkUv", 2, {"Uv": uv, "Radius": raio, "Seed": g.canais(relogio, "b"), "Which": g.valor(float(qual))}), nivel=nivel)[canal]
    # as mesmas poças do chão da praça
    agua = g.no("Custom", {"Wide": g.amostra("noise_tex", _plano(g, 0.021))["RGBA"], "Fine": g.amostra("noise_tex", _plano(g, 0.083, 0.37, 0.37))["RGBA"], "Wetness": g.global_("Wetness")},
                description="Água no chão", include_file_paths=["/Project/MindWater.ush"], output_type=("tipo", 1), inputs=("entradas", ("Wide", "Fine", "Wetness")),
                code="return smoothstep(0.5, 0.95, MindWaterLevel(Wide, Fine, 0.5, Wetness));")
    s = g.codigo("MindFx.ush", "MindMark", 3, {
        "Uv": uv, "Radius": raio, "NoiseWide": ler(0, "R"), "NoiseFine": ler(1, "A"), "Jag": g.no("AppendVector", {"A": ler(2, "R", g.valor(1.0)), "B": ler(3, "A", g.valor(1.0))}), "Pool": agua,
        "Tint": g.canais(g.ajuste("Tint", (0.3, 0.01, 0.02)), "rgb"), "Mode": g.ajuste("Mode", 1.0), "Time": g.tempo(), "Clock": relogio}, {"Opacity": 1, "Glow": 3})
    _decalque(g, s["Opacity"], s["Glow"], BaseColor=s["return"], Roughness=g.no("LinearInterpolate", {"A": g.ajuste("Roughness", 0.12), "B": g.valor(0.04), "Alpha": agua}))
    return g


# --- feitiços, tiros e portões ---
def _somado(nome, texturas=None, **propriedades):
    return _material(nome, texturas, **SOMA, **propriedades)


def tiro():
    g = _somado("M_Beam")
    d = _dados(g)
    g.liga(g.codigo("MindSpell.ush", "MindBeamOffset", 3, {"Corner": _canto(g), "WorldPosition": _parado(g), "Pivot": g.pivo(), "CameraPosition": _camera(g), "Time": d["Time"], "Clock": d["Clock"], "Shape": d["Shape"], "Reach": _alcance(g)})["return"], "WORLD_POSITION_OFFSET")
    g.aceso(g.codigo("MindSpell.ush", "MindBeam", 3, {"Uv": g.uv(), "Tint": d["Tint"], "Time": d["Time"], "Clock": d["Clock"], "Energy": g.ajuste("Energy", 5.0)}))
    return g


def raio():
    g = _somado("M_Bolt", RUIDO)
    d, uv = _dados(g), g.uv()
    g.liga(g.codigo("MindSpell.ush", "MindBoltOffset", 3, {"Noise": g.imagem("noise_tex"), "Uv": uv, "WorldPosition": _parado(g), "Pivot": g.pivo(), "CameraPosition": _camera(g), "Time": d["Time"], "Clock": d["Clock"], "Shape": d["Shape"], "Reach": _alcance(g)})["return"], "WORLD_POSITION_OFFSET")
    g.aceso(g.codigo("MindSpell.ush", "MindBolt", 3, {"Uv": uv, "Distance": g.no("PixelDepth"), **d, "Energy": g.ajuste("Energy", 6.0)}))
    return g


def cauda():
    """Fita de Fx/MindTail: a cor vem nos dois UVs de cima."""
    g = _somado("M_Tail", RUIDO)
    uv = g.uv()
    onde = g.no("Custom", {"Uv": uv, "Time": g.tempo()}, description="Ruído que corre pela cauda", output_type=("tipo", 2), inputs=("entradas", ("Uv", "Time")), code="return float2(Uv.x * 0.8 - Time * 1.1, Uv.y * 0.4);")
    cor = g.no("Custom", {"Rg": g.uv(canal=1), "B": g.uv(canal=2)}, description="Cor da cauda", output_type=("tipo", 3), inputs=("entradas", ("Rg", "B")), code="return float3(Rg, B.x);")
    g.aceso(g.codigo("MindSpell.ush", "MindTail", 3, {"Uv": uv, "Noise": g.amostra("noise_tex", onde)["R"], "Tint": cor, "Energy": g.ajuste("Energy", 3.4)}))
    return g


def coluna():
    g = _somado("M_Pillar", RUIDO)
    d, uv = _dados(g), g.uv()
    g.liga(g.codigo("MindSpell.ush", "MindPillarOffset", 3, {"WorldPosition": _parado(g), "Pivot": g.pivo(), "Time": d["Time"], "Clock": d["Clock"]})["return"], "WORLD_POSITION_OFFSET")
    onde = g.no("Custom", {"Uv": uv, "Time": d["Time"], "Shape": d["Shape"]}, description="Estrias que sobem", output_type=("tipo", 4), inputs=("entradas", ("Uv", "Time", "Shape")),
                code="return float4(Uv.x * 3.0, Uv.y * 0.35 + Time * Shape.x * 0.55, Uv.x * 7.0 + 0.3, Uv.y * 0.8 + Time * Shape.x);")
    g.aceso(g.codigo("MindSpell.ush", "MindPillar", 3, {
        "Uv": uv, "Normal": g.no("VertexNormalWS"), "ToCamera": g.no("CameraVectorWS"), "NoiseWide": g.amostra("noise_tex", g.canais(onde, "rg"))["R"], "NoiseFine": g.amostra("noise_tex", g.canais(onde, "ba"))["A"], "Distance": g.no("PixelDepth"),
        **d, "Energy": g.ajuste("Energy", 2.1)}))
    return g


def _no_corpo(g, codigo, tempo):
    """Lugar do ruído preso à malha, em metros."""
    return g.no("Custom", {"Local": g.parada(), "Time": tempo}, description="Ruído preso ao corpo", output_type=("tipo", 4), inputs=("entradas", ("Local", "Time")), code=f"return {codigo};")


def esfera():
    g = _material("M_Orb", RUIDO, blend_mode=unreal.BlendMode.BLEND_ALPHA_COMPOSITE)
    d = _dados(g)
    onde = _no_corpo(g, "float4(Local.xy * 1.4 + float2(Time * 0.9, -Time * 0.6), Local.zy * 2.6 - Time * 0.8)", d["Time"])
    s = g.codigo("MindSpell.ush", "MindOrb", 3, {"Normal": g.no("VertexNormalWS"), "ToCamera": g.no("CameraVectorWS"), "NoiseWide": g.amostra("noise_tex", g.canais(onde, "rg"))["R"], "NoiseFine": g.amostra("noise_tex", g.canais(onde, "ba"))["A"],
                                                 "Tint": d["Tint"], "Shape": d["Shape"], "Energy": g.ajuste("Energy", 4.0)}, {"Opacity": 1})
    g.veu(s["return"], s["Opacity"])
    return g


def caveira():
    g = _material("M_Skull", RUIDO, two_sided=True)
    d = _dados(g)
    onde, racha = _no_corpo(g, "float4(Local.xy * 4.0 + Local.z * 2.5, Local.zy * 11.0)", d["Time"]), _no_corpo(g, "float4(Local.x * 5.0 + Local.z * 3.5, Local.y * 4.2, 0.0, 0.0)", d["Time"])
    marca = g.no("VertexColor")
    s = g.codigo("MindSpell.ush", "MindSkull", 3, {
        "Mark": marca, "Normal": g.no("VertexNormalWS"), "ToCamera": g.no("CameraVectorWS"), "NoiseWide": g.amostra("noise_tex", g.canais(onde, "rg"))["R"], "NoiseFine": g.amostra("noise_tex", g.canais(onde, "ba"))["A"],
        "NoiseCrack": g.amostra("noise_tex", g.canais(racha, "rg"))["G"], "Tint": d["Tint"], "Time": d["Time"]}, {"Emissive": 3})
    g.superficie(BaseColor=s["return"], Metallic=g.valor(0.0), Specular=g.valor(0.32), Roughness=g.valor(0.78), EmissiveColor=s["Emissive"])
    g.liga(g.canais(marca, "g"), "AMBIENT_OCCLUSION")
    return g


def assombracao():
    g = _material("M_Haunt", RUIDO, blend_mode=unreal.BlendMode.BLEND_ALPHA_COMPOSITE)
    d = _dados(g)
    g.liga(g.codigo("MindSpell.ush", "MindHauntOffset", 3, {"WorldPosition": _parado(g), "Pivot": g.pivo(), "Time": d["Time"], "Clock": d["Clock"], "Shape": d["Shape"]})["return"], "WORLD_POSITION_OFFSET")
    onde = _no_corpo(g, "float4(Local.x * 3.0 + Local.z * 2.0, Local.y * 2.2 - Time * 0.7, Local.x * 7.0, Local.y * 4.0 - Time * 1.3)", d["Time"])
    s = g.codigo("MindSpell.ush", "MindHaunt", 3, {
        "Mark": g.no("VertexColor"), "Normal": g.no("VertexNormalWS"), "ToCamera": g.no("CameraVectorWS"), "NoiseWide": g.amostra("noise_tex", g.canais(onde, "rg"))["R"], "NoiseFine": g.amostra("noise_tex", g.canais(onde, "ba"))["A"],
        "Tint": d["Tint"], "Time": d["Time"], "Clock": d["Clock"], "Energy": g.ajuste("Energy", 1.7)}, {"Opacity": 1})
    g.veu(s["return"], s["Opacity"])
    return g


def selo():
    """Decalque: cada selo tem o seu material, com os números que Fx/MindFx manda."""
    g = _material("M_Sigil", {"runes_tex": ("weapons/runes", "LINEAR_COLOR"), **RUIDO}, material_domain=unreal.MaterialDomain.MD_DEFERRED_DECAL, blend_mode=unreal.BlendMode.BLEND_TRANSLUCENT)
    lugar, centro, tempo, estilo = g.posicao(), g.ajuste("Center", (0.0, 0.0, 0.0, 100.0)), g.tempo(), g.ajuste("Style", 1.0)
    # nascimento, duração, segundos para abrir e giro; `Fill` manda na abertura do aviso de perigo; `Fade`: hora de sumir e em quantos segundos
    entradas = {"Time": tempo, "Clock": g.ajuste("Clock", (0.0, 1.0, 0.25, 0.6)), "Fill": g.ajuste("Fill", -1.0), "Fade": g.canais(g.ajuste("Fade", (1e9, 1.0)), "rg")}
    andamento = g.no("Custom", entradas, description="Abertura, giro e fim", output_type=("tipo", 3), inputs=("entradas", tuple(entradas)),
                     code="const float T = Time - Clock.x;\nconst float Open = Fill >= 0.0 ? Fill : T / max(Clock.z, 1e-3);\nconst float Life = (1.0 - smoothstep(0.62, 1.0, T / max(Clock.y, 1e-3))) * (1.0 - saturate((Time - Fade.x) / max(Fade.y, 1e-3)));\n"
                          "return float3(clamp(Open, 0.02, 1.0), T * Clock.w, Life);")
    ponto = g.codigo("MindSpell.ush", "MindSigilPoint", 2, {"WorldPosition": lugar, "Center": centro})
    runas = g.amostra("runes_tex", g.codigo("MindSpell.ush", "MindRunesUv", 2, {"P": ponto, "Turn": g.canais(andamento, "g"), "Style": estilo}), nivel=g.valor(1.0))
    chao = lambda vezes, canal: g.amostra("noise_tex", g.no("Custom", {"P": lugar}, description="Ruído do chão", output_type=("tipo", 2), inputs=("entradas", ("P",)), code=f"return P.xy * 0.01 * {vezes};"))[canal]
    ruido = g.no("AppendVector", {"A": g.no("AppendVector", {"A": chao(0.21, "R"), "B": chao(0.35, "R")}), "B": chao(0.9, "A")})
    s = g.codigo("MindSpell.ush", "MindSigil", 3, {
        "WorldPosition": lugar, "Center": centro, "CameraPosition": _camera(g), "Runes": g.canais(runas["RGB"], "rg"), "Noise": ruido, "Tint": g.canais(g.ajuste("Tint", (1.0, 0.1, 0.15)), "rgb"), "Style": estilo,
        "Open": g.canais(andamento, "r"), "Life": g.canais(andamento, "b"), "Turn": g.canais(andamento, "g"), "Pure": g.ajuste("Pure", 0.0), "Time": tempo, "Energy": g.ajuste("Energy", 3.0)}, {"Opacity": 1})
    # a corrosão segue a vida do selo; `Alpha` só enfraquece o que sobrou
    _decalque(g, g.no("Multiply", {"A": s["Opacity"], "B": g.ajuste("Alpha", 1.0)}), s["return"], BaseColor=g.valor((0.0, 0.0, 0.0)), Roughness=g.valor(0.6))
    return g


def vortice():
    g = _material("M_Vortex", RUIDO, two_sided=True, blend_mode=unreal.BlendMode.BLEND_MASKED)
    d = _dados(g)
    olhar = g.no("Transform", {"": g.no("CameraVectorWS")}, transform_source_type=unreal.MaterialVectorCoordTransformSource.TRANSFORMSOURCE_WORLD, transform_type=unreal.MaterialVectorCoordTransform.TRANSFORM_LOCAL)
    s = g.codigo("MindSpell.ush", "MindVortex", 3, {"Noise": g.imagem("noise_tex"), "Metres": g.uv(), "Ring": g.canais(g.uv(canal=1), "r"), "ToCamera": olhar, "Tint": d["Tint"], "Shape": d["Shape"], "Time": d["Time"], "Energy": g.ajuste("Energy", 1.0)}, {"Mask": 1})
    g.aceso(s["return"])
    g.liga(g.aberto(s["Mask"]), "OPACITY_MASK")
    return g


# --- magias ---
def corpo():
    """Luas, lanças, espinhos, pináculos e elos: cada cópia traz o atraso e o sorteio dela. O que muda de um para outro está em CORPOS."""
    g = _material("M_Body", RUIDO, usos=("INSTANCED_STATIC_MESHES",), two_sided=True, blend_mode=unreal.BlendMode.BLEND_MASKED)
    d, jeito, local, marca = _dados(g), g.ajuste("Look", (1.0, 1.0, 1.0, 1.0)), g.parada(), g.no("VertexColor")
    copia = g.no("AppendVector", {"A": g.no("PerInstanceCustomData", data_index=0), "B": g.no("PerInstanceCustomData", data_index=1)})
    quando = {"Time": d["Time"], "Clock": d["Clock"], "Shape": d["Shape"]}
    sai = g.codigo("MindMage.ush", "MindBodyOffset", 3, {"Position": g.no("PreSkinnedPosition"), **quando, "Copy": copia, "Span": g.canais(jeito, "a")})
    g.liga(g.no("Transform", {"": sai}, transform_source_type=unreal.MaterialVectorCoordTransformSource.TRANSFORMSOURCE_INSTANCE, transform_type=unreal.MaterialVectorCoordTransform.TRANSFORM_WORLD), "WORLD_POSITION_OFFSET")
    sorteio = g.no("VertexInterpolator", {"": g.canais(copia, "g")})
    ler = lambda qual, canal: g.amostra("noise_tex", g.codigo("MindMage.ush", "MindBodyUv", 2, {"Local": local, "Seed": sorteio, "Time": d["Time"], "Which": g.valor(float(qual))}))[canal]
    s = g.codigo("MindMage.ush", "MindBody", 3, {
        "Local": local, "Normal": g.no("VertexNormalWS"), "ToCamera": g.no("CameraVectorWS"), "NoiseWide": ler(0, "R"), "NoiseFine": ler(1, "A"), "NoiseVein": ler(2, "G"), "Mark": marca, "Tint": g.canais(d["Tint"], "rgb"),
        "Life": g.codigo("MindMage.ush", "MindBodyLife", 1, quando), "Grown": g.no("VertexInterpolator", {"": g.codigo("MindMage.ush", "MindGrown", 1, {**quando, "Copy": copia})}),
        "Matter": g.canais(g.ajuste("Matter", (0.05, 0.05, 0.05)), "rgb"), "Look": jeito}, {"Roughness": 1, "Occlusion": 1, "Emissive": 3, "Mask": 1})
    g.superficie(BaseColor=s["return"], Metallic=g.valor(0.25), Specular=g.valor(0.8), Roughness=s["Roughness"], EmissiveColor=s["Emissive"])
    g.liga(s["Occlusion"], "AMBIENT_OCCLUSION")
    g.liga(s["Mask"], "OPACITY_MASK")
    return g


def abismo():
    """A mão que sai do chão. `Root` e `Along` vêm do esqueleto dela, em Fx/MindFx."""
    g = _material("M_Abyss", RUIDO, usos=("SKELETAL_MESH",), blend_mode=unreal.BlendMode.BLEND_MASKED)
    d, local = _dados(g), g.parada()
    onde = _no_corpo(g, "float4(Local.xy * 2.6 + float2(0.0, -Time * 0.35) + Local.z, Local.zy * 6.0 - Time * 0.2)", d["Time"])
    racha = _no_corpo(g, "float4(Local.xy * 3.4 + Local.z * 2.0, 0.0, 0.0)", d["Time"])
    ceu = g.no("Multiply", {"A": g.no("ScreenPosition")["ViewportUV"], "B": g.valor(5.0)})
    s = g.codigo("MindMage.ush", "MindAbyss", 3, {
        "Local": local, "Normal": g.no("VertexNormalWS"), "ToCamera": g.no("CameraVectorWS"), "NoiseWide": g.amostra("noise_tex", g.canais(onde, "rg"))["R"], "NoiseFine": g.amostra("noise_tex", g.canais(onde, "ba"))["A"],
        "NoiseCrack": g.amostra("noise_tex", g.canais(racha, "rg"))["G"], "Star": g.amostra("noise_tex", ceu)["A"], "Tint": g.canais(d["Tint"], "rgb"), "Life": g.canais(d["Shape"], "r"),
        "Root": g.ajuste("Root", (0.0, 0.0, 0.0, 1.0)), "Along": g.canais(g.ajuste("Along", (0.0, 1.0, 0.0)), "rgb"), "Dither": g.no("Custom", description="Pontilhado", output_type=("tipo", 1), code=f"return {PONTILHADO};"),
        "Energy": g.ajuste("Energy", 2.6)}, {"Mask": 1})
    g.aceso(s["return"])
    g.liga(s["Mask"], "OPACITY_MASK")
    return g


def sol_negro():
    """Disco de sombra com coroa, que entorta o que está atrás dele."""
    g = _material("M_Sun", RUIDO, **COBRE)
    d, uv = _dados(g), g.uv()
    g.liga(g.codigo("MindMage.ush", "MindSunOffset", 3, {"Corner": _canto(g), "WorldPosition": _parado(g), "Pivot": g.pivo(), "CameraPosition": _camera(g), "Shape": d["Shape"]})["return"], "WORLD_POSITION_OFFSET")
    ler = lambda qual, canal: g.amostra("noise_tex", g.codigo("MindMage.ush", "MindSunUv", 2, {"Uv": uv, "Time": d["Time"], "Which": g.valor(float(qual))}), nivel=g.valor(0.0))[canal]
    desvio = g.codigo("MindMage.ush", "MindSunBend", 2, {"Uv": uv, "Shape": d["Shape"], "ViewSize": g.no("ViewSize")})
    # cada cor é puxada um pouco mais que a outra
    fundo = lambda vezes, canal: g.canais(g.no("SceneColor", {"OffsetFraction": g.no("Multiply", {"A": desvio, "B": g.valor(vezes)})}, input_mode=unreal.MaterialSceneAttributeInputMode.OFFSET_FRACTION), canal)
    atras = g.no("AppendVector", {"A": g.no("AppendVector", {"A": fundo(0.92, "r"), "B": fundo(1.0, "g")}), "B": fundo(1.08, "b")})
    s = g.codigo("MindMage.ush", "MindSun", 3, {"Uv": uv, "Behind": atras, "NoiseWide": ler(0, "R"), "NoiseFine": ler(1, "A"), "NoiseRay": ler(2, "G"), "Tint": d["Tint"], "Shape": d["Shape"], "Energy": g.ajuste("Energy", 3.0)}, {"Opacity": 1})
    g.veu(s["return"], s["Opacity"])
    return g


def vidro():
    """Cacos de vitral que voam: cada um com a cor dele."""
    g = _material("M_Glass", RUIDO, **COBRE)
    d = _dados(g)
    quem, quando, como, tamanho = _voo(g, d)
    voo = g.codigo("MindFx.ush", "MindChunk", 3, {**quem, **quando, **como, **tamanho}, {"Age": 1})
    g.liga(voo["return"], "WORLD_POSITION_OFFSET")
    onde = _no_corpo(g, "float4(Local.xy * 1.4, 0.0, 0.0)", d["Time"])
    s = g.codigo("MindMage.ush", "MindGlass", 3, {"Index": quem["Index"], "Age": g.no("VertexInterpolator", {"": voo["Age"]}), "Normal": _face(g), "ToCamera": g.no("CameraVectorWS"), "Noise": g.amostra("noise_tex", g.canais(onde, "rg"))["R"],
                                                   "Tint": g.canais(d["Tint"], "rgb"), "Energy": g.ajuste("Energy", 2.4)}, {"Opacity": 1})
    g.veu(s["return"], s["Opacity"])
    return g


def corvo():
    g = _material("M_Raven", two_sided=True)
    d = _dados(g)
    quem, quando, como, tamanho = _voo(g, d)
    g.liga(g.codigo("MindMage.ush", "MindRaven", 3, {**quem, "Position": g.no("PreSkinnedPosition"), **quando, **como, **tamanho})["return"], "WORLD_POSITION_OFFSET")
    g.aceso(g.codigo("MindMage.ush", "MindRavenColor", 3, {"Normal": _face(g), "ToCamera": g.no("CameraVectorWS"), "Tint": g.canais(d["Tint"], "rgb")}))
    return g


# --- tela ---
def tela():
    """A imagem inteira, depois da curva de tons: só entra na câmera quando há golpe, esquiva ou especial (Player/MindCameraManager.h)."""
    g = _material("M_Screen", material_domain=unreal.MaterialDomain.MD_POST_PROCESS, blendable_location=unreal.BlendableLocation.BL_SCENE_COLOR_AFTER_TONEMAPPING)
    uv, forca = g.no("ScreenPosition")["ViewportUV"], g.ajuste("Force", (0.0, 0.0, 0.0, 0.0))
    s = g.codigo("MindScreen.ush", "MindScreenUv", 4, {"Uv": uv, "Force": forca, "ViewSize": g.no("ViewSize")}, {"Green": 2, "Marks": 2})
    ler = lambda onde, canal: g.canais(g.no("SceneTexture", {"UVs": onde}, scene_texture_id=unreal.SceneTextureId.PPI_POST_PROCESS_INPUT0, filtered=True)["Color"], canal)
    cor = g.no("AppendVector", {"A": g.no("AppendVector", {"A": ler(g.canais(s["return"], "rg"), "r"), "B": ler(s["Green"], "g")}), "B": ler(g.canais(s["return"], "ba"), "b")})
    g.na_tela("SubstratePostProcess", g.codigo("MindScreen.ush", "MindScreen", 3, {
        "Uv": s["Green"], "ScreenUv": uv, "Color": cor, "Marks": s["Marks"], "Force": forca, "HitColor": g.canais(g.ajuste("HitColor", (1.0, 0.25, 0.35)), "rgb"), "Keep": g.canais(g.ajuste("Keep", (1.0, 0.08, 0.19)), "rgb"), "Time": g.tempo()}))
    return g


def _da_interface(nome, texturas=None):
    return _material(nome, texturas, material_domain=unreal.MaterialDomain.MD_UI, blend_mode=unreal.BlendMode.BLEND_TRANSLUCENT)


def rosacea():
    g = _da_interface("M_Rosace")
    s = g.codigo("MindScreen.ush", "MindRosace", 3, {"Uv": g.uv(), "Inner": g.ajuste("Inner", 0.48), "Look": g.ajuste("Look", (1.0, 1.0, 1.0, 0.0)), "Tint": g.canais(g.ajuste("Tint", (1.0, 1.0, 1.0)), "rgb"), "Time": g.tempo()}, {"Opacity": 1})
    g.na_tela("SubstrateUI", s["return"], s["Opacity"])
    return g


def fundo_dos_menus():
    g = _da_interface("M_Backdrop")
    s = g.codigo("MindScreen.ush", "MindBackdrop", 3, {"Uv": g.uv(), "Page": g.ajuste("Page", (1920.0, 1080.0, 1.0, 0.0))}, {"Opacity": 1})
    g.na_tela("SubstrateUI", s["return"], s["Opacity"])
    return g


def portao_da_tela():
    g = _da_interface("M_GateUi", RUIDO)
    s = g.codigo("MindScreen.ush", "MindGateUi", 3, {"Noise": g.imagem("noise_tex"), "Uv": g.uv(), "Arch": g.ajuste("Arch", (300.0, 480.0, 226.0, 0.84)), "Tint": g.canais(g.ajuste("Tint", (0.4, 0.6, 1.0)), "rgb"), "Focus": g.ajuste("Focus", 0.0), "Time": g.tempo()}, {"Opacity": 1})
    g.na_tela("SubstrateUI", s["return"], s["Opacity"])
    return g


def arco_do_menu():
    g = _da_interface("M_Arcade")
    s = g.codigo("MindScreen.ush", "MindArcade", 3, {"Uv": g.uv(), "Arch": g.ajuste("Arch", (540.0, 994.0, 414.8, 0.84)), "Rose": g.canais(g.ajuste("Rose", (270.0, 158.0, 0.0, 0.0)), "rg"), "Time": g.tempo()}, {"Opacity": 1})
    g.na_tela("SubstrateUI", s["return"], s["Opacity"])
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


MESTRES = (faisca, brasa, palha, petala, pedaco, sangue, gota, fumaca, fumo, figura, crescente, rastro, fantasma, onda, marca_no_chao, chuva, respingo,
           tiro, raio, cauda, coluna, esfera, caveira, assombracao, selo, vortice, corpo, abismo, sol_negro, vidro, corvo, tela, rosacea, fundo_dos_menus, portao_da_tela, arco_do_menu)
