# Histórico de versões

## 0.6.2 · Renderer OpenGL

- Viewport de runtime OpenGL 3.3, PBR básico e culling por esfera no frustum.
- Capturas do mesmo estado ECS em CPU ou OpenGL, inclusive após replay.
- Playtest GPU e teste de fallback sem contexto OpenGL.

## 0.6.1 · ECS e física

- Runtime `world` com IDs e componentes separados para transformação, apresentação e corpos.
- Jolt 5.3.0 com passo fixo de 60 Hz, terreno triangular, cápsula do personagem, corpos estáticos e dinâmicos.
- CLI com edição de corpos do manifesto, inspeção, força, raycast e replay.
- A aceitação automatizada reproduz contato com a cabana e deslocamento da caixa pelo personagem.

## 0.5.0 · Base importada

- Studio e Posto Florestal com interior, portas, colisores por objeto, playtest e simulação por JSON.
- A tag 0.5.0 representa a primeira importação Git do código entregue anteriormente. A ordem das entregas anteriores ficou registrada abaixo.

| Entrega | Evolução |
| --- | --- |
| 0.2 | Runtime de sobrevivência e replay. |
| 0.3 | Studio com terreno, malhas OBJ/MTL, edição de cena, rig e pesos. |
| 0.4 | Cenário do vale, sombras CPU, gizmos, colisão de objetos e animações. |
