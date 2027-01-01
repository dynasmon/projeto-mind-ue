# Projeto Mind (Unreal Engine 5.8)

Hack and slash em terceira pessoa numa praça gótica, à noite e sob chuva, com hordas de goblins e orks. Esta é a reconstrução em Unreal da versão 1.2.0, feita em Godot.

**Hoje:** dá para jogar o combate completo com o Guerreiro (três espadas, pistolas, quatro habilidades e o especial) e com o Mago (três focos, 23 magias e o especial), contra seis inimigos em hordas de quatro dificuldades, com estilo e nota no fim. A arte é a definitiva. Faltam o menu principal, as opções, o arsenal, as lições do treino e a música.

## Precisa de
- Unreal Engine 5.8.4, pelo Epic Games Launcher, com "Engine Source" e "Templates and Feature Packs"
- Visual Studio 2026 com desenvolvimento de jogos em C++
- Git com LFS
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
O jogo fica em `Builds\Shipping\Windows\ProjetoMindUE.exe`. A primeira abertura em cada computador demora cerca de um minuto, para preparar os efeitos para a placa de vídeo.

O `CREDITOS.md` e a pasta `licencas` vão junto: quem distribuir o jogo tem de mantê-los.

## Testar e fotografar
```powershell
powershell -ExecutionPolicy Bypass -File Scripts\mind.ps1 testar
powershell -ExecutionPolicy Bypass -File Scripts\mind.ps1 fotografar
```
Os testes comparam cada valor importado com os JSON de `Dados\` e jogam as regras em quatro taxas de quadros. As fotos vão para `Saved\Fotos`.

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
