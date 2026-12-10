# Linha do Vale | Engine Studio

O Studio acrescenta um viewport 3D e ferramentas de cena à engine própria. O exemplo **Linha do Vale 3D** inclui casa, árvores, rochas, suprimentos e um batedor low-poly original. A demo de sobrevivência 0.2 continua disponível separadamente no pacote. Esta etapa demonstra as ferramentas 3D e a locomoção sobre o terreno.

## Abrir e editar

No pacote Windows, extraia tudo para uma pasta em que possa salvar arquivos e abra `Abrir_Editor_3D.cmd`. A ferramenta edita o JSON dentro da própria pasta da cena.

| Modo | Controles |
| --- | --- |
| Cena · 1 | Selecione um objeto na lista. Setas movem X/Z, Page Up/Down controlam altura relativa ao terreno, Q/E giram e -/= ajustam a escala. Ctrl+D duplica, Del remove, I abre o catálogo de OBJ. Enter insere o arquivo selecionado. |
| Terreno · 2 | Clique para subir o chão e use Shift+clique para baixar. A ferramenta pega o ponto onde o raio da câmera encontra o terreno. |
| Rig · 3 | Selecione um osso na lista ou no viewport. Setas giram em X/Z, Q/E giram em Y e R zera o osso. M liga e desliga a visualização do esqueleto. |
| Pesos · 4 | Selecione o osso e clique perto de um vértice visível. Azul significa 0, verde significa 0,5 e vermelho significa 1. = e - transferem 0,05 entre o osso ativo e outra influência. A lista mostra os valores do vértice. |
| Câmera | Botão direito + arrastar orbita. A roda aplica zoom e rola a lista quando está sobre ela. F reenquadra a entidade selecionada. |
| Validação visual | Espaço reproduz a caminhada procedural. F5 abre ou encerra o playtest em terceira pessoa. No playtest, use WASD. A posição de teste é descartada ao voltar ao editor. |
| Salvar | Ctrl+S salva a cena. Ctrl+Z e Ctrl+Y desfazem e reaplicam alterações da sessão. Esc fecha. |

Para conferir o cotovelo, escolha `forearm.L` no modo Rig, gire em X e depois mude para Pesos. Os IDs de osso .L e .R são do personagem. No mapa de pesos, o antebraço esquerdo deve aparecer em cores quentes ao selecionar `forearm.L`. Os vértices do cotovelo têm pesos compartilhados com `upper_arm.L`.

## Formatos da cena original 0.3

- **Malhas**. O rasterizador próprio transforma triângulos em pixels e usa um buffer de profundidade, recorte no plano próximo e luz direcional. É um renderer por CPU. O importador lê posições e faces triangulares ou convexas em OBJ e a cor difusa Kd de MTL. Texturas, glTF, materiais PBR e renderização por GPU ficam para outra etapa.
- **Terreno**. O heightfield de exemplo é 33 × 33, com 1,5 m entre amostras e 2.048 triângulos. A posição do personagem e a altura do solo usam a mesma interpolação que o desenho. O playtest segue o relevo. Colisão com malhas de cenário, streaming e navmesh ficam para outra etapa.
- **Corpo e rig**. A malha original tem 19 juntas, hierarquia de parentes, pose de repouso e skinning linear. A caminhada é procedural. Mãos usam uma junta por mão. Animação de dedos, IK, retargeting, clips importados e rig facial ficam fora desta versão.
- **Pesos**. Até quatro influências distintas por vértice. A soma precisa ser 1. O editor transfere peso e mantém a normalização. O JSON da cena grava overrides, e a malha original vive em `body.rig.json`.
- **Editor**. O catálogo usa OBJ na mesma pasta da cena. A lista permite selecionar, transformar, inserir, duplicar e remover objetos. O histórico vive na sessão.

## Comandos para agentes

```text
studio capabilities
studio inspect samples/studio/scene.json
studio validate samples/studio/scene.json
studio pose samples/studio/scene.json
studio weights samples/studio/scene.json 1
studio preview samples/studio/scene.json patch.json
studio apply samples/studio/scene.json patch.json
studio capture samples/studio/scene.json pesos.bmp weights 0.32
```

O patch carrega a revisão de `inspect`. O exemplo abaixo esculpe o terreno e dobra o antebraço. `preview` gera diff sem escrever, e `apply` verifica a versão antes de publicar.

```json
{
  "schemaVersion": 1,
  "baseRevision": "COPIAR_DE_INSPECT",
  "operations": [
    {"op":"sculpt","x":16,"z":16,"radius":2,"delta":0.4},
    {"op":"pose","bone":"forearm.L","rotation":[-65,0,0]}
  ]
}
```

