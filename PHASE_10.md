# Fase 1.0 · Autoria e simulação

## Operações para agentes

| Objetivo | Fluxo |
| --- | --- |
| Inspecionar antes de editar | `studio capabilities`, `studio inspect SCENE` ou `world state WORLD`. |
| Editar a demo de sobrevivência | Use o fluxo MCP de preview, aplicação, validação e revert descrito na [Fase 0.9](PHASE_09.md). |
| Editar a cena 3D | Use `studio preview SCENE PATCH` seguido de `studio apply SCENE PATCH`. Inclua a `baseRevision` retornada por `studio inspect`. |
| Reproduzir uma alteração | Execute `world replay WORLD REPLAY` ou `studio simulate SCENE SCRIPT` no formato correspondente. |
| Medir desempenho da simulação | Execute `world profile WORLD REPLAY`. O JSON inclui tempos em milissegundos para física, streaming, animação e efeitos. |
| Medir e revisar o quadro | Execute `world render WORLD QUADRO.bmp gpu REPLAY MARCADOR`. O JSON inclui tempo de submissão na CPU, timestamps OpenGL e nome do dispositivo. |

## Assets

O importador registra dependências de OBJ e MTL difuso com SHA-256. O cozimento usa o mesmo carregador de OBJ do Studio, triangula a geometria e produz `.rmesh` em CBOR. O pacote ZIP `.reifpack` inclui um manifesto e tem ordem e timestamps fixos. Use Python 3.9+.

```sh
python tools/assets.py import samples/outpost bancada.obj bancada build/bancada.recipe.json
python tools/assets.py cook build/studio samples/outpost build/bancada.recipe.json build/cooked
python tools/assets.py package build/cooked build/outpost.reifpack
python tools/assets.py verify build/outpost.reifpack
```

Depois de verificar o pacote, extraia a malha ao lado da cena 3D e indique `bancada.rmesh` no campo `asset`. O formato guarda posições, triângulos e cor difusa. Texturas, GLTF/FBX, áudio e montagem direta de pacotes ficam fora do fluxo atual.

## Studio 3D

Abra `studio editor samples/outpost/scene.json`. Use **G/R/T** para alternar entre mover, girar por eixo e escala uniforme. **N** alterna snapping, e **Shift** o aplica temporariamente durante o arraste. As etapas são 0,25 m, 15° e 0,1 de escala.

Marque um objeto pai com **Shift+H**, selecione o filho e use **H** para vinculá-lo. **J** remove o vínculo. Reparenting preserva o transform atual. Aplicar um transform no pai move, gira e redimensiona seus descendentes. A ferramenta valida ciclos antes de salvar e integra o histórico de desfazer. **Ctrl+Shift+P** cria um prefab a partir do objeto selecionado. **Ctrl+P** instancia uma cópia do prefab selecionado ou do primeiro prefab da biblioteca. Instâncias guardam a referência de origem e permitem edição independente.

Um patch pode usar as operações abaixo junto com `transform` e as demais listadas em `studio capabilities`.

```json
[
  {"op":"prefab-save","entity":"bench.original","prefab":"bench"},
  {"op":"prefab-instance","prefab":"bench","id":"bench.copy","position":[1,0,2]},
  {"op":"reparent","entity":"bench.copy","parent":"bench.original"}
]
```

## Expedição 3D

```sh
./build/world profile samples/expedition/expedition.world.json samples/expedition/features.replay.json
./build/world render samples/expedition/expedition.world.json quadro.bmp gpu samples/expedition/features.replay.json features
./build/world play samples/expedition/expedition.world.json
ctest --test-dir build --output-on-failure
```

No modo jogável, use **F3** para depuração no título da janela, **F6** para posicionar tecido e água, **F7** para alternar o ragdoll e **F8** para mudar a expressão. O replay aceita pesos faciais `smile`, `blink` e `jaw`, além dos comandos `placeEffects` e `ragdoll`. Use o marcador `expression` para inspecionar o rosto antes de ligar a queda.

O rosto usa deformação procedural no rig de exemplo. O ragdoll usa restrições por juntas, transfere a pose para a malha e colide com o terreno. O tecido usa partículas ancoradas, restrições e vento. A água combina ondas e aplica empuxo simplificado a corpos dinâmicos Jolt na área da superfície. Os efeitos têm escopo de demonstração. A cápsula do personagem permanece na física do mundo durante o ragdoll visual. O perfil OpenGL é de captura individual e depende do suporte a timestamps. Tempos de Mesa llvmpipe representam renderização por software.

A prova `studio_asset_pipeline_prefabs_and_hierarchy` valida cook, pacote determinístico, rejeição de alteração de entrada e de pacote adulterado, carregamento da malha pelo Studio, transformação hierárquica e rejeição de ciclo. Os testes da expedição validam deformação, restrições e captura com perfil. Ative `ENGINE_GPU_SMOKE_TEST=ON` em um ambiente SDL offscreen com EGL para incluir o teste OpenGL.
