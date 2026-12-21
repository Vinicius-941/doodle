# Ecossistema Doodle: plano unificado

Este documento junta o estado observado no repositório com uma proposta de evolução. **“Atual”** descreve o código e a documentação existentes nesta cópia; **“Proposto”** registra a direção desejada, ainda sujeita a implementação e medição. O foco é separar o Windows aos poucos e preparar o mesmo ecossistema para um portátil. Não escolhe peças nem define uma lista de hardware.

## Visão do produto

O Doodle é um console de jogos pequenos, com identidade visual própria, um sistema simples de usar e ferramentas para criar, testar e distribuir jogos grátis. O mesmo jogo deve funcionar no emulador Windows e, no futuro, no portátil. O catálogo local funciona antes de qualquer serviço de rede; loja conectada e sincronização são camadas opcionais posteriores.

## O que já existe

| Área | Implementação observada | Limite atual ou diferença para a proposta |
|---|---|---|
| Compilador e VM | `doo-compiler/` compila a linguagem Doo em bytecode; `vm-runtime/` executa objetos, funções e ciclo de vida. Os alvos `doo` e `sdk` no CMake compilam sem APIs Win32. O alvo opcional `doodle-linux` usa SDL2/OpenGL e a mesma VM. | A propriedade e carga de VM/cena e algumas natives específicas ainda ficam nos adaptadores de host; a separação do Windows segue incremental. |
| Ciclo de jogo | `engine/runtime_lifecycle.h` compartilha política firmware/jogo, pedidos de transição, ordem das etapas do quadro e ponto de orçamento. Windows, headless e Linux usam esse coordenador; o host SDL carrega firmware e os três jogos reais. | A carga de VM/cena e callbacks de cada plataforma ainda pertencem ao host; o coordenador não substitui todo o runtime. |
| Permissões | Compilador e carregador de bytecode restringem `system_*` e instalação/remoção da loja ao firmware privilegiado. | Não há ainda um modelo geral de permissões por capacidade para cada jogo. |
| Saves | O binding compartilhado resolve o contexto ativo em cada chamada e grava saves por namespace de firmware/jogo. Linux usa `engine/file_saves.h`, que enquadra saves multilinha por comprimento e lê o formato antigo; Windows conserva `saves/<id>.sav`. | Não há sincronização de saves. |
| Vídeo | A tela lógica tem 320 × 180. Draw-clear, retângulo, gradiente, texto e sprite passam por comandos compartilhados; Windows e SDL2/OpenGL os desenham. O host Linux também executa primitivas 3D e modelos OBJ/MTL usados por `test-3d` e DooCraft. | Shaders personalizados e APIs 3D fora desses jogos ainda não estão reproduzidos no host Linux. `info.txt` permite ritmo escolhido pelo jogo; a validação final de apresentação depende da CI Mesa/Xvfb. |
| Controles | D-pad, ações digitais e nomes semânticos de botões são compartilhados. Windows mantém teclado/XInput; o host SDL mapeia teclado para navegação, ações, HOME e nomes de tecla na tela de controles. | O host SDL ainda não oferece mapeamento de controle físico; no portátil serão usados D-pad, Start, Select e quatro ações, sem depender de analógicos. |
| Áudio | Bindings compartilhados representam tons, WAV, loop, parada, volume e eventos de fonte espacial. XAudio2 e o mixer SDL2 oferecem reprodução estéreo com atenuação/pan horizontal. | Não há HRTF, pistas de elevação nem integração específica com fones Bluetooth. Dispositivos físicos não são cobertos pelo smoke de CI. |
| Sistema | O firmware Doo mostra um menu inspirado no XMB, com Configurações, Jogos e Loja; há telas de configurações, detalhes e controles. Doodle é a marca do boot/menu, e novas instalações começam com tema amarelo/preto; os temas anteriores continuam disponíveis. Windows e Linux fornecem o contrato para os fluxos exercitados. | Serviços opcionais e algumas natives ainda variam por host. |
| Loja | Windows e Linux leem catálogo local validado e instalam por staging. A loja empacotada funciona sem conexão; o adaptador Windows também permite `file:///` e HTTP configurável. O host SDL usa catálogo local explícito. | Busca HTTP e sincronização permanecem fora do host Linux. Não há serviço público nem conta; os jogos do catálogo são gratuitos. |
| Entrega e ferramentas | Além de `doo-tool --check/--build` offline, `doodle --debug`, `doodle-headless` e o host SDL2/OpenGL, existe o primeiro kit offline Doodle Studio para Windows. Ele cria/abre projetos 2D/3D, edita e salva `.doo`, mostra diagnósticos de compilação, executa uma cópia isolada no host e gera ZIP de jogo. O depurador pausa e inspeciona a VM real via terminal. O empacotador inclui runtime DLLs transitivas; os guias estão em PT-BR. | Editor sem realce/autocomplete e depurador sem interface gráfica; pacote Windows usa PowerShell/Windows Forms do próprio Windows. Medição da VM é estimativa e recursos são separados pelo tamanho em disco, não por consumo de RAM carregado. Sem publicação ou conta online. |
| Tempo | `delta_time` e `delta_time_real` usam relógio monotônico. Windows usa fuso local; as configurações Linux aceitam hora manual e offset UTC fixo sem interferir no delta monotônico. | Offsets fixos não aplicam DST/regras de regiões. O modo manual reinicia do valor salvo quando o console é reiniciado. |

