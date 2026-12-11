# Fase 1.11 · Missão e sobrevivência no mesmo servidor

Um manifesto multiplayer pode combinar `quest` e `survival`. O cenário [survival-quest.world.json](samples/network/survival-quest.world.json) usa os dois sistemas no Posto Florestal.

| Estado na morte | Tratamento no servidor |
| --- | --- |
| Progresso da missão | Continua vinculado ao jogador. |
| Chave e recompensa da missão | Continuam com o jogador durante a morte e voltam no respawn, sem cópia no corpo. |
| Suprimentos, comida e água no inventário | Ficam no corpo. |
| Itens guardados no stash | Continuam no stash. |
| Colisão do portão | É compartilhada por jogadores e infectado, e a abertura é salva. |

O cliente usa **T** para a missão, **E** para loot, **G/H** para o stash, **Q/C** para comida e água e **R** para respawn. O título da janela mostra o estado da missão e as necessidades do personagem. Os comandos de execução da [fase 1.10](PHASE_110.md) também funcionam usando `samples/network/survival-quest.world.json` e um save próprio.

## Replay e verificação

```sh
ctest --test-dir build -R world_survival_quest_death_respawn_and_restart --output-on-failure
```

A prova inicia um servidor dedicado e dois clientes. O primeiro jogador guarda comida, leva suprimento e obtém a chave. Um infectado o derrota. O teste confirma que o suprimento foi para o corpo e que a chave ficou vinculada. O servidor é encerrado à força enquanto o jogador está morto. Após reiniciar, o replay espera o cooldown, faz o respawn, usa a chave no portão e conclui a missão. O cenário reinicia novamente e confirma a recompensa única. O segundo jogador observa a mudança do portão e conserva o próprio progresso independente.

`quest_validate_save` aceita `expectedLife` opcional para verificar o registro de morte pelo infectado, o respawn e a ausência de itens de missão no corpo anterior. A verificação considera o histórico recente salvo pelo servidor. As evidências da prova ficam em `build/survival-quest-evidence`, com os dois saves anteriores aos reinícios, checkpoints MCP, transcrições e capturas.

O teste cobre um setor de referência. A auditoria da missão é feita sobre o save, e os clientes usam as ações normais do servidor.
