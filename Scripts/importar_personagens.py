"""Traz o herói, as armas, os três focos do mago, os bonecos, os inimigos, o portão e os corpos dos feitiços, com esqueletos, clipes e materiais.

    Scripts\\mind.ps1 importar -Referencia <pasta ProjetoMind-Migracao>

Os clipes passam antes pelas mesmas correções que o original fazia ao importar (godot/tools/post_import.gd).
Só refaz o que mudou, no arquivo de origem ou nas opções daqui.
"""
import math
import os
import sys

import unreal

sys.path.insert(0, os.path.join(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir()), "Scripts"))
from mind_comum import C, FEITO, G, PERSONAGENS, PROJETO, TIPOS, arte, atual, aviso, carregar, catalogo, dados, editor, gravar, importar, importar_texturas, ler, marca
from mind_glb import Glb, em_torno, girar, inverso, vezes
from mind_grafo import SHADERS, instancia, shader_de
import mind_corpos as corpos_fisicos
import mind_materiais_personagens as personagens

ORIGEM = " ".join(sys.argv[1:])
ARQUIVOS = os.path.join(ORIGEM, "godot", "assets")
PREPARADOS = os.path.join(PROJETO, "Intermediate", "Personagens")
MATERIAIS_JSON = dados("materiais.json")
MODELOS = dados("personagens.json")
REFEITOS = arte("personagens.json")  # os que Scripts/blender faz
# cada classe de inimigo tem o seu corpo
CLASSES = {dado["model"]: dado for dado in dados("inimigos.json").values()}
# o chefe vem primeiro: o esqueleto dele tem, além dos ossos dos outros, os da capa
BANDOS = {"Goblin": ("goblin_ladino", "goblin_lanceiro", "goblin_xama"), "Ork": ("ork_chefe", "ork_bruto", "ork_berserker")}

# níveis de detalhe: que parte dos triângulos fica e abaixo de que tamanho na tela. Os reflexos usam do segundo em diante
NIVEIS = {"Ork": [(0.42, 0.78), (0.18, 0.38), (0.06, 0.14)], "Goblin": [(0.45, 0.62), (0.20, 0.32), (0.07, 0.13)], "Hero": [(0.50, 1.60), (0.20, 0.55)], "Weapons": [(0.50, 0.30), (0.25, 0.13)]}
NIVEL_DOS_REFLEXOS = 2
# o herói é feito de partes, e todas usam a caixa da primeira: ela cobre o corpo inteiro em qualquer golpe (cm, frente em +Y)
LIDER, CAIXA = "SK_body__h0", ((-80.0, -80.0, -10.0), (80.0, 80.0, 200.0))

# os clipes duram múltiplos de 1/24 s: a 48 quadros por segundo nenhuma duração muda (só turn_left_90 e turn_right_90 perdem 4 ms)
QUADROS = 48
REPETIDOS = {
    "Hero": {"idle_a", "idle_subtle", "idle_sword", "idle_foldarms", "walk", "walk_relaxed", "walk_backwards", "strafe_left", "strafe_right", "jog", "sprint", "run_anime",
             "crouch_idle", "crouch_walk", "jump_air", "ninjajump_idle", "freefall", "wall_run", "ledge_hang", "climb_wall", "slide", "polearm_idle", "polearm_run", "one_hand_weapon_idle",
             "staff_spin", "pistol_aim_neutral", "pistol_idle", "pistol_idle_aim", "pistol_walk", "idle_two_hand"},
    # os gestos de magia vêm noutro arquivo
    "hero_magic_anims": {"cast_hold", "grasp_hold", "levitate", "claw_idle", "charge_up"},
    **dict.fromkeys(("Goblin", "Ork"), {"idle", "guard", "walk", "jog", "run", "charge", "frenzy", "dart", "sneak", "polearm_run", "spear_idle", "spear_run", "strafe_left", "strafe_right", "walk_backwards", "channel", "dizzy", "power"}),
}
# quem move o corpo é o jogo: nestes clipes o quadril fica no lugar. [y mínimo, y máximo, altura máxima, correção de y], em metros, no espaço do osso raiz (-y = frente, z = cima)
NO_LUGAR = {"sword_dash_rm": (-0.22, 0.33, 9.0, 0.0), "backflip": (-0.12, 0.10, 1.0, 0.0), "land_three_point": (-0.05, 0.05, 1.0, -0.55)}
# guarda de duas mãos: a pose inicial do golpe vertical, respirando. osso: (giro lateral, giro vertical, atraso no ciclo)
RESPIRACAO = {"spine_01": (0.7, 0.9, 0.0), "spine_02": (-1.1, 0.5, 0.05), "spine_03": (-1.3, 0.4, 0.10), "neck_01": (1.2, -0.9, 0.14), "head": (0.6, -0.9, 0.18),
              "clavicle_l": (-1.4, 0.0, 0.10), "clavicle_r": (-1.4, 0.0, 0.10), "upperarm_l": (1.6, 0.0, 0.22), "upperarm_r": (1.6, 0.0, 0.22)}