## Arquitetura proposta

```text
                    ┌─────────────────────────────────────┐
                    │ Sistema Doodle (firmware Doo)       │
                    │ visual atual + Configurações,       │
                    │ Biblioteca, Loja e gestão de saves   │
                    └──────────────────┬──────────────────┘
                                       │ serviços autorizados
              ┌────────────────────────┴────────────────────────┐
              │              Núcleo compartilhado                │
              │ VM Doo · ciclo de jogo · permissões · saves      │
              │ APIs de vídeo, entrada, áudio, tempo e arquivos  │
              └────────────────────────┬────────────────────────┘
                                       │ contrato estável
                    ┌──────────────────┴──────────────────┐
                    │ Interface de hardware/plataforma    │
                    └──────────────────┬──────────────────┘
                          ┌─────────────┴─────────────┐
                          │                           │
                 Emulador Windows             Portátil futuro
                 PC + catálogo local          outro host, sem mudar
                 e loja conectada opcional    as APIs dos jogos
```

O **núcleo compartilhado** roda a VM, inicia e encerra jogos, aplica as permissões e direciona cada jogo ao seu próprio save. Ele não deve chamar diretamente OpenGL, XAudio2, XInput, WinHTTP ou APIs específicas do portátil. A **interface de hardware** traduz o contrato comum para a plataforma ativa: imagem, botões, áudio, arquivos e relógios. O emulador Windows implementa uma ponta; o portátil implementará outra.

O **sistema** continua sendo o firmware Doo e conserva a linguagem visual atual do menu. A evolução organiza a experiência em Configurações, Biblioteca de jogos, Loja e gestão do console/saves, mantendo tema, navegação e telas de aplicativo familiares. O firmware pede operações privilegiadas ao núcleo; jogos comuns não recebem essas permissões.

As ferramentas formam uma cadeia só: **compilador Doo** transforma código em jogo; **SDK** fornece APIs, exemplos e componentes; **depurador** mostra erros, estado e orçamento de execução; **empacotador** produz um pacote instalável. O SDK não inclui serviços online. Publicar, descobrir e baixar jogos são funções do sistema/loja, separadas da criação e execução local.

## Contrato de jogo e experiência

