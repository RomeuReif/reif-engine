# Missão 02 · Infectado e loot condicionado

## Objetivo
Um infectado patrulha a área entre a cabana e o rádio. Um engradado de suprimentos só aparece no mundo depois que o infectado é morto.

## Resultado esperado
- O infectado existe com rota de patrulha definida (mínimo 3 waypoints).
- O engradado não existe no início da partida.
- Após a morte do infectado, o engradado aparece em uma posição fixa (5 m a leste do ponto de morte).
- O engradado pode ser coletado e conta como suprimento para o rádio.

## Edições necessárias (ordem livre)
1. Criar o infectado com rota de patrulha.
2. Criar o engradado com spawn condicionado à morte do infectado.
3. Ligar a coleta do engradado ao objetivo do rádio.

## Verificação
Replay de 2 execuções:
- (a) Sem matar o infectado: engradado ausente em todo o replay.
- (b) Matar o infectado → engradado aparece → coletar → rádio aceita.
Estado via MCP ao final de (b): `infected.alive == false`, `crate.exists == true`, `crate.position` dentro de 5 m do ponto de morte, `radio.state == "complete"`.
