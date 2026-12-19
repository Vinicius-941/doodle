# Doodle 0.5 · Build local para Windows x64

Extraia a pasta inteira em um local com permissão de escrita. Abra **doodle.exe** e aguarde o Linux iniciar. A janela usa OpenGL. Em caso de falha, consulte failure.log, boot.log, qemu.log e console.log nessa pasta. Não execute a partir do visualizador de ZIP.

Use as setas para o direcional. Z, X, A e S correspondem a A, B, X e Y. Q e W são L2 e R2, Enter é Start, Backspace é Select e Esc é HOME. F3 alterna o monitor. Em Controles, troque posições com esquerda e direita. Segure HOME por 2,5 segundos no menu para recuperar o padrão.

O carrossel inclui Quadrado e Vale das Moedas, Configurações e Loja. Abra a loja com Z e instale DooCraft pelo catálogo local gratuito. S abre a ficha de um jogo. Para remover, pressione A na ficha e confirme. Saves ficam separados em saves/ e permanecem ao remover. Cada instalação extraída tem seus próprios dados. Não substitua a pasta de uma versão anterior.

Na edição D, abra um terminal na pasta do programa e execute .\doo.cmd help. O guia em sdk/LEIA-ME.md mostra como criar, compilar e depurar um projeto. Para transferir um pacote entre instalações, feche o console e copie ID.dgame para catalog/ no destino, mantendo o nome. Para atualizar um ID existente use install no SDK. Abra a loja para validar e instalar.

## Nova tela inicial

Esquerda e direita percorrem as capas. Use baixo ou Start para entrar nos cinco atalhos. Navegue com esquerda e direita, confirme com Z e volte com X. As letras exibidas na tela correspondem aos botões do console. A tecla A aciona o botão X e a tecla S aciona Y.

- **Perfil** oferece Sol, Mel, Lua e Pingo. As instalações são compartilhadas. Sol usa os saves e capturas da instalação original. Cada um dos demais guarda preferências, progresso, favoritos, estatísticas e fotos em subpastas p1, p2 ou p3.
- **Progresso** usa esquerda e direita para trocar o jogo. Cima e baixo percorrem três slots e a cópia automática anterior. No teclado, Z copia o progresso ativo, A restaura a cópia e S arquiva um slot manual na pasta archive do perfil. Confirme cada operação. O jogo precisa ter gravado pelo menos uma vez para haver progresso. O gerenciador não cria um save do estado em RAM.
- **Galeria** reúne capturas PNG do perfil. Use Z para ampliar e X para voltar. F12 registra o quadro visível. Para capturar o jogo pausado, escolha Capturar tela no menu rápido.
- **Estatísticas** ordena jogos por tempo de uso. Mostra o tempo por jogo, total do perfil, número de sessões e duração da maior sessão. As sessões anteriores à atualização só contribuem com o tempo que já era registrado.
- **Sistema** oferece atualização offline e um caminho de recuperação após interrupção. Arquivos de progresso são gravados com cópia anterior. O carregador tenta a cópia caso haja falha de integridade. O gerenciador permite restaurar manualmente. O que ainda não foi salvo pode se perder.

### HOME e suspensão

Esc abre o menu rápido durante a partida. Use cima, baixo e Z para continuar, salvar uma captura do jogo, alternar o monitor, suspender em RAM ou sair. X ou Esc retorna à partida. Na tela suspensa, pressione um botão para voltar ao menu rápido. Mantenha o programa aberto. Fechar o emulador encerra a sessão. Em um loop de jogo sem resposta, segure Esc por mais de dois segundos para solicitar a interrupção da VM.

### Atualizar sem rede

1. Use uma distribuição Windows Doodle compatível e de origem confiável. A edição D precisa do pacote D. Confira a procedência separadamente. O hash detecta corrupção e não autentica o autor.
2. Coloque o ZIP e o arquivo de texto com o SHA-256 hexadecimal na pasta updates, com os nomes Doodle.zip e Doodle.sha256. Reserve espaço para uma segunda instalação e feche outras instâncias.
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