| Tema | Direção proposta |
|---|---|
| Imagem | Resolução lógica fixa de **320 × 180**, ampliada pelo host. Jogos 2D de pixel art e 3D low-poly com aparência da era PS1/N64 são estilos de referência, não obrigação de gênero. |
| Memória | O host já estima o estado vivo da VM de cada jogo e congela a execução quando passa de **16 MiB**, sem somar cache compartilhado de mídia ou sistema. Essa conta é aproximada e pós-callback; heap do processo, bytecode, temporários e GPU ficam fora. O teto final deve ser confirmado com jogos representativos. |
| Quadros | Sem teto global de FPS: cada desenvolvedor pode escolher um ritmo, por exemplo 30 ou 60 FPS, ou deixar a execução livre. O host pode reportar a cadência e o tempo de quadro, mas não impõe um máximo geral. A API por jogo já está integrada ao adaptador Windows, sem alterar a semântica de `delta_time` para jogos antigos sem metadado. |
| Controles | D-pad digital, Start, Select e quatro botões de ação. Os nomes A/B/X/Y são provisórios até definir o portátil. Jogos não podem exigir analógicos. HOME continua reservado ao sistema para sair do jogo e voltar à Biblioteca. |
| Áudio | Saída estéreo com posicionamento espacial 3D percebido em fones Bluetooth compatíveis. O contrato deve degradar de modo claro para alto-falantes estéreo ou fones sem recursos espaciais. |
| Tempo | Relógio monotônico para `delta_time`, animação e gameplay: ele avança durante a sessão e não muda quando o usuário corrige o calendário. Relógio de parede para data/hora fica separado, com configuração manual e fuso definidos pelo sistema. O jogo deve saber qual fonte consultou; mudança de calendário não pode saltar o tempo de jogo. |
| Armazenamento | Memória interna com espaço para vários jogos e saves separados. Não definir tamanho fixo de instalação antes de medir um conjunto de jogos prontos. Cartuchos físicos são uma possibilidade futura, não requisito para o primeiro sistema. |
| Distribuição | Compilar, publicar e baixar jogos sem custo. A publicação pode começar com arquivos estáticos e catálogo copiável/local; serviço central e sincronização entram depois. Wi-Fi 6 é uma capacidade desejada para loja conectada e eventual sincronização, sem ser necessária para iniciar o emulador ou usar o SDK offline. |

## Plano de evolução e marcos verificáveis

Os marcos são observáveis no repositório, no emulador ou em pacotes de demonstração. As medições de desempenho e memória devem usar jogos concluídos, não apenas cenas vazias.

| Marco | Trabalho | Como verificar |
|---|---|---|
| 0. Base atual | Registrar a arquitetura existente e os pontos dependentes de Windows. | README, CMake, fontes e manual descrevem o mesmo fluxo; compilação, `--check` e CTest passam no Windows. |
| 1. Primeira fronteira portátil | Extrair relógio de quadro, estado digital, pacing, relógio civil e contratos de sessão/saves para C++ sem APIs Win32; provar cada parte com testes determinísticos. | Os testes simulam timestamps, entradas, ritmo, offset, transições e isolamento de saves. Sem metadado de FPS, o comportamento antigo continua. |
| 2. Núcleo explícito | Definir interface de host para vídeo, entrada, áudio, arquivos, rede e tempo. Separar ciclo VM/jogo, política de permissões e acesso a saves do processo Windows. | Núcleo compila sem headers/APIs Win32; teste de host falso inicia e encerra jogo, bloqueia chamadas privilegiadas e isola saves de dois jogos. |
| 3. Emulador Windows como adaptador | Reorganizar o simulador para implementar a interface e manter firmware/menu, loja atual e controles existentes. | Rodar os jogos atuais e comparar telas, entrada, áudio, saves, loja e instalação; falhas e FPS continuam visíveis. |
| 4. API do jogo estável | Documentar resolução, entrada digital, API 2D/3D, áudio espacial degradável, tempo e limites de memória. Atualizar compilador, prefabs e exemplos conforme as decisões forem aprovadas. | Jogos exemplo compilam e rodam em um host de teste e no emulador; testes verificam limites e permissões. |
| 5. Catálogo local e pacote | Catálogo estático gratuito, leitura local pela Loja visual e instalador de pasta no pacote Windows. | ZIP extraído passa `--check`; teste desconectado lista/instala jogo, valida staging e recusa sobrescrita e caminho inseguro. |
| 6. Loja e sincronização opcional | Conectar catálogo remoto e transferência de saves como recursos que o usuário pode ativar. | Uso offline continua funcional; loja pode atualizar e baixar jogos sem bloquear o menu; sincronização resolve conflito com regra explícita. |
| 7. Portátil de referência | Implementar um segundo adaptador de plataforma quando existir alvo de protótipo, sem escolher peças neste plano. Medir memória por jogo, sistema e mídia com jogos completos. | Os mesmos pacotes e saves de teste rodam nos dois hosts; relatório mostra compatibilidade, FPS e picos de memória. |
| 8. Decisão de capacidade | Definir limites de instalação, mídia e reserva do sistema usando medições dos jogos finalizados e o escopo do protótipo. | Documento de orçamento baseado em medições reproduzíveis e aprovado antes de fixar os tetos. |

