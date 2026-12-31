"""Materiais-mestre do herói, das armas, dos bonecos e dos inimigos. As contas estão em Shaders/MindCharacter.ush."""
import unreal

import os

from mind_comum import FEITO, PERSONAGENS, abrir_ou_criar, atual, aviso, dados, editor, gravar, ler, linear, marca
from mind_grafo import ACABAMENTO, PONTILHADO, Grafo, gravar_instancia, shader_de

PASTA = f"{PERSONAGENS}/Materials"
PERFIL_DE_PELE = f"{PASTA}/SSP_Skin"
MATERIAIS_JSON = dados("materiais.json")
# posição de cada valor nos dados próprios de cada ator: a mesma lista de Core/MindPrimitiveData.h. As cores ocupam quatro
FLASH, FLASH_COR, DISSOLVE, AURA, OLHOS, CARGA = 0, 1, 5, 6, 10, 11
MASCARADO = dict(blend_mode=unreal.BlendMode.BLEND_MASKED)
# sem Nanite: medido com 18 inimigos, ele custa 0,8 ms a mais que os níveis de detalhe de importar_personagens.py
OSSOS = ("SKELETAL_MESH",)
# as camadas do conjunto de acabamentos, na ordem de Scripts/blender/acabamento.py: quantos metros cada imagem cobre
CAMADAS = {"ferro": 0.34, "aco": 0.40, "couro": 0.30, "madeira": 0.42, "osso": 0.22, "pano": 0.20, "fibra": 0.24, "pele": 0.085}
# a camada de cada entrada da paleta: aço, fio, metal escuro, ouro, couro, gema, pelo, madeira, osso, dente, cabelo, corda, pano, trapo, ferro e pano vermelho
ACABADOS = ("aco", "aco", "ferro", "aco", "couro", "osso", "fibra", "madeira", "osso", "osso", "fibra", "fibra", "pano", "pano", "ferro", "pano")
# nas armas do herói os mesmos números são outra coisa: o 5 é a gema e o 6 o canal das runas
ACABADOS_DAS_ARMAS = ("aco", "aco", "ferro", "aco", "couro", "aco", "ferro", "madeira", "osso", "aco", "ferro", "fibra", "pano", "pano", "ferro", "pano")
# quantos metros de pele cabem de lado a lado da textura de cada espécie
PELE_M = {"mon_orc": 2.1, "mon_goblin": 1.75}
# a trama das roupas vista de perto: camada, metros de pano de lado a lado do mapa e força
TRAMAS = {"casual": ("pano", 1.97, 0.9), "boots": ("couro", 0.64, 0.55)}
# muda a cada quadro: o TSR soma os pontos numa transparência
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


def _acabado(g, uv=None, acabados=ACABADOS, vezes=1.0):
    """O acabamento de cada ponto do equipamento, pelo número de material. O UV dessas malhas está em metros."""
    nomes = list(CAMADAS)
    lista = ", ".join(f"float2({vezes / CAMADAS[nome]:.5g}, {nomes.index(nome)})" for nome in acabados)
    return g.acabamento(g.no("Custom", {"Uv": uv or g.uv(), "Ids": g.uv(canal=1)}, description="Camada do acabamento", output_type=("tipo", 3), inputs=("entradas", ("Uv", "Ids")),
                             code=f"static const float2 Layers[16] = {{ {lista} }};\nconst float2 Layer = Layers[clamp(int(Ids.x * 16.0), 0, 15)];\nreturn float3(Uv * Layer.x, Layer.y);"))


def trama(nome):
    if nome in TRAMAS:
        camada, metros, forca = TRAMAS[nome]
        return {"FinishLayer": float(list(CAMADAS).index(camada)), "FinishTiles": metros / CAMADAS[camada], "FinishStrength": forca}


