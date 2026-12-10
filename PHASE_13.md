# Fase 1.3 · Benchmark OpenGL

A cena de referência é a Expedição a 1280×720, com três cascatas de sombra, streaming e um personagem caminhando enquanto a câmera orbita. Compile em Release com `ENGINE_VIDEO=ON` e `ENGINE_GPU=ON`, e rode no desktop com o driver da GPU instalado.

```sh
./build/world benchmark samples/expedition/expedition.world.json 600 120 --require-60 > benchmark-gpu.json
```

No Windows com Visual Studio use `build\Release\world.exe`. Guarde o JSON e a identificação da GPU física no Gerenciador de Dispositivos ou no relatório do driver. Use a mesma versão da engine e a mesma cena ao comparar resultados.

O benchmark separa passo de simulação e submissão CPU, tempo por quadro e timestamps GPU, e calcula FPS médio após drenar a fila da GPU. A aprovação exige 600 amostras ou mais, 60 quadros de aquecimento ou mais, VSync desativado, um renderer NVIDIA/AMD/Intel reconhecido, timestamps GPU completos, média de 60 FPS e p95 de quadro e de GPU de até 16,67 ms. O código 3 indica que a meta não foi atingida ou que o dispositivo não é elegível. O JSON ainda é produzido para comparação.

**Resultado de hardware pendente.** O executor usado no desenvolvimento expõe Mesa llvmpipe e não tem dispositivo DRM ou NVIDIA. O teste com llvmpipe comprova a coleta das amostras e a rejeição de um renderer por software. A meta de 60 FPS em hardware fica em aberto até a execução em GPU física.
