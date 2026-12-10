# Fase 0.9 · MCP transacional

`reifmcp WORKSPACE` usa JSON-RPC por linhas sobre stdio. O projeto de aceitação é a cena Linha do Vale em `samples/survival`. O portão usa a entidade `extraction.radio` e a propriedade `extractionCost`. Os cristais aparecem como `supply` no JSON legado.

No cliente MCP, configure um servidor stdio com o comando absoluto do executável compilado e o caminho absoluto do projeto como primeiro argumento. Exemplo de entrada para o arquivo de configuração do cliente:

```json
{
  "mcpServers": {
    "reif": {
      "command": "/caminho/reif-engine/build/reifmcp",
      "args": ["/caminho/reif-engine/samples/survival"]
    }
  }
}
```

| Operação | Ferramenta |
| --- | --- |
| Ler cena e o estado da última simulação | `read_scene`, `read_state` |
| Criar preview com validação de schema | `edit_entity` ou `preview_diff` |
| Confirmar ou reverter | `apply_diff`, `revert` |
| Executar replay e capturar tela | `execute_replay`, `capture_screen` |
| Ler histórico da sessão | `list_logs` |
| Gerar relatório para uma transação aplicada | `validate_report` |

1. Chame `execute_replay` com `scene.json` e `replay-base.json` para registrar o comportamento com custo 1.
2. Chame `edit_entity` com `{"scene":"scene.json","entity":"extraction.radio","field":"extractionCost","value":2}`.
3. Revise o diff e envie o identificador retornado em `apply_diff`.
4. Execute `replay-cost-2-denied.json` para verificar a recusa com um cristal. Rode `validate_report` com o mesmo identificador e `replay-cost-2.json` para provar a abertura com dois.
5. Reuse o identificador em `revert` quando quiser restaurar o arquivo original.

O preview salva os bytes originais, o diff JSON Patch (`test`/`replace`) e a versão revisada em `.reif-mcp/transactions`. A confirmação e a reversão bloqueiam a cena, conferem a revisão e fazem a troca atômica. Um conflito exige um novo preview. Capturas e relatórios ficam em `.reif-mcp/artifacts`. O relatório inclui os resultados das asserções do replay, inclusive quando falham. Com `ENGINE_VIDEO=OFF`, a captura aparece como indisponível.

```sh
cmake --build build --target reifmcp
ctest --test-dir build -R mcp_transaction_gate_replay --output-on-failure
```

O teste é um cliente MCP stdio automatizado e grava a transcrição, o relatório e o BMP em `build/mcp-evidence`. A integração cobre os documentos da demo de sobrevivência. O formato de cena do Studio 3D continua com a CLI `studio`.
