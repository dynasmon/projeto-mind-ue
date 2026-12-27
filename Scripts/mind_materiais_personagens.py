"""Materiais-mestre do herói, das armas, dos bonecos e dos inimigos. As contas estão em Shaders/MindCharacter.ush."""
import unreal

from mind_comum import PERSONAGENS, abrir_ou_criar, atual, dados, gravar, linear, marca
from mind_grafo import Grafo, gravar_instancia, shader_de

PASTA = f"{PERSONAGENS}/Materials"
PERFIL_DE_PELE = f"{PASTA}/SSP_Skin"
MATERIAIS_JSON = dados("materiais.json")
# posição de cada valor nos dados próprios de cada ator: a mesma lista de Core/MindPrimitiveData.h. As cores ocupam quatro
FLASH, FLASH_COR, DISSOLVE, AURA, OLHOS, CARGA = 0, 1, 5, 6, 10, 11
MASCARADO = dict(blend_mode=unreal.BlendMode.BLEND_MASKED)
OSSOS = ("SKELETAL_MESH",)
# muda a cada quadro: o TSR soma os pontos numa transparência
PONTILHADO = "InterleavedGradientNoise(Parameters.SvPosition.xy, ResolvedView.StateFrameIndexMod8)"
SAIDAS = {"Normal": 3, "Metallic": 1, "Specular": 1, "Roughness": 1, "Occlusion": 1}


def _clarao(g):
    return {"Wetness": g.global_("Wetness"), "Flash": g.parametro("flash", FLASH), "FlashColor": g.parametro("flash_color", FLASH_COR)}


def _paleta(g, material):
    """Cor e superfície do vértice, pelo número de material gravado no segundo UV."""
    cores = [linear(cor).to_tuple() for cor in material["pal_color"]]
    lista = lambda valores: ", ".join("float4(%s)" % ", ".join(f"{v:.6g}" for v in valor) for valor in valores)
    return g.no("Custom", {"Uv": g.uv(canal=1)}, description="Paleta", output_type=("tipo", 4), inputs=("entradas", ("Uv",)), additional_outputs=("saidas", (("Surface", 4), ("Id", 1))),
                code=f"static const float4 Colors[16] = {{ {lista(cores)} }};\nstatic const float4 Surfaces[16] = {{ {lista(material['pal_mr'])} }};\n"
                     "const int Index = clamp(int(Uv.x * 16.0), 0, 15);\nSurface = Surfaces[Index];\nId = Index;\nreturn Colors[Index];")


def _altura(g, dividir=None):
    """Altura acima dos pés, em metros; com `dividir`, de 0 nos pés a 1 na cabeça."""
    entradas = {"WorldPosition": g.posicao(), "Pivot": g.pivo(), **({"Height": dividir} if dividir else {})}
    conta = "(WorldPosition.z - Pivot.z) * 0.01"
    return g.no("Custom", entradas, description="Altura no corpo", output_type=("tipo", 1), inputs=("entradas", tuple(entradas)), code=f"return saturate({conta} / Height);" if dividir else f"return {conta};")


def _acender(g, s, modelo=None, perfil=None, **extra):
    entradas = {"BaseColor": s["return"], "Normal": s["Normal"], "Specular": s["Specular"], "Roughness": s["Roughness"], "EmissiveColor": s["Emissive"], **extra}
    g.superficie(modelo, perfil, **entradas)


def pele():
    g = Grafo("M_Skin", "hero_skin", {"albedo_tex": ("hero/tex/skin_albedo", "COLOR"), "normal_tex": ("hero/tex/skin_normal", "NORMAL"), "orm_tex": ("hero/tex/skin_orm", "MASKS")}, usos=OSSOS, pasta=PASTA)
    uv = g.uv()
    s = g.codigo("MindCharacter.ush", "MindSkin", 3, {
        "Albedo": g.amostra("albedo_tex", uv)["RGB"], "Orm": g.amostra("orm_tex", uv)["RGB"], "NormalMap": g.amostra("normal_tex", uv)["RGB"], "WorldNormal": g.no("VertexNormalWS"),
        "Tint": g.parametro("tint"), "Sss": g.parametro("sss"), "NormalStrength": g.parametro("normal_strength"), **_clarao(g),
    }, {"Normal": 3, "Specular": 1, "Roughness": 1, "Opacity": 1, "Emissive": 3})
    _acender(g, s, "SUBSURFACE_PROFILE", PERFIL_DE_PELE, Metallic=g.valor(0.0), Opacity=s["Opacity"])
    return g