RESPIRO, CHAVES = 183 / QUADROS, 16  # 3,8 s no original, no quadro inteiro mais próximo, para a volta não saltar


# nomes que os corpos dos feitiços trazem no arquivo: cada um recebe o material do feitiço na hora de aparecer
SEM_MATERIAL = {"fx_mesh", "abismo"}
# o brilho das runas de cada foco do mago (hero_visual.gd)
FOCOS = {"cajado": (0.42, 0.62, 1.0), "luva": (0.52, 0.20, 1.0), "anel": (1.0, 0.05, 0.10)}


# --- texturas e materiais ---
def materiais_usados():
    return sorted({nome for modelo in MODELOS.values() for parte in modelo["partes"].values() for nome in parte["materiais"]} - SEM_MATERIAL)


def material_de(parte, slot):
    """O material de um pedaço de malha. O dos inimigos é o da classe, e o dos focos, o do foco."""
    return f"{personagens.PASTA}/MI_{parte}_{slot}" if parte in CLASSES or parte in FOCOS else f"{personagens.PASTA}/MI_{slot}"


def opcoes_da_textura(material, chave):
    if "normal" in chave:
        tipo = "normal"
    elif chave in ("orm_tex", "arm_tex", "detail_orm"):
        tipo = "mascara"
    else:
        tipo = "cor" if SHADERS[shader_de(material)][chave]["cor"] else "dados"
    grupo = {"cor": G.TEXTUREGROUP_CHARACTER, "normal": G.TEXTUREGROUP_CHARACTER_NORMAL_MAP, "mascara": G.TEXTUREGROUP_CHARACTER_SPECULAR, "dados": G.TEXTUREGROUP_CHARACTER}[tipo]
    # os fios somem na distância se cada redução não guardar a mesma parte coberta
    recorte = {"do_scale_mips_for_alpha_coverage": True, "alpha_coverage_thresholds": (0.0, 0.0, 0.0, 0.40)} if shader_de(material) == "hero_hair" and tipo == "cor" else {}
    return {**TIPOS[tipo], "lod_group": grupo, **recorte}


def materiais():
    usados = materiais_usados()
    texturas = {}
    for nome in usados:
        for chave, valor in MATERIAIS_JSON[nome]["parametros"].items():
            if isinstance(valor, str) and valor.startswith("res://") and not valor.endswith("noise.png"):
                # as da praça já vieram com ela, com as opções de cenário
                texturas[valor] = opcoes_da_textura(MATERIAIS_JSON[nome], chave) if "/env/" not in valor else TIPOS["normal" if "normal" in chave else "mascara" if chave in ("arm_tex", "orm_tex") else "cor"]
    importar_texturas(ORIGEM, texturas)
    personagens.perfil_de_pele()
    personagens.acabamento()
    refeitos = sum(criar().construir() for criar in personagens.MESTRES)
    instancias = sum(instancia(nome, MATERIAIS_JSON[nome], personagens.mestre_de(nome), personagens.PASTA, personagens.trama(nome)) for nome in usados)
    instancias += sum(personagens.da_classe(modelo, nome, dado) for modelo, dado in CLASSES.items() for nome in MODELOS[modelo]["partes"][modelo]["materiais"])
    instancias += sum(personagens.do_foco(foco, cor) for foco, cor in FOCOS.items())
    aviso(f"personagens: {len(usados)} materiais, {refeitos} mestres e {instancias} instâncias refeitos")


