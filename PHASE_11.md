# Fase 1.1 · Sobrevivência 3D multiplayer

Dois clientes `world` entram no Posto Florestal pelo servidor dedicado `reifnet`. Cada cliente desenha seu personagem, o outro avatar, a caixa de suprimento e a base com o estado recebido do servidor. A caixa verde pode ser coletada uma vez por ciclo. O jogador que a coletou pode gastar o suprimento para erguer uma parede na base. A mudança é visível aos dois clientes e o servidor restaura a parede, sua colisão e o inventário após reiniciar.

## Abrir duas janelas

Compile com `ENGINE_PHYSICS=ON`, `ENGINE_VIDEO=ON` e `ENGINE_GPU=ON`, que são os padrões. A partir da raiz do repositório, execute cada linha em um terminal separado.

```sh
./build/reifnet server 8380 world-11-save.json admin-local --world samples/network/outpost.world.json
./build/world net-play samples/network/outpost.world.json 127.0.0.1 8380 alice
./build/world net-play samples/network/outpost.world.json 127.0.0.1 8380 bob
```

No Windows, use `build\Release\reifnet.exe` e `build\Release\world.exe` em builds multi-configuração. O servidor escuta em loopback por padrão. Para uma LAN privada, passe o endereço IPv4 da interface do servidor depois do manifesto e use esse mesmo endereço nos clientes. Ambos os PCs precisam do mesmo conteúdo de cena. O transporte TCP do protótipo é sem criptografia e as sessões são identificadas por nome. Use em ambiente controlado.

- **WASD** move. **Shift** corre. O botão direito do mouse gira a câmera.
- **E** coleta a caixa verde dentro de 2 m com linha de visão.
- **F** ergue a parede na plataforma marcada usando um suprimento. A plataforma deve estar ao alcance e o local da parede livre.
- **F3** mostra o tick recebido no título. **Esc** encerra a sessão. No título também aparecem o número de clientes, os suprimentos e o nível da base.

Reinicie com o mesmo arquivo de save. A base, a coleta, o inventário, os jogadores e o prazo da reposição são restaurados. O checkpoint de posição é feito a cada segundo com movimento e junto às operações que gravam o save. As sessões são recriadas ao reconectar. Use um save separado para o modo legado da 0.8.

## Replay, validação e captura

```sh
ctest --test-dir build -R world_multiplayer_two_clients_loot_and_base --output-on-failure
```

O teste usa o roteiro `samples/network/outpost.replay.json`, inicia um servidor real e executa dois processos `world net-replay` via stdin/stdout JSON por linha. `net-replay` e `net-play` compartilham a conexão, as ações e a preparação das réplicas para o renderizador.

A sequência manda os dois avatares andarem, disputa a mesma caixa, exige um ganhador, confere o item removido no cliente observador, constrói a parede, encerra o servidor à força, reconecta ambos e empurra um avatar contra a parede restaurada. O teste grava a transcrição, o save e o relatório em `build/multiplayer-evidence`. Com vídeo, grava quadros antes e depois da coleta, depois da construção e após reiniciar. Com `ENGINE_GPU_SMOKE_TEST=ON`, os quadros usam OpenGL offscreen. Com vídeo e sem esse teste, a captura usa o renderer CPU. Com `ENGINE_VIDEO=OFF`, o replay testa a mesma lógica sem renderizar.

Para escrever um replay de agente, inicie `world net-replay MAPA IP PORTA NOME` e envie um comando por linha. Os comandos são `state`, `input` com `axes:[x,z]` e `sprint` opcional, `collect`, `build`, `capture` com `output` e `backend` opcional, e `quit`. A resposta inicial inclui a cena de rede, e cada ação retorna JSON com `ok`. Em capturas GPU, `render.visibleNetwork` lista os objetos de rede que passaram pelo frustum.

## Escopo técnico

O servidor faz a simulação dos avatares em um setor finito a 20 Hz, usando o terreno e colisores estáticos do Studio e as paredes construídas. Os clientes enviam direção e corrida. O servidor controla velocidade, colisão, alcance, linha de visão, revisão de estado e consumo do suprimento. Os clientes exibem snapshots e animam os avatares recebidos. Este recorte limita sessões a dois jogadores e tem um ponto de loot e uma base. A simulação Jolt de corpos dinâmicos, streaming de terreno via rede, predição do cliente, autenticação remota e operação pela internet ficam fora desta fase.
