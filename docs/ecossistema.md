# Ecossistema Doodle: plano unificado

Este documento junta o estado observado no repositório com uma proposta de evolução. **“Atual”** descreve o código e a documentação existentes nesta cópia; **“Proposto”** registra a direção desejada, ainda sujeita a implementação e medição. O foco é separar o Windows aos poucos e preparar o mesmo ecossistema para um portátil. Não escolhe peças nem define uma lista de hardware.

## Visão do produto

O Doodle é um console de jogos pequenos, com identidade visual própria, um sistema simples de usar e ferramentas para criar, testar e distribuir jogos grátis. O mesmo jogo deve funcionar no emulador Windows e, no futuro, no portátil. O catálogo local funciona antes de qualquer serviço de rede; loja conectada e sincronização são camadas opcionais posteriores.

## O que já existe

| Área | Implementação observada | Limite atual ou diferença para a proposta |
|---|---|---|
| Compilador e VM | `doo-compiler/` compila a linguagem Doo em bytecode; `vm-runtime/` executa objetos, funções e ciclo de vida. Os alvos `doo` e `sdk` no CMake já agrupam código sem APIs Win32. | O host ainda registra grande parte das funções do sistema e do jogo em `simulator/main.cpp`; não há uma interface completa de plataforma compartilhada. |
| Ciclo de jogo | O simulador carrega firmware ou jogo, mantém uma cena e chama os callbacks dos objetos. A VM recebe as funções nativas do host. | A separação entre ciclo comum e serviços exclusivos do sistema ainda é informal. |
| Permissões | Compilador e carregador de bytecode restringem `system_*` e instalação/remoção da loja ao firmware privilegiado. | Não há ainda um modelo geral de permissões por capacidade para cada jogo. |
| Saves | `save_set` e `save_get` usam os dados do programa em execução; cada jogo tem seu arquivo `saves/<id>.sav`. Um jogo só lê o próprio save pela API de jogo. | Formato e diretório são do host Windows; não há sincronização de saves. |
| Vídeo | A tela lógica tem 320 × 180. Há renderização 2D, malhas e shaders de baixo custo. `info.txt` agora pode pedir ritmo por jogo; sem metadado, o host mantém o vsync antigo. | O simulador usa OpenGL e APIs do Windows. O host faz pacing de melhor esforço; renderer e apresentação continuam Windows. |
| Controles | D-pad, quatro botões de ação, L/R, Start, Select, Home, analógicos e gatilhos são mapeados no simulador. O teclado e controles XInput são aceitos. | A proposta portátil usa D-pad, Start, Select e quatro ações com nomes provisórios, sem depender de analógicos. O mapeamento atual do PC não define o formato final do portátil. |
| Áudio | Leitura de WAV e reprodução pelo XAudio2 no simulador. Existem sons posicionais e saída estéreo. | Ainda não há áudio espacial 3D completo; o manual limita a espacialização atual à saída estéreo. |
| Sistema | O firmware Doo mostra um menu inspirado no XMB, com Configurações, Jogos e Loja; há telas de configurações, detalhes e controles. O tema é compartilhado entre as telas. | O firmware depende das funções e caminhos fornecidos pelo host Windows. |
| Loja | Backend de arquivos estáticos, catálogo de texto, download em segundo plano, assinatura opcional/validada quando configurada e instalação em `games/`. Não há conta nem pagamento. `scripts/catalogo-local.ps1` lista/instala da pasta sem rede; nesta branch, a tela visual também pode ler uma pasta local por URI `file:///...`. | Não há sincronização nem interface para procurar pastas; o caminho local precisa ser informado nas Configurações. |
| Entrega e ferramentas | Existem compilação, `--check`, sete testes CTest, `scripts/empacotar.ps1` e instalador local de catálogo. O empacotador prepara uma pasta portátil para Windows. | O empacotador é PowerShell/Windows; há erros, mensagens e contadores, mas não há IDE gráfica nem depurador interativo. O SDK não inclui publicação online. |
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
| Memória | Planejar cerca de **16 MiB de RAM por jogo**, isolada da memória do sistema e da mídia carregada. São três orçamentos que precisam ser medidos e exibidos separadamente. Ainda não se fixa o teto da mídia nem se afirma que 16 MiB já foi alcançado; protótipos representativos devem informar o valor final. |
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
- `engine/` define contexto firmware/jogo, transições e uma porta de saves com namespace por programa. O simulador atual usa a sessão durante carga/retorno e grava saves pela porta, que ainda mapeia ao formato conhecido `saves/<id>.sav`. Testes offline verificam privilégio, retorno e isolamento de dois jogos.
- `scripts/catalogo-local.ps1` lista e instala pacotes de uma pasta sem rede, usa staging e preserva instalações existentes. Ele integra-se ao formato da publicação atual e acompanha o pacote Windows. O adaptador de loja aceita `file:///...` além de HTTP para ler catálogo, capas e jogos. A leitura está no host Windows; o SDK segue sem rede.
- `info.txt` aceita `fps:0` para ritmo livre ou qualquer inteiro positivo para o alvo escolhido pelo desenvolvedor. O adaptador Windows desliga o vsync para esse jogo e usa pacing monotônico; a física recebe o intervalo medido completo. Sem metadado, conserva a política antiga. Não existe teto global de FPS.
- Configurações > Relógio aplica offset UTC fixo e hora do sistema ou manual. Em modo manual, a hora avança pelo relógio monotônico. A configuração é salva no save do sistema; offsets fixos não implementam regras regionais nem horário de verão.
- `MemoryLedger` registra em `sistema/mídia` os bytes decodificados das caches globais compartilhadas de textura e áudio. O módulo e teste suportam categorias por jogo, mas o host ainda não registra heap da VM por jogo; portanto não afirma conformidade com 16 MiB. O ledger não impõe limite.

Esses recortes estabelecem interfaces e fluxos que podem ser testados, mas ainda não formam um núcleo completo independente. A VM, os serviços nativos e a maior parte da sessão continuam concentrados no adaptador Windows.

## Pendências de implementação e medição

- O relógio configurável está integrado ao firmware, mas usa offset fixo; falta suporte a zonas regionais com regras de horário de verão e testes de transições DST.
- A contagem de mídia é global por cache, não separa mídia própria de cada jogo. O runtime do jogo, VM, driver gráfico e alocações do Windows ainda não são contabilizados; o orçamento de 16 MiB não está verificado nem aplicado.
- O áudio atual atenua por distância e faz pan estéreo. HRTF/áudio 3D de fones Bluetooth e o fallback de saída ainda não existem.
- A depuração atual oferece tela de erro, mensagens e contadores F3; breakpoints, inspeção interativa da VM e depurador de jogos ainda faltam.
- O núcleo ainda não é uma biblioteca completa independente: serviços nativos e renderização/áudio permanecem no simulador Windows.

## Fora do escopo deste plano

- Escolher processador, tela, bateria, rádio, memória física, conectores ou fornecedores.
- Fixar teto de armazenamento ou mídia antes de medir jogos completos.
- Fazer o SDK depender de rede, conta, loja ou sincronização.
- Exigir analógicos para navegar ou jogar.
- Trocar o visual do firmware atual antes de haver protótipo e motivo validado.
- Afirmar que a Loja procura automaticamente pastas locais: nesta branch o usuário informa uma URI `file:///...` nas Configurações.
- Afirmar que o áudio espacial para fones ou a medição de RAM por jogo de 16 MiB já estão implementados. Essas frentes ainda precisam de interface e medição real.
