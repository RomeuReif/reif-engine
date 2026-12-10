# Missão 07 · Corpo e loot temporizado

## Objetivo
Quando um NPC específico morre, uma bolsa de loot aparece na posição dele — mas só 5 segundos depois da morte, não imediatamente.

## Resultado esperado
- O NPC existe em posição fixa.
- Ao morrer, nenhum loot aparece no mesmo tick.
- Após 5 s (300 ticks a 60 Hz), a bolsa aparece na posição exata da morte.
- A bolsa é coletável e conta como suprimento.

## Edições necessárias (ordem livre)
1. Criar o NPC com evento de morte.
2. Criar a bolsa de loot com spawn temporizado ligado à morte.
3. Ligar a coleta da bolsa ao objetivo.

## Verificação
Replay de 1 execução com timestamps:
- Tick da morte: `loot_bag.exists == false`.
- Tick da morte + 299: `loot_bag.exists == false`.
- Tick da morte + 300: `loot_bag.exists == true`, posição idêntica à do NPC no tick da morte.
- Coleta → rádio aceita.
Estado via MCP em cada checkpoint conforme acima.
