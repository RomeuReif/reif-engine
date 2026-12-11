# Fase 1.10 · Missões persistentes no multiplayer

Um setor de missão pode ser declarado no manifesto do mundo. O servidor controla o NPC que entrega a missão, os alvos, a chave, o portão e a recompensa.

| Estado do jogador | Quando ocorre |
| --- | --- |
| `not_started` | O jogador ainda não conversou com o NPC. |
| `in_progress` | A missão começou e restam alvos. |
| `ready` | Todos os alvos foram derrotados. Uma nova conversa entrega a chave uma vez. |
| `completed` | O jogador abriu ou encontrou o portão aberto e usou sua chave para acessar a recompensa. |

O portão é compartilhado e sua colisão é calculada no servidor. Alvos derrotados, chave e recompensa são registrados por jogador. Mesmo após outro jogador abrir o portão, a recompensa requer a chave e o progresso do jogador que a solicita. Ações repetidas não duplicam itens. Os itens de missão permanecem vinculados ao jogador se o administrador causar sua morte.

A prova usa o modo local da 1.1, com um cliente que faz a missão e outro que observa. A derrota de alvo é uma interação de proximidade com validação de alcance e linha de visão. Esse modo de missão usa setores dedicados e funciona independentemente do perfil de fome e sede.

## Jogar

Use os executáveis em três terminais a partir da raiz do repositório.

```sh
./build/reifnet server 8380 quest-save.json admin-local --world samples/network/quest.world.json
./build/world net-play samples/network/quest.world.json 127.0.0.1 8380 alice
./build/world net-play samples/network/quest.world.json 127.0.0.1 8380 bob
```

Pressione **T** perto do NPC, dos alvos, do portão ou da recompensa. O progresso aparece no título da janela. O save tem o progresso individual, o inventário e o estado do portão.

Para agentes, use o comando `quest` em `world net-replay` com o ID do alvo em `target`. A ferramenta MCP `quest_validate_save` recebe o caminho relativo de `save`, o `player`, o `expectedState` opcional e, para checar o reinício, o caminho de `before`.

## Evidência

```sh
ctest --test-dir build -R world_network_quest_key_gate_and_restart --output-on-failure
```

O teste salva replays, transcrições de rede e MCP, checkpoints e capturas em `build/network-quest-evidence`. Ele cobre recusas com zero e um alvo, entrega com dois, colisão do portão fechado, abertura replicada, recompensa única e reinício forçado. O estado capturado antes do restart é comparado ao estado no disco após o restart. O teste também confirma que o MCP detecta um save adulterado que perdeu a recompensa.

Esta é uma regressão da nova capacidade de quest multiplayer. O piloto 1.7 segue como registro da versão que foi medida naquela rodada.
