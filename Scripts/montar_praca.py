"""Monta o nível da praça a partir de Dados/praca.json.

    Scripts\\mind.ps1 montar

Refaz só os atores marcados com a etiqueta "Praca": o que for acrescentado à mão no nível fica.
Cada ator leva também a etiqueta com o nome do objeto no JSON (é por ela que os testes o encontram) e a dos grupos dele.
"""
import math
import os
import sys

import unreal

sys.path.insert(0, os.path.join(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir()), "Scripts"))
from mind_comum import MALHAS, MATERIAIS, TEXTURAS, aviso, carregar, cor_de_8_bits, cor_de_luz, dados, editor, linear

NIVEL = "/Game/Mind/Maps/L_Praca"
CM = 100.0
OBJETOS = dados("praca.json")["objetos"]
EXTRA = dados("praca_extra.json")
AJUSTES = dados("praca_ajustes.json")
NAVEGACAO = dados("navegacao.json")
AMBIENTE = dados("ambiente.json")
LUZ = dados("iluminacao.json")
VISTA = dados("vistas.json")["largo"]
# até onde se anda, em cm: o fundo dos becos dos dois lados, os portões ao lado da catedral e o portão do sul
FUNDO_DOS_BECOS, FUNDO_NORTE, FUNDO_SUL = 2120, -2520, 2500
PERFIS = {1: "Praca", 9: "PracaCamera", 25: "PracaParede"}
# rampas invisíveis em que se anda; o que se vê ali é a guia e a escadaria
RAMPAS = ("Colisao/RampaMeioFio", "Colisao/Escadaria")
# formas que a Godot gera por código: plano do chão, quadro da chama e tronco de cone dos feixes
PRIMITIVAS = {"PlaneMesh": f"{MALHAS}/SM_ground_plane", "QuadMesh": "/Engine/BasicShapes/Plane", "CylinderMesh": f"{MALHAS}/SM_light_cone"}
# grupos sem conteúdo próprio viram pastas; a chuva e os respingos são um ator só, feito em chuva()
SEM_ATOR = {"Node3D", "StaticBody3D", "MultiMeshInstance3D"}
# não seguram a chuva: cabos finos, o horizonte pintado, a chama e os feixes de luz
ATRAVESSA = {"cables", "skyline", "QuadMesh", "CylinderMesh"}
LADO_DO_MAPA_M, PONTOS_DO_MAPA = 64.0, 1024

praca = unreal.MindPlazaLibrary
niveis = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
atores = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
canais = lambda *ligados: unreal.LightingChannels(*[canal in ligados for canal in range(3)])


def ajustar(alvo, **valores):
    for chave, valor in valores.items():
        alvo.set_editor_property(chave, valor)


def transformacao(objeto):
    u = objeto["unreal"]
    return unreal.Transform(location=u["pos_cm"], rotation=unreal.Quat(*u["quat_xyzw"]).rotator(), scale=u["escala"])


def rotulo(nome):
    """Nome no editor. A Godot chama os repetidos de "@SpotLight3D@2": aqui ganham um nome que diz o que são."""
    ultimo = nome.split("/")[-1]
    return {"@SpotLight3D": "FocoFachada", "@OmniLight3D": "BrilhoCampanario"}.get(ultimo.rsplit("@", 1)[0], ultimo) + ("_" + ultimo.rsplit("@", 1)[1] if ultimo.startswith("@") else "")


def nascer(objeto, classe, rotacao=None):
    u, nome = objeto["unreal"], objeto["nome"]
    ator = atores.spawn_actor_from_class(classe, unreal.Vector(*AJUSTES["mudou_de_lugar_cm"].get(nome, u["pos_cm"])), rotacao or unreal.Quat(*u["quat_xyzw"]).rotator())
    if not ator:
        raise RuntimeError(f"não criou {nome}")
    ator.set_actor_label(rotulo(nome))
    ajustar(ator, tags=["Praca", nome, *objeto.get("grupos", [])])
    ator.set_actor_scale3d(unreal.Vector(*u["escala"]))  # a luz direcional nasce com 2,5
    ator.set_folder_path("/".join(["Praca", *nome.split("/")[:-1]]))
    return ator


