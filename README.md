# Projeto Mind (Unreal Engine 5.8)

Hack and slash em terceira pessoa numa praça gótica, à noite e sob chuva, com hordas de goblins e orks. Esta é a reconstrução em Unreal da [versão 1.2.0](https://github.com/dynasmon/projeto-mind), feita em Godot.

![O Guerreiro gira a espada na praça, com um portal aberto ao fundo](docs/luta.jpg)

**O jogo está completo.** Duas classes: o Guerreiro (três espadas, pistolas, quatro habilidades e o especial) e o Mago (três focos, 23 magias e o especial). Seis inimigos em hordas de quatro dificuldades, com estilo, nota e recordes. Menu, arsenal, opções, teclas trocáveis e treino com lições. A música da luta tem oito arranjos e cresce com o estilo. Quatro níveis de qualidade, escolhidos pelo próprio jogo na primeira abertura.

Joga-se com teclado e mouse ou com controle: os de Xbox e, por cabo ou Bluetooth, o DualSense e o DualShock 4.

## Baixar
A [página de versões](https://github.com/dynasmon/projeto-mind-ue/releases) tem o jogo pronto para Windows, em cerca de 1 GB. Extraia tudo e abra o executável. As teclas estão no `LEIA-ME.txt`. Ela pode estar um pouco atrás deste código.

Precisa de Windows 10 ou 11 de 64 bits e de placa de vídeo com DirectX 12 (Shader Model 6). Só foi testado em um computador, com uma GeForce RTX 5060 de 8 GB.

| A praça | Os seis inimigos | O especial do Mago |
|:-:|:-:|:-:|
| ![Praça da catedral à noite, sob chuva](docs/praca.jpg) | ![Três goblins à frente de três orks](docs/inimigos.jpg) | ![A Missa do Eclipse sobre a horda](docs/eclipse.jpg) |

| O menu | Os portões | O arsenal |
|:-:|:-:|:-:|
| ![Menu principal, com o Guerreiro diante da catedral](docs/menu.jpg) | ![Os quatro portões, com o recorde de Penitência](docs/portoes.jpg) | ![Arsenal do Mago, com o Cajado do Eclipse escolhido](docs/arsenal.jpg) |

## Para abrir o projeto
- Unreal Engine 5.8.4, pelo Epic Games Launcher, com "Engine Source" e "Templates and Feature Packs"
- Visual Studio 2026 com desenvolvimento de jogos em C++
- Git com LFS: rode `git lfs install` antes de clonar, senão os arquivos de `Content` vêm vazios. São 0,9 GB
- Só para refazer os modelos: Blender 4.5 LTS e o acervo da Poly Haven (ver "Mudar a arte")

## Abrir
```powershell
powershell -ExecutionPolicy Bypass -File Scripts\mind.ps1 compilar
powershell -ExecutionPolicy Bypass -File Scripts\mind.ps1 abrir
```
No editor, `G` esconde as linhas das colisões. O botão Jogar começa a partida; as teclas aparecem na tela.

## Fazer o jogo que abre sem o editor
```powershell
powershell -ExecutionPolicy Bypass -File Scripts\mind.ps1 empacotar -Config Shipping
```
O jogo fica em `Builds\Shipping\Windows\Projeto Mind.exe`. A primeira abertura em cada computador demora alguns segundos a mais, para preparar os efeitos para a placa de vídeo.

Quem mexeu em material, luz ou efeito refaz antes a lista do que o jogo prepara nessa hora. São três passos: empacotar, gravar e empacotar de novo.
```powershell
powershell -ExecutionPolicy Bypass -File Scripts\mind.ps1 empacotar
powershell -ExecutionPolicy Bypass -File Scripts\mind.ps1 gravar
powershell -ExecutionPolicy Bypass -File Scripts\mind.ps1 empacotar -Config Shipping
```

O `LICENSE`, o `CREDITOS.md`, o `LEIA-ME.txt` e a pasta `licencas` vão junto: quem distribuir o jogo tem de mantê-los.

## Testar e fotografar
```powershell
powershell -ExecutionPolicy Bypass -File Scripts\mind.ps1 testar
powershell -ExecutionPolicy Bypass -File Scripts\mind.ps1 fotografar
```
Os testes comparam cada valor importado com os JSON de `Dados\` e jogam as regras em quatro taxas de quadros. As fotos vão para `Saved\Fotos`.

Os roteiros de `Dados\ensaios\` apertam teclas, mouse e controle como uma pessoa faria e conferem o que aparece na tela:
```powershell
powershell -ExecutionPolicy Bypass -File Scripts\mind.ps1 conferir
```

Três robôs jogam na praça de verdade: o de equilíbrio, o aleatório e o que procura esconderijos.
```powershell
powershell -ExecutionPolicy Bypass -File Scripts\mind.ps1 equilibrar
powershell -ExecutionPolicy Bypass -File Scripts\mind.ps1 acaso
powershell -ExecutionPolicy Bypass -File Scripts\mind.ps1 cercar
```

## Mudar os números ou a praça
Editar o JSON em `Dados\`, com o editor fechado, e rodar:
```powershell
powershell -ExecutionPolicy Bypass -File Scripts\mind.ps1 importar
powershell -ExecutionPolicy Bypass -File Scripts\mind.ps1 montar
```

## Mudar a arte
Os modelos em alta saem de scripts do Blender (`Scripts\blender\`), que partem dos originais e de objetos e texturas livres da Poly Haven. `Scripts\baixar_acervo.py` baixa o que está em `Dados\acervo.json` (2,4 GB), e o que o Blender gera fica em `C:\Dev\Acervo\feito`. As escolhas de cor, material e luz estão em `Scripts\receitas.py`. O `CLAUDE.md` explica a ordem.

## Licenças
O código e os recursos criados para este projeto (catedral, prédios, armas, armaduras dos inimigos, bonecos, efeitos, interface e composição musical) estão sob a licença [MIT](LICENSE).

Os recursos de terceiros **não** são cobertos por ela: cada um mantém a licença listada em [CREDITOS.md](CREDITOS.md). Cabelos, sobretudo, botas e as gravações de bateria e guitarra são CC BY e exigem que a atribuição acompanhe o jogo. A Unreal Engine tem licença própria, da Epic Games.
