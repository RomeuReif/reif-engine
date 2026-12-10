# Fase 1.6 · Benchmark em GPU física

**Status pendente.** Este executor expõe zero GPUs físicas. A execução disponível usou Mesa llvmpipe em Debian 13 x86-64, kernel 6.18.64, com SDL offscreen. O inventário não encontrou dispositivos PCI de vídeo, nós DRM ou nós NVIDIA. Os campos abaixo distinguem o controle por software das medições em hardware que faltam.

## Configuração fixa

- Binário Release da Reif Engine 1.5.0 e comando de benchmark da 1.3, sem alterações de código ou cena.
- Expedição em `samples/expedition/expedition.world.json`, 1280×720, OpenGL, VSync desativado na execução registrada, 120 quadros de aquecimento e 600 de medição.
- Renderizador PBR da configuração padrão, três mapas de sombra CSM de 1024×1024, streaming, animação e partículas. A simulação tem um personagem e zero corpos adicionais no manifesto. O ECS começa com 7 entidades, incluindo 6 células e o personagem. O catálogo tem 39 células, com teto de 9 residentes. O replay registrou pico de 6 células residentes, 8 visitadas e 2 descarregadas.
- O personagem avança a 3 m/s e a câmera orbita no benchmark. O replay reproduz os mesmos 720 ticks de movimento. A captura usa a câmera padrão de `world render` ao fim desses ticks. A captura é feita fora da janela de medição.

## Resultados

O p95 de quadro é o tempo de parede por frame, em milissegundos. O valor de CPU por frame é a soma das médias de simulação e preparação/submissão. O timestamp OpenGL mede o intervalo de renderização reportado pelo driver.

| Hardware / renderer | FPS médio | Quadro p95 | CPU média | Timestamp médio / p95 | Driver e sistema |
| --- | ---: | ---: | ---: | ---: | --- |
| GPU física 1 | Pendente | — | — | — | Nenhum adaptador físico disponível nesta sessão. |
| GPU física 2 | Pendente | — | — | — | Segundo equipamento ou adaptador dedicado à execução. |
| llvmpipe, controle por software | **133,24** | **18,58 ms** | **7,49 ms** | **7,50 / 12,82 ms** | Mesa 25.0.7-2+deb13u1, LLVM 19.1.7, GL 4.5 Core. Debian 13, kernel 6.18.64. |

O [resultado bruto resumido](bench/results/llvmpipe.json) registra 600 timestamps, média de 3.707,39 triângulos no passe visível e código 3 no benchmark original. O p95 ultrapassou 16,67 ms nessa execução. Os timestamps correspondem à pilha OpenGL por software. A comparação com hardware fica pendente até existirem medições físicas com a mesma carga.

## Gargalo

No controle por software, a etapa de preparação e submissão do renderer consumiu **7,46 ms de CPU em média**, com p95 de **18,51 ms**. O tick de simulação inteiro, que inclui física Jolt, streaming e animação, consumiu **0,030 ms em média**, com p95 de **0,064 ms**. A diferença coloca o maior custo acompanhado no caminho de renderização. Os tempos dos timestamps OpenGL podem se sobrepor aos da CPU.

Por quadro, a implementação agrupa geometria para sombras e para o passe visível, envia buffers com `glBufferData`, roda três chamadas de desenho de profundidade, desenha o passe PBR e acrescenta o passe de partículas quando há partículas visíveis. A medida da 1.3 agrupa esses custos. A atribuição a uma chamada, ao upload ou a um shader específico exigiria um perfil por passe em hardware. Ao publicar cada GPU, compare simulação, submissão, quadro e timestamps, e só atribua um gargalo mais específico quando houver medição que o sustente.

## Reproduzir nas duas GPUs

Gere o binário em Release com os padrões `ENGINE_VIDEO=ON`, `ENGINE_GPU=ON` e `ENGINE_PHYSICS=ON`. Use Python 3.11 ou superior. No Windows, execute no terminal do desktop com o driver instalado.

```powershell
cmake -S . -B build
cmake --build build --config Release --target world
py -3 bench/run_gpu_benchmark.py --world build/Release/world.exe --out out/gpu-01
```

No Linux, compile com `cmake -S . -B build -DCMAKE_BUILD_TYPE=Release` e `cmake --build build --target world --parallel`. Rode `python3 bench/run_gpu_benchmark.py --world build/world --out out/gpu-01`.

Repita em um segundo equipamento ou selecione o segundo adaptador com a configuração do sistema e rode com `--out out/gpu-02`. Confirme que o renderer OpenGL reportado é o adaptador escolhido. Guarde a identificação do sistema e do driver junto com cada pasta. O script preserva o JSON, o replay, o resultado do replay e a captura BMP. O código 3 do benchmark original também é preservado para que um resultado abaixo da meta permaneça publicável.

O pacote de controle foi gerado com `SDL_VIDEODRIVER=offscreen` no executor Linux. A validação de hardware deve rodar no desktop com o driver da GPU física e registrar o adaptador realmente usado.
