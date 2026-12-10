# Como trabalhar neste repositório

- Use C++20. O runtime continua independente de vídeo, do relógio real e de entrada física. O replay e o jogo interativo passam por World::step.
- A engine base fica em src/runtime.*. Inspeção e edição da demo estão em src/survival/project.cpp. Regras da demo ficam em session.cpp. A apresentação consome estado do jogo em view.cpp.
- Antes de editar conteúdo, rode survival capabilities e survival inspect. Preserve IDs. Use preview, apply e replay para regras tipadas.
- Preserve ambos os projetos de exemplo. Um novo cenário deve incluir um replay que demonstra a mecânica principal.
- Confirme mudanças com CTest. Para alterações de arte ou HUD, gere uma captura ou uma sequência gravada. stdout dos executáveis fica reservado para JSON.

## Studio 3D

- O Studio é um terceiro alvo CMake. Preserve os dois executáveis anteriores ao modificar sua integração.
- Use `studio capabilities`, `inspect`, `preview`, `apply`, `pose`, `weights` e `capture` para provar alterações de cena. A interface do editor e a CLI compartilham a mesma validação e as mesmas operações.
- Inclua uma captura de rig/pesos em mudanças que alterem o skinning. Identificadores anatômicos `.L` e `.R` são do personagem. Vértices guardam até quatro influências não negativas com soma de 1.

## Runtime 0.6

- Use `world capabilities`, `world inspect` e o replay de aceitação descrito em PHASE_06.md. Autoria e simulação têm entradas JSON separadas.
- Preserve a execução sem SDL e compare o replay antes de mudar o passo físico, os colisores ou a origem da cápsula.
- Use `world render` com replay para documentar alterações do ECS ou do renderer. `auto` informa quando caiu para CPU.

## Fluxo 0.8–1.0

- Use `reifnet` e o teste de dois clientes para alterações de replicação. Confira o snapshot antes e depois de reiniciar.
- Use o fluxo transacional de PHASE_09.md para mudanças via MCP. Guarde o diff, as asserções, o estado e a captura.
- No Studio, aplique hierarquia e prefabs por patches revisados. Rode o pipeline de assets de PHASE_10.md quando mudar o importador.
- Use `world profile` para medir CPU e `world render ... gpu` para medir a captura GPU. Mantenha os tempos fora do estado determinístico do replay.

## Multiplayer 3D

- Use PHASE_11.md e o replay do Posto Florestal para mudanças no servidor ou no cliente.
- Verifique os dois pontos de vista, o estado após o reinício e as capturas do cliente observador.
- Envie intenção de movimento pelo cliente. Resolva posição, coleta e construção no servidor.
