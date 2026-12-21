# Doodle 0.9.7 • guia das mudanças locais

## Projetos Doo

Use `doo lint pasta` para compilar e receber avisos sobre inicialização com o próprio nome (D101), condição constante (D102) e laço infinito vazio (D103). Esses avisos analisam linhas isoladas. A verificação de tipos no compilador compara anotações com valores inferíveis em inicializações, atribuições e retornos. Expressões dinâmicas ainda podem falhar na execução.

## Modelos

Rode `doo gltf modelo.glb 0` ou `doo gltf modelo.gltf 0`. O índice começa em zero. O resultado é modelo.obj ao lado da entrada. Mova o OBJ anterior antes de repetir. Use triângulos indexados, coordenadas locais da malha, normais e UV0. Deixe o BIN externo na mesma pasta. Para extrair uma pose esquelética de uma malha com skin, use `doo gltf modelo.glb 0 0 250` (malha, animação, tempo em milissegundos). Repita em tempos diferentes para gerar uma sequência de OBJs. A conversão aplica a hierarquia dos ossos, matrizes inversas de ligação e quatro pesos por vértice. Aceita canais LINEAR e STEP de rotação, escala e posição. Exporte com escala uniforme. Não inclui PBR, morph targets, CUBICSPLINE ou execução direta dos ossos na VM.

## Partidas

O jogo pode definir on_suspend() e on_resume() sem argumentos para a pausa e a retomada pelo sistema. Grave os dados essenciais na pausa. O DooCraft grava a posição ao abrir HOME. Veja a retomada de cena e seus limites no LEIA-ME da raiz. Transferências de saves passam a ser consultadas pelo menu sem bloquear a renderização.

## Escopo

Esta entrega não garante retomada integral após desligamento, sincronização bidirecional automática, equivalência de limites entre todos os caminhos de execução, nem ganho de FPS medido. A compilação e o empacotamento não substituem testes de execução.
