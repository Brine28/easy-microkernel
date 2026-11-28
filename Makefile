# Kullanım:  make            -> kernel.elf + init.bin + ukernel.iso
#            make run        -> BIOS ile QEMU (seri çıktı terminalde)
#            make run-uefi   -> OVMF ile QEMU (OVMF yolunu ayarla)
CC      ?= gcc
LD      ?= ld
OBJCOPY ?= objcopy

KCFLAGS = -std=gnu11 -O2 -g -Wall -Wextra -ffreestanding -fno-stack-protector -fno-stack-check \
          -fno-pie -fno-pic -m64 -march=x86-64 -mno-80387 -mno-mmx -mno-sse -mno-sse2 \
          -mno-red-zone -mcmodel=kernel -fno-tree-loop-distribute-patterns \
          -fno-asynchronous-unwind-tables -Iinclude -Ikernel -Ilimine-protocol/include
UCFLAGS = -std=gnu11 -O2 -Wall -Wextra -ffreestanding -fno-stack-protector -fno-pie -fno-pic \
          -mno-red-zone -mno-80387 -mno-mmx -mno-sse -mno-sse2 -fno-asynchronous-unwind-tables

KOBJ = build/main.o build/lib.o build/mm.o build/cpu.o build/sched.o build/entry.o

.PHONY: all clean run run-uefi deps
all: ukernel.iso

deps:
	test -d limine-protocol || git clone --depth=1 https://github.com/limine-bootloader/limine-protocol
	test -d limine-binary   || (curl -fL -o limine-binary.tar.gz https://github.com/Limine-Bootloader/Limine/releases/latest/download/limine-binary.tar.gz \
	                            && tar xf limine-binary.tar.gz && $(MAKE) -C limine-binary)

build/%.o: kernel/%.c kernel/kernel.h include/abi.h | deps
	@mkdir -p build && $(CC) $(KCFLAGS) -c $< -o $@
build/entry.o: kernel/entry.S | deps
	@mkdir -p build && $(CC) $(KCFLAGS) -c $< -o $@

kernel.elf: $(KOBJ) kernel/linker.ld
	$(LD) -nostdlib -static -z max-page-size=0x1000 -T kernel/linker.ld -o $@ $(KOBJ)

build/init.o: user/init.c include/abi.h | deps
	@mkdir -p build && $(CC) $(UCFLAGS) -c $< -o $@
init.elf: build/init.o user/user.ld
	$(LD) -nostdlib -static -z max-page-size=0x1000 -T user/user.ld -o $@ build/init.o
init.bin: init.elf
	$(OBJCOPY) -O binary $< $@

ukernel.iso: kernel.elf init.bin limine.conf | deps
	rm -rf iso_root && mkdir -p iso_root/boot/limine iso_root/EFI/BOOT
	cp kernel.elf iso_root/boot/kernel
	cp init.bin iso_root/boot/init.bin
	cp limine.conf limine-binary/limine-bios.sys limine-binary/limine-bios-cd.bin limine-binary/limine-uefi-cd.bin iso_root/boot/limine/
	cp limine-binary/BOOTX64.EFI limine-binary/BOOTIA32.EFI iso_root/EFI/BOOT/
	xorriso -as mkisofs -R -r -J -b boot/limine/limine-bios-cd.bin -no-emul-boot -boot-load-size 4 -boot-info-table \
	        -hfsplus -apm-block-size 2048 --efi-boot boot/limine/limine-uefi-cd.bin -efi-boot-part --efi-boot-image \
	        --protective-msdos-label iso_root -o $@
	./limine-binary/limine bios-install $@
	rm -rf iso_root

run: ukernel.iso
	qemu-system-x86_64 -M q35 -m 256M -cdrom ukernel.iso -boot d -serial stdio -display none -no-reboot -no-shutdown

OVMF ?= /usr/share/OVMF/OVMF_CODE.fd
run-uefi: ukernel.iso
	qemu-system-x86_64 -M q35 -m 256M -cdrom ukernel.iso -drive if=pflash,format=raw,readonly=on,file=$(OVMF) \
	        -serial stdio -display none -no-reboot -no-shutdown

clean:
	rm -rf build iso_root kernel.elf init.elf init.bin ukernel.iso