def malha(objeto):
    nome, extra = objeto["nome"], EXTRA.get(objeto["nome"], {})
    ator = nascer(objeto, unreal.StaticMeshActor)
    escala = list(objeto["unreal"]["escala"])
    if objeto["malha"] == "PlaneMesh":
        escala = [e * lado for e, lado in zip(escala, [*objeto["tamanho_m"][:1], objeto["tamanho_m"][-1], 1.0])]
    ator.set_actor_scale3d(unreal.Vector(*escala))
    componente = ator.static_mesh_component
    ajustar(componente, static_mesh=carregar(PRIMITIVAS.get(objeto["malha"]) or f"{MALHAS}/SM_{objeto['malha']}"))
    if objeto["malha"] in PRIMITIVAS:
        componente.set_material(0, carregar(f"{MATERIAIS}/MI_{objeto['materiais'][0].split('/')[-1].removesuffix('.tres')}"))
    # quem segura o corpo e a câmera são os volumes, não as malhas
    componente.set_collision_profile_name("NoCollision")
    # camada 2 do original (prédios, catedral, muros, portas): recebe os focos da fachada e não faz sombra da lua, que nasce atrás dela
    fundo = extra.get("layers") == 2
    ajustar(componente, lighting_channels=canais(0, 1) if fundo else canais(0), cast_shadow=not fundo and extra.get("cast_shadow", 1) != 0, can_ever_affect_navigation=False)

    # dados próprios da peça: cor e força da luminária, cor do feixe, semente da chama
    cor = extra.get("instance_shader_parameters/lamp_color") or extra.get("shader_parameter/color")
    if cor:
        cor = linear(cor)
        componente.set_default_custom_primitive_data_vector4(0, unreal.Vector4(cor.r, cor.g, cor.b, cor.a))
    if "instance_shader_parameters/lamp_power" in extra:
        componente.set_default_custom_primitive_data_float(4, extra["instance_shader_parameters/lamp_power"])
    if "shader_parameter/seed" in extra:
        componente.set_default_custom_primitive_data_float(0, extra["shader_parameter/seed"])
        ajustar(componente, bounds_scale=3.0)  # a chama fica de pé no material; a malha é um plano deitado
    if "feixe_falso" in objeto.get("grupos", []):
        ajustar(ator, hidden=True)  # só aparece quando a neblina volumétrica estiver desligada
    return ator


