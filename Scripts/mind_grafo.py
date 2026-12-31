"""Constrói materiais e instâncias a partir de descrições em Python. As contas ficam em Shaders/*.ush.

Os valores padrão dos parâmetros vêm de Dados/shaders.json e os de cada instância, de Dados/materiais.json.
"""
import unreal

from mind_comum import MATERIAIS, PERSONAGENS, abrir_ou_criar, atual, carregar, dados, gravar, linear, marca, pascal, textura

mel = unreal.MaterialEditingLibrary


def nome_curto(shader):
    """`res://shaders/window.gdshader` vira `window`."""
    return shader.split("/")[-1].removesuffix(".gdshader")


def shader_de(material):
    """Chave em SHADERS de uma entrada de materiais.json. O StandardMaterial3D não tem arquivo de shader."""
    return nome_curto(material.get("shader") or material["tipo"])


SHADERS = {nome_curto(caminho): valores for caminho, valores in dados("shaders.json").items()}
COLECAO = f"{MATERIAIS}/MPC_World"
ACABAMENTO = f"{PERSONAGENS}/Textures/TA_Finish"  # o conjunto que Scripts/blender/acabamento.py desenha
PONTILHADO = "InterleavedGradientNoise(Parameters.SvPosition.xy, ResolvedView.StateFrameIndexMod8)"
# água no chão, chuva, relâmpago e relógio das nuvens: g_sky_time vira SkyTime
GLOBAIS = {pascal(chave.removeprefix("g_")): valor for chave, valor in dados("globais.json").items()}
# que não existem no original: caminho e velocidade da chuva, em cm; ondas na água (lugar, nascimento e força); onde a chuva bate no herói (centro e raio)
VETORES = ["Drift", "Fall", *[f"Ripple{i}" for i in range(8)], *[f"Body{i}" for i in range(4)]]


def _estrutura(classe, **campos):
    valor = classe()
    for chave, conteudo in campos.items():
        valor.set_editor_property(chave, conteudo)
    return valor


class Saida:
    """Uma saída de um nó do grafo."""

    def __init__(self, no, nome=""):
        self.no, self.nome = no, nome

    def __getitem__(self, nome):
        return Saida(self.no, nome)


