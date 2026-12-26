TARGET_ELF := build/nextos-x86_64.elf
TARGET_ISO := build/nextos-x86_64.iso
TARGET_BIOS_ISO := build/nextos-x86_64-bios.iso
TARGET_EFI_IMAGE := build/limine-uefi-cd.bin
TARGET_COMPAT32_FIXTURE := build/apps/probe32.elf

CC := gcc
LD := ld
AS := as
LIMINE := boot/limine
.DEFAULT_GOAL := all

CFLAGS := -m64 -march=x86-64 -mcmodel=kernel -mabi=sysv \
          -ffreestanding -mno-red-zone -mno-mmx -mno-sse -mno-sse2 -fno-stack-protector \
          -fno-stack-check -fno-lto -fno-PIC \
          -Wall -Wextra -Isrc/kernel

LDFLAGS := -T linker.ld -m elf_x86_64 -nostdlib -static
C_SRCS := $(shell find src -name '*.c')
C_OBJS := $(patsubst src/%.c, build/x86_64/%.o, $(C_SRCS)) build/x86_64/kernel/isr_stubs.o

I386_CFLAGS := -m32 -march=i386 -std=gnu11 -O2 -Wall -Wextra \
               -ffreestanding -fno-pie -fno-pic -fno-stack-protector \
               -fno-stack-check -mno-sse -mno-mmx -Iarch/i386 -Isrc/kernel
I386_OBJS := build/i386/boot.o build/i386/kernel.o build/i386/terminal.o \
             build/i386/users.o build/i386/klib.o

.PHONY: all iso bios-iso uefi-tree limine-check run run-uefi clean \
        x86_64 i386 all-arch i386-iso iso-i386 all-iso run-i386 test-users test-compat32 test-efi-image test-net-stack test-fs compat32-fixture

# Keep the familiar default: make creates the x86_64 hybrid BIOS+UEFI ISO.
all: iso

x86_64: $(TARGET_ELF)
all-arch: x86_64 i386

iso: $(TARGET_ISO)
bios-iso: $(TARGET_BIOS_ISO)

build/x86_64/%.o: src/%.c
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c $< -o $@

build/x86_64/kernel/isr_stubs.o: src/kernel/isr_stubs.S
	@mkdir -p $(dir $@)
	$(CC) -m64 -c $< -o $@

$(TARGET_ELF): $(C_OBJS) linker.ld
	@mkdir -p $(dir $@)
	$(LD) $(LDFLAGS) $(C_OBJS) -o $@

limine-check:
	@test -f boot/limine-bios.sys || { echo "ERROR: boot/limine-bios.sys is missing"; exit 1; }
	@test -f boot/limine-bios-cd.bin || { echo "ERROR: boot/limine-bios-cd.bin is missing"; exit 1; }
	@test -f boot/BOOTX64.EFI || { echo "ERROR: boot/BOOTX64.EFI is missing"; exit 1; }
	@test -f $(LIMINE) || { echo "ERROR: Limine host tool boot/limine is missing"; exit 1; }
	@chmod +x $(LIMINE)

$(TARGET_BIOS_ISO): $(TARGET_ELF) $(TARGET_COMPAT32_FIXTURE) boot/limine.conf limine-check
	@command -v xorriso >/dev/null || { echo "ERROR: xorriso is required to create an ISO"; exit 1; }
	@rm -rf build/iso-x86_64-bios
	@mkdir -p build/iso-x86_64-bios/boot
	cp $(TARGET_ELF) build/iso-x86_64-bios/boot/nextos.elf
	mkdir -p build/iso-x86_64-bios/boot/apps
	cp $(TARGET_COMPAT32_FIXTURE) build/iso-x86_64-bios/boot/apps/probe32.elf
	cp boot/limine.conf boot/limine-bios.sys boot/limine-bios-cd.bin build/iso-x86_64-bios/boot/
	cp boot/limine.conf build/iso-x86_64-bios/limine.conf
	xorriso -as mkisofs -R -r -J -b boot/limine-bios-cd.bin \
		-no-emul-boot -boot-load-size 4 -boot-info-table \
		build/iso-x86_64-bios -o $(TARGET_BIOS_ISO)
	$(LIMINE) bios-install $(TARGET_BIOS_ISO)

