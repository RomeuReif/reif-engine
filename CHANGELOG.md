# Histórico de versões

## 1.15.0 · Streaming no multiplayer

- O servidor dedicado resolve movimento no terreno por células com cache limitado e verifica a assinatura do catálogo.
- Cada cliente atualiza sua região 3D a partir da posição autoritativa. O replay expõe células e réplicas locais.
- Dois clientes validam loot, base, missão que atravessa células e persistência após reinício forçado.

## 1.14.0 · Correção de missões no MCP

- `studio_verify` testa uma transação em preview com replays independentes e registra asserções, capturas e estado por caso.
- O caso do caixa-forte demonstra a correção de um colisor e rejeita uma alteração que permitiria abrir o portão sem a chave.
- O coletor de GPU valida o adaptador OpenGL informado sem mudar a cena, o renderer ou as métricas do benchmark de referência.

## 1.13.0 · Diagnóstico de interações

- Playtests, replays e respostas do servidor dedicado expõem o motivo de cada recusa de interação suportada.
- O MCP consegue associar patch aplicado, diagnóstico por tick, asserções, estado final e captura em um relatório JSON.

## 1.12.0 · Regras do Studio no servidor

- Cena editada por MCP usa a mesma simulação de interações no playtest local e no servidor dedicado.
- Dois clientes validam colisão, loot agendado, inventários e dois reinícios forçados.

## 1.11.0 · Sobrevivência e missão integradas

- Quest persistente convive com necessidades, infectado, corpo, stash e respawn.
- Dois reinícios forçados verificam a conservação de itens da missão e o progresso no MCP.

## 1.10.0 · Missões persistentes no multiplayer

- Progresso individual, recompensas únicas e portão compartilhado com colisão autoritativa.
- MCP valida a cadeia de missão e a persistência após reinício forçado.

## 1.9.0 · Patrulha e loot por evento

- NPCs locais com patrulha, derrota por interação e drops condicionados em ticks fixos.
- Replays do Studio registram checkpoints e provam o atraso exato via MCP.

## 1.8.0 · Regras de interação no Studio

- Inventário tipado, dependências entre objetos e bloqueios desativados por itens consumíveis.
- Replay com asserções e captura da sessão por MCP.

## 1.5.0 · Métricas de autonomia

- Runner repetível mede intervenções, tempo até a regressão passar e reversões em duas missões.
- Primeira bateria publicada em PHASE_15.md.

## 1.4.0 · Loop de sobrevivência multiplayer

- Necessidades, infectado, morte, corpo, respawn e stash no servidor dedicado.
- Dois agentes determinísticos executam a missão e o MCP valida o save restaurado.

## 1.3.0 · Infraestrutura de benchmark OpenGL

- Benchmark da Expedição separa CPU, GPU e FPS e rejeita renderizadores por software para o aceite de 60 FPS.
- Medição em GPU física pendente.

## 1.2.0 · MCP no Studio 3D

- Autoria transacional de cenas, malhas, terreno, rig, prefabs e streaming.
- Replay comprova o colisor da cabana instanciada via MCP.

## 1.1.0 · Multiplayer 3D

- Dois clientes World exibem a mesma cena, com avatares, loot e base replicados por um servidor dedicado.
- O replay valida movimento autoritativo, disputa de loot, construção persistente e colisão depois do reinício.

## 1.0.0 · Ferramentas e simulação

- Pipeline OBJ/MTL, malha cozida nativa e pacote reproduzível com verificação SHA-256.
- Perfil CPU/GPU, debug ao vivo e replay 3D de rosto, ragdoll, tecido e água.
- Gizmos de movimento, rotação e escala com snapping, prefabs e hierarquia no Studio.

## 0.9.0 · MCP transacional

- Servidor stdio nativo para edição, replay, capturas, estado e relatório de validação.
- Aceitação automatizada muda o custo do portão de um para dois cristais e testa backup, conflito e reversão.

## 0.8.0 · Servidor dedicado

- Servidor TCP autoritativo, replicação por snapshot, persistência atômica e reposição de loot.
- Replay de integração com dois clientes e reinício do servidor em PHASE_08.md.

## 0.7.0 · Expedição

- Células residentes com terreno e colisores carregados e removidos juntos.
- Grafo configurável com máquina idle/walk/run, blends e camada superior, IK de pés e mãos.
- CSM, dia e noite e partículas determinísticas no runtime OpenGL.
- Replay de travessia, capturas por marcador e testes headless e gráficos.

## 0.6.2 · Renderer OpenGL

- Viewport de runtime OpenGL 3.3, PBR básico e culling por esfera no frustum.
- Capturas do mesmo estado ECS em CPU ou OpenGL, inclusive após replay.
- Playtest GPU e teste de fallback sem contexto OpenGL.

## 0.6.1 · ECS e física

- Runtime `world` com IDs e componentes separados para transformação, apresentação e corpos.
- Jolt 5.3.0 com passo fixo de 60 Hz, terreno triangular, cápsula do personagem, corpos estáticos e dinâmicos.
- CLI com edição de corpos do manifesto, inspeção, força, raycast e replay.
- A aceitação automatizada reproduz contato com a cabana e deslocamento da caixa pelo personagem.

## 0.5.0 · Base importada

- Studio e Posto Florestal com interior, portas, colisores por objeto, playtest e simulação por JSON.
- A tag 0.5.0 representa a primeira importação Git do código entregue anteriormente. A ordem das entregas anteriores ficou registrada abaixo.

| Entrega | Evolução |
| --- | --- |
| 0.2 | Runtime de sobrevivência e replay. |
| 0.3 | Studio com terreno, malhas OBJ/MTL, edição de cena, rig e pesos. |
| 0.4 | Cenário do vale, sombras CPU, gizmos, colisão de objetos e animações. |