## Passos implementados nesta branch

- `sdk/frame_clock.h` calcula o delta com `std::chrono::steady_clock`, fora do loop Win32. Jogos sem metadado conservam o cap legado de 0,1 s; jogos que escolhem ritmo recebem o intervalo medido completo. `delta_time` continua ligado ao relógio monotônico.
- `sdk/input.h` guarda estado de botão pressionado e recém-pressionado em código portátil. O simulador continua mapeando teclado/XInput e preserva os índices e nomes A/B/X/Y; aliases `btn_action_1` a `btn_action_4` dão nomes lógicos novos. Analógicos permanecem opcionais do host legado.
- `engine/` define contexto firmware/jogo, transições, ordem portátil do quadro, serviços e uma porta de saves por programa. O simulador Windows usa o coordenador compartilhado, e seus bindings de saves/input/relógio consultam o contexto da VM em cada chamada. O save segue no formato de arquivo existente. Testes verificam privilégio, rollback de falha de transição e isolamento de saves.
- `headless_host_test` executa a VM Doo sem janela nem rede: inicia firmware de teste, abre jogo, grava save por jogo, retorna ao firmware, reinicia e confere persistência e isolamento. É um host de contrato com programas mínimos de teste; ainda não carrega o firmware visual real.
- `real_source_host_test` é a mesma execução automatizada que `doodle-headless`: compila `firmware/` e `games/quadrado/` do repositório, injeta serviços headless e verifica transições, saves, input, desenho lógico e áudio por bindings. Não oferece renderização visual nem dispositivos físicos.
- `doodle-headless --root . --frames 240 --trace` executa fontes e assets reais numa VM: firmware e XMB lançam Quadrado pelo binding `system_launch`, o host injeta HOME, devolve ao firmware e roda mais quadros. O trace Windows confirmou 1 pedido de lançamento, 1 retorno, saves nos dois namespaces, 463 leituras de recursos, 36.345 comandos lógicos de desenho, 491 flushes e 5 eventos de áudio. Os adapters são determinísticos e sem dispositivos físicos; o executável não é uma experiência visual de usuário final.
- `engine/platform_services.h` define contratos C++ sem dependência de SO para recursos, saves, input, display lógico, áudio, relógio, rede e assinaturas. `DirectoryResources` monta pastas com bloqueio de traversal e symlinks. Bindings sob `engine/` ligam saves por programa, botões digitais, relógio, escala de simulação, transições privilegiadas e desenho 2D/texto à VM; tons, reprodução/loop/parada, volume e eventos de fonte espacial usam contratos compartilhados. Windows e SDL2/Linux conectam esses contratos aos seus próprios backends. Loja HTTP, shaders personalizados, APIs 3D completas e integração de dispositivos ainda são específicos de host ou estão incompletos.
- `simulator/linux_main.cpp` implementa o primeiro host gráfico além do Windows com janela SDL2/OpenGL, entrada de teclado, imagens/texto, primitivas 3D, malhas OBJ/MTL, terreno e passo de física. Ele carrega firmware e os três jogos na mesma VM real; usa saves persistentes por contexto, consulta de save bruto permitida pelo contexto, relógio configurável e áudio estéreo SDL com atenuação e pan posicional. O ciclo também avança alarmes conforme a escala de simulação e aplica a estimativa de orçamento do jogo depois dos callbacks, como no Windows. Helpers de carga e compatibilidade estão em `simulator/source_host_support.h`, sem incluir arquivos de `tests/`. O ritmo de apresentação não impõe cap global.
- `engine/file_saves.h` separa o adaptador de arquivo portátil dos hosts e enquadra valores por tamanho para preservar saves multilinha. `file_saves_test` verifica gravação/recarga de firmware e jogo, isolamento, remoção e leitura do formato Linux legado.
- O host Linux lê catálogo local pelo serviço compartilhado `LocalCatalog`, que centraliza atualização, busca, detecção de instalação, tamanho em disco, instalação por staging e remoção gerenciada. A CI gera um pacote temporário `quadrado-demo`, abre a Loja Doo, instala o pacote, compila suas fontes e testa seu lançamento e retorno ao firmware sem rede. A execução visual automatizada usa Xvfb e Mesa de software; ainda não valida controladores, placas gráficas ou fones físicos.
- `engine/directory_resources.h` implementa leitura/listagem de recursos para uma pasta montada sem chamadas de SO; rejeita caminhos absolutos, `..`, separadores invertidos e componentes symlink. O teste symlink é condicional a o host permitir criá-lo.
- `sdk/local_file.h` agora interpreta URI local de forma portátil para caminhos POSIX e Windows, valida escapes e rejeita autoridades remotas; o adaptador de loja Windows usa essa implementação comum.
- `engine/local_catalog.h/.cpp` lê o formato de catálogo atual, valida IDs/caminhos/tamanhos e instala arquivos locais por staging sem sobrescrever instalações. O Windows já compartilha esse formato, validação e instalador; o Linux agora também usa `LocalCatalog` para atualizar a lista offline, buscar jogos, detectar instalações, medir tamanho em disco e remover pacotes gerenciados. O Windows preserva a exigência de assinatura quando existe chave da loja e mantém a busca HTTP no adaptador. `scripts/catalogo-local.ps1` também funciona offline e o SDK segue sem rede.
- `engine/installed_games.h` centraliza a descoberta de jogos executáveis por fonte ou bytecode nos dois simuladores; exclui pastas sem programa, nomes inválidos e diretórios `.parcial`. Um teste cobre essa regra e a prioridade do Quadrado no menu Linux.
- `doo-tool --check <raiz>` compila firmware e jogos sem a janela; `doo-tool --build <pasta> <saida.doobc> [raiz]` produz bytecode distribuível, valida-o ao recarregar e grava por arquivo temporário. O executável usa uma lista explícita de natives, rejeita chamadas desconhecidas e chamadas privilegiadas em jogos.
- O empacotador copia `store-backend/loja` para `catalogo/`. `store_default_url()` seleciona primeiro o catálogo empacotado, depois o de desenvolvimento; se não encontrar nenhum, usa o endereço HTTP configurado. A loja de fábrica funciona sem servidor.
- `info.txt` aceita `fps:0` para ritmo livre ou qualquer inteiro positivo para o alvo escolhido pelo desenvolvedor. O adaptador Windows desliga o vsync para esse jogo e usa pacing monotônico; a física recebe o intervalo medido completo. Sem metadado, conserva a política antiga. Não existe teto global de FPS.
- Configurações > Relógio aplica offset UTC fixo e hora do sistema ou manual. Em modo manual, a hora avança pelo relógio monotônico. A configuração é salva no save do sistema; offsets fixos não implementam regras regionais nem horário de verão.
- `MemoryLedger` mantém mídia compartilhada em `sistema/mídia`, separada da estimativa de estado mutável do jogo. `vm-runtime/vm_memory.h` percorre instâncias, arrays, structs e strings alcançáveis na cena ativa, evita contar referências compartilhadas duas vezes e aplica o alvo de 16 MiB após os callbacks de cada quadro; ultrapassar o alvo congela o jogo com diagnóstico e permite retornar ao firmware. É medição aproximada após alocação, pois a VM ainda usa o allocator do host; não inclui bytecode, driver, memória do Windows nem mídia compartilhada.
- `doodle --debug` pausa antes da primeira instrução da VM e oferece `continue`, `step` por opcode, `inspect`, breakpoint por arquivo/linha e `quit`. O modelo e os comandos de depuração têm teste portátil; o prompt CLI atual está integrado ao executável Windows e usa snapshots de valores VM.