class Grafo:
    """Descreve um material como dados e só depois o constrói, para não refazer o que não mudou."""

    def __init__(self, nome, shader, texturas=None, usos=("NANITE",), pasta=MATERIAIS, **propriedades):
        self.nome, self.uniforms, self.texturas, self.usos, self.pasta, self.propriedades = nome, SHADERS[shader] if shader else {}, texturas or {}, usos, pasta, propriedades
        self.nos, self.fios, self.raiz = [], [], []

    def no(self, classe, _liga=None, **propriedades):
        self.nos.append((classe, propriedades))
        saida = Saida(len(self.nos) - 1)
        for entrada, origem in (_liga or {}).items():
            self.fios.append((origem.no, origem.nome, saida.no, entrada))
        return saida

    # --- entradas ---
    def posicao(self):
        return self.no("WorldPosition")

    def tempo(self):
        return self.no("Time")

    def uv(self, vezes=1.0, canal=0):
        extra = {} if (vezes, canal) == (1.0, 0) else {"u_tiling": vezes, "v_tiling": vezes, "coordinate_index": canal}
        return self.no("TextureCoordinate", **extra)

    def valor(self, numero):
        return self.no("Constant", r=numero) if isinstance(numero, float) else self.no("Constant3Vector", constant=("cor", tuple(numero)))

    def canais(self, origem, quais):
        return self.no("ComponentMask", {"": origem}, **{canal: canal in quais for canal in "rgba"})

    def global_(self, nome):
        return self.no("CollectionParameter", collection=("asset", COLECAO), parameter_name=nome)

    def pivo(self):
        """Onde está a origem da peça no mundo."""
        return self.no("TransformPosition", {"": self.valor((0.0, 0.0, 0.0))}, transform_source_type=unreal.MaterialPositionTransformSource.TRANSFORMPOSSOURCE_LOCAL,
                       transform_type=unreal.MaterialPositionTransformSource.TRANSFORMPOSSOURCE_WORLD)

    def parada(self):
        """Posição na malha antes dos ossos, em metros e eixos da Godot: o que for desenhado com ela acompanha o corpo."""
        ponto = self.no("Custom", {"Position": self.no("PreSkinnedPosition")}, description="Metros da Godot", include_file_paths=["/Project/MindCommon.ush"], output_type=("tipo", 3),
                        code="return MindMeters(Position);", inputs=("entradas", ("Position",)))
        return self.no("VertexInterpolator", {"": ponto})

    def parametro(self, chave, por_peca=None):
        """Parâmetro com o nome e o valor padrão do uniform da Godot. `por_peca`: posição nos dados próprios de cada ator."""
        uniform = self.uniforms[chave]
        padrao = uniform["padrao"]
        extra = {} if por_peca is None else {"use_custom_primitive_data": True, "primitive_data_index": por_peca}
        if uniform["tipo"] in ("float", "bool"):
            return self.no("ScalarParameter", parameter_name=pascal(chave), default_value=float(padrao), **extra)
        cor = linear(padrao).to_tuple() if uniform["cor"] else tuple((padrao + [0.0, 0.0])[:4])
        vetor = self.no("VectorParameter", parameter_name=pascal(chave), default_value=("cor", cor), **extra)
        return self.canais(vetor, "rg") if uniform["tipo"] == "vec2" else vetor

    def ajuste(self, nome, padrao, por_peca=None):
        """Parâmetro que não existe no original. `padrao`: número ou lista de até quatro."""
        extra = {} if por_peca is None else {"use_custom_primitive_data": True, "primitive_data_index": por_peca}
        if isinstance(padrao, (int, float)):
            return self.no("ScalarParameter", parameter_name=nome, default_value=float(padrao), **extra)
        return self.no("VectorParameter", parameter_name=nome, default_value=("cor", (tuple(padrao) + (0.0, 0.0, 0.0))[:4]), **extra)["RGBA"]

    def amostra(self, chave, uv=None, dx=None, dy=None, nivel=None):
        """Leitura de uma textura do material. A imagem padrão é só um exemplo; cada instância põe a sua. `nivel`: detalhe pedido à mão."""
        arquivo, amostrador = self.texturas[chave]
        liga = {"UVs": uv} if uv else {}
        extra = {}
        if dx:
            liga.update({"DDX(UVs)": dx, "DDY(UVs)": dy})
            extra["mip_value_mode"] = unreal.TextureMipValueMode.TMVM_DERIVATIVE
        if nivel:
            liga["Level"] = nivel
            extra["mip_value_mode"] = unreal.TextureMipValueMode.TMVM_MIP_LEVEL
        return self.no("TextureSampleParameter2D", liga, parameter_name=pascal(chave), texture=("asset", textura(arquivo)),
                       sampler_type=getattr(unreal.MaterialSamplerType, "SAMPLERTYPE_" + amostrador), **extra)

    def acabamento(self, uv):
        """Uma camada do conjunto de acabamentos: inclinação em RG, aspereza em B e tom em A. `uv`: três números, o último é a camada."""
        return self.no("TextureSampleParameter2DArray", {"UVs": uv}, parameter_name="Finish", texture=("asset", ACABAMENTO), sampler_type=unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR)["RGBA"]

    def imagem(self, chave):
        """A textura inteira, para o código ler onde quiser. Em `codigo`, o amostrador dela entra logo depois."""
        arquivo, amostrador = self.texturas[chave]
        return self.no("TextureObjectParameter", parameter_name=pascal(chave) + "Object", texture=("asset", textura(arquivo)), sampler_type=getattr(unreal.MaterialSamplerType, "SAMPLERTYPE_" + amostrador))

    def codigo(self, arquivo, funcao, tamanho, entradas, saidas=None):
        """Chama uma função de Shaders/<arquivo>: as entradas e as saídas entram na ordem em que estão aqui."""
        saidas = saidas or {}
        nomes = [parte for nome, origem in entradas.items() for parte in ((nome, nome + "Sampler") if self.nos[origem.no][1].get("sampler_type") and self.nos[origem.no][0] == "TextureObjectParameter" else (nome,))]
        return self.no("Custom", entradas, description=funcao, include_file_paths=[f"/Project/{arquivo}"], output_type=("tipo", tamanho),
                       code=f"return {funcao}({', '.join([*nomes, *saidas])});", inputs=("entradas", tuple(entradas)), additional_outputs=("saidas", tuple(saidas.items())))

    # --- saídas ---
    def superficie(self, modelo=None, perfil=None, **entradas):
        """`modelo`: SUBSURFACE_PROFILE, HAIR ou CLOTH, no lugar do comum. `perfil`: como a luz se espalha sob a pele."""
        nomes = {"EmissiveColor": "Emissive Color", "FuzzColor": "Fuzz Color", "FuzzAmount": "Fuzz Amount"}
        extra = {"shading_model_override": getattr(unreal.MaterialShadingModel, f"MSM_{modelo}")} if modelo else {}
        if perfil:
            extra["subsurface_profile"] = self.propriedades["subsurface_profile"] = ("asset", perfil)
        material = self.no("SubstrateShadingModels", {nomes.get(k, k): v for k, v in entradas.items()}, **extra)
        self.liga(material, "FRONT_MATERIAL")

    def aceso(self, cor):
        self.liga(self.no("SubstrateUnlitBSDF", {"EmissiveColor": cor}), "FRONT_MATERIAL")

    def veu(self, cor, opacidade):
        """Sem luz, por cima do fundo: soma `cor`, já multiplicada pela opacidade, e deixa passar o resto. Só com a mistura `COBRE`."""
        self.liga(self.no("SubstrateUnlitBSDF", {"EmissiveColor": cor, "TransmittanceColor": self.no("OneMinus", {"": opacidade})}), "FRONT_MATERIAL")
        # sem a opacidade à parte, o motor soma a neblina à placa inteira: diante de um portão aceso, a fumaça mostrava o retângulo em que é desenhada
        self.liga(opacidade, "OPACITY")

    def na_tela(self, no, cor, opacidade=None):
        """Material da interface ou da imagem inteira: `no` é SubstrateUI ou SubstratePostProcess."""
        self.liga(self.no(no, {"Color": cor, **({"Opacity": opacidade} if opacidade else {})}), "FRONT_MATERIAL")

    def aberto(self, mascara):
        """O que fica entre a câmera e o herói se abre em volta dele. Na sombra e nos reflexos continua inteiro."""
        entradas = {"WorldPosition": self.posicao(), "Head": self.global_("Body0"), "Camera": self.no("CameraPositionWS")}
        aberto = self.no("Custom", entradas, description="Aberto em volta do herói", include_file_paths=["/Project/MindCharacter.ush"], output_type=("tipo", 1), inputs=("entradas", tuple(entradas)),
                         code=f"return MindOpenToHero(WorldPosition, Head.xyz, Camera, {PONTILHADO});")
        inteiro = self.valor(1.0)
        aberto = self.no("ShadowReplace", {"Default": aberto, "Shadow": inteiro})
        aberto = self.no("RayTracingQualitySwitch", {"Normal": aberto, "RayTraced": inteiro})
        return self.no("Multiply", {"A": mascara, "B": aberto})

    def liga(self, origem, propriedade):
        self.raiz.append((origem.no, origem.nome, propriedade))

    # --- construção ---
    def _converter(self, valor):
        if not isinstance(valor, tuple):
            return valor
        tipo, conteudo = valor
        largura = {1: "CMOT_FLOAT1", 2: "CMOT_FLOAT2", 3: "CMOT_FLOAT3", 4: "CMOT_FLOAT4"}
        if tipo == "cor":
            return unreal.LinearColor(*conteudo)
        if tipo == "asset":
            return carregar(conteudo)
        if tipo == "tipo":
            return getattr(unreal.CustomMaterialOutputType, largura[conteudo])
        if tipo == "estrutura":
            return _estrutura(getattr(unreal, conteudo[0]), **dict(conteudo[1:]))
        if tipo == "entradas":
            return [_estrutura(unreal.CustomInput, input_name=nome) for nome in conteudo]
        return [_estrutura(unreal.CustomOutput, output_name=nome, output_type=getattr(unreal.CustomMaterialOutputType, largura[n])) for nome, n in conteudo]

    def construir(self):
        caminho = f"{self.pasta}/{self.nome}"
        assinatura = marca(self.nos, self.fios, self.raiz, self.usos, self.propriedades)
        if atual(caminho, assinatura):
            return False
        material = abrir_ou_criar(caminho, unreal.Material, unreal.MaterialFactoryNew())
        # o motor apaga da lista enquanto anda por ela: cada chamada deixa metade
        while mel.get_num_material_expressions(material):
            mel.delete_all_material_expressions(material)
        for chave, valor in self.propriedades.items():
            material.set_editor_property(chave, self._converter(valor))
        nos = []
        for indice, (classe, propriedades) in enumerate(self.nos):
            no = mel.create_material_expression(material, getattr(unreal, "MaterialExpression" + classe), -1600 + 260 * (indice // 8), 220 * (indice % 8))
            for chave, valor in propriedades.items():
                no.set_editor_property(chave, self._converter(valor))
            nos.append(no)
        # "return" é a primeira saída do nó Custom, que só ganha nome quando há outras
        for origem, saida, destino, entrada in self.fios:
            if not mel.connect_material_expressions(nos[origem], saida.replace("return", ""), nos[destino], entrada):
                raise RuntimeError(f"{self.nome}: não ligou {self.nos[origem][0]}.{saida} em {self.nos[destino][0]}.{entrada} {mel.get_material_expression_input_names(nos[destino])}")
        for origem, saida, propriedade in self.raiz:
            if propriedade == "DISPLACEMENT":
                if not unreal.MindPlazaLibrary.connect_displacement(nos[origem]):
                    raise RuntimeError(f"{self.nome}: não ligou o relevo")
            elif not mel.connect_material_property(nos[origem], saida.replace("return", ""), getattr(unreal.MaterialProperty, "MP_" + propriedade)):
                raise RuntimeError(f"{self.nome}: não ligou {self.nos[origem][0]}.{saida} em {propriedade}")
        for uso in self.usos:
            mel.set_material_usage(material, getattr(unreal.MaterialUsage, "MATUSAGE_" + uso))
        mel.recompile_material(material)
        gravar(material, assinatura)
        return True


def colecao():
    """Os valores que mudam a praça inteira de uma vez: água, chuva, relâmpago e relógio do céu."""
    assinatura = marca(GLOBAIS, VETORES)
    if atual(COLECAO, assinatura):
        return
    asset = abrir_ou_criar(COLECAO, unreal.MaterialParameterCollection, unreal.MaterialParameterCollectionFactoryNew())
    existentes = {str(p.get_editor_property("parameter_name")): p for p in asset.get_editor_property("scalar_parameters")}
    lista = []
    for nome, valor in GLOBAIS.items():
        parametro = existentes.get(nome) or unreal.CollectionScalarParameter()
        parametro.set_editor_property("parameter_name", nome)
        parametro.set_editor_property("default_value", valor)
        lista.append(parametro)
    asset.set_editor_property("scalar_parameters", lista)
    existentes = {str(p.get_editor_property("parameter_name")): p for p in asset.get_editor_property("vector_parameters")}
    lista = []
    for nome in VETORES:
        parametro = existentes.get(nome) or unreal.CollectionVectorParameter()
        parametro.set_editor_property("parameter_name", nome)
        lista.append(parametro)
    asset.set_editor_property("vector_parameters", lista)
    gravar(asset, assinatura)


# uniforms que não viram parâmetro: um escolhe o mestre e o outro só serve ao antisserrilhado da Godot
SEM_PARAMETRO = {"use_palette", "tex_size"}


def instancia(nome, material, mestre, pasta=MATERIAIS, extras=None):
    """MI_<nome> com só os parâmetros que o original muda. `extras`: os que só existem aqui, já com o nome do mestre."""
    uniforms = SHADERS[shader_de(material)]
    valores = {chave: valor for chave, valor in material["parametros"].items() if chave in uniforms and chave not in SEM_PARAMETRO}

    def pronto(uniform, valor):
        if uniform["tipo"] == "sampler2D":
            return textura(valor)
        if uniform["tipo"] in ("float", "bool"):
            return float(valor)
        return linear(valor).to_tuple() if uniform["cor"] else tuple(valor)

    return gravar_instancia(f"{pasta}/MI_{nome}", f"{pasta}/{mestre}", {pascal(chave): pronto(uniforms[chave], valor) for chave, valor in valores.items()} | (extras or {}), marca(mestre, valores, *([extras] if extras else [])))


def gravar_instancia(caminho, mestre, valores, assinatura=None):
    """Material que muda alguns parâmetros de um mestre: número, tupla de até quatro ou caminho de textura."""
    assinatura = assinatura or marca(mestre, valores)
    if atual(caminho, assinatura):
        return False
    asset = abrir_ou_criar(caminho, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    mel.clear_all_material_instance_parameters(asset)
    mel.set_material_instance_parent(asset, carregar(mestre))
    existentes = {str(n) for lista in (mel.get_scalar_parameter_names, mel.get_vector_parameter_names, mel.get_texture_parameter_names) for n in lista(asset)}
    for parametro, valor in valores.items():
        if parametro not in existentes:
            raise RuntimeError(f"{caminho}: {mestre} não tem o parâmetro {parametro}")
        if isinstance(valor, str):
            mel.set_material_instance_texture_parameter_value(asset, parametro, carregar(valor))
        elif isinstance(valor, float):
            mel.set_material_instance_scalar_parameter_value(asset, parametro, valor)
        else:
            mel.set_material_instance_vector_parameter_value(asset, parametro, unreal.LinearColor(*(tuple(valor) + (0.0, 0.0, 0.0))[:4]))
    mel.update_material_instance(asset)
    gravar(asset, assinatura)
    return True
