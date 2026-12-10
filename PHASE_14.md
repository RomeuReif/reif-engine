# Fase 1.4 · Loop multiplayer de sobrevivência

Use o servidor e as duas janelas da 1.1 com `samples/network/survival.world.json` e um save novo. O cenário tem suprimento, comida, água, um infectado e um stash com inventários por jogador. O servidor resolve coleta, fome e sede, perseguição e dano, morte, corpo com inventário e respawn. O stash fica no save e pode ser acessado depois de voltar ao setor.

```sh
./build/reifnet server 8380 survival-save.json admin-local --world samples/network/survival.world.json
./build/world net-play samples/network/survival.world.json 127.0.0.1 8380 alice
./build/world net-play samples/network/survival.world.json 127.0.0.1 8380 bob
```

Use **E** para pegar o loot próximo, **Q/C** para comer ou beber, **G/H** para guardar ou retirar suprimento no stash e **R** para respawn depois do intervalo. O título mostra saúde, fome e sede. O perfil de demonstração acelera as necessidades para facilitar o replay.

```sh
ctest --test-dir build -R world_survival_two_agents_and_mcp_restart --output-on-failure
```

O teste tem dois agentes determinísticos com políticas diferentes, cada um dirigindo seu próprio processo `world`. Alice guarda o loot, enfrenta o infectado, morre e retorna. Bob observa o loot sumir, coleta comida e a consome. O teste encerra o servidor à força e o MCP confirma a igualdade estrutural entre os saves antes e depois da inicialização e a sequência dos eventos. Os clientes reconectam e conferem stash, corpo, loot e estado do personagem. Os agentes usados nesta medição são scripts autônomos. O mesmo contrato de rede e MCP fica disponível a outros agentes.

As evidências ficam em `build/survival-mission-evidence`, incluindo transcrições, relatório MCP e capturas quando o vídeo está habilitado. O recorte usa um setor finito e um infectado com perseguição local.
