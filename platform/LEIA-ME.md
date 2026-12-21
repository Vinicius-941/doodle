# Doodle 0.9.8a · Windows x64

A Loja abre direto no catálogo online. X sincroniza e B retorna à biblioteca.

## Arena online

Em Perfil use Start e vincule a conta no site. Abra Quadrado 0.6.0 e pressione Select. São necessários dois a quatro jogadores com contas distintas. Pegue cinco pontos brancos para vencer. B volta ao modo solo. Quem atualizar uma instalação existente pode precisar reinstalar Quadrado pela loja, pois a atualização conserva jogos anteriores. A versão anterior do emulador não tem as funções da arena. Para ver o ranking abra a Central Online, Biblioteca, Quadrado e consulte arena_wins. É preciso ativar a visibilidade em Conta para aparecer no ranking.


## Retomar uma partida

Abra HOME e aguarde o menu antes de fechar a janela. Ao iniciar novamente o mesmo jogo no mesmo perfil, o console tenta recuperar os objetos e campos Doo, inclusive vetores, listas, estruturas e referências compartilhadas. Continuar ou confirmar Sair do jogo descarta o ponto temporário. O carregamento consome o ponto uma vez. Mudanças no bytecode ou no save invalidam a retomada. O limite é 8 MiB serializados, com profundidade até 80 e espaço disponível na RAM do jogo. O modo watch e o depurador não restauram a cena. Continue salvando normalmente. Áudio, relógios, recursos nativos e estado interno de física não fazem parte da cena.

## Sincronização automática opcional

Requer o servidor local com API 0.2.0 deste pacote D. Atualize o código do servidor preservando a configuração e o banco existentes e reinicie o serviço. Vincule o perfil e envie ou baixe o save manualmente pela tela Progresso para estabelecer uma base por jogo. Na pasta do console execute `packages.exe cloud on profile` para ativar ou `packages.exe cloud off profile` para desativar no perfil atual.

Ao voltar à biblioteca, o console tenta enviar o save alterado em segundo plano. Se a cópia remota mudou, a API recusa a substituição. A próxima saída tenta novamente. Para resolver divergências, exporte uma cópia local antes de escolher Enviar ou Baixar manualmente. Ao iniciar o jogo com sincronização ativa, o console baixa uma atualização se a cópia local ainda corresponde à última base comum. Se ambas mudaram, a cópia local permanece ativa e o arquivo .sync.conflict sinaliza o conflito. O primeiro vínculo exige uma transferência manual.


Extraia a pasta inteira em um local com permissão de escrita. Abra **doodle.exe** e aguarde o Linux iniciar. A janela usa OpenGL. Em caso de falha, consulte failure.log, boot.log, qemu.log e console.log nessa pasta. Não execute a partir do visualizador de ZIP.

Use as setas para o direcional. Z, X, A e S correspondem a A, B, X e Y. Q e W são L2 e R2, Enter é Start, Backspace é Select e Esc é HOME. F3 alterna o monitor. Em Controles, troque posições com esquerda e direita. Segure HOME por 2,5 segundos no menu para recuperar o padrão.

O carrossel inclui Quadrado e Vale das Moedas, Configurações e Loja. Abra a loja com Z e instale DooCraft pela Loja online gratuita. S abre a ficha de um jogo. Para remover, pressione A na ficha e confirme. Saves ficam separados em saves/ e permanecem ao remover. Cada instalação extraída tem seus próprios dados. Não substitua a pasta de uma versão anterior.

Na edição D, abra um terminal na pasta do programa e execute .\doo.cmd help. O guia em sdk/LEIA-ME.md mostra como criar, compilar e depurar um projeto. Para transferir um pacote entre instalações, feche o console e copie ID.dgame para catalog/ no destino, mantendo o nome. Para atualizar um ID existente use install no SDK. Abra a loja para validar e instalar.

## Versões independentes

Consulte versions.json na raiz. Console indica a distribuição. Sistema, emulador, SDK, Doo, VM, compilador, motores, portal e API evoluem separadamente. O campo runtimeContract indica compatibilidade e não acompanha o número do console. Bytecode, dgame e dsave mantêm seus identificadores de formato. Cada jogo define versao no próprio info.txt. Use doo.cmd version na edição D.

