# Projeto Mind na Unreal Engine 5.8.4

Reconstrução em Unreal do jogo feito em Godot (v1.2.0). Conversas, comentários, textos do jogo e documentação em português do Brasil.

## Estado
Fases 0 a 5 fechadas e aprovadas pelo usuário. Fase 6 (arte definitiva) **pronta em 31/12/2026**, à espera de o usuário jogar e aprovar: ver `FASE6.md`. Depois vem a Fase 7: interface, música, opções e treino. Ela só começa com o pedido do usuário.

## Onde está cada coisa
O plano e os relatórios ficam na pasta de trabalho do autor (`Project-Mind`), fora deste repositório:
- **Plano e regras do jogo:** `ProjetoMind-Migracao\MIGRACAO.md`. Cada fase só termina com o critério dela cumprido e mostrado ao usuário.
- **Bugs medidos e melhorias:** `migracao-ue\CORRECOES.md`. Ao portar uma função, portar a versão corrigida, que está em `correcoes-godot.patch`.
- **Relatório de cada fase, com medidas e fotos lado a lado:** `migracao-ue\FASE2.md` a `FASE6.md`.
- `ProjetoMind-Migracao\` é referência, somente leitura.

Em caso de conflito, vale nesta ordem: o código em `godot/scripts/` já com o patch, os números em `dados/*.json`, o `MIGRACAO.md`.

## Comandos
Todos são `powershell -ExecutionPolicy Bypass -File Scripts\mind.ps1 <ação>`:

| Ação | O que faz |
|---|---|
| `compilar` | Compila o C++ |
| `importar` | Leva os números de `Dados\` para os Data Assets e os controles. Com `-Referencia <pasta ProjetoMind-Migracao>`, traz também texturas, malhas e materiais |
| `montar` | Refaz a praça em `/Game/Mind/Maps/L_Praca` |
| `testar` | Roda os testes. `-Filtro ProjetoMind.Praca` roda uma parte |
| `equilibrar` | O robô joga as hordas na praça, sem placa de vídeo, e dá tempo, dano e nota. `-Robo "sword_1m,sword_2m:0,1:2:0.6"` são armas (`sword_1m`, `sword_2m`, `sword_heavy`, `staff`, `ring`, `glove`), dificuldades, partidas e reflexo |
| `acaso` | O robô aleatório procura falhas. `-Robo "7:120"` são a semente e os segundos |
| `cercar` | Procura lugares da praça em que um inimigo não alcança o herói parado. `-Robo "ork_bruto:0/6"` é a classe e a parte do trabalho |
| `fotografar` | Grava em `Saved\Fotos` a praça vista de cada ponto de `Dados\vistas.json`. `-Vista menu` tira uma só |
| `empacotar` | Deixa em `Builds\<Config>\Windows` o jogo que abre sem o editor. `-Config Shipping` faz a versão final |
| `abrir` | Abre o editor com o servidor MCP em `http://127.0.0.1:8000/mcp` |

- Todas, menos `abrir`, compilam antes, para nunca usar um módulo antigo. Por isso, fechar o editor antes de rodá-las: com ele aberto a DLL fica presa.
- `importar` e `montar` regravam assets. Não rodar junto com `fotografar` ou `testar`, que mantêm o nível aberto.

## Organização
- `Source/ProjetoMindUE/`: o jogo. Mesmos nomes de pasta da Godot (`Player`, `Combat`, `Enemies`, `Horde`...), mais `Data`, `World`, `Tools` e `Tests`. Identificadores em inglês, comentários em português.
- `Source/ProjetoMindUEEditor/`: só no editor. Importação (`Import`), montagem da praça (`World`) e os testes que comparam o projeto com os JSON (`Tests`).
- `Dados/`: os JSON que geram os Data Assets, a praça e os materiais.
- `Scripts/`: importação da arte e montagem da praça, em Python do editor. `Scripts/blender/` faz os modelos em alta, fora dele.
- `Shaders/`: os shaders do original em HLSL. Os materiais os chamam por nós Custom.
- `Content/Mind/`: tudo que é próprio ou livre (CC0). Nada de loja entra no repositório.
- Testes: `ProjetoMind.<Grupo>.<Assunto>.<Caso>`. O filtro `ProjetoMind` roda todos.
- `Config/DefaultEngine.ini` tem os mesmos padrões gráficos que a 5.8 grava em um projeto novo. Substrate e a faixa de luminância não mudam no meio do projeto.
- `Config/DefaultScalability.ini` e o bloco `[SystemSettings]` de `DefaultEngine.ini` têm os ajustes de desempenho, com o ganho medido de cada um.
- `Config/DefaultGame.ini` lista os tipos de Data Asset que o jogo carrega por nome. O que não estiver lá não entra no jogo empacotado.
- `empacotar` leva junto do jogo os componentes do Visual C++, o `CREDITOS.md` e `Dados/licencas`, que várias licenças (CC BY) exigem. Recurso novo entra no `CREDITOS.md` no mesmo commit.

## Dados e praça
- Os Data Assets, os materiais e os atores com a etiqueta `Praca` são **gerados**: mudar o JSON ou o script e rodar `importar` ou `montar`. Mudança feita à mão neles se perde. O que for acrescentado ao nível sem essa etiqueta fica.
- `armas`, `constantes`, `controles`, `inimigos`, `materiais` e `praca.json` são cópias do pacote. `ambiente`, `globais`, `malhas`, `praca_extra` e `shaders.json` saem dele com `Scripts/extrair_referencia.py`, e `navegacao.json`, com `Scripts/extrair_navegacao.gd`.
- `iluminacao.json` são escolhas **nossas**: o que a Unreal calcula de outro jeito (queda da luz, neblina, curva de tons), ajustado para dar a mesma imagem.
- Cada teste de comparação tem um par `PercebeCadaValor`, que troca um valor por vez no JSON e exige que a comparação reclame. Valor novo no JSON sem conferência também reprova.
- Em `iluminacao.json`, `sombra_a_mais_e_tamanho_cm` dá sombra a luzes que no original atravessavam a pedra, e `brilho_no_molhado` abaixa o reflexo de uma luz no chão molhado.
- O chão, a água e as paredes molhadas estão em `Shaders/MindGround.ush`, `MindWater.ush` e `MindSurface.ush`; a chuva e os respingos, em `MindRain.ush`. O relevo das pedras é geometria do Nanite, só visual: a colisão continua plana.
- `praca_ajustes.json` é o que a praça tem **de propósito** diferente do original: peças a mais, muros virados, cerca, degraus. Os testes o conhecem; corrigir um defeito da praça é mudar este arquivo e rodar `montar`.
- Na guia e na escadaria se anda numa rampa invisível (perfil `PracaRampa`). Os corpos caídos e os pés do herói ficam nos degraus que se veem (`PracaDegrau`, canal `Steps`).
- Há duas malhas de navegação: `Mind`, de quem tem o corpo estreito, e `Ork`. Mudou colisão, caminho ou peça da praça: rodar `cercar` com as seis classes.
- O visual de referência é o original em Alta e Ultra. As fotos de `godot/docs/` são de Média ou Baixa, sem a neblina que recebe luz. Os feixes falsos dos postes (etiqueta `feixe_falso`) só aparecem nesses dois níveis: ligar quando houver níveis de qualidade.

## Arte definitiva
A arte em alta é uma **camada por cima** dos dados do original, que continuam intactos:
1. `Dados/acervo.json` lista o que veio da Poly Haven (CC0). `Scripts/baixar_acervo.py` baixa para `C:\Dev\Acervo\polyhaven` e confere as somas. **O teto de download combinado com o usuário (2,6 GB) está gasto:** baixar mais só com novo sim dele, com nome, origem e tamanho.
2. `Scripts/blender/*.py` (Blender 4.5.18, em `C:\Dev\Ferramentas`) geram os modelos e as texturas em `C:\Dev\Acervo\feito`. Rodam sem janela, com a pasta do original em `MIND_REFERENCIA`. `corpo`, `olhos`, `pele`, `arreios` e `maos` fazem os inimigos; `heroi`, `cabelo` e `roupas`, o herói; `armas` e `ferraria`, as armas; `catedral`, `casas`, `rua`, `gotico` e `aderecos`, a praça; `ver` fotografa.
3. `Scripts/receitas.py` escreve em `Dados/arte/<nome>` o que muda em `Dados/<nome>`: materiais, malhas, peças a mais e luz. **Não editar `Dados/arte` à mão.** Python (`mind_comum.somar`) e C++ (`FMindJson::Load`) somam os dois, então o jogo e os testes veem um dado só. A chave `sem` tira o que não serve mais.
4. `importar -Referencia ...` e `montar`, como sempre. Sem o acervo no computador, fica o que já foi importado.

- **Mesmos nomes, medidas, ossos e pontos de encaixe do original.** Golpes, colisões e clipes dependem deles.
- **Peso das animações** (`Animation/MindWeight`): o golpe acelera até o impacto, o corpo cede no pouso e a arma puxa o pulso. Só mexe na pose: o instante do dano é o mesmo, e há teste para isso.
- **Adereços que reagem** (`World/MindProps`): peças com a marca `solto` voam e as com `balanca` balançam. É só imagem, sem colisão. `UMindPresentation` é quem avisa.
- **Níveis de detalhe** de personagens e armas: `NIVEIS`, em `importar_personagens.py`. Nanite em malha com ossos custou 0,8 ms a mais com 18 inimigos.
- Testado e recusado, para não repetir: MegaLights, luzes em clustered deferred, sombra da lua mais grossa e material opaco nos monstros vivos.
- **Medir sempre ao lado de uma versão que não mudou, na mesma hora.** O mesmo pacote variou 0,5 ms numa noite, conforme o que mais usava a placa de vídeo.

## Abertura e vídeo
- `Core/MindLoading.h` cobre a tela até os shaders ficarem prontos e mostra uma vez cada efeito e inimigo. **Efeito novo entra em `UMindFx::WarmUp`** e inimigo novo no desfile da tela de carregamento (`UMindHorde::Parade`); senão, o primeiro uso engasga. Os menus também passam por lá uma vez.
- `Core/MindVideo.h` aplica as opções de vídeo de `settings.gd`. Sem ele, fora do editor a Unreal escolhe sozinha a resolução da imagem 3D (73% em 1080p).
- As opções ficam em `Saved\Config\Windows\GameUserSettings.ini`: ao lado do jogo em `Development` e em `%LOCALAPPDATA%\ProjetoMindUE` em `Shipping`. Apagar a pasta `Saved` refaz a primeira abertura.

## Interface
- É desenhada em Slate, à mão: `UI/MindPainter.h` tem as formas e as letras, e as telas ficam em `MindDeck` (luta), `MindOverlay` (nomes, barras e números sobre a cena), `MindMenuView` (menus) e `MindHud` (quem abre e fecha).
- A página tem no mínimo 1920 × 1080 unidades e cresce para o lado ou para baixo conforme a tela: nunca prender uma medida em 1920 ou em 1080.
- As cores de `MindInk.h` e `MindEffects::Color` são lineares. As do original são sRGB: converter ao portar.
- As letras são de peso fixo, geradas por `Scripts/mind_fontes.py` a partir das duas fontes variáveis: o motor não muda o peso delas.
- O menu pode mudar entre a lógica e o desenho do mesmo quadro: quem desenha não guarda índice de item do quadro anterior.

## Efeitos e magias
- As regras do Mago estão em `Combat/MindMage` e `Combat/MindEclipse`; o que se vê, em `Fx/MindMageView` e `Fx/MindEclipseView`, que só ouvem os avisos delas.
- **O que uma magia acende, ela apaga**, também quando é interrompida por morte, menu ou troca de classe. O teste `ProjetoMind.Mago.Efeitos` cobra isso de cada uma.
- **Decalque:** o motor pesa a luz dele duas vezes pela cobertura. Usar `_decalque`, em `mind_materiais_efeitos.py`, que já desconta uma.
- **Efeito deitado no chão** fica 10 cm acima dele: rente, o relevo das pedras o cobre.
- **Efeito que pode passar rente à câmera** se apaga perto dela, senão tapa a luta.
- O herói tem as peças das duas classes (`Hero->Wardrobe`). O que copia o corpo dele, como as pós-imagens, precisa das duas.

## Corpos de quem morre
- `Scripts/mind_corpos.py` diz que partes o corpo tem, quanto pesam e até onde cada junta vai; as medidas das cápsulas saem da malha. `Enemies/MindRagdoll` solta o corpo e o segura quando o tempo dos inimigos para (a física não obedece ao tempo de cada ator).
- As regras não sabem do corpo: a cápsula do inimigo fica onde ele morreu.
- **A pose é calculada antes do passo da física.** O que pende do corpo solto (a capa do chefe) usa onde o osso vai estar no fim do quadro (`Foresee`, em `MindEnemyAnim.cpp`).
- A pose de partida tem de caber nos limites das juntas; fora deles, a física a corrige com um tranco.
- A física não sai igual de uma vez para outra: os testes dela cobram faixas e contagens, não um valor.

## Trabalhar no editor pelo MCP
- Enviar **todos** os parâmetros, inclusive os opcionais (`null`, `""` ou `[]`). Sem eles a chamada é recusada.
- Salvar o nível: `AssetTools.save_assets` com o caminho dele. `save_actor` só serve para níveis com um arquivo por ator.
- Ver o resultado: `EditorAppToolset.CaptureViewport` (câmera à escolha) ou `CaptureEditorImage` (janela inteira). Em segundo plano o editor não redesenha a vista: a janela inteira pode sair com as malhas ainda incompletas.
- Testar sem fechar o editor: `AutomationTestToolset.DiscoverTests` e depois `RunTests`.
- Plano B, sem MCP: `UnrealEditor-Cmd.exe <projeto> -ExecutePythonScript=<arquivo.py> -unattended -nosplash -nosound -nopause`.

## Armadilhas já descobertas
- **Posição de personagem:** na Godot é a dos pés; na Unreal, o centro da cápsula.
- **Cor de vértice de `.glb`:** já chega em linear ao material. Converter de novo escurece os cantos e apaga o desgaste.
- **Malha `.glb`:** entra com os eixos e o tamanho certos, sem ajuste. Os `.glb` do pacote não trazem textura.
- **Neblina volumétrica:** recebe uma única luz direcional, a de maior `ForwardShadingPriority`.
- **Canais de luz:** 0 é a praça, 1 só o casario do fundo e 2 os personagens (`Core/MindLighting.h`). Luz num ator escondido não acende, e o gerente de câmera nasce escondido.
- **Cabelo:** o modelo de luz dele ignora o `SpecularScale` das luzes. O brilho se ajusta no material (`MindHair`).
- **Câmera ortográfica:** precisa de `SetUseCameraHeightAsViewTarget(false)`; sem isso o motor corta o que está acima do chão.
- **Editar código durante a compilação ou o empacotamento:** mistura versões do mesmo cabeçalho e o jogo trava em lugares sem relação. Esperar terminar; se aconteceu, tocar no cabeçalho e refazer.
- **`DefaultScalability.ini`:** só aceita variáveis que o motor marca como de qualidade. As outras param o empacotamento e vão em `[SystemSettings]`.
- **Imagem de abertura do Windows:** no jogo empacotado, só `Content/Splash/Splash.bmp`.
- **Desfoque atrás dos menus:** o filtro padrão da 5.8 (Kawase) não desfoca nada. `UI.SlatePostBlurUseDualKawaseFilter=0`.
- **Brilho em material recortado:** a luz indireta enxerga também a parte recortada. Brilho que cresce sem limite na borda clareia a cena inteira.
- **Personagem e luz indireta:** `MindLighting::MarkCharacter` tira os corpos do retrato que o Lumen guarda das superfícies (`bAffectDynamicIndirectLighting`). O retrato só é refeito de tempos em tempos: quem brilhou por um instante seguia iluminando a si mesmo por segundos.
- **Efeito que encobre o fundo:** usar a mistura `COBRE` e o `veu` de `mind_grafo.py`. Com `BLEND_TRANSLUCENT` no Substrate, o motor soma a neblina à placa inteira, e perto de uma luz forte aparece o retângulo.
- **Caixa do herói:** todas as partes usam a do corpo inteiro (`CAIXA`, em `importar_personagens.py`). Com a da pose parada, as botas sumiam de perto.
- **Pano em tiras:** a distância entre vizinhas não diz de que lado cada uma está. `FMindStrands::Sew` também guarda o lado, medido pelos ombros; sem isso a capa torce e não volta.
- **Luz dentro da própria peça:** a luz de um lampião nasce abaixo do telhado dele, senão ele a tapa.
- **Um teste que passa uma vez pode falhar em uma de dez:** em mudança de física, repetir o mesmo teste várias vezes antes de confiar.
- **Física em menos de 60 quadros por segundo:** anda em passos menores (`bSubstepping`); num passo só, as juntas esticam.
- **Janela sem foco:** o motor corta o som. Para gravar som num ensaio, usar `-ini:Engine:[Audio]:UnfocusedVolumeMultiplier=1.0`. A versão `Shipping` ignora isso: pôr o mesmo ajuste em `Engine.ini`, ao lado do `GameUserSettings.ini` dela, antes de cada abertura, porque o jogo apaga o arquivo ao fechar.
- **Frente dos modelos:** personagens importados olham para +Y e o ator, para +X. Nos bonecos de treino, o modelo olha para as costas do marcador.
- **14 erros `Condition failed` na partida do editor:** são testes do próprio motor que esperam textos em inglês, e o editor está em português. Ignorar.

## Ver o jogo sem jogar
`-MindEnsaio=<roteiro.json>` joga um roteiro sozinho, fotografa, grava o som e o tempo de cada quadro em `quadros.csv` (`Tools/MindRehearsal.h` explica o formato). No editor, rodar com `-game -RenderOffscreen -DisablePython` e, para sair sempre igual, `-UseFixedTimeStep -FPS=60`. Funciona também no jogo empacotado, inclusive em `Shipping`: é assim que se mede.

Antes de anotar um desempenho, conferir numa foto se a tela diz `imagem 100%`: o `F4` fica gravado em `GameUserSettings.ini`, e uma medida com a imagem em 70% parece ótima. No ensaio, as teclas só valem com `"teclado": true`.

Outro programa que use a placa de vídeo dobra o tempo de alguns quadros. Medir duas vezes e olhar se os lentos aparecem também antes de começar a luta.

A média de quadros por segundo sai certa sem janela (`-RenderOffscreen`), mas o pior quadro não: sem a fila da tela o processador corre à frente da placa e trava em seguida, com quadros de 200 ms que ninguém veria. Ritmo e engasgos se medem com a janela de verdade.

O ensaio põe o herói e a câmera onde o roteiro manda. O que depende da abertura de verdade (primeira vista, tela cheia, foco) só aparece abrindo o executável sem parâmetros.

## Regras de trabalho
- Commits sem linha de coautor. Só enviar ao GitHub quando o usuário pedir.
- Este repositório é **público**. Assets da Fab, Megascans ou outra loja **nunca** entram nele, nem em commit antigo: as licenças costumam proibir redistribuir o arquivo-fonte. Conferir também se não vai junto senha, e-mail ou nota sobre o computador do autor.
- Versão de teste: etiqueta `v0.<fase>.0-dev`, com o pacote `Development` sem a pasta `Saved` nem os símbolos (`.pdb`). Os símbolos da versão publicada ficam guardados em `Builds\Simbolos`: sem eles não se lê o erro que um testador mandar.
- Login na Epic, aceite de licenças e compras são do usuário.
- Dizer sempre o que foi testado e o que não foi. FPS se mede em build empacotada, não no editor.
- MCP: uma chamada por vez. Salvar e fazer commit antes de mudanças grandes no nível.

## Código
- C++ para regras; Blueprint só para ligar assets. Sem Gameplay Ability System e, por enquanto, sem StateTree.
- As regras não conhecem a apresentação: combate e jogador emitem delegates; som, efeito e tremor respondem a eles.
- Os dados ficam em metros e nos eixos da Godot. A conversão acontece só em `Data/MindUnits.h`.
- Cada grupo de `godot/tests/run_tests.gd` é portado para `Tests/` junto com a função que ele testa.
