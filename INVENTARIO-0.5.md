# Inventário inicial — Doodle 0.4 para 0.5

Base: v0.4.0 (7be64b40a620dd22ac8d60938d391da890329eb5). A árvore foi extraída do objeto Git local, sem arquivos não rastreados nem modificações da cópia anterior.

## Build ativo e percurso do jogo

O README identifica platform/build.py e platform/package.py como fluxo ativo; CMake na raiz é anterior. build.py gera init Linux i686 estático com Zig 0.13.0, host Windows e doo-tool.exe com MinGW64. Usa C++17, SDL2/SDL2_image/SDL2_ttf, OpenGL, Winsock e bibliotecas disponíveis no MinGW. Busca Zig em ../v03-tools/zig-windows-x86_64-0.13.0 e MinGW em MINGW64 (padrão C:/msys64/mingw64). package.py também espera ../v03-tools/qemu e ../v03-tools/linux, licenças e ferramentas; fixa C:/msys64/mingw64 e grava em outputs/Doodle-0.4 fora desta cópia. Conferir todos os insumos e ajustar caminhos antes de rodar. Build limpo ainda não executado.

Fluxo identificado no código: doo.cmd -> sdk/doo.ps1 -> doo-tool.exe --build -> tools/doo_tool.cpp -> compileAll em doo-compiler -> saveBytecode e loadBytecode -> jogo.doobc -> catálogo/instalação -> platform/guest/game.cpp carrega bytecode com loadBytecode na VM. A execução no console ainda não foi demonstrada nesta cópia. Na verificação preliminar, um doo-tool.exe preexistente compilou platform/sdk/templates/2d em out-check/jogo.doobc (71.306 bytes); sua correspondência exata com o commit não foi comprovada.

## Base e lacunas

- platform: QEMU, host, guest, RAM, ferramentas e SDK 0.4; o README descreve 64 MiB, divididos em 32 MiB para Linux e 32 MiB para jogo, 640 × 360 e cota cumulativa de 2.048.000.000 bytes. São características documentadas, não medidas nesta sessão.
- doo-compiler: compilador existente; vm-runtime: bytecode, VM, depurador e contabilização de memória; sdk: prefabs, física, áudio e outras bibliotecas; tools: compilador de terminal. A cobertura de cada requisito da 0.5 ainda requer inspeção e teste.
- Modelos 2D/3D e jogos legados existem; README documenta Quadrado e Vale das Moedas instalados e DooCraft no catálogo. Nenhum foi executado nesta sessão.
- Doo 0.4 documenta laços em arrays e mantém for tradicional e while. O modelo usa object, var, function create/step/draw, literais hexadecimais e arrays. Manter compatibilidade é requisito; a gramática e precedência exatas ainda precisam ser extraídas do compilador.
- doo.ps1 exige main.doo e gera jogo.doobc; pack publica diretório de catálogo. .du, .dgame e .dsave especificados para 0.5 não devem ser declarados implementados.
- O README relata DooCraft a 7,34 e 105,18 FPS em duas versões, 79 quadros cada, câmera parada; dados preexistentes, não reproduzidos aqui.

## Contratos iniciais para evolução

Versão da linguagem D é própria do Doodle, sem dependência de Dlang. A 0.5 deve aceitar main.du e manter projetos .doo, recusando conflito; regras completas de gramática e migração ainda pendentes. .dgame será ZIP com manifesto versionado e bytecode e recursos validados; .dsave será contêiner separado e versionado com ID, slot e integridade; ambos são propostas obrigatórias, ainda não formatos implementados. Dados, limites, compatibilidade, exemplos inválidos e versionamento detalhado devem ser especificados antes de suas implementações.

## Retomada

Inspecionar platform/guest/game.cpp e o caminho de inicialização, exercitar um jogo compilado em instalação temporária do console, documentar sintaxe existente e contratos versionados com exemplos válidos e inválidos. Conferir e registrar dependências reais para build limpo. Manter etapa 01 parcial até concluir essas verificações.