def _roupa(nome, modelo, textura):
    g = Grafo(nome, "hero_cloth", {"albedo_tex": (f"hero/tex/{textura}_albedo", "COLOR"), "normal_tex": (f"hero/tex/{textura}_normal", "NORMAL"), "orm_tex": (f"hero/tex/{textura}_orm", "MASKS")}, usos=OSSOS, pasta=PASTA, two_sided=True)
    uv = g.no("Multiply", {"A": g.uv(), "B": g.parametro("uv_scale")})
    ajustes = {"NormalStrength": "normal_strength", "RoughnessMul": "roughness_mul", "SpecularLevel": "specular", "MetallicMul": "metallic_mul", "Absorb": "absorb", "WetRough": "wet_rough",
               "BacklightAmount": "backlight_amount", "RimAmount": "rim_amount"}
    s = g.codigo("MindCharacter.ush", "MindCloth", 3, {
        "Albedo": g.amostra("albedo_tex", uv)["RGB"], "Orm": g.amostra("orm_tex", uv)["RGB"], "NormalMap": g.amostra("normal_tex", uv)["RGB"], "WorldNormal": g.no("VertexNormalWS"), "FrontFace": g.no("TwoSidedSign"),
        "Tint": g.parametro("tint"), "Lining": g.parametro("lining"), "UseLining": g.parametro("use_lining"), **{entrada: g.parametro(chave) for entrada, chave in ajustes.items()}, **_clarao(g),
    }, {**SAIDAS, "Fuzz": 3, "Emissive": 3})
    _acender(g, s, modelo, Metallic=s["Metallic"], **({"FuzzColor": s["Fuzz"], "FuzzAmount": g.valor(0.55)} if modelo else {}))
    g.liga(s["Occlusion"], "AMBIENT_OCCLUSION")
    return g


def tecido():
    return _roupa("M_Cloth", "CLOTH", "casual")


def couro():
    return _roupa("M_Leather", None, "boots")


def cabelo():
    g = Grafo("M_Hair", "hero_hair", {"albedo_tex": ("hero/tex/hair_long_albedo", "COLOR"), "normal_tex": ("hero/tex/hair_long_normal", "NORMAL")}, usos=OSSOS, pasta=PASTA, two_sided=True, opacity_mask_clip_value=0.0, **MASCARADO)
    uv = g.uv()
    cor = g.amostra("albedo_tex", uv)
    pontilhado = g.no("Custom", {}, description="Pontilhado que muda a cada quadro", output_type=("tipo", 1), code=f"return {PONTILHADO};", inputs=("entradas", ()))
    s = g.codigo("MindCharacter.ush", "MindHair", 3, {
        "Albedo": cor["RGBA"], "NormalMap": g.amostra("normal_tex", uv)["RGB"], "Dither": pontilhado, "Tint": g.parametro("tint"), "Scissor": g.parametro("scissor"), "RoughnessBase": g.parametro("roughness_base"), **_clarao(g),
    }, {"Normal": 3, "Scatter": 1, "Specular": 1, "Roughness": 1, "Backlit": 1, "Mask": 1, "Emissive": 3})
    _acender(g, s, "HAIR", Metallic=s["Scatter"], Backlit=s["Backlit"])
    g.liga(s["Mask"], "OPACITY_MASK")
    return g


