TARGET_ELF := build/nextos.elf
TARGET_ISO := build/nextos.iso

CC := gcc
LD := ld

CFLAGS := -m64 -march=x86-64 -mcmodel=kernel -mabi=sysv \
          -ffreestanding -mno-red-zone -mno-mmx -mno-sse -mno-sse2 -fno-stack-protector \
          -fno-stack-check -fno-lto -fno-PIC \
          -Wall -Wextra -Isrc/kernel

LDFLAGS := -T linker.ld -m elf_x86_64 -nostdlib -static

C_SRCS := $(shell find src -name '*.c')
C_OBJS := $(patsubst src/%.c, build/%.o, $(C_SRCS))

.PHONY: all iso run run-uefi clean

all: $(TARGET_ISO)

build/%.o: src/%.c
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c $< -o $@

$(TARGET_ELF): $(C_OBJS) linker.ld
	@mkdir -p $(dir $@)
	$(LD) $(LDFLAGS) $(C_OBJS) -o $@

$(TARGET_ISO): $(TARGET_ELF) boot/limine.conf
	@mkdir -p iso_root/boot
	cp $(TARGET_ELF) iso_root/boot/nextos.elf
	cp boot/limine.conf iso_root/boot/limine.conf
	cp boot/limine-bios.sys boot/limine-bios-cd.bin boot/BOOTX64.EFI iso_root/boot/ 2>/dev/null || true
	xorriso -as mkisofs -b boot/limine-bios-cd.bin \
		-no-emul-boot -boot-load-size 4 -boot-info-table \
		--efi-boot boot/BOOTX64.EFI \
		-efi-boot-part --efi-boot-image --protective-msdos-label \
		iso_root -o $(TARGET_ISO)
	./boot/limine bios-install $(TARGET_ISO) 2>/dev/null || true

run: $(TARGET_ISO)
	qemu-system-x86_64 -M q35 -m 512M -cdrom $(TARGET_ISO) -serial stdio

run-uefi: $(TARGET_ISO)
	qemu-system-x86_64 -M q35 -m 512M -cdrom $(TARGET_ISO) \
		-drive if=pflash,format=raw,readonly=on,file=/usr/share/ovmf/x64/OVMF_CODE.4m.fd \
		-serial stdio

clean:
	rm -rf build iso_root
