# Doodle 0.3 · Linux convidado

O kernel e os módulos i386 vêm do [Tiny Core Linux 16.x](https://mirror.math.princeton.edu/pub/tinycorelinux/16.x/x86/release/distribution_files/). O kernel é o 6.12.11-tinycore, sob GPL-2.0, com [fontes, configuração e patches disponíveis no espelho](https://mirror.math.princeton.edu/pub/tinycorelinux/16.x/x86/release/src/kernel/). Para a cópia local, `prepare.py` verifica os SHA-256, mantém o original e altera o campo de boot `initrd_addr_max` no deslocamento 0x22c para 0x01ffffff em `vmlinuz-doodle`. Assim o QEMU carrega inclusive o initramfs na metade inferior da RAM.

O comando `python initramfs.py caminho/do/init saida.cpio.gz` gera um arquivo newc com o ELF estático i386, os seis módulos de VirtIO, os dispositivos essenciais e os diretórios para procfs e sysfs. O PID 1 chama `doodle_devices()` de `devices.h` para montar ambos os sistemas e descobrir a porta `/dev/vport0p1`. A opção `--root pasta` permite incluir arquivos estáticos adicionais. O sistema de arquivos é volátil.

O QEMU expõe 64 MiB e o argumento `mem=32M` limita o Linux à metade inferior, que inclui kernel, memória reservada pelo PC, initramfs, drivers e interface. O /proc/meminfo mostra apenas a parte administrada pelo alocador Linux. Os 32 MiB superiores são acessados pelo runtime confiável por meio de mmap de /dev/mem com deslocamento 0x02000000. O programa Doo deve acessar essa arena exclusivamente pelo alocador da VM. Este mecanismo separa a reserva física e não protege o jogo contra código nativo privilegiado. ACPI e SMM devem permanecer desligados nesta máquina para evitar que tabelas de firmware ocupem o final da RAM. Encerrar com RB_AUTOBOOT e -no-reboot.

Para reproduzir a prova independente em PowerShell, a partir de work/v03-tools/linux após executar prepare.py e preparar QEMU e Zig.

```powershell
../zig-windows-x86_64-0.13.0/zig.exe cc -target x86-linux-musl -static -Os -s ../../doodle03/platform/linux/boot_probe.c -o init
../python/python.exe ../../doodle03/platform/linux/initramfs.py init boot.cpio.gz
../qemu/qemu-system-i386.exe -L ../qemu/share -machine pc,accel=tcg,acpi=off,smm=off -cpu max -m 64M -nodefaults -display none -no-reboot -serial stdio -monitor none -net none -kernel vmlinuz-doodle -initrd boot.cpio.gz -append 'mem=32M acpi=off console=ttyS0,115200 panic=-1 rdinit=/init' -device virtio-serial-pci -chardev file,id=doodle,path=virtio2.log -device virtserialport,chardev=doodle,name=org.doodle.bus,nr=1
```

O programa de prova escreve um padrão diferente na primeira palavra de cada uma das 8192 páginas, verifica a última palavra da arena e escreve uma mensagem de controle pelo dispositivo VirtIO. O boot de prova registrou MemTotal de 20144 KiB, MemAvailable de 14252 KiB e ausência de swap. A interface completa deve ser medida separadamente.