## Host SDL multiplataforma

- O alvo padrão `doodle` compila a mesma fonte SDL2/OpenGL (`simulator/linux_main.cpp` e serviços SDL) no Windows e Linux. O adaptador anterior `simulator/main.cpp`, que usa Win32/XInput/WinHTTP/BCrypt, só entra no build se `DOODLE_BUILD_LEGACY_WINDOWS_HOST=ON`; não é exigido pelo executável do console.
- O host SDL integra teclado e até dois controles SDL compatíveis com D-pad digital, quatro ações, ombros, Start, Back/Select e Guide/Home; áudio estéreo posicional; janela e tela cheia; relógio civil manual ou do sistema com offset UTC fixo; persistência por jogo; tela de firmware e ciclo jogo/retorno; atualização e instalação do catálogo local ou HTTP(S), incluindo verificação ECDSA P-256 quando há chave pública.
- A renderização SDL inclui shaders `padrao` e `ps1`, carrega shaders `.vert/.frag` do jogo e preserva iluminação, textura e uniforme de tempo. Quando o contexto OpenGL não oferece a API de shader, o host mantém caminho de iluminação fixa para shaders embutidos; shaders personalizados exigem GLSL compatível.
- `scripts/empacotar.ps1` reúne o executável Windows e DLLs de runtime; `scripts/empacotar-linux.sh` reúne executável Linux e estrutura de dados. A matriz CI constrói Release nos dois sistemas, executa testes e o fluxo de smoke com fontes reais, firmware, três jogos, loja local e instalação. O pacote Linux usa bibliotecas SDL/OpenGL/cURL/OpenSSL do sistema e declara dependências no LEIAME; não é um bundle universal de bibliotecas.
- A independência do código Win32 no caminho de produção é estrutural: o alvo SDL não lista `main.cpp`, `net.cpp` nem `assinatura.cpp`, e o adaptador Win32 fica opt-in. A compatibilidade visual e funcional do SDL com cada driver e dispositivo físico requer execução nos equipamentos correspondentes.
 - `AudioSource` acompanha posição 3D do objeto, atenua por distância e distribui o som entre os dois canais estéreo conforme o lado da câmera. A matemática de pan está num helper portátil e tem teste; não há pistas de elevação nem HRTF.

