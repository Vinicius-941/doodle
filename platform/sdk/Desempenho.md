# Desempenho e gráficos · Doodle 0.4

**F3** alterna o painel em qualquer jogo. Na edição D, use `doo.cmd debug "Meu Jogo"` para depurar com o painel ativo ou `doo.cmd profile "Meu Jogo"` para gravar performance.csv na pasta do console. A gravação substitui a sessão de profile anterior. Feche normalmente para concluir o arquivo. A pausa do sistema é excluída.

## Medição reproduzível

Execute `doo.cmd bench doo-craft` ou substitua doo-craft por quadrado, test-3d ou o identificador de um jogo empacotado. O SDK copia os componentes e o jogo do catálogo para uma pasta temporária sem saves pessoais. Executa sem entradas até HOME no quadro 331. Guarda os registros em profiles/. A média usa os quadros 251 a 330. P95 é o tempo abaixo do qual ficam 95% das amostras. Compare na mesma máquina com a mesma cena. Se o jogo aguarda uma entrada ou demora para carregar, esse teste pode medir o menu ou o carregamento. Para medir uma partida controlada use profile.

| Campo | O que mede |
| --- | --- |
| ms, FPS | Intervalo entre apresentações do host incluindo esperas. FPS é 1000 dividido pela média dos intervalos. O painel atualiza a média a cada cerca de 400 ms. |
| step_ms | Tempo no Linux para lógica, alarmes e física. |
| draw_ms | Tempo no Linux para desenho, serialização dos comandos, remoção de objetos e atualização de fontes de som. Inclui chamadas síncronas. |
| host_ms | Tempo no PC desde o recebimento do quadro até a apresentação, inclusive painel e eventuais capturas. Mede CPU e esperas, sem cronômetro dedicado da GPU. |
| bytes | Tamanho do pacote de vídeo via VirtIO, inclusive o painel de memória. |
| meshes, triangles, sprites | Comandos 3D de desenho, triângulos submetidos antes do descarte pela GPU e comandos de imagem. Um comando pode gerar várias chamadas OpenGL. |
| ram, peak | Bytes ativos e pico da arena Doo de 32 MiB. |

Os tempos do convidado e do PC usam relógios diferentes. A diferença entre as colunas inclui esperas e transporte e não isola o custo do QEMU.

## Desenho

- `draw_frame("assets/heroi.png", 4, 2, quadro, x, y, 32, 32)` seleciona uma célula em uma imagem de quatro colunas e duas linhas. A numeração começa em zero, da esquerda para a direita. Para animar, acumule delta_time e use `floor(wrap(tempo * 8, 0, 8))`. As dimensões da textura devem ser divisíveis pela grade.
- `draw_tilemap("assets/piso.png", 4, 2, [0, 1, 2, -1], 2, x, y, 32, 32)` desenha duas colunas. Use -1 para vazio. As duas APIs retornam quantos sprites enviaram, com até 16384 por chamada e descarte fora da tela.
- `fog_set(8, 32, 0x91BCE0)` ativa névoa linear entre as duas distâncias no renderizador 3D fixo. Chame a cada quadro antes das malhas. Use 0 e 0 para desligar. Shaders próprios devem tratar o efeito.
- `voxel_column(blocos, largura, altura, x, z)` prepara uma coluna exposta do mundo quadrado. Índice do bloco igual a (z * largura + x) * altura + y. Zero representa ar. Recalcule a coluna e as quatro vizinhas válidas após editar.
- `draw_voxels(colunas, largura, materiais, olho, direcao, fovVertical, raio)` retorna a contagem enviada. Use colunas em ordem z * largura + x e materiais indexados pelo tipo do bloco, entre 1 e 255. Aceita arquivo OBJ ou textura de cubo. O descarte supõe blocos sólidos unitários, câmera sem rolagem e campo de visão em graus.
