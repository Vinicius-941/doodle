# Doo • serviços online 0.9.8

No perfil ativo use Start para vincular sua conta. Y no perfil abre a Central. Use esquerda e direita para alternar entre amigos, conquistas, avisos e conflitos. X ativa ou desativa a sincronização de saves. Estabeleça a primeira cópia manual em Progresso.

O emulador escolhe o servidor em shop/url.txt e vincula as operações ao ID do jogo em execução. O jogo não recebe o token. Os recursos de rede exigem um perfil vinculado e o SDK 0.6.2. O ID deve existir no catálogo para registrar conquistas e pontos.

## Ciclo típico

Chame online_connect() uma vez, no evento de criação. O retorno indica que a conexão começou. No evento de atualização consulte online_connected() antes de entrar em uma sala. Nova tentativa após uma queda exige chamar online_connect() de novo. O intervalo mínimo é de três segundos. Use room_join(codigo) para voltar a uma sala que ainda existe.

- online_username() retorna o nome da conta ou texto vazio.
- room_create() cria uma sala privada para até quatro participantes.
- room_id() retorna o código após a confirmação.
- room_list() solicita as salas públicas do jogo.
- room_match() procura sala pública com lugar ou abre outra.
- room_join("codigo") e room_leave() entram e saem da sala.
- network_send("posicao", "12,50") envia texto. Use canal de até 64 bytes e conteúdo de até 1024 bytes, sem quebras de linha nem tabulação. Espere ao menos 30 ms entre envios. Um retorno falso significa que a solicitação não entrou na fila.
- network_receive() consome uma mensagem da fila de 64 eventos ou devolve texto vazio. Os eventos de sala são texto JSON com type igual a ready, room, list, data, left, pong ou error. Em data, from identifica o remetente, data.channel e data.value contêm a mensagem. Trate mensagens como dados externos.
- network_ping() solicita uma medição. network_latency() devolve o tempo de ida e volta em ms ou -1 antes da resposta.
- achievement_unlock("inicio") completa a meta cadastrada no Estúdio. achievement_progress("moedas", 50) envia progresso acumulado, nunca um incremento.
- leaderboard_submit("pontos", 123) grava o melhor valor inteiro não negativo. leaderboard_read("pontos") solicita a tabela. Só aparecem perfis com visibilidade ativada.
- Eventos de resultado usam sent, ranking ou error seguidos por uma tabulação e o conteúdo. As solicitações são assíncronas. O jogo deve distinguir enfileirar de confirmar. Pontos e conquistas aceitos pelo processo auxiliar que falharem no envio ficam na pasta local do vínculo e são tentados na conexão seguinte. Não há fila de eventos gerados antes da primeira conexão.

## Arena do Quadrado 0.6.0

Select alterna do modo local para a busca pública. B volta ao modo local. Dois a quatro perfis vinculados disputam cinco pontos, com uma nova rodada após quatro segundos. Ao perder a conexão o jogo tenta recuperar a vaga por até 30 segundos. O servidor mantém a sala em RAM e publica posições 20 vezes por segundo. O cliente envia somente uma sequência e a máscara direcional. O placar arena_wins aceita gravação apenas do servidor. A API arena_state() oferece os valores numéricos do último quadro, na ordem jogador, participantes, alvo X e Y, vencedor e quatro trincas de posição X, Y e pontos. O jogo incluído na instalação atualizada pode ser baixado novamente na Loja se você tiver a versão antiga.

O servidor autentica participantes e controla a sala. A validação das regras de partida, interpolação e resolução de divergências de estado dependem do jogo. Não use o ranking como competição com prêmio.