def _comum(nome, uma_textura, **propriedades):
    """Material comum da Godot com textura de cor e recorte: olhos, sobrancelhas e cílios."""
    g = Grafo(nome, "StandardMaterial3D", {"albedo_texture": (uma_textura, "COLOR")}, usos=OSSOS, pasta=PASTA, **propriedades)
    cor = g.amostra("albedo_texture", g.uv())
    especular = g.no("Custom", {"Specular": g.parametro("metallic_specular")}, description="Especular da Godot", include_file_paths=["/Project/MindCommon.ush"], output_type=("tipo", 1),
                     code="return MindSpecular(Specular);", inputs=("entradas", ("Specular",)))
    g.superficie(BaseColor=g.no("Multiply", {"A": cor["RGB"], "B": g.parametro("albedo_color")}), Metallic=g.parametro("metallic"), Specular=especular, Roughness=g.parametro("roughness"))
    return g, cor


def olho():
    return _comum("M_Eye", "hero/tex/eye_albedo")[0]


def pelo():
    g, cor = _comum("M_HairCard", "hero/tex/brow_albedo", two_sided=True, opacity_mask_clip_value=0.35, **MASCARADO)
    g.liga(cor["A"], "OPACITY_MASK")
    return g


def metal():
    g = Grafo("M_Metal", "StandardMaterial3D", usos=OSSOS, pasta=PASTA)
    g.superficie(BaseColor=g.parametro("albedo_color"), Metallic=g.parametro("metallic"), Specular=g.valor(0.5), Roughness=g.parametro("roughness"))
    return g


def arma():
    g = Grafo("M_Weapon", "weapon", {"runes_tex": ("weapons/runes", "LINEAR_COLOR"), "detail_normal": ("weapons/metal_normal", "NORMAL"), "detail_orm": ("weapons/metal_orm", "MASKS"), "water_tex": ("fx/noise", "LINEAR_COLOR")}, usos=(), pasta=PASTA, **MASCARADO)
    uv, detalhe, parada, tempo = g.uv(), g.uv(6.0), g.parada(), g.tempo()
    agua = lambda codigo: g.no("Custom", {"Local": parada, "Time": tempo}, description="Água na lâmina", output_type=("tipo", 2), code=f"return {codigo};", inputs=("entradas", ("Local", "Time")))
    paleta = _paleta(g, MATERIAIS_JSON["weapon"]["parametros"])
    s = g.codigo("MindCharacter.ush", "MindWeapon", 3, {
        "PalColor": paleta["return"], "PalSurface": paleta["Surface"], "Id": paleta["Id"], "DetailNormal": g.amostra("detail_normal", detalhe)["RGB"], "DetailOrm": g.amostra("detail_orm", detalhe)["RGB"],
        "Runes": g.canais(g.amostra("runes_tex", uv), "rg"), "Uv": uv,
        "WaterA": g.amostra("water_tex", agua("float2(Local.x * 5.0 + Local.z * 3.0, Local.y * 0.30 + Time * 0.05)"))["RGBA"], "WaterB": g.amostra("water_tex", agua("float2(Local.x * 9.0, Local.y * 0.9 + Time * 0.55)"))["RGBA"],
        "VertexColor": g.no("VertexColor"), "Local": parada, "VertexNormal": g.no("VertexNormalWS"), "ToCamera": g.no("CameraVectorWS"), "Time": tempo,
        "RuneColor": g.parametro("rune_color"), "Charge": g.parametro("charge", CARGA), "Dissolve": g.parametro("dissolve", DISSOLVE), "Rain": g.global_("Rain"), **_clarao_da_arma(g),
    }, {**SAIDAS, "Mask": 1, "Emissive": 3})
    _acender(g, s, Metallic=s["Metallic"])
    g.liga(s["Occlusion"], "AMBIENT_OCCLUSION")
    g.liga(s["Mask"], "OPACITY_MASK")
    return g


def _clarao_da_arma(g):
    # o shader original das armas não pisca com o golpe
    return {"Wetness": g.global_("Wetness"), "Flash": g.valor(0.0), "FlashColor": g.valor((0.0, 0.0, 0.0))}


