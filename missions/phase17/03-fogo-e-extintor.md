# Missão 03 · Fogo e extintor

## Objetivo
Um incêndio bloqueia o único caminho entre a cabana e o rádio. O jogador precisa pegar um extintor e apagar o fogo antes de passar.

## Resultado esperado
- O incêndio existe e bloqueia a passagem (colisão sólida enquanto ativo).
- O extintor existe na cabana.
- Usar o extintor no incêndio apaga o fogo e libera a passagem.
- Sem o extintor, o jogador não consegue atravessar.

## Edições necessárias (ordem livre)
1. Criar o incêndio com colisão e estado `active`.
2. Criar o extintor na cabana.
3. Ligar o uso do extintor ao estado do incêndio.
4. Ligar a passagem à condição `fire.state == "extinguished"`.

## Verificação
Replay de 2 execuções:
- (a) Tentar passar sem extintor: jogador bloqueado, incêndio ativo.
- (b) Pegar extintor → usar no incêndio → passar → rádio.
Estado via MCP ao final de (b): `fire.state == "extinguished"`, `player.position` do outro lado, `extinguisher.uses == 0`.