# --- preparo dos arquivos ---
def fonte(modelo):
    """O arquivo de um modelo: o refeito, se houver. Nada, se o acervo não está neste computador: fica o que já foi importado."""
    nome = os.path.basename(modelo)
    if nome not in REFEITOS:
        return os.path.join(ARQUIVOS, f"{modelo}.glb")
    refeito = os.path.join(FEITO, "personagens", f"{nome}.glb")
    return refeito if os.path.exists(refeito) else None


def preparar(modelo, prefixo, corrigir=None):
    """Copia o GLB para Intermediate com os nomes que os assets terão."""
    glb = Glb(fonte(modelo))
    if corrigir:
        corrigir(glb)
    for no in glb.json["nodes"]:
        if "mesh" in no:
            no["name"] = prefixo + no["name"]
            glb.json["meshes"][no["mesh"]]["name"] = no["name"]
    # a Unreal põe o nome do arquivo antes do nome de cada clipe e, se houver uma malha só, dá a ela o nome do arquivo
    pasta = os.path.join(PREPARADOS, os.path.basename(modelo))
    os.makedirs(pasta, exist_ok=True)
    malhas = [no["name"] for no in glb.json["nodes"] if "mesh" in no]
    destino = os.path.join(pasta, f"{prefixo if glb.json.get('animations') else malhas[0] if len(malhas) == 1 else prefixo + os.path.basename(modelo)}.glb")
    glb.gravar(destino)
    return destino


def corrigir_clipes(glb):
    for nome, (minimo, maximo, altura, correcao) in NO_LUGAR.items():
        clipe = glb.clipe(nome)
        amostra = clipe["samplers"][glb.canal(clipe, "pelvis", "translation")["sampler"]]
        amostra["output"] = glb.novo([(x, min(max(y + correcao, minimo), maximo), min(z, altura)) for x, y, z in glb.ler(amostra["output"])], "VEC3")

    # idle_two_hand
    origem = glb.clipe("two_handed_overhead_slam")
    tempos, parado = glb.novo([(RESPIRO * k / CHAVES,) for k in range(CHAVES + 1)], "SCALAR"), glb.novo([(0.0,), (RESPIRO,)], "SCALAR")
    guarda = {"name": "idle_two_hand", "channels": [], "samplers": []}
    for canal in origem["channels"]:
        inicio, tipo = glb.ler(origem["samplers"][canal["sampler"]]["output"])[0], {"translation": "VEC3", "rotation": "VEC4", "scale": "VEC3"}[canal["target"]["path"]]
        osso = glb.json["nodes"][canal["target"]["node"]]["name"]
        entrada, valores = parado, [inicio, inicio]
        if tipo == "VEC4" and osso in RESPIRACAO:
            lado, vertical, atraso = RESPIRACAO[osso]
            volta = inverso(glb.giro_global(osso))
            eixo_x, eixo_y = girar(volta, (1.0, 0.0, 0.0)), girar(volta, (0.0, 1.0, 0.0))
            fases = [math.tau * (k / CHAVES - atraso) for k in range(CHAVES + 1)]
            entrada, valores = tempos, [vezes(inicio, vezes(em_torno(eixo_x, lado * math.sin(f)), em_torno(eixo_y, vertical * math.sin(f + 1.1)))) for f in fases]
        guarda["samplers"].append({"input": entrada, "interpolation": "LINEAR", "output": glb.novo(valores, tipo)})
        guarda["channels"].append({"sampler": len(guarda["samplers"]) - 1, "target": dict(canal["target"])})
    glb.json["animations"].append(guarda)


