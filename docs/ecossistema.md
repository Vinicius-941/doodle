# Ecossistema Doodle: plano unificado

Este documento junta o estado observado no repositório com uma proposta de evolução. **“Atual”** descreve o código e a documentação existentes nesta cópia; **“Proposto”** registra a direção desejada, ainda sujeita a implementação e medição. O foco é separar o Windows aos poucos e preparar o mesmo ecossistema para um portátil. Não escolhe peças nem define uma lista de hardware.

## Visão do produto

O Doodle é um console de jogos pequenos, com identidade visual própria, um sistema simples de usar e ferramentas para criar, testar e distribuir jogos grátis. O mesmo jogo deve funcionar no emulador Windows e, no futuro, no portátil. O catálogo local funciona antes de qualquer serviço de rede; loja conectada e sincronização são camadas opcionais posteriores.

## O que já existe

| Área | Implementação observada | Limite atual ou diferença para a proposta |
|---|---|---|
| Compilador e VM | `doo-compiler/` compila a linguagem Doo em bytecode; `vm-runtime/` executa objetos, funções e ciclo de vida. Os alvos `doo` e `sdk` no CMake compilam sem APIs Win32. | Uma parte grande das natives de vídeo 2D/3D, áudio, mídia, loja, janela e dispositivos ainda fica em `simulator/main.cpp`; não existe backend visual Linux. |
| Ciclo de jogo | `engine/runtime_lifecycle.h` compartilha política de firmware/jogo, pedidos de transição, ordem das etapas de quadro e ponto de orçamento. O simulador Windows e o host headless usam esse coordenador. | A propriedade e carga de VM/cena e as callbacks de cada plataforma ainda pertencem ao host; o coordenador não substitui todo o runtime. |
| Permissões | Compilador e carregador de bytecode restringem `system_*` e instalação/remoção da loja ao firmware privilegiado. | Não há ainda um modelo geral de permissões por capacidade para cada jogo. |
| Saves | O binding compartilhado resolve o contexto ativo em cada chamada e grava saves por namespace de firmware/jogo. O adaptador Windows mapeia os namespaces para o formato atual `saves/<id>.sav`. | A implementação persistente de arquivos ainda é do simulador; não há sincronização de saves. |
| Vídeo | A tela lógica tem 320 × 180. Draw-clear, retângulo, gradiente, texto e sprite passam por comandos compartilhados; o adaptador OpenGL Windows os executa imediatamente para preservar a ordem com 3D. `info.txt` aceita ritmo por jogo. | Malhas, shaders, decoder de mídia e apresentação física continuam no simulador Windows. O host faz pacing de melhor esforço. |
| Controles | D-pad, quatro botões de ação, L/R, Start, Select, Home, analógicos e gatilhos são mapeados no simulador. O teclado e controles XInput são aceitos. | A proposta portátil usa D-pad, Start, Select e quatro ações com nomes provisórios, sem depender de analógicos. O mapeamento atual do PC não define o formato final do portátil. |
| Áudio | Bindings compartilhados representam tons, reprodução/loop de arquivo, parada e volume mestre como eventos; o adaptador XAudio2 mantém IDs e ciclo de voz. `AudioSource` posicional segue no código Windows com atenuação e pan estéreo horizontal. | O binding posicional ainda não foi ligado ao adaptador Windows; não há HRTF, pistas de elevação nem integração específica com fones Bluetooth. |
| Sistema | O firmware Doo mostra um menu inspirado no XMB, com Configurações, Jogos e Loja; há telas de configurações, detalhes e controles. Dudu é a marca do boot/menu, e novas instalações começam com tema amarelo/preto; os temas anteriores continuam disponíveis. | O firmware depende das funções e caminhos fornecidos pelo host Windows. |
| Loja | O simulador aceita catálogo local por `file:///...` ou catálogo HTTP. Ambos usam o parser/validador compartilhado; instalações locais usam staging e recusam substituição. O script PowerShell também funciona offline. | O download HTTP e o registro visual da loja permanecem no adaptador Windows; não há sincronização nem busca automática de pastas. |
| Entrega e ferramentas | Existem compilação, `--check`, `--debug`, 20 testes CTest, `doodle-headless` e GitHub Actions que compila e executa em Linux. O CLI carrega fontes reais do firmware e do Quadrado na mesma VM e percorre XMB → `system_launch` → jogo → HOME → firmware usando o ciclo compartilhado. | O host headless não renderiza em tela nem acessa dispositivos; usa sinks determinísticos. O empacotador é PowerShell/Windows; o depurador é um prompt de console, sem IDE gráfica. O SDK não inclui publicação online. |
| Tempo | `delta_time` e `delta_time_real` usam relógio monotônico. A hora do sistema usa fuso local do Windows por padrão; Configurações > Relógio permite hora manual e offset UTC fixo. | Offsets fixos não aplicam DST/regras de regiões. O modo manual reinicia do valor salvo quando o console é reiniciado. |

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
- `engine/platform_services.h` define contratos C++ sem dependência de SO para recursos, saves, input, display lógico, áudio, relógio, rede e assinaturas. `DirectoryResources` monta pastas com bloqueio de traversal e symlinks. Bindings sob `engine/` ligam saves por programa, botões digitais, relógio, escala de simulação, transições privilegiadas e desenho 2D/texto à VM; tons, reprodução/loop/parada e volume usam eventos de áudio compartilhados. O simulador Windows usa ciclo, saves, controles digitais, relógio, catálogo local, desenho 2D/texto e áudio básico compartilhados. `AudioSource` posicional, loja HTTP, 3D, janela e integração dos dispositivos ainda permanecem majoritariamente no host Windows.
- `engine/directory_resources.h` implementa leitura/listagem de recursos para uma pasta montada sem chamadas de SO; rejeita caminhos absolutos, `..`, separadores invertidos e componentes symlink. O teste symlink é condicional a o host permitir criá-lo.
- `sdk/local_file.h` agora interpreta URI local de forma portátil para caminhos POSIX e Windows, valida escapes e rejeita autoridades remotas; o adaptador de loja Windows usa essa implementação comum.
- `engine/local_catalog.h/.cpp` lê o formato de catálogo atual, valida IDs/caminhos/tamanhos e instala arquivos locais por staging sem sobrescrever instalações. O menu Windows usa esse núcleo ao ler URI local e preserva a exigência de assinatura quando existe chave da loja; a busca HTTP continua no adaptador Windows. `scripts/catalogo-local.ps1` também funciona offline e o SDK segue sem rede.
- `info.txt` aceita `fps:0` para ritmo livre ou qualquer inteiro positivo para o alvo escolhido pelo desenvolvedor. O adaptador Windows desliga o vsync para esse jogo e usa pacing monotônico; a física recebe o intervalo medido completo. Sem metadado, conserva a política antiga. Não existe teto global de FPS.
- Configurações > Relógio aplica offset UTC fixo e hora do sistema ou manual. Em modo manual, a hora avança pelo relógio monotônico. A configuração é salva no save do sistema; offsets fixos não implementam regras regionais nem horário de verão.
- `MemoryLedger` mantém mídia compartilhada em `sistema/mídia`, separada da estimativa de estado mutável do jogo. `vm-runtime/vm_memory.h` percorre instâncias, arrays, structs e strings alcançáveis na cena ativa, evita contar referências compartilhadas duas vezes e aplica o alvo de 16 MiB após os callbacks de cada quadro; ultrapassar o alvo congela o jogo com diagnóstico e permite retornar ao firmware. É medição aproximada após alocação, pois a VM ainda usa o allocator do host; não inclui bytecode, driver, memória do Windows nem mídia compartilhada.
- `doodle --debug` pausa antes da primeira instrução da VM e oferece `continue`, `step` por opcode, `inspect`, breakpoint por arquivo/linha e `quit`. O modelo e os comandos de depuração têm teste portátil; o prompt CLI atual está integrado ao executável Windows e usa snapshots de valores VM.
- `AudioSource` acompanha posição 3D do objeto, atenua por distância e distribui o som entre os dois canais estéreo conforme o lado da câmera. A matemática de pan está num helper portátil e tem teste; não há pistas de elevação nem HRTF.

