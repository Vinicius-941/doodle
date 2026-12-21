# Doodle Online 0.2

## Servidor deste PC

O servidor web usa Node 24 e MySQL 8.0. A edição D inclui esta pasta ao lado de portal. Com node.exe, npm.cmd e mysqld.exe disponíveis no terminal, execute no PowerShell dentro da edição D

    .\web08\start.ps1

O script inicia uma instância independente em 127.0.0.1 na porta 3307 e o site em http://127.0.0.1:17808/. Se o site já estiver ativo, ele não é substituído. A cópia original do MySQL continua com sua configuração. O servidor Node e o MySQL precisam permanecer ligados. O script não cria inicialização automática com o Windows.

A pasta privada %LOCALAPPDATA%\Doodle08 contém as chaves, os arquivos da instância, os pacotes, os saves, o catálogo inicial e os registros de execução. Não distribua essa pasta. O portal inicial importa os três jogos fornecidos. Depois, a tabela games contém a seleção aprovada.

## Administrar

Crie uma conta pelo site. Para permitir que uma conta específica modere o portal, execute localmente na edição D, substituindo NOME pelo usuário cadastrado

    node .\web08\server.js moderator NOME

Somente o administrador local pode conceder esse papel. Não há senha inicial nem cadastro público de moderadores. A conta escolhida verá os envios no painel Publicar e poderá remover comentários nas páginas dos jogos.

## Publicação e sincronização

- Gere o arquivo com doo.cmd pack e selecione-o em Publicar. O limite de envio é 80 MiB por arquivo, cinco propostas pendentes por conta e cem jogos no catálogo. O servidor confere formato, nomes, tamanhos, manifesto, hashes e cabeçalhos. A revisão humana continua necessária.
- Atualizações exigem o mesmo ID, o mesmo proprietário e outra versão. Use numeração como 1.0.0. O catálogo sinaliza versões diferentes. No console, Start na loja online habilita atualização de versões superiores durante sincronizações solicitadas. Somente jogos instalados pela mesma fonte na 0.8 têm recibo para atualização automática.
- Selecione o perfil ativo no console, entre em Perfil e aperte Start. No site, com a conta aberta, use Vincular console e digite o código em até cinco minutos. Confirme no console. O vínculo é específico do perfil, servidor e usuário do Windows, dura até 90 dias e pode ser revogado no site.
- Em Progresso, Start envia o save atual e Select baixa o save da conta. Confirme antes de substituir. A Central Online oferece as dez últimas revisões por slot. O console pode sincronizar após o primeiro envio manual. Não há fusão de partidas. Guarde backups .dsave.
- O servidor não oferece recuperação de senha por e-mail. Use uma senha exclusiva para essa instalação de teste. O armazenamento local de uploads e versões antigas exige supervisão de espaço em disco.

## Domínio

O servidor aceita o endereço local e doodle.omniconvert.tech com HTTPS pelo proxy. A publicação no domínio depende da autorização do titular da zona e da disponibilidade contínua do PC. Somente o HTTP do portal deve ser encaminhado. O MySQL fica em loopback. Com o endereço público ativo, use https://omniconvert.tech/ no arquivo shop/url.txt dos consoles remotos. Os vínculos precisam ser refeitos se o endereço for alterado.A versão de desenvolvimento gera snapshots diários em %LOCALAPPDATA%\Doodle08\backups quando o novo servidor está em execução. node server.js backup gera a cópia do dia. node server.js restore AAAA-MM-DD exige banco vazio. Sessões são excluídas da cópia. Guarde os backups também fora do PC.