uefi-tree: $(TARGET_ELF) $(TARGET_COMPAT32_FIXTURE) boot/limine.conf limine-check
	@rm -rf build/uefi
	@mkdir -p build/uefi/EFI/BOOT build/uefi/boot
	cp boot/BOOTX64.EFI build/uefi/EFI/BOOT/BOOTX64.EFI
	cp boot/limine.conf build/uefi/EFI/BOOT/limine.conf
	cp $(TARGET_ELF) build/uefi/boot/nextos.elf
	mkdir -p build/uefi/boot/apps
	cp $(TARGET_COMPAT32_FIXTURE) build/uefi/boot/apps/probe32.elf
	@echo "UEFI tree ready in build/uefi."

$(TARGET_EFI_IMAGE): $(TARGET_ELF) $(TARGET_COMPAT32_FIXTURE) boot/BOOTX64.EFI boot/limine.conf tools/mk_efi_image.py
	@mkdir -p $(dir $@)
	python3 tools/mk_efi_image.py $@ boot/BOOTX64.EFI boot/limine.conf $(TARGET_ELF) $(TARGET_COMPAT32_FIXTURE)
	@test "$$(stat -c %s $@)" -eq 16777216 || { echo "ERROR: EFI image size mismatch"; exit 1; }

$(TARGET_ISO): $(TARGET_ELF) $(TARGET_EFI_IMAGE) $(TARGET_COMPAT32_FIXTURE) boot/limine.conf limine-check
	@command -v xorriso >/dev/null || { echo "ERROR: xorriso is required to create an ISO"; exit 1; }
	@rm -rf build/iso-x86_64
	@mkdir -p build/iso-x86_64/boot
	cp $(TARGET_ELF) build/iso-x86_64/boot/nextos.elf
	mkdir -p build/iso-x86_64/boot/apps
	cp $(TARGET_COMPAT32_FIXTURE) build/iso-x86_64/boot/apps/probe32.elf
	cp boot/limine.conf build/iso-x86_64/limine.conf
	cp boot/limine.conf build/iso-x86_64/boot/limine.conf
	cp boot/limine-bios.sys boot/limine-bios-cd.bin build/iso-x86_64/boot/
	cp $(TARGET_EFI_IMAGE) build/iso-x86_64/boot/limine-uefi-cd.bin
	xorriso -as mkisofs -R -r -J -b boot/limine-bios-cd.bin \
		-no-emul-boot -boot-load-size 4 -boot-info-table --efi-boot boot/limine-uefi-cd.bin \
		-efi-boot-part --efi-boot-image --protective-msdos-label \
		build/iso-x86_64 -o $(TARGET_ISO)
	$(LIMINE) bios-install $(TARGET_ISO)

# A tiny i386 ELF executable used to verify module loading and ELF32 parsing.
compat32-fixture: $(TARGET_COMPAT32_FIXTURE)

$(TARGET_COMPAT32_FIXTURE): tests/apps/probe32.S
	@mkdir -p $(dir $@)
	$(AS) --32 $< -o build/apps/probe32.o
	$(LD) -m elf_i386 -nostdlib -Ttext 0x08048000 -e _start -o $@ build/apps/probe32.o

# 32-bit NextOS kernel: legacy Multiboot/GRUB BIOS path.
i386: build/i386/nextos-i386.elf

build/i386/boot.o: arch/i386/boot.s
	@mkdir -p $(dir $@)
	$(AS) --32 $< -o $@

build/i386/kernel.o: arch/i386/kernel.c
	@mkdir -p $(dir $@)
	$(CC) $(I386_CFLAGS) -c $< -o $@

