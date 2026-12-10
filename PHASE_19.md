# Fase 1.9 · Patrulha e loot por evento no Studio

O Studio agora aceita NPCs simples que patrulham pontos do mapa e ativam drops quando derrotados. A mesma sessão atualiza os eventos no playtest e no replay. A cena define o atraso em ticks e a posição do drop em relação ao ponto de derrota.

| Propriedade | Efeito |
| --- | --- |
| `interaction: "npc"` com `npc.hitPoints` | Define de 1 a 16 interações bem-sucedidas até a derrota. Use **E** perto do alvo no playtest. A interação respeita alcance e linha de visão. |
| `npc.speed` e `npc.patrol` | Configuram velocidade em m/s e uma lista circular de pontos `[x,z]` em coordenadas do mapa. O NPC segue a rota usando os colisores da cena. Omita a rota para deixá-lo parado. |
| `spawn.afterDeath` | Define o ID do NPC que libera um item. O item fica oculto e indisponível até esse evento. |
| `spawn.delayTicks` | Define de 0 a 3.600 ticks de atraso. Zero libera no tick da derrota. O relógio roda a 60 Hz. |
| `spawn.offset` | Define deslocamento `[x,y,z]` relativo ao NPC derrotado. A altura é relativa ao piso no ponto de chegada. |

O preview valida a referência ao NPC, os limites dos pontos e a posição do drop. Uma dependência que exige um item que só o próprio alvo pode liberar bloqueia a publicação da cena.

## Replay e MCP

Use `studio_play` com uma cena e um replay. O passo `{"op":"wait","ticks":299}` avança apenas o relógio. O passo `{"op":"checkpoint","name":"antes"}` registra o estado para inspeção. O retorno inclui `tick`, `checkpoints`, `deathTick` do NPC, `spawnTick` e posição do drop. Um item já coletado conserva o registro da chegada e fica oculto na cena. Os passos de movimento e interação do replay são aplicados no tick atual. O avanço de tempo é explícito por `wait`.

Os exemplos em [samples/outpost/events](samples/outpost/events) usam a autoria MCP em uma cópia do Posto Florestal.

- **Patrulha** · Três pontos e dois usos para derrotar o NPC. O replay sem derrota confirma a ausência do engradado. O positivo mede o deslocamento de 5 m a leste, coleta o suprimento e conclui o rádio.
- **Drop temporizado** · A derrota ocorre no tick 12. A bolsa permanece ausente no tick 311 e aparece no tick 312, exatamente no ponto do NPC. A coleta é única e conclui o rádio.

```sh
ctest --test-dir build -R mcp_studio_npc_patrol_and_timed_drops --output-on-failure
```

O teste grava replays, resultados via MCP, estados por checkpoint e, com vídeo, o quadro da bolsa no momento da chegada.

O recorte cobre interações e patrulha no Studio local. A derrota usa interação de proximidade, sem simular um sistema geral de combate. Os testes são regressões das novas capacidades e o resultado histórico do piloto 1.7 continua registrado separadamente.
