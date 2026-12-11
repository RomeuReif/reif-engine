# 1.15 · Mundo 3D com streaming no multiplayer

Dois clientes podem percorrer um mundo com terreno dividido em células. O servidor calcula movimento, alcance e colisão com a mesma grade de altura dos clientes. Cada cliente carrega terreno e instancia avatares, loot, bases e objetivos dentro da própria janela de células. A coleta, a construção e o progresso da missão pertencem ao save do servidor.

| Camada | Configuração da Expedição Multiplayer |
| --- | --- |
| Catálogo | 39 células de 24 × 24 m, com 13 × 13 amostras de altura. |
| Cliente 3D | Raio de uma célula, até 9 células residentes por cliente. A janela segue a posição confirmada pelo servidor. |
| Servidor | Consulta sob demanda com cache de até 18 grades de altura para dois clientes. A assinatura do mapa inclui as células. |
| Persistência | Disponibilidade do loot e prazo de respawn, base fortificada, inventário, posição e missão individual. |

O protocolo mantém snapshots de estado compartilhado. A janela de células limita o terreno e os objetos apresentados por cliente. O mapa de exemplo usa o sistema de missões do servidor dedicado. O modo separado `studioGameplay` continua disponível para cenas finitas. Os arquivos do catálogo são conteúdo de implantação e devem permanecer estáveis durante a sessão.

## Ensaio

1. Bob vê o item, Alice coleta e Bob confirma que ele sumiu da apresentação local. A segunda coleta é recusada.
2. Alice usa o suprimento para fortificar a base. Depois visita a célula `[0,2]`, descarregando a célula `[0,0]`. Bob fica na região inicial, com uma janela diferente.
3. Bob cruza as mesmas fronteiras e volta a ver Alice. A dupla retorna à origem, onde o muro reaparece e o loot continua coletado. Alice conclui a missão, que tem dois alvos junto à fronteira remota.
4. O servidor é encerrado à força. Depois de reiniciar, a base, a coleta, o inventário e o progresso são conferidos nos clientes. O MCP compara o save e confirma a missão concluída.
5. Uma alteração de altura em uma célula distante gera uma assinatura diferente. O servidor recusa a conexão do cliente com o mapa divergente.

## Reprodução

```sh
ctest --test-dir build --output-on-failure -R '^world_streamed_multiplayer_loot_and_base_restart$'
```

O teste usa `samples/network/streaming.world.json` e `samples/network/streaming.replay.json`. Em `build/streaming-network-evidence/` ficam os comandos e respostas do servidor e dos dois clientes, o save, a validação MCP e, com vídeo, as capturas BMP. Durante um `world net-replay`, a operação JSON `{"op":"view"}` consulta a janela local, os IDs das réplicas apresentadas e a posição 3D do jogador. O snapshot da rede expõe os contadores do cache em `multiplayer.streaming`.
