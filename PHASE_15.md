# Fase 1.5 · Métricas de autonomia

## Resultado publicado

Foram cinco execuções de cada missão, em Linux, com build Release já configurada e OpenGL via Mesa llvmpipe nas capturas multiplayer. A missão de Studio usa a captura CPU. Os agentes são políticas determinísticas exercitando as mesmas ferramentas disponíveis aos agentes via MCP e rede.

| Métrica | Resultado |
| --- | --- |
| Missões concluídas | **10 de 10** |
| Intervenções humanas durante as missões | **0 em 10**, após configuração e início da medição |
| Tempo até build verde | **21,19 s**, do início de `cmake --build` ao fim de todo o CTest |
| Mediana da missão de editar e validar a cabana | **0,38 s** |
| Mediana da missão de sobrevivência multiplayer | **2,45 s** |
| Taxa de reversão não planejada | **0/15 transações aplicadas** |
| Taxa bruta de reversão | **10/15 (66,7%)**, pelos dois controles de reversão de streaming em cada missão Studio |

Os números medem a execução do protocolo em tarefas já roteirizadas. A preparação das tarefas e do ambiente antecede a janela de medição. O teste de conflito do CTest injeta uma alteração de controle, e a bateria de autonomia repete o fluxo com edição em workspace isolado. Os tempos dependem do ambiente e o build inclui a regressão local.

## Reproduzir a medição

```sh
python tools/autonomy.py --build build --output build/autonomy-run --backend gpu --runs 5
```

Em um build headless, use `--backend none`. O runner salva tempos, resultados por tentativa, logs, transcrições e contagem de transações. O tempo usa relógio monotônico. A taxa de reversão usa como denominador as transações aplicadas com sucesso. O relatório separa as reversões planejadas dos controles de streaming das demais reversões observadas.