# --- importação ---
def opcoes(esqueleto=None, so_clipes=False):
    p = unreal.InterchangeGenericAssetsPipeline()
    p.material_pipeline.set_editor_property("import_materials", False)
    p.material_pipeline.texture_pipeline.set_editor_property("import_textures", False)
    p.common_meshes_properties.set_editor_property("recompute_normals", False)
    p.common_meshes_properties.set_editor_property("vertex_color_import_option", unreal.InterchangeVertexColorImportOption.IVCIO_REPLACE)
    p.mesh_pipeline.set_editor_property("collision", False)
    p.mesh_pipeline.set_editor_property("build_nanite", False)
    p.mesh_pipeline.set_editor_property("generate_lightmap_u_vs", False)
    p.mesh_pipeline.set_editor_property("combine_skeletal_meshes_behavior", unreal.InterchangeCombineSkeletalMeshesBehavior.DO_NOT_COMBINE)
    # o corpo de quem cai é montado aqui, em mind_corpos.py: o automático não sabe para onde um joelho dobra
    p.mesh_pipeline.set_editor_property("create_physics_asset", False)
    p.animation_pipeline.set_editor_property("import_animations", so_clipes)
    p.animation_pipeline.set_editor_property("custom_bone_animation_sample_rate", QUADROS)
    p.animation_pipeline.set_editor_property("frame_alignment", unreal.InterchangeFrameAlignment.SNAP_TO_CLOSEST)
    comuns = p.common_skeletal_meshes_and_animations_properties
    comuns.set_editor_property("import_only_animations", so_clipes)
    if esqueleto:
        comuns.set_editor_property("skeleton", esqueleto)
    pilha = unreal.InterchangePipelineStackOverride()
    pilha.add_pipeline(p)
    return pilha


def com_esqueleto(modelo, prefixo, pasta, corrigir=None, clipes=False):
    """Importa um GLB com ossos: as partes, ou os clipes sobre o esqueleto que já existe. Devolve quantos assets refez."""
    nome = os.path.basename(modelo)
    esqueleto = f"{PERSONAGENS}/{pasta}/SKEL_{pasta}"
    esperados = [prefixo + chave for chave in (*MODELOS[nome]["clipes"], *(["idle_two_hand"] if corrigir else []))] if clipes else [prefixo + chave for chave in MODELOS[nome]["partes"]]
    destino = f"{PERSONAGENS}/{pasta}/{'Animations' if clipes else 'Meshes'}"
    repetidos = REPETIDOS.get(nome, REPETIDOS.get(pasta, ()))
    if not fonte(modelo):
        return 0
    niveis = None if clipes else NIVEIS.get(pasta)
    assinatura = marca(ler(fonte(modelo)), prefixo, QUADROS, NO_LUGAR, RESPIRACAO, sorted(repetidos), 1 if clipes else 4, *([niveis, NIVEL_DOS_REFLEXOS] if niveis else []), *([CAIXA] if LIDER in esperados else []))
    if all(atual(f"{destino}/{asset}", assinatura) for asset in esperados):
        return 0
    arquivo = preparar(modelo, prefixo, corrigir)
    existe = editor.does_asset_exist(esqueleto)
    importar([(arquivo, f"{destino}/")], opcoes(carregar(esqueleto) if existe else None, clipes))
    if not existe:
        criado = carregar(f"{destino}/{esperados[0]}").get_editor_property("skeleton")
        if not editor.rename_loaded_asset(criado, esqueleto):
            raise RuntimeError(f"não renomeou {criado.get_path_name()}")
        gravar(carregar(esqueleto), assinatura)
    for asset in esperados:
        objeto = carregar(f"{destino}/{asset}")
        if clipes:
            objeto.set_editor_property("loop", asset.removeprefix(prefixo) in repetidos)
        else:
            # cada parte da lista é uma cópia: muda-se a cópia e devolve-se a lista inteira
            partes = list(objeto.get_editor_property("materials"))
            for parte in partes:
                slot = str(parte.get_editor_property("material_slot_name"))
                if slot not in SEM_MATERIAL:
                    parte.set_editor_property("material_interface", carregar(material_de(asset.removeprefix(prefixo), slot)))
            objeto.set_editor_property("materials", partes)
            if niveis and not unreal.MindCharacterLibrary.build_levels(objeto, [unreal.Vector2D(*nivel) for nivel in niveis], NIVEL_DOS_REFLEXOS):
                raise RuntimeError(f"sem níveis de detalhe: {asset}")
            if asset == LIDER:
                medida = objeto.get_imported_bounds()
                centro, meia = medida.origin, medida.box_extent
                objeto.set_editor_property("negative_bounds_extension", centro - meia - unreal.Vector(*CAIXA[0]))
                objeto.set_editor_property("positive_bounds_extension", unreal.Vector(*CAIXA[1]) - centro - meia)
        gravar(objeto, assinatura)
    return len(esperados)


