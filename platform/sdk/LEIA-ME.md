# Doodle 0.4 D · Primeiro jogo com Doo

Extraia todo o pacote em uma pasta gravável no Windows. Abra o PowerShell nessa pasta, ao lado de `doodle.exe` e `doo.cmd`. Use o editor de texto que preferir. Os comandos usam o Windows PowerShell e o compilador distribuído no SDK. O fluxo é local e funciona sem conta.

Consulte também [Doo 0.4](Doo04.md) e [desempenho e gráficos](Desempenho.md).

## Crie um projeto 2D

Escolha uma pasta que ainda não exista. Use aspas em caminhos com espaços.

```powershell
.\doo.cmd new ".\Meu Jogo" 2d meu-jogo
.\doo.cmd check ".\Meu Jogo"
.\doo.cmd build ".\Meu Jogo"
.\doo.cmd run ".\Meu Jogo"
```

O jogo abre dentro do emulador. Mova o quadrado com o direcional, troque a cor com A e saia com B ou HOME. Abra o mesmo jogo de novo para conferir a cor salva.

Edite `Meu Jogo\main.doo` em UTF-8. Mude o valor de `ritmo` de 180 para 250 e salve o arquivo. Execute `run` outra vez. O movimento passa a percorrer mais pixels por segundo.

Use uma pasta separada para experimentar a câmera, a luz e as formas primitivas em 3D.

```powershell
.\doo.cmd new ".\Meu Mirante" 3d meu-mirante
.\doo.cmd run ".\Meu Mirante"
```

No Mirante, esquerda e direita giram a câmera. Cima e baixo regulam a altura. A troca a forma e B sai.

## Comandos

| Comando | Resultado |
|---|---|
| `doo.cmd help` | Lista o uso da ferramenta. |
| `doo.cmd new PASTA 2d ID` | Cria um projeto 2D na pasta indicada. Também aceita o modelo `3d`. Se omitir o ID, a ferramenta tenta derivá-lo do nome da pasta. |
| `doo.cmd check PASTA` | Compila e relê bytecode temporário para localizar erros de sintaxe ou validação. |
| `doo.cmd build PASTA` | Cria `.doodle\jogo.doobc` dentro do projeto. |
| `doo.cmd pack PASTA` | Compila e publica uma pasta de jogo com manifesto no catálogo local deste kit. |
| `doo.cmd run PASTA` | Prepara o pacote e pede ao emulador que instale ou atualize o jogo e o execute. |
| `doo.cmd debug PASTA` | Abre o jogo com o depurador no terminal. |