def acabamento():
    """Empilha as oito imagens. Sem o acervo neste computador, fica o conjunto que já existe."""
    arquivos = [f"{FEITO}/texturas/gear/acab_{nome}.png" for nome in CAMADAS]
    if not all(map(os.path.exists, arquivos)) and editor.does_asset_exist(ACABAMENTO):
        return
    assinatura = marca(*map(ler, arquivos), 1)
    if not atual(ACABAMENTO, assinatura):
        conjunto = unreal.MindCharacterLibrary.build_texture_array(ACABAMENTO, arquivos)
        if not conjunto:
            raise RuntimeError("não montou o conjunto de acabamentos")
        gravar(conjunto, assinatura)
        aviso("conjunto de acabamentos refeito")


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
    }, {"Normal": 3, "Specular": 1, "Roughness": 1, "Occlusion": 1, "Opacity": 1, "Emissive": 3})
    _acender(g, s, "SUBSURFACE_PROFILE", PERFIL_DE_PELE, Metallic=g.valor(0.0), Opacity=s["Opacity"])
    g.liga(s["Occlusion"], "AMBIENT_OCCLUSION")
    return g


def _roupa(nome, modelo, textura):
    g = Grafo(nome, "hero_cloth", {"albedo_tex": (f"hero/tex/{textura}_albedo", "COLOR"), "normal_tex": (f"hero/tex/{textura}_normal", "NORMAL"), "orm_tex": (f"hero/tex/{textura}_orm", "MASKS")}, usos=OSSOS, pasta=PASTA, two_sided=True)
    uv = g.no("Multiply", {"A": g.uv(), "B": g.parametro("uv_scale")})
    ajustes = {"NormalStrength": "normal_strength", "RoughnessMul": "roughness_mul", "SpecularLevel": "specular", "MetallicMul": "metallic_mul", "Absorb": "absorb", "WetRough": "wet_rough",
               "BacklightAmount": "backlight_amount", "RimAmount": "rim_amount"}
    fio = g.no("Custom", {"Uv": g.uv(), "Tiles": g.ajuste("FinishTiles", 1.0), "Layer": g.ajuste("FinishLayer", 5.0)}, description="Trama", output_type=("tipo", 3), inputs=("entradas", ("Uv", "Tiles", "Layer")), code="return float3(Uv * Tiles, Layer);")
    s = g.codigo("MindCharacter.ush", "MindCloth", 3, {
        "Albedo": g.amostra("albedo_tex", uv)["RGB"], "Orm": g.amostra("orm_tex", uv)["RGB"], "NormalMap": g.amostra("normal_tex", uv)["RGB"], "WorldNormal": g.no("VertexNormalWS"), "FrontFace": g.no("TwoSidedSign"),
        "Tint": g.parametro("tint"), "Lining": g.parametro("lining"), "UseLining": g.parametro("use_lining"), **{entrada: g.parametro(chave) for entrada, chave in ajustes.items()},
        "Weave": g.acabamento(fio), "WeaveStrength": g.ajuste("FinishStrength", 0.0), **_clarao(g),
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
        "Albedo": cor["RGBA"], "NormalMap": g.amostra("normal_tex", uv)["RGB"], "Dither": pontilhado, "Tint": g.parametro("tint"), "Scissor": g.parametro("scissor"), "RoughnessBase": g.parametro("roughness_base"), "VertexColor": g.no("VertexColor"), **_clarao(g),
    }, {"Normal": 3, "Scatter": 1, "Specular": 1, "Roughness": 1, "Backlit": 1, "Mask": 1, "Emissive": 3})
    _acender(g, s, "HAIR", Metallic=s["Scatter"], Backlit=s["Backlit"])
    g.liga(s["Mask"], "OPACITY_MASK")
    return g


