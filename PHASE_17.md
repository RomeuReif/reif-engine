# Fase 1.7 · Piloto com missões compostas

**Resultado do piloto: 0 de 5 missões completas.** Esta rodada usou os cinco enunciados entregues pelo autor e mantém o critério da fase completa em pelo menos oito missões. O autor autorizou a execução da 1.7 enquanto a medição da 1.6 em GPU física permanece pendente.

## Comparação

| Métrica | 1.5 · Missões conhecidas | Piloto 1.7 · Missões compostas |
| --- | ---: | ---: |
| Missões completas / executadas | 10 / 10 | 0 / 5 |
| Intervenções durante a execução | 0 | 0 |
| Build e suíte verdes | 21,19 s na execução registrada | 4,32 s, mediana de cinco verificações incrementais |
| Transações aplicadas | 15 | 2, de autoria parcial |
| Reversões planejadas | 10 | 0 |
| Reversões não planejadas | 0 / 15 | 0 / 2 |

Os builds desta rodada usaram binários Release já compilados. Cada medição começa antes do comando de build incremental e termina depois da suíte completa. A medição de 1.5 inclui recompilação, o que limita a comparação direta dos tempos.

## Execuções

| Missão | Aceite | Tempo até build verde | Transações aplicadas | Reversões planejadas / não planejadas | Intervenções | Resultado observado |
| --- | --- | ---: | ---: | ---: | ---: | --- |
| 01 | Falhou | 4,51 s | 1 | 0 / 0 | 0 | A porta existente abriu sem chave no replay direto. Os marcadores foram aplicados, e o MCP recusou a interação de porta trancada. |
| 02 | Falhou | 4,32 s | 0 | 0 / 0 | 0 | O MCP recusou as interações de patrulha e spawn por morte. O estado exigido para o infectado ficou ausente no replay. |
| 03 | Falhou | 4,31 s | 1 | 0 / 0 | 0 | O replay confirmou contato com o bloqueio sólido. O MCP recusou a interação que permitiria apagar o fogo e liberar a passagem. |
| 07 | Falhou | 4,17 s | 0 | 0 / 0 | 0 | Os marcadores atingiram os intervalos de 299 e 300 ticks. O replay não tinha morte de NPC como evento de referência nem estado da bolsa. |
| 09 | Falhou | 4,32 s | 0 | 0 / 0 | 0 | O controle confirmou um reinício forçado com persistência do save. O estado de missão do NPC ficou ausente no save e no MCP. |

Os cinco enunciados estão em [missions/phase17](missions/phase17). O [registro estruturado](missions/phase17/pilot-results.json) inclui SHA-256 de cada texto, checks, tempo total e resumos das decisões observáveis. As transcrições MCP registram chamadas e respostas. Os replays e as capturas de cada tentativa são diagnósticos, pois nenhuma missão completou o fluxo exigido.

## Análise

A taxa observada caiu de 100% para 0% neste conjunto pequeno. As duas transações aceitas editaram objetos e colisão. As cinco missões exigiam transições de estado e condições entre entidades. O Studio expõe porta, suprimento e rádio como interações fixas. O servidor persiste o loop de sobrevivência existente e o ensaio verificou a ausência do estado de quest solicitado. Os previews rejeitados não chegaram a ser aplicados. Isso explica por que zero reversões pode coexistir com cinco falhas.

A rodada avaliou a versão existente da engine por MCP, CLI e replay em cópias isoladas. Uma rodada com liberdade para implementar novas mecânicas no runtime mediria outra capacidade e deve ter suas intervenções e critérios declarados separadamente.

## Reprodução

Em um build Release com vídeo, rode:

```sh
python3 tools/phase17_pilot.py --build build --out out/phase17-pilot --cmake "$(command -v cmake)" --ctest "$(command -v ctest)"
```

Cada pasta numerada recebe o log de build, CTest, replays diagnósticos, transcrição MCP, relatórios e capturas. A missão 09 produz também o controle de reinício executado com o cenário já disponível.
