# Fase 1.6 · Benchmark em GPU física

**Status pendente.** A GTX 1650 e a Radeon integrada do Ryzen 5 5600GT foram escolhidas para a medição. A sessão atual expõe zero GPUs físicas e não tem acesso ao PC onde estão os adaptadores. A execução disponível usou Mesa llvmpipe em Debian 13 x86-64, kernel 6.18.64, com SDL offscreen. O inventário não encontrou dispositivos PCI de vídeo, nós DRM ou nós NVIDIA. Os campos abaixo distinguem o controle por software das medições em hardware que faltam.

## Configuração fixa

- Binário Release da Reif Engine 1.5.0 e comando de benchmark da 1.3, sem alterações de código ou cena.
- Expedição em `samples/expedition/expedition.world.json`, 1280×720, OpenGL, VSync desativado na execução registrada, 120 quadros de aquecimento e 600 de medição.
- Renderizador PBR da configuração padrão, três mapas de sombra CSM de 1024×1024, streaming, animação e partículas. A simulação tem um personagem e zero corpos adicionais no manifesto. O ECS começa com 7 entidades, incluindo 6 células e o personagem. O catálogo tem 39 células, com teto de 9 residentes. O replay registrou pico de 6 células residentes, 8 visitadas e 2 descarregadas.
- O personagem avança a 3 m/s e a câmera orbita no benchmark. O replay reproduz os mesmos 720 ticks de movimento. A captura usa a câmera padrão de `world render` ao fim desses ticks. A captura é feita fora da janela de medição.

## Resultados

O p95 de quadro é o tempo de parede por frame, em milissegundos. O valor de CPU por frame é a soma das médias de simulação e preparação/submissão. O timestamp OpenGL mede o intervalo de renderização reportado pelo driver.

| Hardware / renderer | FPS médio | Quadro p95 | CPU média | Timestamp médio / p95 | Driver e sistema |
| --- | ---: | ---: | ---: | ---: | --- |
| NVIDIA GeForce GTX 1650 | Pendente | — | — | — | A medir no PC com as duas GPUs. |
| AMD Radeon integrada ao Ryzen 5 5600GT | Pendente | — | — | — | A medir no mesmo PC, com a iGPU selecionada. |
| llvmpipe, controle por software | **133,24** | **18,58 ms** | **7,49 ms** | **7,50 / 12,82 ms** | Mesa 25.0.7-2+deb13u1, LLVM 19.1.7, GL 4.5 Core. Debian 13, kernel 6.18.64. |

O [resultado bruto resumido](bench/results/llvmpipe.json) registra 600 timestamps, média de 3.707,39 triângulos no passe visível e código 3 no benchmark original. O p95 ultrapassou 16,67 ms nessa execução. Os timestamps correspondem à pilha OpenGL por software. A comparação com hardware fica pendente até existirem medições físicas com a mesma carga.

## Gargalo

No controle por software, a etapa de preparação e submissão do renderer consumiu **7,46 ms de CPU em média**, com p95 de **18,51 ms**. O tick de simulação inteiro, que inclui física Jolt, streaming e animação, consumiu **0,030 ms em média**, com p95 de **0,064 ms**. A diferença coloca o maior custo acompanhado no caminho de renderização. Os tempos dos timestamps OpenGL podem se sobrepor aos da CPU.

Por quadro, a implementação agrupa geometria para sombras e para o passe visível, envia buffers com `glBufferData`, roda três chamadas de desenho de profundidade, desenha o passe PBR e acrescenta o passe de partículas quando há partículas visíveis. A medida da 1.3 agrupa esses custos. A atribuição a uma chamada, ao upload ou a um shader específico exigiria um perfil por passe em hardware. Ao publicar cada GPU, compare simulação, submissão, quadro e timestamps, e só atribua um gargalo mais específico quando houver medição que o sustente.

## Reproduzir nas duas GPUs

Use o código da fase 1.6 para compilar exatamente a versão 1.5.0 usada no controle. Mantenha o checkout principal na versão mais recente para usar o coletor com verificação do renderer. No Windows, abra o Developer PowerShell do Visual Studio com suporte a C++, Git, CMake e Python 3.11+.

```powershell
$reifBaseline = git log -1 --format=%H --grep='^Record 1.6 software baseline and reproducible GPU benchmark procedure$'
if (-not $reifBaseline) { throw "Commit da fase 1.6 ausente. Obtenha o histórico completo." }
git worktree add --detach ../reif-gpu-reference $reifBaseline
if ($LASTEXITCODE -ne 0) { throw "Falha ao criar o checkout de referência." }
cmake -S ../reif-gpu-reference -B ../reif-gpu-reference/build -DENGINE_VIDEO=ON -DENGINE_GPU=ON -DENGINE_PHYSICS=ON
if ($LASTEXITCODE -ne 0) { throw "Falha ao configurar a build." }
cmake --build ../reif-gpu-reference/build --config Release --target world
if ($LASTEXITCODE -ne 0) { throw "Falha ao compilar world.exe." }
$reifWorld = (Resolve-Path ../reif-gpu-reference/build/Release/world.exe).Path
```

Para cada rodada, confirme que o adaptador aparece no Gerenciador de Dispositivos com o driver do fabricante. No Windows, adicione o mesmo `world.exe` em **Configurações → Sistema → Tela → Gráficos** e selecione pelo nome a GPU da rodada. Se o OpenGL continuar usando a outra GPU, rode da sessão local com o monitor conectado à saída da GPU desejada. Para o vídeo integrado, essa é a saída da placa-mãe, com a iGPU habilitada. O renderer reportado pelo próprio benchmark é a confirmação final. [Preferências gráficas do Windows](https://support.microsoft.com/en-au/windows/hardware/display-graphics/optimizations-for-windowed-games-in-windows-11)

```powershell
# Com a GTX 1650 selecionada
py -3 bench/run_gpu_benchmark.py --reference-root ../reif-gpu-reference --world $reifWorld --out out/gtx-1650 --expect-renderer "GTX 1650"

# Com a Radeon integrada selecionada, após fechar o processo da primeira rodada
py -3 bench/run_gpu_benchmark.py --reference-root ../reif-gpu-reference --world $reifWorld --out out/ryzen-5600gt-igpu --expect-renderer "Radeon"
```

No Linux, use o mesmo checkout de referência com `cmake -S ../reif-gpu-reference -B ../reif-gpu-reference/build -DCMAKE_BUILD_TYPE=Release`, compile o alvo `world` e passe `../reif-gpu-reference/build/world` para o coletor via `python3`. Rode na sessão gráfica com o driver de cada adaptador.

As pastas de saída devem ser novas. Em caso de GPU errada, o comando devolve erro e preserva `benchmark.json` e `system.json`. Repita com outra pasta após corrigir a seleção. Uma coleta completa preserva `result.json`, os dados brutos, o replay e `reference.bmp`. O resultado continua válido para publicação abaixo de 60 FPS. O código 3 da verificação original fica registrado em `originalBenchmarkExitCode`. Verifique no JSON os 600 timestamps e o estado do VSync antes de comparar o p95 com o controle.
