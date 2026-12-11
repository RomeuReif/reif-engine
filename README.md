# Reif Engine · 1.15

Runtime C++20 escrito para o projeto. SDL3 fornece janela, entrada e desenho, e nlohmann/json fornece leitura de JSON. O executável **engine** roda a amostra 2D de movimento do M0. **survival** roda **Linha do Vale**, uma demo original de sobrevivência em primeira pessoa.

## Jogar Linha do Vale

Se estiver usando o pacote Windows, extraia a pasta e abra `Jogar_Linha_do_Vale.cmd`. Para compilar a partir deste código-fonte, use CMake 3.24+, um compilador C++20 e Internet na primeira configuração. No Windows, execute no Developer PowerShell do Visual Studio com suporte de C++ para desktop.

```powershell
cmake -S . -B build
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
.\build\Release\survival.exe play samples/survival/scene.json
```

No Linux, use `cmake -S . -B build -DCMAKE_BUILD_TYPE=Release`, `cmake --build build --parallel`, `ctest --test-dir build --output-on-failure` e `./build/survival play samples/survival/scene.json`. Instale os headers de X11 ou Wayland para uma build com janela no desktop. Em CI, configure `-DENGINE_VIDEO=OFF` para validar somente lógica e autoria, ou mantenha vídeo e use `-DSDL_UNIX_CONSOLE_BUILD=ON` caso queira gerar capturas por software sem bibliotecas de desktop.

| Controles | Ação |
| --- | --- |
| WASD | Mover |
| Mouse ou setas esquerda e direita | Girar |
| E | Coletar um item próximo ou interagir com o rádio |
| 1, 2, 3 | Usar curativo, beber água e comer |
| Esc | Fechar |

Siga para a caixa laranja perto do ponto inicial, pegue-a com E e leve-a ao rádio verde. Há outra caixa ao sul do caminho, além de água, comida e curativo perto do galpão. Os infectados causam dano por contato. A célula de movimento é aproximada em oito direções. O renderer usa raycasting com oclusão por coluna e objetos em billboards, e a simulação usa colisão 2D compartilhada pelo modo interativo e pelo replay.

## Como um agente edita e comprova a mudança

Os comandos abaixo usam o executável `survival` no PATH. Rode `survival capabilities` para descobrir o conjunto de comandos da build instalada.

1. Copie `samples/survival/scene.json` para um arquivo de trabalho.
2. Rode `survival inspect scene-trabalho.json` e leia `revision`.
3. Salve o patch abaixo em `patch.json` com a revisão recebida.

```json
{
  "schemaVersion": 1,
  "baseRevision": "SUBSTITUIR_PELA_REVISAO",
  "operations": [
    {"op":"setRule","key":"extractionCost","value":2}
  ]
}
```

4. Rode `survival preview scene-trabalho.json patch.json` e revise as propriedades antes/depois.
5. Rode `survival apply scene-trabalho.json patch.json`.
6. Rode `survival replay scene-trabalho.json samples/survival/replay-cost-2.json --frame resultado.bmp`. O replay comprova que a primeira caixa é insuficiente, a segunda permite extrair e o custo é cobrado uma vez.
7. Para revisar a partida inteira, rode `survival record scene-trabalho.json samples/survival/replay-cost-2.json frames`. Isso gera BMPs consecutivos a 20 FPS e uma resposta JSON com os eventos. A pasta precisa estar vazia. Decodifique as imagens com uma ferramenta de vídeo ou use quadros selecionados na revisão.

A edição revisa o token do arquivo em disco e usa um lock durante a gravação por substituição. A prévia preserva o arquivo original. A CLI retorna código 1 para replay divergente, 2 para entradas ou operações inválidas e 3 para revisão desatualizada. Se uma interrupção abrupta deixar o diretório `.edit-lock`, confirme que nenhuma sessão ainda edita a cena e remova esse diretório antes de repetir a operação.

Os testes cobrem extração, dano e morte, uso de água e comida, geração de quadro, edição inválida, prévia, conflito e replay da cena editada. Consulte [Roadmap de produção](ROADMAP.md) para os próximos sistemas.

## Engine Studio

A bancada 3D edita `samples/valley/scene.json`. Abra `studio editor samples/valley/scene.json` ou consulte [Studio 3D](STUDIO.md).

## Runtime ECS e física

A [Fase 0.6](PHASE_06.md) documenta o alvo `world`, a reprodução da colisão com a cabana,
os comandos JSON e os renderizadores do runtime. O [histórico de versões](CHANGELOG.md)
registra a evolução do projeto.

A [Fase 0.7](PHASE_07.md) acrescenta streaming de células, animação e IK, sombras
em cascatas e uma expedição com replay de aceitação.

A [Fase 0.8](PHASE_08.md) entrega o servidor dedicado local, replicação, persistência e economia.
A [Fase 0.9](PHASE_09.md) apresenta as ferramentas MCP e a prova do portão.
A [Fase 1.0](PHASE_10.md) documenta assets, profiling, efeitos físicos e operações de autoria para agentes.

A [Fase 1.1](PHASE_11.md) integra o servidor ao cliente 3D e inclui replay de dois jogadores no Posto Florestal, com loot disputado, base persistente e captura.

- [1.2 · MCP no Studio 3D](PHASE_12.md)
- [1.3 · Protocolo de benchmark OpenGL e estado da medição em hardware](PHASE_13.md)
- [1.4 · Loop de sobrevivência multiplayer](PHASE_14.md)
- [1.5 · Resultados de autonomia e comandos de reprodução](PHASE_15.md)
- [1.6 · Medição em GPU física](PHASE_16.md) — GTX 1650 e Radeon integrada do 5600GT aguardando medição. Controle Mesa llvmpipe (software) com **133,24 FPS médios** e **18,58 ms de p95** a 1280×720.
- [1.8 · Inventário, condições de interação e colisão no Studio](PHASE_18.md)
- [1.9 · Patrulha de NPC, drop por evento e checkpoints de replay](PHASE_19.md)
- [1.10 · Missões persistentes e portões no servidor multiplayer](PHASE_110.md)
- [1.11 · Missão com sobrevivência, morte e respawn persistentes](PHASE_111.md)
- [1.12 · Cenas e regras do Studio no servidor dedicado](PHASE_112.md)
- [1.13 · Diagnóstico de interações e relatórios de replay via MCP](PHASE_113.md)
- [1.14 · Correção de missões por MCP com replays antes da aplicação](PHASE_114.md)
- [1.15 · Streaming multiplayer, disputa por loot e base persistente](PHASE_115.md)
