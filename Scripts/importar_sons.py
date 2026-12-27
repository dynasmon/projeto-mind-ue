"""Traz o banco de sons e monta a mesa de som: um canal e uma classe por grupo e o eco da praça.

    Scripts\\mind.ps1 importar -Referencia <pasta ProjetoMind-Migracao>

Volume, variação de tom, vozes e intervalo de cada som continuam nas regras (DA_Rules, `Sound`); como ele some com a distância está em Audio/MindAudio.cpp.
"""
import os
import sys

import unreal

sys.path.insert(0, os.path.join(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir()), "Scripts"))
from mind_comum import abrir_ou_criar, atual, aviso, carregar, catalogo, dados, gravar, importar, ler, marca

ORIGEM = " ".join(sys.argv[1:])
AUDIO = "/Game/Mind/Audio"
MESA = f"{AUDIO}/Mix"
SFX = dados("constantes.json")["scripts/core/sfx.gd"]
CONTINUOS = ("rain", "fire", "portal")
GRUPOS = ("Efeitos", "Ambiente", "Interface", "Musica")


def ajustar(objeto, **valores):
    for chave, valor in valores.items():
        objeto.set_editor_property(chave, valor)
    return objeto


def estrutura(tipo, **valores):
    return ajustar(tipo(), **valores)


def efeito(nome, classe, ajustes):
    fabrica = ajustar(unreal.SoundSubmixEffectFactory(), sound_effect_submix_preset_class=classe)
    return ajustar(abrir_ou_criar(f"{MESA}/{nome}", classe, fabrica), settings=ajustes)


def montar_mesa():
    """Um canal por grupo, todos na saída principal; os efeitos passam pelo eco curto da pedra. O jogo põe o limitador na saída."""
    assinatura = marca(ler(__file__))
    if atual(f"{MESA}/Submix_Efeitos", assinatura):
        return
    efeito("FX_Limitador", unreal.SubmixEffectDynamicsProcessorPreset, estrutura(
        unreal.SubmixEffectDynamicsProcessorSettings, dynamics_processor_type=unreal.SubmixEffectDynamicsProcessorType.LIMITER,
        threshold_db=-1.0, knee_bandwidth_db=1.0, look_ahead_msec=4.0, attack_time_msec=1.0, release_time_msec=90.0))
    eco = efeito("FX_EcoDaPraca", unreal.SubmixEffectReverbPreset, estrutura(
        unreal.SubmixEffectReverbSettings, reflections_delay=0.038, reflections_gain=0.32, late_delay=0.055, late_gain=0.55, decay_time=1.7, decay_hf_ratio=0.55,
        density=0.9, diffusion=0.8, air_absorption_gain_hf=0.985, gain_hf=0.62, gain=0.0, wet_level=0.16, dry_level=1.0))
    for nome in GRUPOS:
        canal = abrir_ou_criar(f"{MESA}/Submix_{nome}", unreal.SoundSubmix, unreal.SoundSubmixFactory())
        ajustar(canal, submix_effect_chain=[eco] if nome == "Efeitos" else [])
        classe = abrir_ou_criar(f"{MESA}/SC_{nome}", unreal.SoundClass, unreal.SoundClassFactory())
        propriedades = classe.get_editor_property("properties")
        ajustar(propriedades, default_submix=canal, apply_effects=False, reverb=False, is_ui_sound=nome == "Interface", is_music=nome == "Musica")
        ajustar(classe, properties=propriedades)
        gravar(classe, assinatura)
        gravar(canal, assinatura)
    for nome in ("FX_Limitador", "FX_EcoDaPraca"):
        gravar(carregar(f"{MESA}/{nome}"), assinatura)
    aviso("mesa de som montada")


def principal():
    montar_mesa()
    pasta = os.path.join(ORIGEM, "godot", "assets", "audio")
    pedidos, itens = {}, {}
    for som, (variacoes, _, _, _, _, grupo) in SFX["BANK"].items():
        for i in range(1, variacoes + 1):
            pedidos[f"{som}_{i}"] = (os.path.join(pasta, "sfx", f"{som}_{i}.wav"), grupo, False)
    for som in CONTINUOS:
        pedidos[som] = (os.path.join(pasta, "ambience", f"{som}.ogg"), "Ambiente", True)
    novos = {}
    for nome, (arquivo, grupo, continuo) in pedidos.items():
        itens[nome] = f"{AUDIO}/{'Loops' if continuo else 'Sfx'}/S_{nome}"
        assinatura = marca(ler(arquivo), grupo, continuo, 1)
        if not atual(itens[nome], assinatura):
            novos[nome] = assinatura
    importar([(pedidos[nome][0], itens[nome]) for nome in novos])
    for nome, assinatura in novos.items():
        _, grupo, continuo = pedidos[nome]
        # na memória inteiro e pronto: o primeiro golpe não espera o disco
        ajustar(carregar(itens[nome]), sound_class_object=carregar(f"{MESA}/SC_{grupo}"), looping=continuo,
                loading_behavior=unreal.SoundWaveLoadingBehavior.LOAD_ON_DEMAND if continuo else unreal.SoundWaveLoadingBehavior.FORCE_INLINE, compression_quality=85)
        gravar(carregar(itens[nome]), assinatura)
    aviso(f"{len(pedidos)} sons, {len(novos)} importados")
    catalogo("Sounds", {**itens, "limiter": f"{MESA}/FX_Limitador", **{f"submix_{nome}": f"{MESA}/Submix_{nome}" for nome in GRUPOS}})


principal()
