"""Traz o banco de sons e as músicas, e monta a mesa de som: um canal e uma classe por grupo, o eco da praça e a música que cede aos golpes.

    Scripts\\mind.ps1 importar -Referencia <pasta ProjetoMind-Migracao>

Volume, variação de tom, vozes e intervalo de cada som continuam nas regras (DA_Rules, `Sound`); como ele some com a distância está em Audio/MindAudio.cpp.
"""
import os
import sys

import unreal

sys.path.insert(0, os.path.join(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir()), "Scripts"))
from mind_comum import abrir_ou_criar, atual, aviso, carregar, catalogo, dados, editor, gravar, importar, ler, marca

ORIGEM = " ".join(sys.argv[1:])
AUDIO = "/Game/Mind/Audio"
MESA = f"{AUDIO}/Mix"
SFX = dados("constantes.json")["scripts/core/sfx.gd"]
CONTINUOS = ("rain", "fire", "portal")
ARRANJOS = 8  # da música de luta, do lento ao metal mais pesado
MUSICAS = ("menu", *(f"combo_{i}" for i in range(ARRANJOS)))
GRUPOS = ("Efeitos", "Ambiente", "Interface", "Musica")
SEGUE_CALADO = unreal.VirtualizationMode.PLAY_WHEN_SILENT  # com a janela sem foco o som contínuo segue calado, e não volta do começo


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
    """Um canal por grupo, todos na saída principal; os efeitos passam pelo eco curto da pedra e a música abaixa sozinha sob eles. O jogo põe o limitador na saída."""
    assinatura = marca(ler(__file__))
    if atual(f"{MESA}/Submix_Efeitos", assinatura):
        return
    efeito("FX_Limitador", unreal.SubmixEffectDynamicsProcessorPreset, estrutura(
        unreal.SubmixEffectDynamicsProcessorSettings, dynamics_processor_type=unreal.SubmixEffectDynamicsProcessorType.LIMITER,
        threshold_db=-1.0, knee_bandwidth_db=1.0, look_ahead_msec=4.0, attack_time_msec=1.0, release_time_msec=90.0))
    eco = efeito("FX_EcoDaPraca", unreal.SubmixEffectReverbPreset, estrutura(
        unreal.SubmixEffectReverbSettings, reflections_delay=0.038, reflections_gain=0.32, late_delay=0.055, late_gain=0.55, decay_time=1.7, decay_hf_ratio=0.55,
        density=0.9, diffusion=0.8, air_absorption_gain_hf=0.985, gain_hf=0.62, gain=0.0, wet_level=0.16, dry_level=1.0))
    # o limiar do original é -15 dB, mas a Unreal baixa todos os sons em 3 dB antes da mesa
    cede = efeito("FX_Cede", unreal.SubmixEffectDynamicsProcessorPreset, estrutura(
        unreal.SubmixEffectDynamicsProcessorSettings, dynamics_processor_type=unreal.SubmixEffectDynamicsProcessorType.COMPRESSOR, peak_mode=unreal.SubmixEffectDynamicsPeakMode.PEAK,
        threshold_db=-18.0, ratio=1.7, knee_bandwidth_db=4.0, look_ahead_msec=0.0, attack_time_msec=2.0, release_time_msec=280.0,
        key_source=unreal.SubmixEffectDynamicsKeySource.SUBMIX, external_submix=abrir_ou_criar(f"{MESA}/Submix_Efeitos", unreal.SoundSubmix, unreal.SoundSubmixFactory())))
    for nome in GRUPOS:
        canal = abrir_ou_criar(f"{MESA}/Submix_{nome}", unreal.SoundSubmix, unreal.SoundSubmixFactory())
        ajustar(canal, submix_effect_chain={"Efeitos": [eco], "Musica": [cede]}.get(nome, []))
        classe = abrir_ou_criar(f"{MESA}/SC_{nome}", unreal.SoundClass, unreal.SoundClassFactory())
        propriedades = classe.get_editor_property("properties")
        ajustar(propriedades, default_submix=canal, apply_effects=False, reverb=False, is_ui_sound=nome == "Interface", is_music=nome == "Musica", always_play=nome == "Musica")
        ajustar(classe, properties=propriedades)
        gravar(classe, assinatura)
        gravar(canal, assinatura)
    # com uma tela aberta sobre a luta, a música e a praça soam como atrás de uma porta. O filtro daqui corta mais devagar que o do original, a 900 Hz: começa antes
    ajustar(abrir_ou_criar(f"{MESA}/SM_Porta", unreal.SoundMix, unreal.SoundMixFactory()), initial_delay=0.0, fade_in_time=0.35, fade_out_time=0.35, duration=-1.0, sound_class_effects=[
        estrutura(unreal.SoundClassAdjuster, sound_class_object=carregar(f"{MESA}/SC_{nome}"), low_pass_filter_frequency=550.0) for nome in ("Musica", "Ambiente")])
    for nome in ("FX_Limitador", "FX_EcoDaPraca", "FX_Cede", "SM_Porta"):
        gravar(carregar(f"{MESA}/{nome}"), assinatura)
    aviso("mesa de som montada")


