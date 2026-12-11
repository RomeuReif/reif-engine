# Fase 1.12 · Regras do Studio no servidor dedicado

Um mundo multiplayer com `studioGameplay: true` carrega a cena editada no Studio e executa a mesma sessão de regras usada no playtest local. O servidor resolve alcance, inventário, interações, movimento, colisão e relógio de drops. O inventário de itens pertence a cada jogador. O suprimento legado do Posto Florestal mantém seu contador de sessão. Portas, recipientes, NPCs, drops e o objetivo concluído são compartilhados.

## Fluxo de autoria para agentes

1. Abra uma cópia de `samples/outpost/scene.json` pelo MCP e use `studio_preview` com as operações em [studio-gameplay.operations.json](samples/network/studio-gameplay.operations.json).
2. Use `apply_diff`. Inicie o servidor com [studio-gameplay.world.json](samples/network/studio-gameplay.world.json) apontando para essa cópia.
3. Jogue com **E** ou envie `{"op":"studio_use","target":"service_gate"}` pelo replay de rede. A ação exige o alvo ao alcance, com linha de visão. O servidor devolve o evento e o estado replicado.
4. Após reiniciar, use `studio_validate_save` para conferir o checkpoint persistido e os inventários por JSON Pointer. `before` é opcional e compara o save completo ao snapshot anterior ao reinício.

O relógio das interações mantém **60 ticks por segundo de simulação**, avançando três ticks por pulso de rede. O checkpoint salva a condição dos objetos, suas transformações e os ticks de derrota e chegada dos drops. Interações que alteram o estado são salvas antes da resposta. Entre interações, o relógio é salvo nos checkpoints periódicos e pausa quando o servidor está desligado.

O recorte habilita a sessão de regras do Studio em um setor dedicado. O manifesto desse modo usa save próprio e fica separado dos perfis específicos de construção, sobrevivência e quest das fases anteriores.

## Prova reproduzível

```sh
ctest --test-dir build -R world_studio_rules_multiplayer_and_restart --output-on-failure
```

A prova cria a cena pelo MCP, inicia dois clientes e confere a recusa por falta da chave e a colisão do portão fechado. Depois da abertura, ambos recebem o novo estado. O infectado derrotado agenda a caixa de suprimento para 60 ticks depois. Um encerramento forçado durante a espera preserva o evento pendente. O replay espera o loot aparecer, verifica que só pode ser coletado uma vez e conclui o rádio. Outro reinício preserva o portão aberto e a missão concluída. O teste grava capturas, transcrições e saves em `build/studio-network-evidence`.