def _abrir(g, mascara):
    """Quem fica entre a câmera e o herói se abre em volta dele. Na sombra e nos reflexos o corpo continua inteiro."""
    entradas = {"WorldPosition": g.posicao(), "Head": g.global_("Body0"), "Camera": g.no("CameraPositionWS")}
    aberto = g.no("Custom", entradas, description="Aberto em volta do herói", include_file_paths=["/Project/MindCharacter.ush"], output_type=("tipo", 1), inputs=("entradas", tuple(entradas)),
                  code=f"return MindOpenToHero(WorldPosition, Head.xyz, Camera, {PONTILHADO});")
    inteiro = g.valor(1.0)
    aberto = g.no("ShadowReplace", {"Default": aberto, "Shadow": inteiro})
    aberto = g.no("RayTracingQualitySwitch", {"Normal": aberto, "RayTraced": inteiro})
    return g.no("Multiply", {"A": mascara, "B": aberto})


def _monstro(nome, texturas, usos=OSSOS):
    g = Grafo(nome, "monster", {**texturas, "noise_tex": ("fx/noise", "LINEAR_COLOR")}, usos=usos, pasta=PASTA, two_sided=True, **MASCARADO)
    parada = g.parada()
    ruido = g.codigo("MindCharacter.ush", "MindShadeUv", 4, {"Local": parada})
    corpo = {"NoiseWide": g.amostra("noise_tex", g.canais(ruido, "rg"))["R"], "NoiseFine": g.amostra("noise_tex", g.canais(ruido, "ba"))["A"], "Up": _altura(g, g.parametro("height")),
             "VertexColor": g.no("VertexColor"), "WorldNormal": g.no("VertexNormalWS"), "ToCamera": g.no("CameraVectorWS")}
    aura = g.no("VectorParameter", parameter_name="Aura", default_value=("cor", (0.0, 0.0, 0.0, 0.0)), use_custom_primitive_data=True, primitive_data_index=AURA)
    morte = {"ShadowColor": g.parametro("shadow_color"), "Dissolve": g.parametro("dissolve", DISSOLVE), "Aura": aura["RGBA"], **_clarao(g)}
    return g, parada, corpo, morte


def pele_de_monstro():
    g, _, corpo, morte = _monstro("M_Monster", {"albedo_tex": ("monsters/tex/goblin_albedo", "COLOR"), "normal_tex": ("monsters/tex/goblin_normal", "NORMAL"), "orm_tex": ("monsters/tex/goblin_orm", "MASKS")})
    uv = g.uv()
    s = g.codigo("MindCharacter.ush", "MindMonsterSkin", 3, {
        "Albedo": g.amostra("albedo_tex", uv)["RGB"], "Orm": g.amostra("orm_tex", uv)["RGB"], "NormalMap": g.amostra("normal_tex", uv)["RGB"], **corpo,
        "Tint": g.parametro("tint"), "Desaturate": g.parametro("desaturate"), "PaintColor": g.parametro("paint_color"), "Paint": g.parametro("paint"), **morte,
    }, {"Normal": 3, "Specular": 1, "Roughness": 1, "Occlusion": 1, "Mask": 1, "Emissive": 3})
    # a pele deles também espalha a luz, com metade da força da humana
    _acender(g, s, "SUBSURFACE_PROFILE", PERFIL_DE_PELE, Metallic=g.valor(0.0), Opacity=g.valor(0.5))
    g.liga(s["Occlusion"], "AMBIENT_OCCLUSION")
    g.liga(_abrir(g, s["Mask"]), "OPACITY_MASK")
    return g


