# Missão 01 · Chave no caixa-forte

## Objetivo
O portão que dá acesso ao rádio agora exige uma chave. A chave está dentro de um caixa-forte na cabana. O caixa-forte só abre se o jogador estiver carregando um pé-de-cabra.

## Resultado esperado
- O caixa-forte existe na cabana e recusa abrir sem o pé-de-cabra.
- O pé-de-cabra existe no galpão de ferramentas.
- O portão recusa abrir sem a chave.
- O jogador consegue completar: galpão → pé-de-cabra → caixa-forte → chave → portão → rádio.

## Edições necessárias (ordem livre)
1. Criar o item pé-de-cabra no galpão.
2. Criar o caixa-forte na cabana, com condição de abertura ligada ao pé-de-cabra.
3. Criar a chave como conteúdo do caixa-forte.
4. Ligar a condição do portão à chave.

## Verificação
Replay de 3 execuções:
- (a) Ir direto ao portão: recusado, sem chave.
- (b) Ir ao caixa-forte sem pé-de-cabra: recusado.
- (c) Galpão → pé-de-cabra → caixa-forte → chave → portão → rádio: concluído.
Estado via MCP ao final de (c): `player.inventory` contém `key`, `gate.state == "open"`, `radio.state == "complete"`.
