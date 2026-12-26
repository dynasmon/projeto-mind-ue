# Projeto Mind na Unreal Engine 5.8.4

Reconstrução em Unreal do jogo feito em Godot (v1.2.0). Conversas, comentários, textos do jogo e documentação em português do Brasil.

## Estado
Fases 0 e 1 fechadas em 26/12/2026: compila, abre, o MCP cria atores e os testes rodam pela linha de comando. Próxima: Fase 2 (dados e praça). Atualizar esta linha ao fechar cada fase.

## Onde está cada coisa
- **Plano e regras do jogo:** `C:\Users\natha\Project-Mind\ProjetoMind-Migracao\MIGRACAO.md`. Cada fase só termina com o critério dela cumprido e mostrado ao usuário.
- **Bugs medidos e melhorias:** `C:\Users\natha\Project-Mind\migracao-ue\CORRECOES.md`. Ao portar uma função, portar a versão corrigida, que está em `correcoes-godot.patch`.
- `ProjetoMind-Migracao\` é referência, somente leitura.

Em caso de conflito, vale nesta ordem: o código em `godot/scripts/` já com o patch, os números em `dados/*.json`, o `MIGRACAO.md`.

## Comandos
```powershell
powershell -ExecutionPolicy Bypass -File Scripts\mind.ps1 compilar
powershell -ExecutionPolicy Bypass -File Scripts\mind.ps1 testar
powershell -ExecutionPolicy Bypass -File Scripts\mind.ps1 abrir
```
`abrir` inicia o editor com o servidor MCP em `http://127.0.0.1:8000/mcp`. `testar` compila antes, para nunca testar um módulo antigo. Com o editor aberto, feche-o antes de compilar mudanças em C++.

## Organização
- `Source/ProjetoMindUE/`: mesmos nomes de pasta da Godot (`Player`, `Combat`, `Enemies`, `Horde`...), mais `Data` e `Tests`. Identificadores em inglês, comentários em português.
- `Content/Mind/`: tudo que é próprio ou livre (CC0). Pacotes de loja ficam nas pastas deles, fora de `Mind/`.
- Testes: `ProjetoMind.<Grupo>.<Assunto>.<Caso>`. O filtro `ProjetoMind` roda todos.
- `Config/DefaultEngine.ini` tem os mesmos padrões gráficos que a 5.8 grava em um projeto novo. Substrate e a faixa de luminância não mudam no meio do projeto.

## Trabalhar no editor pelo MCP
- Enviar **todos** os parâmetros, inclusive os opcionais (`null`, `""` ou `[]`). Sem eles a chamada é recusada.
- Salvar o nível: `AssetTools.save_assets` com o caminho dele. `save_actor` só serve para níveis com um arquivo por ator.
- Ver o resultado: `EditorAppToolset.CaptureViewport` (câmera à escolha) ou `CaptureEditorImage` (janela inteira).
- Testar sem fechar o editor: `AutomationTestToolset.DiscoverTests` e depois `RunTests`.
- Plano B, sem MCP: `UnrealEditor-Cmd.exe <projeto> -ExecutePythonScript=<arquivo.py> -unattended -nosplash -nosound -nopause`.
- Malha `.glb` entra com os eixos e o tamanho certos, sem ajuste (conferido com `large_castle_door.glb`). Os `.glb` do pacote não trazem textura.

## Regras de trabalho
- Commits sem linha de coautor. Só enviar ao GitHub quando o usuário pedir.
- Este repositório é privado. Assets da Fab, Megascans ou outra loja **nunca** vão para o repositório público.
- Login na Epic, aceite de licenças e compras são do usuário.
- Dizer sempre o que foi testado e o que não foi. FPS se mede em build empacotada, não no editor.
- MCP: uma chamada por vez. Salvar e fazer commit antes de mudanças grandes no nível.

## Código
- C++ para regras; Blueprint só para ligar assets. Sem Gameplay Ability System e, por enquanto, sem StateTree.
- As regras não conhecem a apresentação: combate e jogador emitem delegates; som, efeito e tremor respondem a eles.
- Os dados ficam em metros e nos eixos da Godot. A conversão acontece só em `Data/MindUnits.h`.
- Cada grupo de `godot/tests/run_tests.gd` é portado para `Tests/` junto com a função que ele testa.