def montar_luta(faixas):
    """Os arranjos da luta num som só: tocam juntos, amostra por amostra, e o jogo mexe no volume de cada um. `Posicao` conta onde a música está.

    A Unreal não deixa regravar um MetaSound por cima de outro: para mudar as ligações, apague o asset antes de importar."""
    caminho, assinatura = f"{AUDIO}/Music/MS_Luta", marca(ler(__file__), faixas)
    if not editor.does_asset_exist(caminho):
        ligar_luta(caminho, faixas)
    if not atual(caminho, assinatura):
        gravar(ajustar(carregar(caminho), sound_class_object=carregar(f"{MESA}/SC_Musica"), virtualization_mode=SEGUE_CALADO), assinatura)
        aviso(f"música de luta com {len(faixas)} arranjos")
    return caminho


def ligar_luta(caminho, faixas):
    oficina = unreal.get_engine_subsystem(unreal.MetaSoundBuilderSubsystem)
    feito = unreal.MetaSoundBuilderResult.SUCCEEDED

    def certo(resposta):
        """Cada passo devolve o que fez e se deu certo."""
        *partes, resultado = resposta if isinstance(resposta, tuple) else (resposta,)
        if resultado != feito:
            raise RuntimeError("o MetaSound da luta não ficou pronto")
        return partes[0] if len(partes) == 1 else partes

    obra, ao_tocar, _, saidas = certo(oficina.create_source_builder("MS_Luta", unreal.MetaSoundOutputAudioFormat.STEREO, False))
    sim, _ = oficina.create_bool_meta_sound_literal(True)
    peca = lambda *nome: certo(obra.add_node_by_class_name(unreal.MetasoundFrontendClassName(*nome), 1))
    entrada = lambda no, nome: certo(obra.find_node_input_by_name(no, nome))
    saida = lambda no, nome: certo(obra.find_node_output_by_name(no, nome))
    misturador = peca("AudioMixer", f"Audio Mixer (Stereo, {ARRANJOS})", "")
    for i, faixa in enumerate(faixas):
        toca = peca("UE", "Wave Player", "Stereo")
        certo(obra.connect_nodes(ao_tocar, entrada(toca, "Play")))
        certo(obra.set_node_input_default(entrada(toca, "Wave Asset"), oficina.create_object_meta_sound_literal(carregar(faixa))))
        for opcao in ("Loop", "Maintain Audio Sync"):
            certo(obra.set_node_input_default(entrada(toca, opcao), sim))
        certo(obra.connect_nodes(saida(toca, "Out Left"), entrada(misturador, f"In {i} L")))
        certo(obra.connect_nodes(saida(toca, "Out Right"), entrada(misturador, f"In {i} R")))
        cheio, tipo = oficina.create_float_meta_sound_literal(1.0 if i == 0 else 0.0)
        certo(obra.connect_nodes(certo(obra.add_graph_input_node(f"Volume{i}", tipo, cheio)), entrada(misturador, f"Gain {i}")))
        if i == 0:
            zero, _ = oficina.create_float_meta_sound_literal(0.0)
            certo(obra.connect_nodes(saida(toca, "Playback Time"), certo(obra.add_graph_output_node("Posicao", "Time", zero))))
    for lado, destino in zip("LR", saidas):
        certo(obra.connect_nodes(saida(misturador, f"Out {lado}"), destino))
    pasta, nome = caminho.rsplit("/", 1)
    certo(unreal.get_editor_subsystem(unreal.MetaSoundEditorSubsystem).build_to_asset(obra, "Projeto Mind", nome, pasta))


def principal():
    montar_mesa()
    pasta = os.path.join(ORIGEM, "godot", "assets", "audio")
    pedidos, itens = {}, {}
    for som, (variacoes, _, _, _, _, grupo) in SFX["BANK"].items():
        for i in range(1, variacoes + 1):
            pedidos[f"{som}_{i}"] = (os.path.join(pasta, "sfx", f"{som}_{i}.wav"), grupo, False)
    for som in CONTINUOS:
        pedidos[som] = (os.path.join(pasta, "ambience", f"{som}.ogg"), "Ambiente", True)
    for som in MUSICAS:
        pedidos[som] = (os.path.join(pasta, "music", f"{som}.ogg"), "Musica", True)
    novos = {}
    for nome, (arquivo, grupo, continuo) in pedidos.items():
        itens[nome] = f"{AUDIO}/{'Music' if nome in MUSICAS else 'Loops' if continuo else 'Sfx'}/S_{nome}"
        assinatura = marca(ler(arquivo), grupo, continuo, 2 if continuo else 1)
        if not atual(itens[nome], assinatura):
            novos[nome] = assinatura
    importar([(pedidos[nome][0], itens[nome]) for nome in novos])
    for nome, assinatura in novos.items():
        _, grupo, continuo = pedidos[nome]
        # na memória inteiro e pronto: o primeiro golpe não espera o disco. Das músicas fica só o começo
        espera = unreal.SoundWaveLoadingBehavior
        ajustar(carregar(itens[nome]), sound_class_object=carregar(f"{MESA}/SC_{grupo}"), looping=continuo,
                loading_behavior=espera.RETAIN_ON_LOAD if nome in MUSICAS else espera.LOAD_ON_DEMAND if continuo else espera.FORCE_INLINE, compression_quality=85)
        if continuo:
            ajustar(carregar(itens[nome]), virtualization_mode=SEGUE_CALADO)
        gravar(carregar(itens[nome]), assinatura)
    aviso(f"{len(pedidos)} sons, {len(novos)} importados")
    itens["combo"] = montar_luta([itens[som] for som in MUSICAS if som != "menu"])
    catalogo("Sounds", {**itens, "limiter": f"{MESA}/FX_Limitador", "porta": f"{MESA}/SM_Porta", **{f"submix_{nome}": f"{MESA}/Submix_{nome}" for nome in GRUPOS}})


principal()