Esses recortes estabelecem interfaces e fluxos compartilhados, mas ainda não formam um núcleo completo independente. A VM e o ciclo lógico já compilam fora do host Windows; a carga completa de programa e grande parte das natives e backends ainda pertencem ao simulador Windows.

## Pendências de implementação e medição

- O relógio configurável está integrado ao firmware, mas usa offset fixo; falta suporte a zonas regionais com regras de horário de verão e testes de transições DST.
- A medição do jogo é uma estimativa de estado vivo e roda após callbacks por quadro; sem allocator próprio na VM, não é uma guarda no instante da alocação e pode deixar temporários transitórios fora da amostra. A mídia segue global por cache, separada do jogo. Driver gráfico e alocações do Windows continuam fora da medição.
- O áudio espacial atual usa pan estéreo horizontal e atenuação por distância. HRTF e integração específica de fones Bluetooth ainda não existem.
- O Doodle Studio é um primeiro protótipo funcional offline, não uma IDE completa: editor simples sem realce/autocomplete, diagnósticos do compilador e botão para execução isolada. O depurador integrado pausa, define/remove breakpoint por arquivo/linha e inspeciona campos, locais e pilha via terminal; faltam janela visual de inspeção e recursos avançados de IDE.
- O núcleo ainda não é uma biblioteca completa independente: serviços nativos e renderização/áudio permanecem no simulador Windows.
- O host SDL usa a mesma implementação de produção nos builds Windows e Linux; o host Win32 antigo permanece opcional para comparação. Ainda faltam validação manual de controles/dispositivos e confirmação da paridade de drivers gráficos em máquinas físicas.
- Os contratos e a VM são portáteis; inicialização de janela, eventos, renderização e áudio ficam no adaptador SDL multiplataforma. Isso remove Win32 do caminho padrão do console, embora o código legado continue na árvore para build opt-in.

## Fora do escopo deste plano

- Escolher processador, tela, bateria, rádio, memória física, conectores ou fornecedores.
- Fixar teto de armazenamento ou mídia antes de medir jogos completos.
- Fazer o SDK depender de rede, conta, loja ou sincronização.
- Exigir analógicos para navegar ou jogar.
- Trocar o visual do firmware atual antes de haver protótipo e motivo validado.
- Afirmar que a Loja procura automaticamente pastas locais: nesta branch o usuário informa uma URI `file:///...` nas Configurações.
- Afirmar que HRTF, host visual portátil ou medição exata do processo já estão implementados. A medição por jogo é uma estimativa pós-callback do estado VM; o teste `headless_host_test` usa programas mínimos, enquanto `doodle-headless` percorre fontes reais do firmware e de Quadrado com serviços sem dispositivos.