build/i386/terminal.o: arch/i386/terminal.c arch/i386/terminal.h src/modules/users.h
	@mkdir -p $(dir $@)
	$(CC) $(I386_CFLAGS) -c $< -o $@

build/i386/users.o: src/modules/users.c src/modules/users.h src/kernel/klib.h
	@mkdir -p $(dir $@)
	$(CC) $(I386_CFLAGS) -c $< -o $@

build/i386/klib.o: src/kernel/klib.c src/kernel/klib.h
	@mkdir -p $(dir $@)
	$(CC) $(I386_CFLAGS) -c $< -o $@

build/i386/nextos-i386.elf: $(I386_OBJS) arch/i386/linker.ld
	$(CC) -m32 -nostdlib -no-pie -Wl,-m,elf_i386 -Wl,-T,arch/i386/linker.ld \
		-o $@ $(I386_OBJS)

i386-iso: build/i386/nextos-i386.iso
iso-i386: i386-iso

build/i386/nextos-i386.iso: build/i386/nextos-i386.elf arch/i386/grub/grub.cfg
	@command -v grub-mkrescue >/dev/null || { echo "ERROR: grub-mkrescue is required for the 32-bit ISO"; exit 1; }
	@mkdir -p build/i386/iso/boot/grub
	cp build/i386/nextos-i386.elf build/i386/iso/boot/nextos-i386.bin
	cp arch/i386/grub/grub.cfg build/i386/iso/boot/grub/grub.cfg
	grub-mkrescue -o $@ build/i386/iso

all-iso: iso i386-iso

run: $(TARGET_ISO)
	qemu-system-x86_64 -M q35 -m 512M -cdrom $(TARGET_ISO) -serial stdio

run-i386: i386
	qemu-system-i386 -m 256M -kernel build/i386/nextos-i386.elf

run-uefi: uefi-tree
	@echo "Use build/uefi on a FAT32 EFI partition."

clean:
	rm -rf build iso_root

test-users:
	@mkdir -p build/tests
	$(CC) -O0 -fno-builtin -Isrc -Isrc/kernel tests/users_test.c src/modules/users.c src/kernel/klib.c -o build/tests/users_test
	./build/tests/users_test

test-compat32: $(TARGET_COMPAT32_FIXTURE)
	@mkdir -p build/tests
	$(CC) -O2 -Wall -Wextra tests/compat32_test.c src/compat/elf32.c -o build/tests/compat32_test
	./build/tests/compat32_test
	$(CC) -O2 -Wall -Wextra tests/compat32_file_test.c src/compat/elf32.c -o build/tests/compat32_file_test
	./build/tests/compat32_file_test $(TARGET_COMPAT32_FIXTURE)

test-efi-image: $(TARGET_EFI_IMAGE)
	python3 tests/verify_efi_image.py $(TARGET_EFI_IMAGE) $(TARGET_ELF) $(TARGET_COMPAT32_FIXTURE)

# Host-side tests for the hardware-independent network protocol layer.
test-net-stack:
	@mkdir -p build/tests
	$(CC) -O2 -Wall -Wextra -Isrc/net tests/net_stack_test.c src/net/net_stack.c -o build/tests/net_stack_test
	./build/tests/net_stack_test

# Compile the freestanding read-only ext4 implementation independently.
test-ext4-ro:
	@mkdir -p build/tests
	$(CC) -O2 -Wall -Wextra -Werror -std=gnu11 -Isrc/fs -c src/fs/ext4_ro.c -o build/tests/ext4_ro.o

# Host-side tests for partition parsing and read-only filesystem identification.
test-fs: 
	@mkdir -p build/tests
	$(CC) -O2 -Wall -Wextra -Werror -std=gnu11 -Isrc/fs tests/fs/fs_test.c src/fs/partition.c src/fs/probe.c -o build/tests/fs_test
	./build/tests/fs_test