## Comunidade na 0.8

O endereço padrão é https://omniconvert.tech/. O servidor continua hospedado no PC do projeto. Se você administra uma instância própria na mesma máquina, configure http://127.0.0.1:17808/ em shop/url.txt. Abra esse endereço e clique em Entrar / Cadastrar. Na edição D, web08/README.md explica como iniciar o serviço, habilitar moderação e administrar o banco. A edição U usa o servidor já ativo pelo endereço em shop/url.txt.

Entre na loja e pressione a tecla A para sincronizar. Start na loja online alterna a atualização automática durante as sincronizações de jogos instalados pela mesma fonte na 0.8.

Para vincular o perfil ativo, entre em Perfil e pressione Enter. No site, abra Vincular console e digite o código. Confirme com Z no console. Em Progresso, Enter envia e Backspace baixa o save do jogo selecionado, após confirmação. O servidor guarda uma cópia por jogo e conta.

## Modo offline e conectividade

Se o servidor 0.8 estiver desligado, **portal.exe** abre a versão estática sem contas. O endereço local é http://127.0.0.1:17806/ e o conteúdo fica em portal/. Para encerrar, execute `.\portal.exe stop` no PowerShell nesta pasta. Só uma cópia do portal atende por vez. Encerre a anterior antes de trocar de instalação. Cada edição inclui os três jogos públicos. A edição U também serve os jogos localmente.

Na Loja, pressione a tecla A do teclado (botão X do console) para sincronizar. O Doodle inicia o servidor local se necessário. O servidor continua ativo ao sair. O catálogo local funciona sem internet. A edição D tem ferramentas para criar pacotes e atualizar o índice. Veja shop/Loja.md.

**Configurações → Wi-Fi** exibe redes, intensidade e estado. Confirme uma rede conhecida para conectar ou a rede ativa para desconectar. A alteração afeta a conexão do PC. Para redes novas, use a lista de redes do Windows que se abre e informe a senha lá. Se o Windows bloquear a busca, confira a permissão de localização para aplicativos de desktop.

**Configurações → Bluetooth** procura dispositivos Bluetooth clássico. Confirme um dispositivo novo para solicitar o pareamento. Para gerenciar os já pareados ou usar Bluetooth LE, abra o painel do Windows pelo botão Y (tecla S). Pressione Start (Enter) na lista para escolher uma saída de áudio disponível nesta sessão. Fones Bluetooth precisam estar conectados no Windows. Controles compatíveis são detectados pelo SDL.

Nos dois menus, X do console (tecla A) atualiza a lista. O sistema utiliza os adaptadores e serviços do Windows. Os jogos não recebem acesso direto a eles. Nenhuma senha é armazenada no Doodle.

## Perfis e progresso

**Perfis locais.** Abra Perfil na barra inferior. Os quatro perfis antigos continuam disponíveis e você pode criar mais quatro. Vá até o cartão + para criar. Para editar, selecione um perfil e pressione o botão X do console (tecla A). Edite o nome com o direcional e Z. A tecla A apaga uma letra, S alterna maiúsculas, minúsculas e acentos, X termina a digitação. Use esquerda e direita para mudar o avatar e a cor. Confirme em Salvar e usar ou pressione Enter no editor. O nome admite 12 caracteres. Mudar o nome não altera a pasta nem o histórico. O último perfil usado volta na próxima inicialização.

**Transferir progresso.** Em Progresso, escolha o jogo. Q (L2) exporta o progresso ativo para transfer/ID.dsave. W (R2) importa esse arquivo para o perfil atual após confirmação. Para transferir entre perfis, exporte, mude de perfil, escolha o mesmo jogo e importe. Retire o arquivo da pasta após a transferência. Uma nova exportação não sobrescreve um arquivo existente. A CLI também usa o perfil ativo.

**Loja online.** A loja abre direto no catálogo online de omniconvert.tech. Consulte shop/Loja.md para conectar um endereço HTTPS ou preparar um catálogo com a edição D. A comunicação usa a rede do PC.

