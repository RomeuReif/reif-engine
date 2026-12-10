# Fase 1.2 · MCP no Studio 3D

Inicie `reifmcp RAIZ_DO_PROJETO` como servidor MCP stdio, com a mesma configuração usada na fase 0.9. Os caminhos enviados nas ferramentas são relativos à raiz.

| Ferramenta | Operação |
| --- | --- |
| `studio_inspect` | Entidades, hierarquia, prefabs, colisores, ossos, pose e pesos. |
| `studio_preview` | Operações do Studio, incluindo `add`, `mesh`, `transform`, `sculpt`, `pose`, `weight`, `prefab-save`, `prefab-instance` e `reparent`. |
| `streaming_preview` | Raio de streaming ou uma célula com edição de alturas internas e pinheiros. As amostras de borda são compartilhadas e protegidas. |
| `apply_diff` e `revert` | Publicam com verificação de conflito ou restauram os bytes originais. |
| `studio_validate` | Executa replay físico no mundo, registra asserções e pode capturar o quadro. |
| `studio_capture` | Captura o viewport, colisores, terreno, esqueleto ou pesos. |

A missão de aceitação cria uma nova cabana a partir do prefab e da malha `posto.obj`, altera seu colisor e verifica que um raio e o personagem atingem a nova parede. Também edita o terreno, a pose, os pesos e a configuração de streaming. A prova de teste injeta uma alteração concorrente para testar o conflito.

```sh
ctest --test-dir build -R mcp_studio_cabin_collision_and_streaming --output-on-failure
```

A transcrição fica em `build/mcp-studio-evidence/transcript.json`. O relatório e as capturas são gerados em `.reif-mcp/artifacts` dentro do workspace do teste. O MCP reutiliza os formatos do Studio e do runtime. A ferramenta de malha referencia uma malha existente no projeto e a edição de rig cobre pose e pesos.