def _equipamento(nome, material, usos=OSSOS):
    g, parada, corpo, morte = _monstro(nome, {"normal_tex": ("weapons/metal_normal", "NORMAL"), "orm_tex": ("weapons/metal_orm", "MASKS")}, usos)
    uv, paleta = g.uv(5.0), _paleta(g, MATERIAIS_JSON[material]["parametros"])
    mancha = g.no("Custom", {"Local": parada}, description="Manchas de ferrugem", output_type=("tipo", 2), code="return Local.xy * 1.7 + Local.z;", inputs=("entradas", ("Local",)))
    s = g.codigo("MindCharacter.ush", "MindMonsterGear", 3, {
        "PalColor": paleta["return"], "PalSurface": paleta["Surface"], "Id": paleta["Id"], "DetailOrm": g.amostra("orm_tex", uv)["RGB"], "NormalMap": g.amostra("normal_tex", uv)["RGB"], "Blot": g.amostra("noise_tex", mancha)["R"],
        **corpo, "Time": g.tempo(), "GlowColor": g.parametro("glow_color"), **morte,
    }, {**SAIDAS, "Mask": 1, "Emissive": 3})
    _acender(g, s, Metallic=s["Metallic"])
    g.liga(s["Occlusion"], "AMBIENT_OCCLUSION")
    # só o que tem ossos anda por aí: o arco do portal fica no lugar
    g.liga(_abrir(g, s["Mask"]) if usos == OSSOS else s["Mask"], "OPACITY_MASK")
    return g


def equipamento_de_monstro():
    return _equipamento("M_MonsterGear", "mon_gear")


def pedra_do_portal():
    """O arco usa a conta do equipamento dos monstros, com paleta própria."""
    return _equipamento("M_PortalStone", "portal_stone", ())


def olho_de_monstro():
    g = Grafo("M_MonsterEye", "monster_eye", {"tex": ("monsters/tex/eye", "COLOR")}, usos=OSSOS, pasta=PASTA, **MASCARADO)
    s = g.codigo("MindCharacter.ush", "MindMonsterEye", 3, {
        "Texel": g.amostra("tex", g.uv())["RGBA"], "GlowColor": g.parametro("glow_color"), "Energy": g.parametro("energy"), "Eyes": g.parametro("eyes", OLHOS), "Dissolve": g.parametro("dissolve", DISSOLVE)}, {"Mask": 1, "Emissive": 3})
    g.superficie(BaseColor=s["return"], Metallic=g.valor(0.0), Specular=g.valor(0.98), Roughness=g.valor(0.08), EmissiveColor=s["Emissive"])
    g.liga(_abrir(g, s["Mask"]), "OPACITY_MASK")
    return g


def _boneco(nome, texturas):
    g = Grafo(nome, "dummy", {**texturas, "noise_tex": ("fx/noise", "LINEAR_COLOR")}, usos=(), pasta=PASTA, two_sided=True, **MASCARADO)
    ruido = g.codigo("MindCharacter.ush", "MindEmberUv", 4, {"Local": g.parada()})
    corpo = {"NoiseWide": g.amostra("noise_tex", g.canais(ruido, "rg"))["R"], "NoiseFine": g.amostra("noise_tex", g.canais(ruido, "ba"))["A"], "Height": _altura(g),
             "VertexColor": g.no("VertexColor"), "WorldNormal": g.no("VertexNormalWS"), "ToCamera": g.no("CameraVectorWS"),
             "Absorb": g.parametro("absorb"), "Ember": g.parametro("ember"), "Dissolve": g.parametro("dissolve", DISSOLVE), **_clarao(g)}
    return g, corpo


def _pronto(g, s):
    _acender(g, s, Metallic=s["Metallic"])
    g.liga(s["Occlusion"], "AMBIENT_OCCLUSION")
    g.liga(s["Mask"], "OPACITY_MASK")
    return g


def boneco():
    g, corpo = _boneco("M_Dummy", {"albedo_tex": ("env/tex/wood_diff", "COLOR"), "normal_tex": ("env/tex/wood_nor", "NORMAL"), "arm_tex": ("env/tex/wood_arm", "MASKS")})
    uv = g.no("Multiply", {"A": g.uv(), "B": g.parametro("uv_scale")})
    return _pronto(g, g.codigo("MindCharacter.ush", "MindDummy", 3, {
        "A": g.no("Multiply", {"A": g.amostra("albedo_tex", uv)["RGB"], "B": g.parametro("tint")}), "Arm": g.amostra("arm_tex", uv)["RGB"], "NormalScale": g.parametro("normal_strength"), "NormalMap": g.amostra("normal_tex", uv)["RGB"], "Glow": g.valor((0.0, 0.0, 0.0)), **corpo,
    }, {**SAIDAS, "Mask": 1, "Emissive": 3}))


