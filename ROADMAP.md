# Evolução para produção de jogos de sobrevivência

O objetivo é criar um motor próprio de uso humano e automatizado, capaz de sustentar jogos originais de sobrevivência em escala crescente. Linha do Vale é o cenário de regressão inicial.

| Marco | Sistema | Prova de entrega |
| --- | --- | --- |
| 0.2 | Jogo de sobrevivência, visão em primeira pessoa, ferramentas CLI e replay visual | O agente altera o custo de extração e comprova a regra em uma partida executada. |
| 0.3 | Fundamentos entregues no Studio. Triângulos, OBJ, terreno esculturável, editor, personagem com rig e pesos | Validar uma edição completa e sua captura pela CLI. Evoluir GPU, glTF animado e colisão de cenário antes de ligar esse fluxo à sobrevivência em produção. |
| 0.4 | Editor de cena e pipeline de assets. IDs persistentes, preview, diff, undo/redo, erros localizados e importação incremental | Pessoa e agente editem a mesma cena pelo mesmo contrato. Renomear um asset preserva referências. Atualizar um material refaz só seus derivados. |
| 0.5 | Servidor dedicado autoritativo e primeiro cliente remoto. Replicação, conexão, reconexão e persistência mínima | Dois clientes entram, disputam o mesmo item, desconectam e voltam. A autoridade do servidor decide uma única coleta. Estado confirmado sobrevive ao reinício do servidor. |
| 0.6 | Mundo por setores, terreno, streaming, navegação, animação, inventário e estado persistente do personagem | Caminhar por vários setores e voltar sem duplicar entidades, quebrar estado ou exceder os orçamentos medidos. |
| 0.7 | Produção de jogos com agentes. Criação de cenas e projetos, catálogo e descoberta de schemas, isolamento dos testes e pacote reproduzível | Codex e Claude constroem duas fases a partir de especificações separadas. Métricas incluem testes, edição manual, tempo, custo e qualidade visual revisada. |
| 1.0 | Ferramentas de produção, integração, profiling, compatibilidade, distribuição e recuperação | Dois jogos originais exercitam importação, saves, empacotamento e atualização de versões. O jogo multiplayer de referência passa em testes de carga e longa duração. |

A primeira decisão do 3D é o backend gráfico e o formato de malhas. Use uma cena pequena com orçamento explícito antes de aumentar o mapa. O teste de rede começa com inventário e movimento compartilhados, porque duplicação de itens e reconexão exigem uma autoridade de estado clara. O editor gráfico e a CLI compartilham a lógica de autoria. A IA consegue descobrir comandos, editar e corrigir usando versões estáveis, replays, logs e imagens.
