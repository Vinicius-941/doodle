# Google Cloud + Cloudflare R2 • implantação de homologação

Nada neste pacote é ativado ao extrair. A instalação Linux genérica vem depois destas instruções. Para Google Cloud use o destino do túnel indicado aqui no lugar do nome api.

1. Confira se a conta possui franquia Compute Engine livre e se ela não está em uso. Configure alertas. Alertas não interrompem cobrança. A máquina e2-micro é compartilhada, com apenas 1 GiB. O disco padrão de 30 GB inclui o sistema. Tráfego externo, armazenamento extra e operações do R2 podem gerar cobranças.
2. No Cloud Shell, após revisar o projeto e as cotas, use DOODLE_PROJECT=ID_DO_PROJETO sh google-cloud.sh provision uma única vez. O script cria recursos reais na Carolina do Sul. Não cria IPv4 público, NAT ou portas de internet abertas para entrada. Requer acesso IAP e OS Login administrativo. Não repita sem conferir os recursos já criados em caso de erro.
3. Acesse pelo comando SSH exibido. Transfira o pacote via gcloud compute scp com --tunnel-through-iap. Instale Docker Engine com Compose v2. Confira conectividade IPv6 dos repositórios de pacotes e das imagens. Se falhar, não adicione NAT pago. É possível preparar as imagens Linux x86-64 fora da VM e transferi-las pelo IAP.
4. Execute a instalação privada abaixo. Para os comandos de gestão nesta VM, exporte COMPOSE_FILE=compose.yaml:google.yaml na mesma sessão administrativa. No Cloudflare Tunnel encaminhe doodle.omniconvert.tech para http://127.0.0.1:17808. O segundo arquivo usa a rede do host para o túnel IPv6. Mantenha o MySQL em seu socket privado.
5. Crie um bucket R2 privado chamado doodle-catalog. O Worker edge.mjs só distribui jogos e capas aprovados. No computador de desenvolvimento instale o Wrangler, autentique a conta e publique com npx wrangler deploy na pasta deste pacote. O arquivo wrangler.toml só contém rotas de homologação. FILL começa em no e objetos ausentes geram 503. Durante a primeira carga use yes e publique novamente. Abra os arquivos aprovados para popular o bucket. Volte para no após replicar para evitar novas leituras grandes da VM. Repita ao aprovar novos conteúdos. Cada cópia inicial consome saída do Google e cada solicitação consulta metadados no servidor.
6. O bucket do catálogo deve ficar separado do bucket de backups. Não use dados reais na homologação. Antes de transferir o domínio principal, confira login, catálogo, saves, disponibilidade IPv6 e faturamento. Publique rotas equivalentes para omniconvert.tech somente na virada. Para reverter, volte o túnel e remova as rotas novas, preservando os dados.

# Doodle Server 0.9.8 • prévia Linux

O pacote contém a API 0.2, portal, jogos de exemplo, MySQL 8.4 e configuração do Cloudflare Tunnel. Funciona como projeto Docker Compose, sem exigir uma conta Oracle. Exige Linux com Docker Compose v2, OpenSSL e espaço persistente. Ainda não validado em produção.

## Instalação privada

Extraia para uma pasta exclusiva em um servidor Linux. Execute os comandos como administrador nessa pasta. Não publique a pasta private. Use uma conta dedicada ao serviço e mantenha acesso administrativo restrito.

1. Execute `sh manage.sh init` para preparar chaves, arquivos e banco. Aguarde o MySQL iniciar.
2. Se quiser migrar, faça a restauração abaixo ANTES do primeiro start.
3. Execute `sh manage.sh start`. A API fica em 127.0.0.1:17808 e o banco usa socket Unix. O endereço /api/health consulta o MySQL. Use `sh manage.sh status` e `sh manage.sh logs`. Os contêineres reiniciam com o Docker salvo se parados deliberadamente.
4. Cadastre a conta no portal e use `sh manage.sh moderator NOME` no servidor. A Central Online disponibiliza estatísticas e denúncias à moderação.
5. Use `sh manage.sh stop` para parar. Não remova a pasta private.

## Migração

Bloqueie alterações na origem antes da cópia final. No servidor Windows, use Node 24 com as dependências instaladas e rode `node server.js backup` na pasta web08 desta edição. Transfira por canal privado o JSON gerado e a pasta files do diretório de backups para private/data/backups. Os arquivos incluem informações confidenciais. Não envie esses dados para um repositório.

Na instalação nova e vazia, execute `sh manage.sh restore IDENTIFICADOR` usando o nome do JSON sem extensão. A restauração recusa bancos ocupados. Volte ao passo 3. Os usuários precisam entrar de novo e vincular os consoles. Preserve a instalação original para reversão. Uma migração pode ser revertida apontando o túnel à origem anterior, desde que não tenha havido novas gravações na instalação remota.

## Publicação opcional

Configure no painel da Cloudflare um túnel gerenciado com destino http://api:17808 e hostname de homologação aceito pelo servidor (doodle.omniconvert.tech). Salve o token diretamente no servidor em private/tunnel. Execute `sh manage.sh public`. Só transfira omniconvert.tech após confirmar o serviço e a migração. O domínio dos consoles permanece omniconvert.tech. Não mantenha dois bancos recebendo gravações em paralelo.

## Backups

O serviço cria snapshots locais diários. Para R2, instale restic e crie um bucket privado. Em private/r2.env grave as três variáveis RESTIC_REPOSITORY (s3:https://CONTA.r2.cloudflarestorage.com/BUCKET), AWS_ACCESS_KEY_ID e AWS_SECRET_ACCESS_KEY, uma por linha, formato shell. Proteja o arquivo com modo 600. Execute `sh manage.sh r2-init` uma vez e guarde uma cópia de private/restic.key em local seguro separado. Sem essa chave não é possível decifrar os backups.

Agende `sh manage.sh r2-backup` diariamente pelo agendador do Linux, com caminho absoluto até o script. O comando cria um snapshot manual e envia o diretório de backups cifrado. A retenção do restic é de 7 diários, 4 semanais e 3 mensais. O histórico local não é apagado automaticamente. Monitore espaço, consumo R2 e limpeza de dados antigos. Os jogos continuam servidos pelo disco do servidor. Não há bucket público.

## Integração

A Central Online está em /online.html. Logs e contas ficam fora da imagem. A sincronização de saves requer uma transferência manual inicial, perfil vinculado e a opção de sincronização do console. A Central permite baixar ou restaurar uma das dez últimas revisões. O endpoint /api/slot/JOGO/SLOT recebe um .dsave no campo file com X-Doodle-Base igual ao digest conhecido ou new. A API de jogos recebe em POST /api/play/JOGO um token de dispositivo e JSON com badge ou board e value. Os resultados são informados pelo cliente, sem validação competitiva.

O WebSocket /online aceita salas temporárias de até quatro conexões e eventos JSON create, join, match, list, ping, leave e data. Não há simulação autoritativa nem integração de partidas nos jogos existentes. Salas desaparecem ao reiniciar. Esta prévia não inclui a distribuição assinada de atualizações do sistema, recuperação por e-mail, moderação avançada, nem toda a API Doo dos serviços sociais.