def boneco_de_paleta():
    g, corpo = _boneco("M_DummyPalette", {"normal_tex": ("weapons/metal_normal", "NORMAL"), "arm_tex": ("weapons/metal_orm", "MASKS")})
    uv, paleta = g.uv(5.0), _paleta(g, MATERIAIS_JSON["dm_pal"]["parametros"])
    return _pronto(g, g.codigo("MindCharacter.ush", "MindDummyPalette", 3, {
        "PalColor": paleta["return"], "PalSurface": paleta["Surface"], "Id": paleta["Id"], "DetailArm": g.amostra("arm_tex", uv)["RGB"], "NormalStrength": g.parametro("normal_strength"), "NormalMap": g.amostra("normal_tex", uv)["RGB"], "Eyes": g.parametro("eyes", OLHOS), **corpo,
    }, {**SAIDAS, "Mask": 1, "Emissive": 3}))


MESTRES = (pele, tecido, couro, cabelo, olho, pelo, metal, arma, pele_de_monstro, equipamento_de_monstro, pedra_do_portal, olho_de_monstro, boneco, boneco_de_paleta)
# os do material comum e os que têm uma variação por paleta; o resto sai do nome do shader
POR_NOME = {"eye": "M_Eye", "brow": "M_HairCard", "lash": "M_HairCard", "metal_dark": "M_Metal", "casual": "M_Cloth", "suit": "M_Cloth", "coat": "M_Cloth", "portal_stone": "M_PortalStone"}
POR_SHADER = {"hero_skin": "M_Skin", "hero_cloth": "M_Leather", "hero_hair": "M_Hair", "weapon": "M_Weapon", "monster": "M_Monster", "monster_eye": "M_MonsterEye", "dummy": "M_Dummy"}


def mestre_de(nome):
    material = MATERIAIS_JSON[nome]
    if nome in POR_NOME:
        return POR_NOME[nome]
    if material["parametros"].get("use_palette"):
        return {"monster": "M_MonsterGear", "dummy": "M_DummyPalette"}[shader_de(material)]
    return POR_SHADER[shader_de(material)]


def da_classe(modelo, nome, dado):
    """MI_<modelo>_<material>: a cor da pele, a pintura e os olhos de cada classe (enemy.gd). A cor é multiplicada em sRGB, como lá."""
    pele = nome in ("mon_goblin", "mon_orc")
    base = MATERIAIS_JSON[nome]["parametros"].get("tint")
    valores = {"GlowColor": linear(dado["eye_color"]).to_tuple()}
    if pele:
        valores |= {"Tint": linear({c: base[c] * dado["tint"][c] for c in "rgba"}).to_tuple(), "Paint": float(dado["paint"]), "PaintColor": linear(dado["paint_color"]).to_tuple()}
    return gravar_instancia(f"{PASTA}/MI_{modelo}_{nome}", f"{PASTA}/MI_{nome}", {chave: valor for chave, valor in valores.items() if chave != "GlowColor" or not pele})


def perfil_de_pele():
    """Como a luz se espalha sob a pele: o padrão do motor, medido em pele clara, com o brilho mais fechado de pele molhada."""
    ajustes = dict(roughness0=0.70, roughness1=1.20, lobe_mix=0.80)
    if atual(PERFIL_DE_PELE, marca(ajustes)):
        return
    asset = abrir_ou_criar(PERFIL_DE_PELE, unreal.SubsurfaceProfile, unreal.SubsurfaceProfileFactory())
    perfil = asset.get_editor_property("settings")
    for chave, valor in ajustes.items():
        perfil.set_editor_property(chave, valor)
    asset.set_editor_property("settings", perfil)
    gravar(asset, marca(ajustes))
