# QEMU para Windows

O emulador x86 usa o pacote de 64 bits de Stefan Weil [qemu-w64-setup-20260811.exe](https://qemu.weilnetz.de/w64/2026/qemu-w64-setup-20260811.exe), compilação v11.1.0-12130-ge470268ff4. O script de preparação verifica o [SHA-512 publicado](https://qemu.weilnetz.de/w64/2026/qemu-w64-setup-20260811.sha512) e usa 7-Zip para extrair o executável, bibliotecas, firmware e avisos. A instalação global é dispensável.

O QEMU é distribuído sob a GPL versão 2. Consulte COPYING, COPYING.LIB e share/doc/about/license.html. O distribuidor mantém o [código-fonte](https://github.com/stefanweil/qemu) e as [instruções de compilação](https://qemu.weilnetz.de/w64/). O firmware da máquina PC inclui [SeaBIOS](https://www.seabios.org/) e ROMs de boot. Os componentes de terceiros mantêm suas próprias licenças.

Modo de execução do Doodle 0.3 no Windows

- Máquina PC de 64 MiB, uma CPU i386 com TCG. ACPI e SMM desativados para evitar reservas de firmware no banco do jogo.
- Console serial em boot.log e diagnósticos do emulador em qemu.log.
- Porta virtio-serial org.doodle.bus ligada ao host por conexão TCP em loopback, com porta efêmera. A máquina não possui placa de rede ou disco do PC.
- O Linux recebe mem=32M e a outra metade da RAM física fica reservada para uso do jogo.