Esses recortes estabelecem interfaces e fluxos compartilhados, mas ainda não formam um núcleo completo independente. A VM e o ciclo lógico já compilam fora do host Windows; a carga completa de programa e grande parte das natives e backends ainda pertencem ao simulador Windows.

## Pendências de implementação e medição

- O relógio configurável está integrado ao firmware, mas usa offset fixo; falta suporte a zonas regionais com regras de horário de verão e testes de transições DST.
- A medição do jogo é uma estimativa de estado vivo e roda após callbacks por quadro; sem allocator próprio na VM, não é uma guarda no instante da alocação e pode deixar temporários transitórios fora da amostra. A mídia segue global por cache, separada do jogo. Driver gráfico e alocações do Windows continuam fora da medição.
- O áudio espacial atual usa pan estéreo horizontal e atenuação por distância. HRTF e integração específica de fones Bluetooth ainda não existem.
- O depurador mínimo é um prompt de console com comandos por opcode e arquivo/linha; faltam interface gráfica, visualização rica de pilha e integração com um IDE.
- O núcleo ainda não é uma biblioteca completa independente: serviços nativos e renderização/áudio permanecem no simulador Windows.
- A pipeline Linux compila VM/SDK e executa o firmware/jogo real com stubs; ainda falta um host visual não Windows para testar o menu, os controles e os dispositivos reais.
- Os contratos de plataforma para renderização, áudio, rede, assinaturas e recursos já estão definidos, mas os registradores de VM correspondentes ainda moram no host Windows; contratos sozinhos não substituem um backend Linux.
- A camada compartilhada ainda não cobre o catálogo/loja inteiro, todas as APIs de malha/3D, renderer físico, decoder de imagem, saída de áudio, janela e input host. Os bindings portáveis são testados, mas ainda não substituíram o monólito Windows.

## Fora do escopo deste plano

- Escolher processador, tela, bateria, rádio, memória física, conectores ou fornecedores.
- Fixar teto de armazenamento ou mídia antes de medir jogos completos.
- Fazer o SDK depender de rede, conta, loja ou sincronização.
- Exigir analógicos para navegar ou jogar.
- Trocar o visual do firmware atual antes de haver protótipo e motivo validado.
- Afirmar que a Loja procura automaticamente pastas locais: nesta branch o usuário informa uma URI `file:///...` nas Configurações.
- Afirmar que HRTF, host visual portátil ou medição exata do processo já estão implementados. A medição por jogo é uma estimativa pós-callback do estado VM; o teste `headless_host_test` usa programas mínimos, enquanto `doodle-headless` percorre fontes reais do firmware e de Quadrado com serviços sem dispositivos.