def luz(objeto):
    dado, extra, tipo = objeto["luz"], EXTRA.get(objeto["nome"], {}), objeto["tipo"]
    classe = {"OmniLight3D": unreal.PointLight, "SpotLight3D": unreal.SpotLight, "DirectionalLight3D": unreal.DirectionalLight}[tipo]
    ator = nascer(objeto, classe, praca.look_rotation(unreal.Quat(*objeto["godot"]["quat_xyzw"])))
    c = ator.light_component
    c.set_mobility(unreal.ComponentMobility.MOVABLE)
    ajustar(c, light_color=cor_de_luz(dado["cor"]), cast_shadows=dado["sombra"], use_temperature=False, lighting_channels=canais(1) if extra.get("light_cull_mask") == 2 else canais(0))
    nome = {"@SpotLight3D": "FocoFachada", "@OmniLight3D": "BrilhoCampanario"}.get(objeto["nome"].split("/")[-1].rsplit("@", 1)[0], objeto["nome"].split("/")[-1])
    # esta luz só tinge os prédios: não há nada no céu para o chão molhado refletir
    ajustar(c, specular_scale=LUZ["brilho_no_molhado"].get(nome, 1.0))
    if tipo == "DirectionalLight3D":
        # a neblina recebe uma única luz direcional: a que tem névoa no original
        ajustar(c, intensity=praca.lux(dado["energia"]), volumetric_scattering_intensity=dado["nevoa"], forward_shading_priority=int(dado["nevoa"] > 0),
                atmosphere_sun_light=False, light_source_angle=extra.get("light_angular_distance", 0.0))
        return ator
    # o fogo e a rosácea fazem sombra aqui; no original, não
    tamanho = LUZ["sombra_a_mais_e_tamanho_cm"].get(nome)
    ajustar(c, attenuation_radius=dado["alcance_m"] * CM, source_radius=tamanho or extra.get("light_size", 0.0) * CM, cast_shadows=dado["sombra"] or tamanho is not None)
    expoente = LUZ["queda_suave"].get(nome)
    if expoente:
        ajustar(c, use_inverse_squared_falloff=False, light_falloff_exponent=expoente, volumetric_scattering_intensity=dado["nevoa"] * LUZ["reforco_na_neblina"][nome],
                intensity=praca.soft_intensity(dado["energia"], dado["atenuacao"], LUZ["referencia_m"][nome], dado["alcance_m"], expoente))
    else:
        ajustar(c, use_inverse_squared_falloff=True, intensity_units=unreal.LightUnits.CANDELAS, volumetric_scattering_intensity=dado["nevoa"] * praca.fog_share(dado["atenuacao"]),
                intensity=praca.candelas(dado["energia"], dado["atenuacao"], LUZ["referencia_m"][nome]))
    if tipo == "SpotLight3D":
        ajustar(c, outer_cone_angle=dado["angulo"], inner_cone_angle=praca.spot_inner_angle(dado["angulo"], extra.get("spot_angle_attenuation", 1.0)))
        if dado["projetor"]:
            ajustar(c, light_function_material=carregar(f"{MATERIAIS}/M_RoseLight"))
    return ator


def colisao(objeto):
    forma = {**objeto["colisao"], **AJUSTES["outra_forma"].get(objeto["nome"], {})}
    ator = nascer(objeto, unreal.BlockingVolume)
    if forma["forma"] == "BoxShape3D":
        praca.set_box(ator, unreal.Vector(*forma["unreal_tamanho_cm"]))
    elif forma["forma"] == "CylinderShape3D":
        praca.set_cylinder(ator, forma["raio_m"], forma["altura_m"])
    else:
        praca.set_convex(ator, [unreal.Vector(*ponto) for ponto in forma["pontos"]])
    ator.brush_component.set_collision_profile_name("PracaRampa" if objeto["nome"].startswith(RAMPAS) else PERFIS[forma["camadas"]])
    return ator


def marcador(objeto):
    rotacao = praca.look_rotation(unreal.Quat(*objeto["godot"]["quat_xyzw"]))
    if "boneco_spawn" not in objeto.get("grupos", []):
        # no JSON a posição é a dos pés; na Unreal, quem nasce fica com o centro da cápsula neste ponto
        inicio = nascer(objeto, unreal.PlayerStart, rotacao)
        inicio.add_actor_world_offset(unreal.Vector(0, 0, inicio.root_component.get_scaled_capsule_half_height()), False, False)
        return inicio
    ator = nascer(objeto, unreal.MindDummySpawn, rotacao)
    ajustar(ator, hp=objeto["meta"]["hp"], model=objeto["meta"]["modelo"])
    return ator


def sonda(objeto):
    """Reflexo fixo, para quando o Lumen estiver desligado."""
    ator = nascer(objeto, unreal.BoxReflectionCapture)
    x, y, z = EXTRA["Sonda"]["size"]
    ator.set_actor_scale3d(unreal.Vector(x * CM / 2, z * CM / 2, y * CM / 2))
    deslocamento = EXTRA["Sonda"]["origin_offset"]
    ajustar(ator.capture_component, capture_offset=unreal.Vector(deslocamento[0] * CM, deslocamento[2] * CM, deslocamento[1] * CM), box_transition_distance=100.0)
    return ator


