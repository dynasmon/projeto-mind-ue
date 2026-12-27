"""O corpo físico de quem morre: que partes caem, quanto pesam e até onde cada junta vai. O jogo o solta em Enemies/MindRagdoll.

No original eram três quedas prontas. As medidas das cápsulas saem dos vértices de cada malha; aqui fica só o que a malha não diz.
Espaço da malha: frente +Y, cima +Z, esquerda +X. As partes de um lado só são escritas para o esquerdo e espelhadas.
"""
import unreal

from mind_comum import atual, carregar, editor, gravar, marca

DEDOS = [f"{dedo}_0{n}" for dedo in ("thumb", "index", "middle", "ring", "pinky") for n in (1, 2, 3)]
CAPA = [f"capa_{tira}_{elo}" for tira in range(3) for elo in range(4)]

# forma: ossos cujos vértices ela cobre e para onde aponta ("lado": atravessa o corpo; None: o lado mais comprido). Um número a mais é até onde ela conta, em cm;
# "enfeite" só serve para o motor saber o tamanho na tela: chifres, orelhas e a capa, que tem a própria simulação de pano
CENTRO = [
    dict(osso="pelvis", ponta="spine_01", massa=16, formas=[(["pelvis"], "lado")]),
    dict(osso="spine_02", pai="pelvis", ponta="spine_03", massa=12, formas=[(["spine_01", "spine_02"], "lado")], meio=(0.0, 0.15, 1.0), cone=(28, 18), torcao=18),
    dict(osso="spine_03", pai="spine_02", ponta="neck_01", massa=24, formas=[(["spine_03", "clavicle_l", "clavicle_r"], "lado"), (CAPA, None, "enfeite")], meio=(0.0, 0.10, 1.0), cone=(24, 16), torcao=18),
    dict(osso="head", pai="spine_03", massa=8, formas=[(["head", "neck_01"], None, 24), (["head"], None, "enfeite")], cone=(38, 30), torcao=45),
]
LADO = [
    dict(osso="upperarm", pai="spine_03", ponta="lowerarm", massa=4, formas=[(["upperarm"], "lowerarm")], meio=(0.72, 0.42, -0.55), cone=(80, 72), torcao=40),
    dict(osso="lowerarm", pai="upperarm", ponta="hand", massa=4, formas=[(["lowerarm"], "hand"), (["hand", *DEDOS], "middle_01")], dobra=(4, 140)),
    dict(osso="thigh", pai="pelvis", ponta="calf", massa=11, formas=[(["thigh"], "calf")], meio=(0.14, 0.55, -0.82), cone=(56, 26), torcao=18),
    dict(osso="calf", pai="thigh", ponta="foot", massa=8, formas=[(["calf"], "foot"), (["foot", "ball"], None)], dobra=(2, 135), eixo=(-1.0, 0.0, 0.0)),
    # sem pai: a arma escapa da mão de quem morre e cai sozinha
    dict(osso="weapon", massa=5, formas=[(["weapon"], None)]),
]


def espelhar(parte, lado):
    """A parte escrita para o esquerdo, no lado pedido."""
    com = lambda osso: osso if osso in ("pelvis", "spine_03", "lado", None) else f"{osso}_{lado}"
    nova = {**parte, "osso": com(parte["osso"]), "formas": [([com(osso) for osso in ossos], com(para), *resto) for ossos, para, *resto in parte["formas"]]}
    for chave in ("pai", "ponta"):
        if chave in parte:
            nova[chave] = com(parte[chave])
    if lado == "r" and "meio" in parte:
        x, y, z = parte["meio"]
        nova["meio"] = (-x, y, z)
    return nova


PARTES = [*CENTRO, *(espelhar(parte, lado) for parte in LADO for lado in "lr")]


def _parte(p):
    nova = unreal.MindRagdollPart()
    formas = []
    for ossos, para, *resto in p["formas"]:
        forma = unreal.MindRagdollShape()
        forma.set_editor_property("bones", ossos)
        forma.set_editor_property("across", para == "lado")
        forma.set_editor_property("ornament", "enfeite" in resto)
        forma.set_editor_property("reach", next((valor for valor in resto if valor != "enfeite"), 0))
        if para and para != "lado":
            forma.set_editor_property("toward", para)
        formas.append(forma)
    valores = dict(bone=p["osso"], mass=p["massa"], shapes=formas, cone=unreal.Vector2D(*p.get("cone", (0, 0))), twist=p.get("torcao", 0), bend=unreal.Vector2D(*p.get("dobra", (0, 0))),
                   hinge=unreal.Vector(*p.get("eixo", (0, 0, 0))), middle=unreal.Vector(*p.get("meio", (0, 0, 0))))
    for chave, campo in (("pai", "parent"), ("ponta", "tip")):
        if chave in p:
            valores[campo] = p[chave]
    for campo, valor in valores.items():
        nova.set_editor_property(campo, valor)
    return nova


def montar(pasta, modelo, arquivo):
    """Refaz o corpo se a malha de origem ou estas partes mudaram. Devolve 1 se refez."""
    malha, caminho = carregar(f"{pasta}/SK_{modelo}"), f"{pasta}/PHYS_{modelo}"
    assinatura = marca(arquivo, PARTES, 1)
    if atual(caminho, assinatura) and malha.get_editor_property("physics_asset") == carregar(caminho):
        return 0
    corpo = unreal.MindCharacterLibrary.build_ragdoll(malha, caminho, [_parte(p) for p in PARTES])
    if not corpo:
        raise RuntimeError(f"sem corpo físico: {modelo}")
    gravar(corpo, assinatura)
    if not editor.save_loaded_asset(malha, only_if_is_dirty=False):
        raise RuntimeError(f"não gravou SK_{modelo}")
    # o que a importação criava antes deste
    antigo = f"{pasta}/SK_{modelo}_PhysicsAsset"
    if editor.does_asset_exist(antigo) and not editor.delete_asset(antigo):
        raise RuntimeError(f"não apagou {antigo}")
    return 1
