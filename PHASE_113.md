# 1.13 · Diagnóstico de interações para agentes

O playtest do Studio e o servidor dedicado compartilham as regras de interação. Os replays informam por que um alvo estava indisponível no momento da tentativa. O agente pode usar o diagnóstico para corrigir uma rota, uma condição de missão ou o posicionamento de um colisor.

| Motivo | O que o agente pode verificar |
| --- | --- |
| `out_of_reach` | A distância horizontal e o limite de altura da interação. |
| `occluded` | `clearance` é a fração desobstruída do segmento entre o personagem e o alvo, de 0 a 1. |
| `requires_item` | `requirements.item` informa o ID e a quantidade em posse do jogador. |
| `requires_entity` | `requirements.entity` informa o ID e se o estado exigido foi atingido. |
| `drop_pending` / `drop_scheduled` | `requirements.spawn` informa o NPC de origem e o tick previsto, quando conhecido. |
| `door_obstructed` | A rotação da porta colocaria o colisor sobre um personagem. |
| `unknown_target` / `already_collected` | O ID não pertence à cena ou o alvo já foi coletado. |

## Operação pelo MCP

1. Abra o processo `reifmcp <workspace>` com a cópia de trabalho. Use `studio_diagnose` com `scene` e `target` para consultar o alvo na posição inicial da cena, no tick zero.
2. Faça a edição com `studio_preview` e `apply_diff`. Passe o ID da transação e os caminhos de `scene` e `replay` para `studio_play`. Use `capture: "third"` para salvar o quadro final do Studio.
3. Use passos `{"op":"inspect","target":"loot_bag","expectReason":"drop_scheduled"}` para consultar a causa em um tick do replay. Passos `use` registram o diagnóstico associado à tentativa e continuam aceitando `expectEvent`.
4. Leia o JSON em `report` sob `.reif-mcp/artifacts/`. Ele contém a revisão da cena, o patch, os comandos reproduzidos, os resultados por passo, as asserções, a captura e o estado final. Um replay que execute até o final com asserção falha também produz relatório. O MCP exige que a revisão aplicada ainda corresponda à transação indicada. Em headless, uma captura solicitada fica marcada como `unavailable`.

Em multiplayer, `studio_use` retorna `diagnostic` no mesmo pacote que `event` e `state`. O inventário usado no diagnóstico pertence ao cliente que pediu a ação. As razões referem-se à avaliação do servidor no tick antes de aplicar a interação.

## Reprodução

A partir de uma build Linux com Python e física habilitados:

```sh
ctest --test-dir build --output-on-failure -R 'mcp_studio_inventory_conditions_and_collision|world_studio_rules_multiplayer_and_restart'
```

O primeiro teste escreve o relatório, a transcrição MCP e a cena editada sob `build/studio-rules-evidence/diagnostics/`. O replay está em `samples/outpost/diagnostics/replay.json`. Com vídeo, a captura BMP final fica em `.reif-mcp/artifacts/` dentro do diretório de evidências. O segundo teste registra as respostas de dois clientes sob `build/studio-network-evidence/`.

O teste local verifica a parede com o alvo dentro do alcance, a recusa por falta de chave ou por dependência do portão e um drop agendado para 300 ticks após a derrota. O NPC cai no tick 12, o drop segue ausente no 311 e aparece no 312. O teste multiplayer confere as recusas do servidor por falta da chave, por drop pendente e por tentativa de coletar o mesmo item duas vezes.
