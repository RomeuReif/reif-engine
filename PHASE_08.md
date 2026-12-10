# Fase 0.8 · Servidor dedicado

```sh
cmake -S . -B build -DENGINE_VIDEO=OFF
cmake --build build --target reifnet
./build/reifnet server 8380 ./world-save.json meu-admin
./build/reifnet client 8380 connect alice
./build/reifnet client 8380 state TOKEN
./build/reifnet client 8380 collect TOKEN loot.0
./build/reifnet client 8380 event meu-admin evento.json
```

O servidor TCP é um processo separado, escuta em loopback e aplica comandos em ordem.
Cada leitura retorna um snapshot com revisão, entidades, inventários, saúde, clima, veículos,
bases e corpos. O servidor valida alcance, saúde e disponibilidade antes de coletar.
A gravação é feita antes de confirmar a alteração e usa publicação por substituição.
O slot de loot respawna pelo prazo UTC persistido. Sessões são recriadas a cada processo.

O evento aceita, por exemplo, `{"type":"weather","value":"rain"}`. Outros tipos são
`respawn` com `item`, `damage` com `player` e `amount`, `vehicle` ou `base` com
`id` e `value` e `shutdown`. O token é para administração local. O protocolo usa JSON
delimitado por linha, solicitações curtas e snapshots sob demanda. A fase não inclui
identidade remota autenticada, movimentação por rede ou integração com o viewport.

```sh
python tests/network.py build/reifnet
```

A prova inicia dois clientes, exige exatamente um vencedor para a mesma coleta, compara
snapshots, persiste clima, combustível, integridade e corpo com inventário, reinicia
e espera o respawn do slot. CTest executa a prova quando Python está disponível.

A versão 1.0 testa também o reinício após encerramento forçado e rejeita dois servidores
gravando o mesmo save. O arquivo auxiliar `.lock` recebe um bloqueio liberado pelo
sistema operacional quando o processo termina.
