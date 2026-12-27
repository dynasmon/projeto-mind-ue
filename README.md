# Projeto Mind (Unreal Engine 5.8)

Hack and slash em terceira pessoa numa praça gótica, à noite e sob chuva, com hordas de goblins e orks. Esta é a reconstrução em Unreal da versão 1.2.0, feita em Godot.

**Hoje:** dá para jogar um pedaço completo: a praça sob chuva, o Guerreiro com a espada de 2 m, bonecos de treino e o Goblin Ladino. Hordas, outras armas, magias e menus ainda não existem.

## Precisa de
- Unreal Engine 5.8.4, pelo Epic Games Launcher, com "Engine Source" e "Templates and Feature Packs"
- Visual Studio 2026 com desenvolvimento de jogos em C++
- Git com LFS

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
O jogo fica em `Builds\Shipping\Windows\ProjetoMindUE.exe`. A primeira abertura em cada computador demora cerca de 50 segundos, para preparar os efeitos para a placa de vídeo.

## Testar e fotografar
```powershell
powershell -ExecutionPolicy Bypass -File Scripts\mind.ps1 testar
powershell -ExecutionPolicy Bypass -File Scripts\mind.ps1 fotografar
```
Os testes comparam cada valor importado com os JSON de `Dados\`. As fotos vão para `Saved\Fotos`.

## Mudar os números ou a praça
Editar o JSON em `Dados\`, com o editor fechado, e rodar:
```powershell
powershell -ExecutionPolicy Bypass -File Scripts\mind.ps1 importar
powershell -ExecutionPolicy Bypass -File Scripts\mind.ps1 montar
```
