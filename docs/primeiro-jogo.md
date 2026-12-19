# Doodle Studio: do primeiro arquivo ao ZIP instalável

Este guia descreve o Studio que acompanha o SDK offline. Ele usa PowerShell e Windows Forms já incluídos no Windows, o compilador portátil `doo-tool.exe` e o mesmo host SDL do console. Não requer Visual Studio, CMake, vcpkg, Python nem conexão de rede na máquina de quem cria o jogo.

## Começar

1. Extraia `Doodle-Studio.zip` para uma pasta local. Caminhos com espaços e caracteres acentuados são aceitos.
2. Abra `DoodleStudio.bat` ou `DoodleStudio.ps1`.
3. Escolha **Novo projeto**, selecione uma pasta vazia e o modelo 2D ou 3D.
4. Selecione `main.doo` na lista, edite e use **Salvar**.
5. Use **Compilar e validar**. Erros do compilador aparecem no painel inferior; um código de saída zero produz `ok`.
6. Use **Executar** para compilar o projeto, criar uma cópia temporária isolada e abri-la no host SDL. Start inicia o jogo; Esc retorna ao firmware. Os saves de execução ficam nessa pasta temporária, não junto aos saves de outro Doodle.
7. Use **Depurar** para abrir o mesmo host com o depurador interativo. No prompt, `help` lista comandos, `b main.doo:12` coloca um breakpoint, `continue` (ou `c`) continua, `step` (`s`) avança uma instrução, `inspect` (`i`) mostra locals/fields/stack e `q` encerra. O depurador pausa no firmware primeiro; defina o breakpoint no arquivo do projeto e continue até o jogo.
8. Use **Empacotar ZIP** para validar o código e criar o jogo sem fontes. Extraia a pasta do jogo em `Doodle\games\<id>` de uma instalação do console.

## Estrutura de projeto

```text
MeuJogo/
  main.doo       objeto raiz do jogo
  info.txt       titulo: Meu Jogo; fps: 60
  icon.png       capa opcional do menu (320×180 recomendado)
  *.doo          outros objetos; compilados em conjunto
  imagens, sons, modelos e shaders opcionais
```

O objeto declarado em `main.doo` recebe `create`, `step` e `draw`. Destruir a raiz termina a sessão. Recursos são lidos por caminho relativo à pasta do jogo. Consulte [manual.md](manual.md) para sintaxe, controles, API e exemplos completos.

## Orçamento de memória

O perfil oficial do console é **32 MiB por jogo**. Durante o jogo, pressione **F3** para abrir/fechar o monitor. O número de RAM Doo é uma estimativa do estado vivo alcançável pela cena, verificada após os callbacks; não representa o processo inteiro, drivers ou alocações externas. A comparação interna de 16 MiB não é uma opção de usuário.

Esta é uma estimativa de estado Doo, não uma medição do processo inteiro. Conta capacidade reservada de instâncias, arrays e payload de strings e structs. Não intercepta o heap nativo, bytecode/código, temporários, fragmentação do allocator, buffers de áudio, texturas/driver/GPU ou a memória residente do firmware. Recursos são compartilhados ou atribuídos pelo host; o resumo do Studio mede o tamanho dos arquivos no disco, não RAM carregada. Use o medidor como dado comparável entre quadros e jogos, sem tratá-lo como perfil completo de hardware.

O host não impõe uma taxa global de quadros. `fps:` em `info.txt` pede um ritmo por jogo; o desenvolvedor escolhe o valor ou usa `0` para deixar livre.

## Limites da primeira versão do Studio

- O editor é leve e sem realce sintático nem autocomplete; a linguagem e as mensagens do compilador continuam disponíveis.
- O depurador interativo usa uma janela de terminal separada, ligada à VM real. Não há interface gráfica de inspeção ainda.
- O modelo 3D mostra objetos e recursos exemplo. O Studio não inclui editor de cenas, modelador, editor de áudio nem publicador remoto.
- O empacotador gera um ZIP de jogo. Envio, loja pública, contas, colaboração e SDK online não fazem parte deste kit offline.
- Os caminhos de execução são temporários e isolados; feche o jogo para devolver o controle ao Studio. Os resultados de depuração são gravados apenas pelo desenvolvedor quando clicar Salvar.