def avulso(classe, nome, posicao=(0, 0, 0)):
    """Ator que o JSON não traz: céu, neblina, ajuste de imagem e volume de navegação."""
    ator = atores.spawn_actor_from_class(classe, unreal.Vector(*posicao))
    ator.set_actor_label(nome)
    ajustar(ator, tags=["Praca", "Ambiente/" + nome])
    ator.set_folder_path("Praca/Ambiente")
    return ator


def neblina(c):
    """A Godot soma duas neblinas por metro: uma de cor constante e a volumétrica, que recebe as luzes. Na Unreal elas viram uma só:
    a extinção é a soma, só a parte volumétrica espalha luz e a cor constante entra como brilho próprio."""
    constante, volumetrica = AMBIENTE["fog_density"], AMBIENTE["volumetric_fog_density"]
    total = constante + volumetrica
    cor = [canal * AMBIENTE["fog_light_energy"] for canal in linear(AMBIENTE["fog_light_color"]).to_tuple()[:3]]
    brilho = linear(AMBIENTE["volumetric_fog_emission"]).to_tuple()[:3]
    albedo = linear(AMBIENTE["volumetric_fog_albedo"]).to_tuple()[:3]
    # unidades do motor: a densidade é por 1000 cm e em potência de 2; a volumétrica usa metade dela; o brilho próprio é por 10000 cm
    densidade = constante / CM * 1000 / math.log(2)
    ajustar(c, fog_density=densidade, fog_height_falloff=LUZ["neblina"]["queda_com_altura"], fog_cutoff_distance=LUZ["neblina"]["sem_neblina_depois_de_m"] * CM,
            fog_inscattering_luminance=unreal.LinearColor(*cor, 1.0), enable_volumetric_fog=True, volumetric_fog_distance=AMBIENTE["volumetric_fog_length"] * CM,
            volumetric_fog_scattering_distribution=AMBIENTE["volumetric_fog_anisotropy"], volumetric_fog_extinction_scale=total / CM / (densidade / 1000 / 2),
            volumetric_fog_albedo=cor_de_8_bits([a * volumetrica / total for a in albedo]),
            volumetric_fog_emissive=unreal.LinearColor(*[(c1 * constante + c2 * volumetrica) / CM * 10000 for c1, c2 in zip(cor, brilho)], 1.0))