def sem_esqueleto(modelo, prefixo, pasta):
    nome = os.path.basename(modelo)
    esperados = [prefixo + chave for chave in MODELOS[nome]["partes"]]
    if not fonte(modelo):
        return 0
    niveis = NIVEIS.get(os.path.basename(pasta))
    assinatura = marca(ler(fonte(modelo)), prefixo, 2, *([niveis] if niveis else []))
    if all(atual(f"{pasta}/{asset}", assinatura) for asset in esperados):
        return 0
    importar([(preparar(modelo, prefixo), f"{pasta}/")], opcoes())
    for asset in esperados:
        malha = carregar(f"{pasta}/{asset}")
        for indice, parte in enumerate(malha.get_editor_property("static_materials")):
            slot = str(parte.get_editor_property("material_slot_name"))
            if slot not in SEM_MATERIAL:
                malha.set_material(indice, carregar(material_de(asset.removeprefix(prefixo), slot)))
        if niveis and not unreal.MindCharacterLibrary.build_static_levels(malha, [unreal.Vector2D(*nivel) for nivel in niveis]):
            raise RuntimeError(f"sem níveis de detalhe: {asset}")
        gravar(malha, assinatura)
    return len(esperados)


if __name__ == "__main__":
    materiais()
    corpos = [(f"monsters/{modelo}", pasta) for pasta, modelos in BANDOS.items() for modelo in modelos]
    refeitos = sum(com_esqueleto(modelo, "SK_", pasta) for modelo, pasta in [("hero/hero", "Hero"), ("weapons/mage_hands", "Hero"), ("magic/hand", "Hand"), *corpos])
    soltos = {"Weapons": ("weapons/weapons", "weapons/mage_staff"), "Dummies": ("env/dummies",), "Portal": ("magic/portal",), "Shapes": ("magic/shapes",)}
    refeitos += sum(sem_esqueleto(modelo, "SM_", f"{PERSONAGENS}/{pasta}") for pasta, modelos in soltos.items() for modelo in modelos)
    clipes = com_esqueleto("hero/hero_anims", "A_", "Hero", corrigir_clipes, clipes=True) + com_esqueleto("hero/hero_magic_anims", "A_", "Hero", clipes=True)
    clipes += com_esqueleto("monsters/goblin_anims", "A_", "Goblin", clipes=True) + com_esqueleto("monsters/orc_anims", "A_", "Ork", clipes=True)
    aviso(f"personagens: {refeitos} malhas e {clipes} clipes importados")
    refeitos = sum(corpos_fisicos.montar(f"{PERSONAGENS}/{pasta}/Meshes", modelo, ler(fonte(f"monsters/{modelo}"))) for pasta, modelos in BANDOS.items() for modelo in modelos if fonte(f"monsters/{modelo}"))
    aviso(f"personagens: {refeitos} corpos físicos montados")
    for nome, malhas, animados in (("Hero", ("hero", "mage_hands"), ("hero_anims", "hero_magic_anims")), ("Goblin", BANDOS["Goblin"], ("goblin_anims",)), ("Ork", BANDOS["Ork"], ("orc_anims",)), ("Hand", ("hand",), ())):
        partes = {parte: f"{PERSONAGENS}/{nome}/Meshes/SK_{parte}" for modelo in malhas for parte in MODELOS[modelo]["partes"]}
        extras = ["idle_two_hand"] if nome == "Hero" else []
        catalogo(nome, {**partes, **{clipe: f"{PERSONAGENS}/{nome}/Animations/A_{clipe}" for clipe in (*(c for modelo in animados for c in MODELOS[modelo]["clipes"]), *extras)}})
    for nome, modelos in soltos.items():
        catalogo(nome, {parte: f"{PERSONAGENS}/{nome}/SM_{parte}" for modelo in modelos for parte in MODELOS[os.path.basename(modelo)]["partes"]})
