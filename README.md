# Doodle

Console experimental com linguagem própria (**Doo**, no formato da GML), compilador, máquina virtual,
simulador para Windows, firmware e SDK para desenvolvimento de jogos.
O compilador, a VM e o simulador são implementados em C++; o firmware, os prefabs
do SDK e os jogos são escritos em Doo.

## Vibe Coding

Este projeto foi desenvolvido com **Vibe Coding**, usando inteligência artificial
para auxiliar na criação e evolução do código a partir de instruções em linguagem natural.

## Compilar e executar

Requisitos: Windows, Visual Studio com as ferramentas de desenvolvimento C++
e CMake 3.20 ou superior.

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

O simulador abre o firmware: um menu no estilo XMB com três colunas — Configurações,
Jogos e Loja — e quatro telas de aplicativo em tela cheia: a loja, as configurações
(volume, tema, endereço da loja e controles), a ficha do jogo (**Y** na lista: capa,
espaço em disco, dados salvos, apagar save e desinstalar) e a tabela de controles.
O tema escolhido vale em todas as telas, e "Desligar o console" fecha o console.
Os arquivos `.doo` são compilados ao carregar o programa; editar um jogo não
exige recompilar o simulador. Mantenha as pastas de código e recursos no local
usado na configuração do CMake.

## Estrutura

| Pasta | Conteúdo |
|---|---|
| `doo-compiler/` | Compilador da linguagem Doo |
| `vm-runtime/` | Máquina virtual e execução do bytecode |
| `simulator/` | Simulador Windows: renderização OpenGL, input e áudio |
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

Com SDL2, SDL2_image, SDL2_ttf e OpenGL instalados, compile e abra o mesmo
firmware e os jogos numa janela SDL/OpenGL:

```sh
cmake -S . -B build-linux -DCMAKE_BUILD_TYPE=Release -DDOODLE_BUILD_LINUX_HOST=ON
cmake --build build-linux --parallel
./build-linux/doodle-linux --root .
```

O smoke gráfico executado na CI usa Xvfb/Mesa, visita Quadrado, DooCraft e
test-3d, testa o retorno ao firmware e instala/abre um pacote local de teste.

Veja o [manual da linguagem Doo e do SDK](docs/manual.md) para as APIs,
exemplos de uso e limitações atuais.

Veja também o [plano do ecossistema](docs/ecossistema.md), que separa o que já está implementado
da proposta de evolução para o emulador Windows e um futuro portátil.

Para o fluxo de instalação sem rede a partir de uma pasta de catálogo, consulte
[store-backend/README.md](store-backend/README.md).