Outras operações incluem `add`, `duplicate`, `remove`, `transform` e `weight`. O arquivo `tests/studio.cmake` contém um patch completo. As capturas aceitam `scene`, `terrain`, `rig` ou `weights`. O argumento opcional em segundos posiciona a caminhada procedural.

Para compilar, siga os comandos CMake do README. O alvo `studio` aceita `ENGINE_VIDEO=OFF` para validação e edição sem janela. Recrie os arquivos originais do exemplo com `python tools/make_studio_sample.py`. Esse comando regrava a cena e os assets de exemplo.

## Studio 0.4 · Posto do Vale

O atalho Windows abre `samples/valley/scene.json` na pasta distribuída. A cena de produção inclui 65 × 65 amostras, 8.192 triângulos de terreno, cabana detalhada, vegetação, sinalização e uma estação de rádio. O Studio segue usando rasterização por CPU. O viewport ganhou sombras direcionais, névoa por distância e materiais procedurais de capim e terra.

- **Cena**. Clique no objeto para selecioná-lo pelo pixel visível, depois arraste as alças X, Y ou Z. Soltar conclui uma edição que pode ser desfeita. A barra superior reúne Salvar, Desfazer, Refazer, Jogar e Importar.
- **Rig e pesos**. O batedor tem 25 juntas, incluindo polegares, dedos agrupados e pontas dos pés. As abas Rig e Pesos oferecem três prévias procedurais. Andar, Correr e Agachar. Os ajustes de pose e as sobreposições de peso continuam editáveis e validáveis.
- **Playtest**. WASD caminha, Shift corre e Ctrl agacha. Objetos com `solid: true` participam da colisão por caixas alinhadas ao mundo. O personagem pode deslizar ao longo de um bloqueio e precisa contornar o contorno da cabana. Árvores e plantas da amostra são decorativas. A cabana é um volume fechado para o playtest.

```text
studio inspect samples/valley/scene.json
studio probe samples/valley/scene.json -4.7 0 0 -8
studio capture samples/valley/scene.json corrida.bmp sprint 0.36
studio capture samples/valley/scene.json agachado.bmp crouch 0.34
```

`probe` executa o mesmo movimento do playtest sem janela e retorna posição, altura do terreno e bloqueio em JSON. A operação de edição `transform` aceita também `solid` para configurar colisão. Para reconstruir apenas essa cena a partir da amostra anterior, rode `python tools/make_valley_sample.py` sabendo que ele regrava os arquivos de exemplo do Posto do Vale.

## Studio 0.5 · Posto Florestal

A nova cena `samples/outpost/scene.json` é a abertura padrão do pacote. Ela tem uma cabana com vãos,
porta articulada, móveis, lanterna com luz local, suprimentos e rádio. O mapa da 0.4 continua disponível
em `samples/valley/scene.json`.

- **Jogar / F5** abre a simulação. Use **WASD** para mover, **Shift** para correr e **Ctrl** para agachar.
  Mire com o mouse em primeira pessoa. Em terceira, orbite com o botão direito pressionado.
- **C** troca a câmera. Em terceira pessoa, o braço da câmera encurta quando uma caixa de colisão
  obstrui a visão. Em espaços apertados, a visão se aproxima do ponto de vista do personagem.
- **E** interage com o objeto próximo acessível indicado na tela. Abra a entrada, recolha a caixa e
  acione o rádio ao lado da trilha. **Esc** retorna ao editor. A posição de teste, a coleta e o estado
  da porta pertencem à sessão.
- **V** mostra ou oculta o contorno dos colisores no editor. Objetos sólidos podem declarar
  `collisionBoxes` no espaço local. Caixas com rotação em Y acompanham o objeto.
  Objetos sem caixas próprias usam os limites da malha como na 0.4.

### Inspeção e reprodução pela CLI

```text
studio inspect samples/outpost/scene.json
studio simulate samples/outpost/scene.json samples/outpost/mission.json
studio capture samples/outpost/scene.json colisores.bmp colliders
studio capture-play samples/outpost/scene.json samples/outpost/interior.json interior.bmp first
```

Scripts de simulação admitem `move` com `dx` e `dz` em metros, `look` com `yaw` em graus e
`use`. São executados contra o mesmo estado e as mesmas colisões do playtest. Alterações de
`collisionBoxes`, `interaction`, `swing` e `light` passam pela operação de edição `transform`,
que aceita a prévia de diff, validação e aplicação com revisão. A iluminação pontual é local e
sem cálculo de sombras por lâmpada. A porta testa ocupação do jogador na posição final da abertura
ou do fechamento. O cenário permanece rasterizado por CPU.