def _comum(nome, uma_textura, sombra=False, **propriedades):
    """Material comum da Godot com textura de cor e recorte: olhos, sobrancelhas e cílios. `sombra`: a cor do vértice escurece a cor e o brilho."""
    g = Grafo(nome, "StandardMaterial3D", {"albedo_texture": (uma_textura, "COLOR")}, usos=OSSOS, pasta=PASTA, **propriedades)
    cor = g.amostra("albedo_texture", g.uv())
    especular = g.no("Custom", {"Specular": g.parametro("metallic_specular")}, description="Especular da Godot", include_file_paths=["/Project/MindCommon.ush"], output_type=("tipo", 1),
                     code="return MindSpecular(Specular);", inputs=("entradas", ("Specular",)))
    base = g.no("Multiply", {"A": cor["RGB"], "B": g.parametro("albedo_color")})
    if sombra:
        luz = g.no("VertexColor")["G"]
        base, especular = g.no("Multiply", {"A": base, "B": luz}), g.no("Multiply", {"A": especular, "B": luz})
    g.superficie(BaseColor=base, Metallic=g.parametro("metallic"), Specular=especular, Roughness=g.parametro("roughness"))
    return g, cor


def olho():
    # a sombra das pálpebras e dos cílios vem na malha
    return _comum("M_Eye", "hero/tex/eye_albedo", sombra=True)[0]


def pelo():
    g, cor = _comum("M_HairCard", "hero/tex/brow_albedo", two_sided=True, opacity_mask_clip_value=0.35, **MASCARADO)
    g.liga(cor["A"], "OPACITY_MASK")
    return g


def metal():
    g = Grafo("M_Metal", "StandardMaterial3D", usos=OSSOS, pasta=PASTA)
    g.superficie(BaseColor=g.parametro("albedo_color"), Metallic=g.parametro("metallic"), Specular=g.valor(0.5), Roughness=g.parametro("roughness"))
    return g


