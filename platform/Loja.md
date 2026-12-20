# Loja Doodle 0.8

O padrão é https://omniconvert.tech/. Para uma instância própria local use http://127.0.0.1:17808/. Para publicar jogos nessa edição, use o painel Publicar do site. Consulte web08/README.md na edição D. As instruções abaixo descrevem a alternativa estática, sem contas.

Abra portal.exe e acesse http://127.0.0.1:17806/ neste PC. Para usar essa alternativa, troque o endereço em shop/url.txt pela URL acima. Para oferecer outros jogos, copie os arquivos ID.dgame para portal e execute `.\packages.exe shelf portal`. O portal é local e atende apenas a conexões do próprio computador. Para encerrar use `.\portal.exe stop`.

## Conectar o console

O catálogo local continua disponível sem rede. Para usar outro catálogo, peça o endereço da pasta ao responsável pela loja. Na pasta shop ao lado de doodle.exe, crie url.txt com uma única linha contendo o endereço HTTPS da pasta que contém catalog.json. O endereço deve ser direto, sem parâmetros, credenciais ou redirecionamentos. Para desenvolvimento, também é possível usar HTTP em localhost.

Abra a Loja pelo carrossel. Pressione o botão X do console, tecla A do teclado, para alternar para a loja online. Pressione X novamente para sincronizar. Use cima e baixo para alternar entre todos, novos, atualizações e instalados. Use esquerda e direita para ver os jogos. Y abre a ficha. A confirma e B volta.

A sincronização baixa a lista e as capas. O jogo é baixado após confirmação. A última lista recebida fica em shop/current. Em caso de erro, confira shop/error.txt. Para trocar de fornecedor, altere url.txt e sincronize de novo. O fornecedor precisa permanecer acessível até o fim do download.

Use apenas endereços de confiança. Os hashes detectam divergência em relação ao índice recebido. O operador desse índice controla também os hashes e os identificadores de atualização. Uma versão diferente é sinalizada como atualização mesmo quando for anterior. Compare versões antes de substituir. O identificador define o espaço dos saves.

## Preparar um catálogo com a edição D

1. Configure titulo, autor, descricao e versao em info.txt do projeto. Use uma linha por campo, como `autor: Estúdio Sol`.
2. Execute `.\doo.cmd pack MeuJogo`. Copie o arquivo ID.dgame de .doodle para uma pasta dedicada, por exemplo Vitrine. Não altere o nome do pacote.
3. Execute `.\doo.cmd storefront Vitrine`. O comando verifica os pacotes e gera catalog.json e as capas ID.png. Ao substituir uma capa, retire da pasta o PNG da versão anterior. Use PNG com até 1 MiB e dimensões inferiores a 2048 por eixo. O catálogo admite até 100 jogos.
4. Hospede somente os arquivos de Vitrine em um servidor estático HTTPS sob seu controle. Para desenvolvimento local com Python, execute `python -m http.server 8080 --bind 127.0.0.1 --directory Vitrine` e use `http://127.0.0.1:8080/` em shop/url.txt.
5. Distribua o endereço da pasta. Para atualizar um jogo, mantenha o ID, altere versao, empacote e gere o índice de novo. Disponibilize o índice por último.

A ferramenta gera arquivos localmente. Não envia pacotes, perfis, capturas ou saves a um serviço. O console consulta o servidor configurado pelo usuário por GET. O formato .dgame conserva o contrato de runtime 0.5. A cota de armazenamento instalado continua compartilhada pelos perfis.