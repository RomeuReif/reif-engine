# 1.14 · Corrigir missões pelo MCP

`studio_verify` executa de um a oito replays sobre uma edição que ainda está em preview. Cada caso parte da mesma revisão candidata com uma sessão e um inventário novos. Uma rodada passa quando todos os casos têm pelo menos uma asserção e todas passam. O comando mantém a cena em disco e o último estado de `studio_play` intactos.

## Caso do caixa-forte

O pé-de-cabra permite abrir o caixa-forte, que entrega a chave do portão do rádio. Uma regressão reproduzível estendia o colisor lateral do galpão até o caminho da ferramenta. O diagnóstico no tick 0 registrou `occluded` a 0,96 m. A caixa do colisor avançava 2,00 m no eixo X local enquanto a malha vai até 1,291 m. O patch ajusta o limite para 1,30 m e mantém o colisor sólido.

| Replay | Resultado com a correção |
| --- | --- |
| Ir direto ao portão | Portão fechado por falta da chave. Rádio recusado. |
| Ir ao caixa-forte sem o pé-de-cabra | Caixa-forte fechado. Inventário vazio. |
| Pegar o pé-de-cabra, abrir o caixa-forte, usar a chave e acionar o rádio | Chave no inventário, portão aberto e rádio concluído. |

O teste também verifica uma segunda candidata que ajustava o colisor e removia a exigência da chave. O caminho vencedor passava, mas o replay direto ao portão detectava a regressão e derrubava o resultado conjunto. A candidata foi descartada antes de qualquer aplicação.

## Fluxo do agente

1. Rode `studio_play` para reproduzir a falha. Use `studio_diagnose` e `studio_inspect` para localizar a causa.
2. Rode `studio_preview` com a correção e passe a transação a `studio_verify`.

```json
{
  "transaction": "<id do studio_preview>",
  "cases": [
    {"replay":"rules/key-denied-gate.json"},
    {"replay":"rules/key-denied-safe.json"},
    {"replay":"rules/key-complete.json","capture":"third"}
  ]
}
```

3. Leia o relatório geral e os relatórios por caso sob `.reif-mcp/artifacts/`. Eles incluem a revisão testada, o patch, os comandos, as asserções e, por caso, o estado final e a captura solicitada.
4. Use `apply_diff` depois de revisar `ok` e `studio_play` com a mesma transação para confirmar o estado aplicado. `studio_verify` e `apply_diff` recusam uma cena cuja revisão base mudou. A ferramenta de verificação é opcional. A decisão de aplicar cabe ao agente.

## Reprodução

```sh
ctest --test-dir build --output-on-failure -R '^mcp_studio_repair_with_negative_controls$'
```

O ensaio escreve a cena quebrada, a reparada, os relatórios e as chamadas do MCP em `build/studio-repair-evidence/`. A build com vídeo grava capturas. A headless registra `unavailable` no campo da captura. O ensaio usa uma missão conhecida, com a falha e o reparo versionados para regressão.
