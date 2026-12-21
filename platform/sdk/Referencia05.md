# Doo 0.5 · Referência prática

Comece por [Doo05.md](Doo05.md) para criar o projeto. A pasta contém main.doo e id.txt. O comando pack gera o instalável .dgame em .doodle. O .doobc é o bytecode interno. O .dsave transporta os dados de um slot.

## Código e dependências

Dentro de um objeto, declare parâmetros, tipos de retorno e valores padrão conforme necessário.

    function dobro(n: number = 1): number {
        return n * 2
    }

    function exemplo() {
        var [x, y] = [2, 3]
        var ganho = dobro(n: x)
        var ajustar = fn(v: number): number { return v + ganho }
        return ajustar(y)
    }

As anotações verificam valores em execução. Uma função anônima guarda uma cópia dos valores capturados. Alterações em listas e registros compartilhados permanecem visíveis. A instância dona precisa continuar viva. Use array_map, array_filter e array_reduce para percorrer listas com funções. Use attempt com uma função e uma limpeza opcional. Consulte ok e o campo value ou error do resultado. Use raise para sinalizar falha.

Um arquivo pode declarar uma interface antes do objeto. implements confere nomes e aridade. Enumere constantes com enum Estado {Parado, Correndo} no objeto. A expressão match (n) {1: 10, 2: 20, else: 0} seleciona um valor.

Guarde dependências locais em modules, cada uma declarando export object. Use nomes únicos. A CLI percorre subpastas e aceita import Nome as Apelido. Execute doo lock pasta para fixar os arquivos por SHA-256 em doo.lock.json. Versione esse arquivo. Quando editar intencionalmente um módulo, repita lock. O cache compara fontes, dependências, prefabs, compilador, modo e conteúdo do bytecode. Qualquer alteração em código recompila o projeto inteiro. build --release e pack removem a numeração de linhas. Prefira debug para investigar falhas.

## Consultas no terminal

    .\doo.cmd definition jogo\main.doo --line 8 --column 12
    .\doo.cmd references jogo\main.doo --line 8 --column 12
    .\doo.cmd signature jogo\main.doo --line 8 --column 12
    .\doo.cmd serve

Em serve envie um objeto JSON por linha e leia a resposta com o mesmo id. Use caminhos absolutos, linhas e colunas a partir de 1. Por exemplo

    {"id":1,"method":"complete","file":"C:/Jogos/Demo/main.doo","line":4,"column":7}

As consultas usam o código salvo. Nomes iguais em escopos distintos podem aparecer juntos. A resolução de membros é heurística. A CLI funciona sem editor próprio.

## Dados e tarefas

- json_encode e json_decode convertem dados simples. data_pack e data_unpack usam DD01, tamanho de 32 bits little-endian e JSON UTF-8. Evite referências circulares.
- buffer_new(bytes) cria armazenamento de bytes. buffer_write_u16(buffer, deslocamento, valor) e buffer_read_u16(buffer, deslocamento) operam a partir de zero em little-endian. Também há u8 e u32.
- set_new, set_add, set_has e set_remove trabalham com conjuntos. queue_take remove o primeiro elemento. array_sort ordena valores homogêneos.
- noise2(x, y, semente), quat_axis(eixo, radianos), quat_rotate(q, vetor) e mat4_mul(a, b) usam matrizes de 16 números por linhas quando aplicável.
- task_start inicia uma função cooperativa. Guarde o identificador para task_cancel. Chame yield_frame(), wait_seconds(segundos) ou wait_event(nome) diretamente no corpo da tarefa. signal(nome) libera esperas. Não há execução em outra CPU.

## Movimento e som

Use coordenadas XY para 2D e Y vertical no mundo 3D. Use uma unidade de mundo consistente e velocidades por segundo. Para um passo fixo, multiplique a velocidade pela duração do passo. Consulte physics_alpha para interpolar a apresentação.

- sweep_convex2(a, b, delta) recebe dois contornos convexos em ordem, cada um com 3 a 64 vec3 de Z zero. O primeiro se desloca por delta sem girar. Use delta zero para sobreposição. O ponto é um vértice de suporte, não uma média da superfície de contato.
- sweep_sphere(centro, raio, delta, outroCentro, outroRaio) move a primeira esfera contra a segunda. Para círculos, mantenha Z zero.
- Ambas retornam nil se livres ou um registro com time entre zero e um, normal, point e depth. Para parar no impacto, avance por delta multiplicado por time. As consultas não aplicam forças.
- music_stream("assets/faixa.wav", 1, true) usa WAV PCM estéreo de 16 bits, 48 kHz e cabeçalho simples de 44 bytes. music_fade(0, 2) reduz o ganho em dois segundos. music_stop() libera a reprodução. asset_read permite leituras de até 256 KiB por chamada.

## Depuração

No depurador, use b main.doo:11 if x > 10, p x, p local[0], bt, next, out e objects. Os dados de perfil incluem custo da física e da coleta, objetos, alocações e maior bloco livre. performance.json resume a sessão ao sair, considerando até um milhão de quadros. Observe fragmentação mesmo com memória total disponível. O orçamento do jogo continua em 32 MiB.

Leia também o [índice por unidade de código](API05.md).