**Migrar da 0.5.** Feche o console e guarde uma cópia da pasta antiga. A opção Sistema da 0.5 pode instalar a 0.6 em paralelo com o ZIP e o SHA-256 da mesma edição. Também é possível extrair em outra pasta e, com as duas versões fechadas, copiar saves e screenshots da instalação anterior. O SDK e os pacotes de jogos continuam compatíveis com o formato 0.5.

## Tela inicial

Esquerda e direita percorrem as capas. Use baixo ou Start para entrar nos cinco atalhos. Navegue com esquerda e direita, confirme com Z e volte com X. As letras exibidas na tela correspondem aos botões do console. A tecla A aciona o botão X e a tecla S aciona Y.

- **Perfil** oferece Sol, Mel, Lua e Pingo. Até oito perfis compartilham as instalações. Sol usa os saves e capturas da instalação original. Cada um dos demais guarda preferências, progresso, favoritos, estatísticas e fotos em subpastas p1, p2 ou p3.
- **Progresso** usa esquerda e direita para trocar o jogo. Cima e baixo percorrem três slots e a cópia automática anterior. No teclado, Z copia o progresso ativo, A restaura a cópia e S arquiva um slot manual na pasta archive do perfil. Confirme cada operação. O jogo precisa ter gravado pelo menos uma vez para haver progresso. O gerenciador não cria um save do estado em RAM.
- **Galeria** reúne capturas PNG do perfil. Use Z para ampliar e X para voltar. F12 registra o quadro visível. Para capturar o jogo pausado, escolha Capturar tela no menu rápido.
- **Estatísticas** ordena jogos por tempo de uso. Mostra o tempo por jogo, total do perfil, número de sessões e duração da maior sessão. As sessões anteriores à atualização só contribuem com o tempo que já era registrado.
- **Sistema** oferece atualização offline e um caminho de recuperação após interrupção. Arquivos de progresso são gravados com cópia anterior. O carregador tenta a cópia caso haja falha de integridade. O gerenciador permite restaurar manualmente. O que ainda não foi salvo pode se perder.

### HOME e suspensão

Esc abre o menu rápido durante a partida. Use cima, baixo e Z para continuar, salvar uma captura do jogo, alternar o monitor, suspender em RAM ou sair. X ou Esc retorna à partida. Na tela suspensa, pressione um botão para voltar ao menu rápido. Mantenha o programa aberto. Fechar o emulador encerra a sessão. Em um loop de jogo sem resposta, segure Esc por mais de dois segundos para solicitar a interrupção da VM.

### Atualizar sem rede

1. Use uma distribuição Windows Doodle compatível e de origem confiável. A edição D precisa do pacote D. O atualizador exige um manifesto assinado para a edição correta.
2. Use Procurar para consultar o servidor ou coloque o pacote e seu manifesto em updates com os nomes Doodle.zip e Doodle.manifest. Reserve espaço para uma segunda instalação e feche outras instâncias.
3. Em Sistema, escolha Procurar ou Instalar e confirme. Aguarde a extração. A nova instalação fica em uma subpasta de updates indicada em installed.txt. Em caso de erro consulte updates/error.txt.
4. Feche a versão atual e abra o novo doodle.exe. A cópia leva os jogos instalados, os saves, as fotos e os diretórios de catálogo ausentes no novo pacote. Projetos do SDK ficam na pasta original. A pasta antiga permanece disponível para retorno. Os dados das duas cópias passam a evoluir separadamente.

## Biblioteca e desempenho

Na biblioteca, Select (Backspace) abre Recentes. Alterne com Favoritos usando esquerda ou direita. Y (S) abre a ficha. Pressione Y novamente para marcar ou desmarcar o favorito. A ficha mostra o tempo acumulado das sessões encerradas normalmente, incluindo carregamento e descontando a pausa do sistema.

F3 alterna o monitor. F4 ou Start + Select também abre o menu rápido.

O SDK inclui o comando profile e o guia sdk/Desempenho.md. A tecla F3 não limita a taxa de quadros. Os registros de desempenho só são gravados ao iniciar com --profile.

## Arquitetura e limites

QEMU emula um PC i686 com TCG e 64 MiB de RAM. Linux 6.12.11 Tiny Core recebe os primeiros 32 MiB incluindo kernel, módulos, initramfs e serviços. O programa /init do Doodle é o PID 1. Ele gerencia interface, preferências, relógio civil, biblioteca, ciclo dos jogos, entrada lógica e chamadas da VM. O kernel monta proc e sysfs e carrega os módulos VirtIO. Não há swap nem placa de rede na máquina.