Ao usar PowerShell, prefixe os comandos com `.\`. Erros de compilação incluem o arquivo e a linha. Corrija o código antes de repetir o comando.

## Depure a execução

Feche a instância anterior do console. Inicie o depurador em um terminal que aceite entrada pelo teclado.

```powershell
.\doo.cmd debug ".\Meu Jogo"
```

Na primeira pausa digite um comando de cada vez. No modelo 2D original, a linha 17 atualiza a posição horizontal. Ao editar o arquivo, ajuste o número para a nova linha da instrução.

```text
b main.doo:17
c
i
s
i
d main.doo:17
c
```

- `b arquivo:linha` adiciona um ponto de parada. `d arquivo:linha` remove o ponto.
- `i` mostra arquivo, linha, função, variáveis locais por índice, campos do objeto e pilha.
- `s` avança uma instrução de bytecode. Várias instruções podem corresponder à mesma linha de código.
- `c` continua a execução e `q` interrompe a sessão de depuração.

## Instale pela loja e compartilhe o jogo

1. Edite `info.txt`. Mantenha os campos `titulo:`, `descricao:` e `versao:`. Altere a versão a cada atualização que deve aparecer na loja.
2. Troque a capa de exemplo em `icon.png` por sua imagem. As capas dos modelos têm 160 × 88 pixels. Guarde imagens, sons e modelos adicionais na pasta `assets`.
3. Execute `.\doo.cmd pack ".\Meu Jogo"`. O kit grava `catalog\meu-jogo` com bytecode, capa, metadados, recursos, identificador do projeto e `manifesto.sha256`.
4. Abra `doodle.exe`. Entre na Loja, selecione o jogo e pressione A para instalar. Depois abra o jogo pela biblioteca. Use Y para ver a ficha e X na ficha para solicitar remoção.
5. Para distribuir localmente, copie a pasta inteira `meu-jogo` para `catalog` em outra instalação do Doodle 0.3, com o console fechado. Não copie arquivos avulsos para `games`. A loja confere o manifesto ao instalar. Se editar um arquivo do pacote, repita `pack` a partir do projeto original.

O arquivo `id.txt` define o identificador estável usado no catálogo e na associação com os saves. Use até 64 letras ASCII, dígitos, hífens ou sublinhados. Evite os IDs reservados dos jogos existentes. O arquivo `project.key` identifica o projeto e reduz o risco de sobrescrever outro pacote do catálogo por engano. Ele é público, acompanha o pacote e não autentica o autor. Preserve os dois arquivos nas próximas versões.

## Como a Doo organiza um jogo

O compilador processa os arquivos `.doo` na raiz do projeto, começando por `main.doo`. Cada arquivo define um objeto. Use `var` para campos e variáveis locais. Funções aceitam parâmetros e podem devolver valores com `return`. Use `if`, `else`, `for` e `while` para controlar o fluxo. Arrays começam no índice zero. Por exemplo, `var cores = [0xFFC927, 0x4AD9D1]` permite ler `cores[0]`.

O objeto principal recebe `create()` ao iniciar, `step()` para a lógica, `draw()` para desenhar e `destroy()` ao sair normalmente. `instance_destroy()` encerra o objeto atual. Finalizar o objeto principal termina o jogo. Salve os dados importantes no momento da mudança, pois uma interrupção pode impedir o último callback.

Para reutilizar outro objeto, crie por exemplo `Estrela.doo` com `object Estrela`. No início de `main.doo`, antes de `object Jogador`, escreva `import Estrela as Astro`. Em `create()`, use `var estrela = instance_create(Astro)`. O módulo importado deve existir entre as fontes ou prefabs disponíveis.

## Referência rápida de APIs

| Grupo | Funções e comportamento |
|---|---|
| Vídeo 2D | `draw_clear(cor)`, `draw_rectangle(x, y, largura, altura, cor, alfa)`, `draw_text(x, y, texto, tamanho, cor)`, `draw_sprite("assets/heroi.png", x, y, largura, altura)`. A origem é o canto superior esquerdo em 640×360. Use cores RGB como `0xFFCE25`. |
| Vídeo 3D | `vec3(x, y, z)`, `camera_set(olho, alvo, campoDeVisao)`, `light_ambient(cor)`, `light_directional(direcao, cor, intensidade)`, `draw_mesh(mesh_cube, posicao, rotacao, escala, cor)`. Consulte o modelo 3D para a ordem de desenho. |
| Controles | `button_check(btn_a)`, `button_check_pressed(btn_a)` e `button_check_released(btn_a)` consultam estado, início e fim do toque. `direction_x()` é positivo à direita e `direction_y()` é positivo para cima. Subtraia Y para mover para cima em 2D. |
| Botões | `btn_up`, `btn_down`, `btn_left`, `btn_right`, `btn_a`, `btn_b`, `btn_x`, `btn_y`, `btn_l2`, `btn_r2`, `btn_start` e `btn_select`. HOME pertence ao sistema. |
| Ritmo | `frame_rate(0)` deixa a apresentação livre. `frame_rate(45)` pede 45 quadros por segundo se os recursos permitirem. `frame_rate()` consulta o alvo. Multiplique velocidades por `delta_time`, em segundos. |
| Relógio e localização | `clock_date()`, `clock_time()`, `language()` e `region()`. Use `pt-BR` ou `en` para traduções. A região é independente e devolve `BR`, `US`, `PT` ou `GB`. Escolha um texto padrão quando faltar tradução. |
| Áudio | `audio_play_tone(440, 75)` toca 440 Hz por 75 ms. Para áudio posicional, chame `audio_listener(vec3(0,0,0), 0)` e `audio_play_at("assets/som.wav", vec3(3,0,0), 12, 0.8)`. A orientação é em radianos. A fonte usa posição, alcance e volume. |
| Saves | `save_set("pontos", 15)` grava no espaço do jogo. `save_get("pontos", 0)` recupera o valor ou usa o padrão na ausência de dados. |
| Memória | `ram_used()`, `ram_peak()` e `ram_limit()` devolvem bytes da arena do jogo. O limite é de 33.554.432 bytes. F3 mostra o monitor do console. |

## Orçamento e diagnóstico

A arena de 32 MiB inclui a pilha reservada do jogo, o bytecode carregado e as alocações C++ do runtime na partida, incluindo cabeçalhos e alinhamento dos blocos. Arrays dinâmicos podem exigir simultaneamente o bloco antigo e o novo ao crescer. Uma área livre fragmentada pode recusar um pedido mesmo com soma de bytes livres suficiente. Evite referências circulares e descarte estruturas sem uso.

O monitor mede o orçamento da arena. Operações internas da libc, o próprio kernel e recursos de áudio e gráficos no hospedeiro têm contabilidade separada. A cota de instalações é de 2048 MB decimais somados entre os jogos. O dispositivo aceita até 12 MiB de bytecode e 16 KiB de metadados por pacote. Os arquivos de mídia ocupam espaço na instalação mesmo quando ainda não estão em uso.