def ambiente():
    ceu = avulso(unreal.StaticMeshActor, "Ceu")
    ceu.set_actor_scale3d(unreal.Vector(2000, 2000, 2000))
    c = ceu.static_mesh_component
    ajustar(c, static_mesh=carregar("/Engine/BasicShapes/Sphere"), cast_shadow=False, affect_dynamic_indirect_lighting=False, affect_distance_field_lighting=False, visible_in_ray_tracing=False, can_ever_affect_navigation=False)
    c.set_material(0, carregar(f"{MATERIAIS}/MI_sky"))
    c.set_collision_profile_name("NoCollision")

    luz_do_ceu = avulso(unreal.SkyLight, "LuzDoCeu", (0, 0, 1000)).light_component
    luz_do_ceu.set_mobility(unreal.ComponentMobility.MOVABLE)
    ajustar(luz_do_ceu, real_time_capture=True, intensity=1.0, lower_hemisphere_is_black=False, volumetric_scattering_intensity=AMBIENTE["volumetric_fog_ambient_inject"])

    neblina(avulso(unreal.ExponentialHeightFog, "Neblina").component)

    imagem = avulso(unreal.PostProcessVolume, "Imagem")
    ajustar(imagem, unbound=True)
    ajustes = imagem.settings
    saturacao, contraste = AMBIENTE["adjustment_saturation"], AMBIENTE["adjustment_contrast"]
    for chave, valor in dict(
            auto_exposure_method=unreal.AutoExposureMethod.AEM_MANUAL, auto_exposure_apply_physical_camera_exposure=False,
            auto_exposure_bias=math.log2(1.2 * AMBIENTE["tonemap_exposure"]),  # a exposição da Unreal divide por 1,2
            bloom_intensity=AMBIENTE["glow_intensity"], bloom_threshold=AMBIENTE["glow_hdr_threshold"], vignette_intensity=0.0, motion_blur_amount=0.0, lens_flare_intensity=0.0, scene_fringe_intensity=0.0,
            local_exposure_highlight_contrast_scale=1.0, local_exposure_shadow_contrast_scale=1.0,
            color_saturation=unreal.Vector4(saturacao, saturacao, saturacao, 1.0), color_contrast=unreal.Vector4(contraste, contraste, contraste, 1.0),
            **LUZ["curva_de_tons"]).items():  # a curva do filme no lugar da AgX da Godot
        ajustar(ajustes, **{"override_" + chave: True, chave: valor})
    ajustar(imagem, settings=ajustes)

    # a malha de navegação original para no meio dos becos e dos corredores ao lado das torres: quem se escondia lá no fundo ficava a salvo.
    # A nossa vai até os muros
    alto = [NAVEGACAO["limites_m"][ponta][1] * CM for ponta in ("menor", "maior")]
    limites = avulso(unreal.NavMeshBoundsVolume, "Navegacao", (0, (FUNDO_NORTE + FUNDO_SUL) / 2, sum(alto) / 2))
    praca.set_box(limites, unreal.Vector(2 * FUNDO_DOS_BECOS, FUNDO_SUL - FUNDO_NORTE, alto[1] - alto[0]))


def calcada():
    """A calçada que falta no original: a pedra que se vê e o chão em que se pisa."""
    ator = avulso(unreal.StaticMeshActor, "CalcadaAMais")
    ajustar(ator.static_mesh_component, static_mesh=carregar(f"{MALHAS}/SM_sidewalk_more"), lighting_channels=canais(0), can_ever_affect_navigation=False)
    ator.static_mesh_component.set_collision_profile_name("NoCollision")
    dado = AJUSTES["calcada_a_mais"]
    alto = dado["altura_m"] * CM
    for nome, (x0, z0, x1, z1) in dado["retangulos_m"].items():
        piso = avulso(unreal.BlockingVolume, "Calcada" + nome, ((x0 + x1) / 2 * CM, (z0 + z1) / 2 * CM, alto / 2))
        praca.set_box(piso, unreal.Vector((x1 - x0) * CM, (z1 - z0) * CM, alto))
        piso.brush_component.set_collision_profile_name("Praca")
    return ator


def degraus():
    """Os degraus que se veem na escadaria, só para os corpos caídos e os pés."""
    for numero, (alto, metade, frente, fundo) in enumerate(AJUSTES["degraus"]["degraus_m"], 1):
        degrau = avulso(unreal.BlockingVolume, f"Degrau{numero}", (0, (fundo + frente) / 2 * CM, alto / 2 * CM))
        praca.set_box(degrau, unreal.Vector(2 * metade * CM, (frente - fundo) * CM, alto * CM))
        degrau.brush_component.set_collision_profile_name("PracaDegrau")
        ajustar(degrau.brush_component, can_ever_affect_navigation=False)


