# Projeto Mind (Unreal Engine 5.8)

Hack and slash em terceira pessoa numa praça gótica, à noite e sob chuva, com hordas de goblins e orks. Esta é a reconstrução em Unreal da versão 1.2.0, feita em Godot.

**Hoje:** a praça está montada, com luzes, colisões e navegação, e os números do jogo estão importados. Ainda não há personagem nem combate.

## Precisa de
- Unreal Engine 5.8.4, pelo Epic Games Launcher, com "Engine Source" e "Templates and Feature Packs"
- Visual Studio 2026 com desenvolvimento de jogos em C++
- Git com LFS

## Abrir
```powershell
powershell -ExecutionPolicy Bypass -File Scripts\mind.ps1 compilar
powershell -ExecutionPolicy Bypass -File Scripts\mind.ps1 abrir
```
No editor, `G` esconde as linhas das colisões. O botão Jogar já começa no ponto certo da praça, mas ainda sem personagem.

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
