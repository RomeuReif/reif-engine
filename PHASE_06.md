# Fase 0.6 · Reif Engine

## Compilar e reproduzir

Requisitos. CMake 3.24+, compilador C++20 e rede para o primeiro download das dependências fixadas.

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DENGINE_VIDEO=OFF
cmake --build build --parallel
ctest --test-dir build --output-on-failure
./build/world replay samples/physics/outpost.world.json samples/physics/acceptance.replay.json
```

No Windows com gerador Visual Studio, use `cmake --build build --config Release`,
`ctest --test-dir build -C Release` e `build\Release\world.exe`.

O replay confirma o contato da cápsula com a parede da cabana e mede a posição da caixa móvel
em relação ao quadro marcado antes do empurrão. Nenhuma força por CLI é usada nesse trajeto.
O JSON inclui o resultado de cada verificação, snapshots ordenados e os ticks.
O código de saída é 0 para verificação válida, 1 para uma assertiva reprovada e 2 para erro de entrada.

## CLI

Execute a partir da raiz do código. Para criar e remover corpos, faça uma cópia com o mesmo diretório pai
do manifesto, pois o campo `scene` referencia um caminho relativo.

```sh
W=samples/physics/outpost.world.json
./build/world list "$W"
./build/world inspect "$W" crate.physics
./build/world force "$W" crate.physics 150 0 0 30
./build/world raycast "$W" -5.8 1.2 0 -5.8 1.2 -7
./build/world create "$W" meu-corpo.json
./build/world remove "$W" meu-corpo
```

```json
{"id":"meu-corpo","motion":"dynamic","position":[2,1,4],"halfExtents":[0.35,0.35,0.35],"mass":8}
```

A força é em newtons e vale pelos ticks indicados. Os comandos de simulação não gravam o estado físico
no manifesto. O raycast consulta corpos e cenário. A cápsula virtual do jogador não é um corpo atingível por esse raycast.
Criação e remoção na CLI alteram os corpos adicionais do manifesto; as operações `create` e `remove` de replay
alteram a sessão em memória, inclusive seus corpos no Jolt. Os objetos originais continuam na cena do Studio.
O runtime ECS usa o terreno e os colisores autorados no Studio. O playtest de missão antigo continua
num caminho separado. O teste de repetibilidade compara execuções do mesmo binário e ambiente.