def cerca():
    """No original dá para sair da praça: os portões ao lado da catedral não têm colisão e, de salto em salto pelas paredes, passa-se por cima
    dos muros. Aqui o que sobra entre os prédios é maciço até onde ninguém chega, e uma cerca segura quem subir nos telhados."""
    alto, oeste, leste, norte, sul = 6000, -2490, 2490, -2995, 2790
    blocos = {"AtrasDaNave": ((-705, norte), (705, -2690)), "PortaoSul": ((-240, 2535), (240, sul))}
    for lado, nome in ((-1, "Oeste"), (1, "Leste")):
        blocos |= {
            "PortaoLateral" + nome: ((lado * 1480, norte), (lado * 1960, FUNDO_NORTE)), "MuroNorte" + nome: ((lado * 1940, norte), (lado * leste, -2070)),
            "BecoNorte" + nome: ((lado * FUNDO_DOS_BECOS, -920), (lado * leste, -580)), "BecoSul" + nome: ((lado * FUNDO_DOS_BECOS, 580), (lado * leste, 920)),
            "MuroSul" + nome: ((lado * 1620, 2150), (lado * leste, sul))}
    blocos |= {"CercaOeste": ((oeste - 100, norte), (oeste, sul)), "CercaLeste": ((leste, norte), (leste + 100, sul)),
               "CercaNorte": ((oeste - 100, norte - 100), (leste + 100, norte)), "CercaSul": ((oeste - 100, sul), (leste + 100, sul + 100))}
    for nome, (a, b) in blocos.items():
        ator = avulso(unreal.BlockingVolume, "Cerca" + nome.removeprefix("Cerca"), ((a[0] + b[0]) / 2, (a[1] + b[1]) / 2, alto / 2))
        praca.set_box(ator, unreal.Vector(abs(a[0] - b[0]), abs(a[1] - b[1]), alto))
        ator.brush_component.set_collision_profile_name("PracaCamera")


def chuva(feitos, *avulsos):
    """A chuva para no que estiver mais alto em cada ponto: o mapa sai das malhas que acabaram de ser postas."""
    seguram = [*(feitos[o["nome"]] for o in OBJETOS if o["tipo"] == "MeshInstance3D" and o["malha"] not in ATRAVESSA), *avulsos]
    alturas = praca.bake_heights(seguram, f"{TEXTURAS}/T_plaza_heights", LADO_DO_MAPA_M, PONTOS_DO_MAPA)
    if not editor.save_loaded_asset(alturas, only_if_is_dirty=True):
        raise RuntimeError("não gravou o mapa de alturas")
    ajustar(avulso(unreal.MindRain, "Chuva"), heights=alturas, side_m=LADO_DO_MAPA_M)


MONTAR = {"MeshInstance3D": malha, "OmniLight3D": luz, "SpotLight3D": luz, "DirectionalLight3D": luz, "CollisionShape3D": colisao, "Marker3D": marcador, "ReflectionProbe": sonda}

if editor.does_asset_exist(NIVEL):
    niveis.load_level(NIVEL)
    atores.destroy_actors([a for a in atores.get_all_level_actors() if "Praca" in [str(t) for t in a.tags]])
elif not niveis.new_level(NIVEL, False):
    raise RuntimeError(f"não criou {NIVEL}")

feitos = {}
for objeto in OBJETOS:
    if objeto["tipo"] in SEM_ATOR:
        continue
    ator = MONTAR[objeto["tipo"]](objeto)
    pai = feitos.get(objeto["nome"].rpartition("/")[0])
    if pai:
        ator.attach_to_actor(pai, "", unreal.AttachmentRule.KEEP_WORLD, unreal.AttachmentRule.KEEP_WORLD, unreal.AttachmentRule.KEEP_WORLD, False)
    feitos[objeto["nome"]] = ator
ambiente()
degraus()
cerca()
chuva(feitos, calcada())
mundo = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
poligonos = praca.build_navigation(mundo)
praca.set_first_view(mundo, *(unreal.Vector(x * CM, z * CM, y * CM) for x, y, z in (VISTA["pos"], VISTA["olhar"])))
if not niveis.save_current_level():
    raise RuntimeError(f"não gravou {NIVEL}")
aviso(f"praça montada: {len(feitos)} dos {len(OBJETOS)} objetos viraram atores, navegação com {poligonos} polígonos")
