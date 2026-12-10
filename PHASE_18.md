# Fase 1.8 · Regras de interação no Studio

As interações de cena podem depender de um item do inventário ou do estado de outro objeto. O playtest interativo, o replay do Studio e o MCP usam a mesma sessão. Objetos com regras inválidas são recusados no preview, antes de aplicar a edição.

| Campo em `rules` | Efeito |
| --- | --- |
| `requiresItem` | Exige pelo menos uma unidade no inventário. |
| `grantsItem` | Define o item entregue uma única vez por `item` ou `container`. |
| `requiresEntity` | Exige que a porta ou recipiente esteja aberto, o perigo esteja desativado ou outro rádio tenha concluído. |
| `consumeRequiredItem` | Consome uma unidade após uma interação de uso único bem-sucedida. |

Um objeto `hazard` começa sólido. Depois de usar o item exigido, a sessão atualiza seu estado para `extinguished` e remove a colisão, a luz e a malha. Portas com chave usam a abertura normal com dobradiça e mantêm a chave no inventário. Os objetos de suprimento e rádio das cenas anteriores continuam disponíveis.

## Autorizar, inspecionar e reproduzir

O diretório [samples/outpost/rules](samples/outpost/rules) contém operações de cena e replays de aceitação que usam os assets do Posto Florestal. As operações são aplicadas em uma cópia do nível pelo teste. Elas podem ser enviadas como a lista `operations` para `studio_preview` e confirmadas com `apply_diff`.

- **Chave** · A porta recusa abrir antes da chave, o recipiente recusa antes do pé-de-cabra, e o rádio exige o portão aberto. O replay positivo completa o fluxo e testa que reabrir o recipiente não duplica a chave.
- **Extintor** · O replay negativo verifica bloqueio físico e fogo ativo. O positivo coleta e consome o extintor, atravessa a passagem e conclui o rádio.

Use `studio_play` via MCP com `scene`, `replay` e opcionalmente `capture` como `first`, `third` ou `none`. O resultado traz asserções, inventário e estado por objeto. `read_state` retorna o estado do último replay. Na CLI, `studio simulate` sai com código 1 se alguma asserção falhar. Os passos aceitam `expectEvent`, `expectBlocked` e `assert` por JSON Pointer. Uma ação `use` pode indicar o ID do objeto e continua sujeita às mesmas regras de distância e linha de visão do playtest. No editor, **F5** inicia o playtest e **E** interage com o objeto mais próximo acessível.

```sh
ctest --test-dir build -R mcp_studio_inventory_conditions_and_collision --output-on-failure
```

O teste salva transcrições, replays, resultados e capturas em `build/studio-rules-evidence`. Com vídeo desativado, executa as mesmas verificações de regras e estado.

O escopo desta entrega é o playtest local do Studio. As provas são regressões escritas após o piloto para validar a nova capacidade. Os resultados da 1.7 continuam registrados separadamente. Patrulha de NPC, eventos temporizados de morte e persistência de quest multiplayer continuam fora deste recorte.