def arma():
    g = Grafo("M_Weapon", "weapon", {"runes_tex": ("weapons/runes", "LINEAR_COLOR"), "water_tex": ("fx/noise", "LINEAR_COLOR")}, usos=OSSOS, pasta=PASTA, **MASCARADO)
    uv, parada, tempo = g.uv(), g.parada(), g.tempo()
    agua = lambda codigo: g.no("Custom", {"Local": parada, "Time": tempo}, description="Água na lâmina", output_type=("tipo", 2), code=f"return {codigo};", inputs=("entradas", ("Local", "Time")))
    paleta = _paleta(g, MATERIAIS_JSON["weapon"]["parametros"])
    s = g.codigo("MindCharacter.ush", "MindWeapon", 3, {
        "PalColor": paleta["return"], "PalSurface": paleta["Surface"], "Id": paleta["Id"], "Detail": _acabado(g, acabados=ACABADOS_DAS_ARMAS, vezes=1.4),
        "Patina": g.amostra("water_tex", agua("float2(Local.x * 2.3 + Local.z * 1.9, Local.y * 1.15 + 0.37)"))["RGBA"], "Grind": g.amostra("water_tex", agua("float2(Local.y * 21.0, (Local.x + Local.z) * 0.9)"))["B"],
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
    poros = g.no("Custom", {"Uv": uv, "Tiles": g.ajuste("PoreTiles", 24.0)}, description="Poros", output_type=("tipo", 3), inputs=("entradas", ("Uv", "Tiles")), code=f"return float3(Uv * Tiles, {list(CAMADAS).index('pele')});")
    s = g.codigo("MindCharacter.ush", "MindMonsterSkin", 3, {
        "Albedo": g.amostra("albedo_tex", uv)["RGB"], "Orm": g.amostra("orm_tex", uv)["RGB"], "NormalMap": g.amostra("normal_tex", uv)["RGB"], "Pores": g.acabamento(poros), **corpo,
        "Tint": g.parametro("tint"), "Desaturate": g.parametro("desaturate"), "PaintColor": g.parametro("paint_color"), "Paint": g.parametro("paint"), **morte,
    }, {"Normal": 3, "Specular": 1, "Roughness": 1, "Occlusion": 1, "Mask": 1, "Emissive": 3})
    # sem o espalhamento de luz da pele humana: com 18 em cena ele custava 0,4 ms, e nesta distância não se vê
    _acender(g, s, Metallic=g.valor(0.0))
    g.liga(s["Occlusion"], "AMBIENT_OCCLUSION")
    g.liga(g.aberto(s["Mask"]), "OPACITY_MASK")
    return g


def _equipamento(nome, material, texturas=None, usos=OSSOS):
    """Com `texturas` (relevo e máscara), um material só para a peça inteira; sem elas, o acabamento de cada entrada da paleta."""
    g, parada, corpo, morte = _monstro(nome, texturas or {}, usos)
    paleta = _paleta(g, MATERIAIS_JSON[material]["parametros"])
    if texturas:
        uv = g.uv(0.7)
        acabado = g.no("Custom", {"NormalMap": g.amostra("normal_tex", uv)["RGB"], "Arm": g.amostra("orm_tex", uv)["RGB"]}, description="Pedra", output_type=("tipo", 4), inputs=("entradas", ("NormalMap", "Arm")),
                       code="return float4(NormalMap.xy * 0.5 + 0.5, Arm.g - 0.25, Arm.r * Arm.r * 0.62);")
    else:
        acabado = _acabado(g)
    mancha = g.no("Custom", {"Local": parada}, description="Manchas de ferrugem", output_type=("tipo", 2), code="return Local.xy * 1.7 + Local.z;", inputs=("entradas", ("Local",)))
    s = g.codigo("MindCharacter.ush", "MindMonsterGear", 3, {
        "PalColor": paleta["return"], "PalSurface": paleta["Surface"], "Id": paleta["Id"], "Detail": acabado, "Blot": g.amostra("noise_tex", mancha)["R"],
        **corpo, "Time": g.tempo(), "GlowColor": g.parametro("glow_color"), **morte,
    }, {**SAIDAS, "Mask": 1, "Emissive": 3})
    _acender(g, s, Metallic=s["Metallic"])
    g.liga(s["Occlusion"], "AMBIENT_OCCLUSION")
    g.liga(g.aberto(s["Mask"]), "OPACITY_MASK")
    return g


def equipamento_de_monstro():
    return _equipamento("M_MonsterGear", "mon_gear")


def pedra_do_portal():
    """O arco usa a conta do equipamento dos monstros, com paleta própria."""
    return _equipamento("M_PortalStone", "portal_stone", {"normal_tex": ("acervo/env/rock_01_nor", "NORMAL"), "orm_tex": ("acervo/env/rock_01_arm", "MASKS")}, ())


def olho_de_monstro():
    g = Grafo("M_MonsterEye", "monster_eye", {"tex": ("monsters/olho", "COLOR")}, usos=OSSOS, pasta=PASTA, **MASCARADO)
    s = g.codigo("MindCharacter.ush", "MindMonsterEye", 3, {
        "Texel": g.amostra("tex", g.uv())["RGBA"], "GlowColor": g.parametro("glow_color"), "Energy": g.parametro("energy"), "Eyes": g.parametro("eyes", OLHOS), "Dissolve": g.parametro("dissolve", DISSOLVE)}, {"Mask": 1, "Emissive": 3})
    g.superficie(BaseColor=s["return"], Metallic=g.valor(0.0), Specular=g.valor(0.98), Roughness=g.valor(0.08), EmissiveColor=s["Emissive"])
    g.liga(g.aberto(s["Mask"]), "OPACITY_MASK")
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
        valores |= {"Tint": linear({c: base[c] * dado["tint"][c] for c in "rgba"}).to_tuple(), "Paint": float(dado["paint"]), "PaintColor": linear(dado["paint_color"]).to_tuple(), "PoreTiles": PELE_M[nome] / CAMADAS["pele"]}
    return gravar_instancia(f"{PASTA}/MI_{modelo}_{nome}", f"{PASTA}/MI_{nome}", {chave: valor for chave, valor in valores.items() if chave != "GlowColor" or not pele})


def do_foco(parte, cor):
    """MI_<malha>_weapon: a cor das runas de cada foco do mago."""
    return gravar_instancia(f"{PASTA}/MI_{parte}_weapon", f"{PASTA}/MI_weapon", {"RuneColor": linear(cor).to_tuple()})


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
