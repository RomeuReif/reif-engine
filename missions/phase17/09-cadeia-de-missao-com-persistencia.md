# Missão 09 · Cadeia de missão com persistência

## Objetivo
Um NPC dá uma missão: matar 2 infectados → voltar ao NPC → receber uma chave → abrir uma porta → pegar um item. O estado da missão precisa sobreviver a um reinício forçado do servidor.

## Resultado esperado
- O NPC existe com estado de missão `not_started` / `in_progress` / `ready` / `completed`.
- O NPC recusa entregar a chave com menos de 2 mortes.
- Com 2 mortes, o NPC entrega a chave.
- A porta abre com a chave e o item é coletado.
- Após reinício forçado do servidor, `npc.quest_state == "completed"` e `player.inventory` preservado.

## Edições necessárias (ordem livre)
1. Criar o NPC com contador de mortes e estados de missão.
2. Criar a porta com condição de chave.
3. Criar o item atrás da porta.
4. Persistir `npc.quest_state` e `player.inventory` no save do servidor.

## Verificação
Replay de 1 execução + reinício:
- (a) Com 0 mortes: NPC recusa.
- (b) Com 1 morte: NPC recusa.
- (c) Com 2 mortes: NPC entrega chave.
- (d) Porta abre, item coletado, `quest_state == "completed"`.
- (e) Reinício forçado → recarregar → `quest_state` ainda `completed`, inventário intacto.
Estado via MCP em cada checkpoint.