Cada jogo Doo executa em processo filho. O mapa físico de 32 a 64 MiB é limpo no início da partida. A arena inclui a pilha reservada de 1 MiB, bytecode, objetos e buffers alocados com new durante a execução, inclusive comandos pendentes. A arena recusa alocações antes do excesso. O monitor mostra o pico e o uso da arena. O uso de Linux é aproximado por 32 MiB menos MemAvailable, incluindo reservas. RAM de jogo não corresponde a 32 MiB líquidos de objetos. Serviços da biblioteca C, processo e kernel usam a área do sistema. O isolamento se aplica à linguagem Doo e não permite carregar plugins nativos. Não é um confinamento para código nativo privilegiado.

O canal VirtIO serial passa comandos a dispositivos do emulador no Windows via TCP local. A GPU virtual renderiza em OpenGL a 640×360. Os três jogos antigos usam coordenadas 320×180 em escala dupla. A saída é proporcional. A memória de texturas, modelos, buffers de som e driver no PC não entra na arena. Não há cota de VRAM. O áudio estéreo usa pan e atenuação por distância. A frequência de apresentação dos jogos é livre, sujeita ao desempenho da CPU emulada, GPU e transferência. A API frame_rate permite escolher um alvo. O relógio monotônico independe do calendário.

O dispositivo de armazenamento mantém os arquivos em games/ com limite cumulativo de 2.048.000.000 bytes lógicos. Verifica tamanho e manifesto SHA-256, valida cópia temporária e recupera transações interrompidas. catalog/, saves/, sistema e preparação ficam separados. A atualização precisa de espaço temporário no Windows. O limite do bytecode individual é 12 MiB. O manifesto detecta corrupção e não certifica autoria. Cópias manuais no Windows podem ultrapassar a cota e bloquear novas partidas. A cota é aplicada pelo dispositivo, não pelo sistema de arquivos do PC.

As gravações usam temporário validado, substituição e cópia anterior .bak. Arquivos com erro de integridade são recuperados da cópia válida se existir. Mantenha um backup separado antes de mover uma instalação. A região e o idioma são independentes. O conteúdo de cada jogo depende das traduções oferecidas pelo autor.

Fontes, licenças e origem dos componentes ficam em font/, firmware/icons/, qemu/ e licenses/.

## Prévia local das etapas técnicas

Select abre a lista. Alterne com esquerda e direita para ver recentes, favoritos ou espaço ocupado por jogo. O monitor F3 inclui opcodes do quadro, texturas e vozes. A execução com --profile grava functions.tsv ao sair normalmente, com chamadas e instruções exclusivas por função. O custo de funções nativas não equivale à contagem de opcodes.

A Doo aceita valor ?? alternativa para usar a alternativa somente se valor for nil. save_batch recebe pares de chave e valor para uma gravação conjunta. save_indexed(prefixo, base) lê registros numéricos com a última edição por índice. O terceiro argumento grava um registro compactado como índice * base + valor. cpu_rate() e cpu_last_frame() informam taxa nominal e operações do quadro anterior. audio_environment(eco, doppler) aceita eco de 0 a 1 e fator Doppler de 0 a 2.

Parâmetros experimentais sem benchmark, não equivalentes a hardware físico. 24 milhões de opcodes/s com controle em blocos, 32 MiB de texturas de jogo contabilizadas como RGBA, 2048 px por eixo, 524288 triângulos e 32768 chamadas 3D por quadro, 16384 sprites, 32 vozes e 16 MiB de amostras simultâneas. Não há teto global de FPS. Drivers, modelos, buffers temporários, fontes e streaming não entram nesses limites de texturas e amostras. Mantidos 32 MiB de RAM para jogos, 32 MiB para Linux e 2048 MB instaláveis.

Inclui atlas em lote, comandos compactos de voxels, colisão de caixas orientadas, consulta aproximada de terreno e DooCraft 0.6.0. Antes de migrar, guarde uma cópia dos saves. Compilação sem testes de execução. Não é o aceite completo das etapas do roadmap.
