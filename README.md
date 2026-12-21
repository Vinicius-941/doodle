## Doodle 0.8 para Windows x64

[Versões independentes](platform/versions.json) · [Doodle Online 0.1](https://omniconvert.tech/)

[Guia do servidor 0.8](platform/web08/README.md) · Portal com MySQL local, contas, publicação moderada e saves sincronizados. A edição D inclui web08/start.ps1.

### Alternativa estática da 0.7

Abra **portal.exe** para iniciar a loja em http://127.0.0.1:17806/. Na Loja do Doodle, use X do console duas vezes para sincronizar. O servidor atende somente o PC local. Configurações inclui redes Wi-Fi, Bluetooth clássico e seleção de saída de áudio usando o Windows.

Perfis com nome, cor e avatar, transferência de progresso e loja por catálogo HTTPS configurável. A edição D inclui o comando storefront. [Guia da loja](platform/Loja.md).

A tela inicial reúne perfis, progresso, galeria, estatísticas e atualização local. Pressione baixo para acessar os atalhos e Esc durante o jogo para abrir o menu rápido. A suspensão dura enquanto o console estiver aberto.

[Guia do sistema](platform/LEIA-ME.md) · [SDK Doo](platform/sdk/Doo05.md) · [Referência](platform/sdk/Referencia05.md) · [Cobertura e limitações](PROGRESSO-0.5.md)

- **U** inclui o console, Linux, biblioteca e loja local. Extraia a pasta inteira em um local gravável e abra **doodle.exe**.
- **D** inclui o mesmo console e o SDK de terminal com compilador, depurador, empacotador e modelos 2D e 3D. Execute `.\doo.cmd help` na pasta extraída.

Use as setas, Z para confirmar, X para voltar, Esc para HOME e F3 para o monitor. Quadrado e Vale das Moedas vêm instalados. DooCraft está na loja local.

O QEMU emula a máquina x86 com 64 MiB. Linux recebe 32 MiB e a arena dos jogos Doo recebe os outros 32 MiB. O Doodle implementa a interface, a VM Doo e os dispositivos de vídeo, áudio, controles e armazenamento. A saída é de 640 × 360 e as instalações compartilham 2048 MB decimais. Os recursos gráficos e de áudio do PC ficam fora da arena.

### Novidades da 0.4.0

- F3 mostra FPS, tempo por quadro, RAM e comandos gráficos. F4 ou Start + Select pausa a sessão. F12 salva uma captura.
- Select abre Recentes e Favoritos. Y abre a ficha com tempo de jogo e permite marcar favoritos.
- DooCraft ganhou descarte de blocos fora da câmera e controles digitais de visão. Use Select com as setas.
- O SDK ganhou laços sobre arrays, cinco funções nativas, sprites em grade, tilemaps, névoa e desenho de voxels. Use `doo.cmd bench doo-craft` para medir o jogo ou `doo.cmd profile "Meu Jogo"` para gravar uma sessão em CSV.

**Desempenho do DooCraft** — Na mesma cena com câmera parada, o jogo anterior obteve 7,34 FPS e o otimizado 105,18 FPS. Foram 79 quadros por versão no mesmo emulador 0.4 com monitor ativo. O desempenho varia conforme a máquina e a cena. A pausa mantém o jogo na RAM apenas durante a sessão.

[Guia de desempenho](https://github.com/Vinicius-941/doodle/blob/v0.4.0/platform/sdk/Desempenho.md) · [Novidades de Doo](https://github.com/Vinicius-941/doodle/blob/v0.4.0/platform/sdk/Doo04.md)

[Arquitetura e instruções](https://github.com/Vinicius-941/doodle/blob/v0.4.0/platform/LEIA-ME.md) · [SDK](https://github.com/Vinicius-941/doodle/blob/v0.4.0/platform/sdk/LEIA-ME.md)

O código da 0.4 fica em platform/. Use platform/build.py e platform/package.py com as dependências de platform/linux e platform/qemu, Zig 0.13.0 e MinGW64. O fluxo CMake abaixo pertence à versão anterior.

---

# Doodle

Console experimental com linguagem própria (**Doo**, no formato da GML), compilador, máquina virtual,
firmware e SDK para desenvolvimento de jogos. O host gráfico de produção usa SDL2/OpenGL no Windows e Linux;
o simulador Win32 antigo permanece como alvo opcional de compatibilidade.
O compilador, a VM e o simulador são implementados em C++; o firmware, os prefabs
do SDK e os jogos são escritos em Doo.

## Kit de desenvolvimento

Para criar jogos sem configurar um ambiente de compilação, baixe o pacote
offline **Doodle Studio** na pasta `dist` (ou gere-o com
`scripts/empacotar-sdk.ps1`). O Studio cria projetos 2D/3D, edita Doo, compila,
executa no host SDL, abre o depurador interativo e empacota um ZIP instalável.
O passo a passo e as APIs estão em [docs/primeiro-jogo.md](docs/primeiro-jogo.md). A tipografia bitmap embutida do console está documentada em [docs/doodle-sans.md](docs/doodle-sans.md).
O pacote usa PowerShell/Windows Forms já incluídos no Windows e não consulta a
rede. O depurador pausa na VM real, mas sua interface é terminal; o medidor F3
é uma estimativa do estado mutável da VM, não do processo inteiro.

## Vibe Coding

Este projeto foi desenvolvido com **Vibe Coding**, usando inteligência artificial
para auxiliar na criação e evolução do código a partir de instruções em linguagem natural.

## Compilar e executar

Requisitos: CMake 3.20 ou superior, compilador C++17, SDL2, SDL2_image,
cURL, OpenSSL e OpenGL. A fonte Doodle Sans não depende de SDL_ttf nem de fontes do sistema. No Windows, abra com Visual Studio e use o
manifesto `vcpkg.json`; no Linux, instale as bibliotecas SDL2/OpenGL/cURL/OpenSSL
da distribuição antes de configurar.

```powershell
cmake -B build
cmake --build build --config Release
.\build\Release\doodle.exe
```

A tela do console tem **320 × 180** pixels (16:9) e é ampliada por um número
inteiro de vezes, sem suavizar. Use `--console` para abrir direto em tela cheia
(F11 ou Alt+Enter alterna a qualquer momento) e `--fps` para ligar os
contadores de quadro e de orçamento, que F3 também mostra e esconde. Use
`--debug` para iniciar a VM com depuração interativa no console (`continue`,
`step`, `inspect` e breakpoints por arquivo/linha).

Para executar o firmware/XMB e o jogo Quadrado sem janela, com adapters headless
para os serviços físicos, compile `doodle-headless` e use:

```powershell
cmake --build build --config Release --target doodle-headless
.\build\Release\doodle-headless.exe --root . --frames 240 --trace
```

O SDK offline e multiplataforma também inclui `doo-tool`: `doo-tool --check .` compila o firmware e os
jogos; `doo-tool --build games/quadrado games/quadrado/jogo.doobc .` gera e valida bytecode distribuível.
Esse CLI não abre janela, não usa rede e rejeita natives desconhecidas ou privilegiadas em jogos.

O simulador abre com o mascote crescendo e encolhendo; depois mostra um carrossel 320 × 180
com um jogo em foco, vizinhos menores, Loja e Configurações. **A** abre/joga, **Y** abre a
ficha e voltar mantém a seleção. Loja e ajustes também usam carrosséis. O sistema usa uma
paleta monocromática de amarelo creme, mel e ocre, com o mascote em tons de ouro. A fonte
Doodle Sans é bitmap e não depende de fontes instaladas; veja [docs/doodle-sans.md](docs/doodle-sans.md).
Tema, plano de fundo, volume, catálogo, relógio, tela cheia e tamanho do texto continuam salvos.
`firmware/doodle.png` também alimenta o ícone do executável Windows.
Os arquivos `.doo` são compilados ao carregar o programa; editar um jogo não
exige recompilar o simulador. Mantenha as pastas de código e recursos no local
usado na configuração do CMake.

## Estrutura

| Pasta | Conteúdo |
|---|---|
| `doo-compiler/` | Compilador da linguagem Doo |
| `vm-runtime/` | Máquina virtual e execução do bytecode |
| `simulator/` | Host SDL/OpenGL multiplataforma; adaptador Win32 opcional |
| `firmware/` | Boot, menu e as telas do console, escritos em Doo |
| `sdk/` | Física, modelos, áudio, saves e prefabs em Doo |
| `games/` | Jogos: Quadrado, teste 3D e DooCraft |
| `store-backend/` | Loja digital: servidor estático e script de publicação |
| `tests/` | Testes do compilador, runtime e SDK |
| `docs/` | Manual da linguagem e do SDK |

## Entregar o console

```powershell
.\scripts\empacotar.ps1
```

Monta `dist\Doodle` (e `dist\Doodle.zip`) com o executável, o firmware, os prefabs e os jogos compilados.
Quem receber é só abrir o `doodle.exe` de dentro da pasta: não precisa instalar nada. O console lê o que
está ao lado do executável, então dá para levar a pasta em pendrive.

## Loja

A loja é um servidor de arquivos estáticos — sem framework, sem banco, sem login. Para pôr no ar:

```powershell
.\store-backend\publicar.ps1
python -m http.server 8080 --directory store-backend\loja
```

No console, a terceira coluna do menu lista o catálogo: **A** instala (ou abre, se já estiver instalado) e
**X** atualiza a lista. Detalhes do formato em [store-backend/README.md](store-backend/README.md).

Para instalar sem rede a partir de uma pasta de catálogo já publicada, use
`scripts/catalogo-local.ps1 -Catalogo <pasta> -Listar` e depois
`scripts/catalogo-local.ps1 -Catalogo <pasta> -Instalar <id>`. O empacotador inclui esse auxiliar e o
catálogo gratuito disponível na pasta entregue; o firmware o usa antes do endereço HTTP salvo. A
instalação local não substitui jogos que já existem. A Loja visual também aceita uma URI
`file:///C:/caminho/catalogo` no campo Loja das Configurações para navegar em outro catálogo local.

## Controles

Setas controlam o direcional; **Z / X / A / S** correspondem aos botões
**A / B / X / Y**. **Q / W** são L / R, **Enter** é Start,
**Backspace** é Select e **Esc** retorna ao firmware (HOME). Os analógicos
são as setas (esquerdo) e **I / J / K / L** (direito) no teclado.
Também há suporte a controle XInput.

Consulte os controles específicos do [DooCraft](games/doo-craft/README.md).

## Verificação

```powershell
.\build\Release\doodle.exe --check
ctest --test-dir build -C Release --output-on-failure
```

O primeiro comando compila o firmware e todos os jogos sem abrir janela.
O segundo executa os testes automatizados. Builds e saves locais ficam fora
do controle de versão.

## Host gráfico Linux

O alvo `doodle` usa a mesma fonte SDL2/OpenGL nos dois sistemas. No Linux, com
as bibliotecas SDL2, OpenGL, cURL e OpenSSL instaladas, compile e abra o console:

```sh
cmake -S . -B build-linux -DCMAKE_BUILD_TYPE=Release -DDOODLE_BUILD_SDL_HOST=ON
cmake --build build-linux --parallel
./build-linux/doodle --root .
```

No Windows, o mesmo alvo SDL é `build/Release/doodle.exe`; CMake usa as
dependências do manifesto vcpkg e copia as DLLs necessárias ao lado do programa.
`DOODLE_BUILD_LEGACY_WINDOWS_HOST=ON` adiciona o executável Win32 antigo sem
torná-lo requisito do host SDL. A CI testa os dois builds e executa os pacotes
extraídos; no Linux usa Xvfb/Mesa, visitando Quadrado, DooCraft e test-3d,
retornando ao firmware e instalando/abrindo um pacote local de teste.

Veja o [manual da linguagem Doo e do SDK](docs/manual.md) para as APIs,
exemplos de uso e limitações atuais.

Veja também o [plano do ecossistema](docs/ecossistema.md), que distingue recursos implementados,
arquitetura multiplataforma e etapas que ainda dependem de protótipos e medições.

Para o fluxo de instalação sem rede a partir de uma pasta de catálogo, consulte
[store-backend/README.md](store-backend/README.md).
