# Fase 0.7 · Expedição

A fase usa o runtime ECS e Jolt da 0.6. Os comandos anteriores e as cenas do Studio continuam disponíveis.

## Reproduzir

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DENGINE_VIDEO=OFF
cmake --build build --parallel
ctest --test-dir build --output-on-failure
W=samples/expedition/expedition.world.json
R=samples/expedition/acceptance.replay.json
./build/world state "$W"
./build/world replay "$W" "$R"
```

Para capturar, configure com `ENGINE_VIDEO=ON` e `ENGINE_GPU=ON`. Em um Linux sem desktop, use
`-DSDL_UNIX_CONSOLE_BUILD=ON -DENGINE_GPU_SMOKE_TEST=ON` com Mesa/EGL. Escolha o executável
da build com vídeo nos comandos abaixo.

```sh
./build-video/world play "$W"
./build-video/world render "$W" dia.bmp gpu "$R" dia
./build-video/world render "$W" noite.bmp gpu "$R" noite
./build-video/world render "$W" travessia.bmp auto "$R" travessia
```

Em Linux offscreen, prefixe as capturas GPU com `SDL_VIDEODRIVER=offscreen`. O argumento após o
replay seleciona o marcador e interrompe o replay naquele ponto. Rode o replay completo para a
aceitação de todas as etapas. A simulação sem SDL e as capturas CPU continuam separadas.
CSM, ciclo visual e partículas translúcidas são recursos do backend OpenGL. O fallback CPU
mostra a geometria residente e a pose final.

## Sistemas

- **Células.** O catálogo referencia arquivos JSON por coordenada. Cada arquivo tem amostras do
  terreno e árvores decorativas. O runtime mantém uma janela de raio configurável, adiciona
  malhas ao ECS e colisores ao Jolt, e remove os dois quando a célula sai da janela. O contador
  registra células visitadas, residentes, descarregadas e o pico. O carregamento é síncrono.
  A 0.7 faz streaming de terreno e cenário decorativo. Corpos do manifesto permanecem globais e
  ainda não têm salvamento por célula. A borda do catálogo bloqueia a locomoção.
- **Animação.** A máquina alterna entre idle, walk e run. O blend por velocidade mistura clipes
  procedurais, com uma camada superior que mantém a locomoção das pernas. Os limiares,
  pontos de blend e alvos dos punhos são editáveis em `samples/expedition/expedition.anim.json`.
  O replay aciona a camada por `handLayer`.
- **IK.** O solucionador analítico usa duas articulações por membro. Os pés amostram o mesmo
  terreno triangular usado na física. O quadril visual se ajusta para dar alcance à perna e
  a rotação do pé acompanha a inclinação. A métrica é a distância da referência de apoio ao
  terreno quando plantada, com compensação da sola. Os punhos têm alvos no espaço do rig.
- **Visual.** O relógio simulado controla a direção solar, a cor do céu e a luz ambiente.
  As três cascatas direcionais usam mapas de profundidade de 1.024², cortes a 13, 31 e 66 m,
  transição nas divisões e filtro PCF. O sistema de poeira tem semente fixa, limite de 96 partículas,
  aceleração ascendente da poeira, tempo de vida e transparência.
- **CLI.** `state` e o replay expõem contadores de streaming, pesos de blend, erros de IK,
  hora e partículas. `sample` permite verificar campos via JSON Pointer. A física da 0.6
  continua reproduzível com o replay original.

## Aceitação

O replay percorre mais de 160 m, toca mais células que o orçamento de 9 residentes, confirma via
raycast que a célula inicial saiu do Jolt e mede a estabilidade do apoio no terreno.
O teste visual registra profundidade ocupada nas três cascatas, partículas e iluminação de dia e
à noite. Também força o fallback CPU com o driver de vídeo dummy. As capturas GPU da entrega
foram executadas em Linux com Mesa llvmpipe.
